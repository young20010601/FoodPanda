#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "account/account.h"
#include "common/safe_file.h"
#include "customer_orders/customer_orders.h"
#include "customer_orders/screen.h"
#include "menu/menu.h"
#include "order_notes/order_notes.h"
#include "payment/payment.h"
#include "schedule/schedule.h"
#include "ui/widgets.h"

namespace {

schedule::Minutes at(const std::string& text) {
    const auto time = schedule::parseTime(text);
    EXPECT_TRUE(time.has_value()) << text;
    return time.value_or(schedule::Minutes{});
}

const std::string ME = "B12902001";

customer_orders::OrderRecord draftOrder(const std::string& orderedAt, int totalPaid, int storeId = 1) {
    customer_orders::OrderRecord order;
    order.studentId = ME;
    order.orderedAt = orderedAt;
    order.paymentMethod = payment::PaymentMethod::Cash;
    order.itemSubtotal = totalPaid;
    order.deliveryFee = 0;
    order.itemDiscount = 0;
    order.deliveryDiscount = 0;
    order.tip = 0;
    order.totalPaid = totalPaid;

    customer_orders::StoreOrder store;
    store.storeId = storeId;
    store.storeName = "測試便當店";
    store.itemSubtotal = totalPaid;
    store.deliveryFee = 0;
    store.deliveryPayable = 0;
    store.itemDiscount = 0;
    store.tip = 0;
    store.totalPaid = totalPaid;
    store.items.push_back({101, "招牌便當", totalPaid, 1});
    order.stores.push_back(std::move(store));
    return order;
}

class CustomerOrdersFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_customer_orders_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        path_ = dir_ / "customer_orders.txt";
        catalog_.load(dir_ / "stores.txt");
        account::logout();
        ui::setLang(ui::Lang::Zh);
    }

    void TearDown() override {
        account::logout();
        std::filesystem::remove_all(dir_);
    }

    std::filesystem::path dir_;
    std::filesystem::path path_;
    menu::StoreCatalog catalog_;
};

TEST_F(CustomerOrdersFileTest, CreatesFileAddsPaidOrderAndReloads) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;

    const std::optional<int> id =
        store.add(draftOrder("2026-12-10 12:00", 180), error);
    ASSERT_TRUE(id.has_value()) << error;
    EXPECT_EQ(store.of(ME).size(), 1U);

    customer_orders::OrderStore reloaded;
    ASSERT_TRUE(reloaded.load(path_, error)) << error;
    EXPECT_NE(reloaded.find(*id), nullptr);
}

// 兩個視窗（兩個 OrderStore 各自讀檔）：A、B 都在對方存檔前讀進記憶體，再各自新增訂單
TEST_F(CustomerOrdersFileTest, TwoWindowsAddingOrdersKeepBothWithDistinctIds) {
    customer_orders::OrderStore a;
    customer_orders::OrderStore b;
    std::string error;
    ASSERT_TRUE(a.load(path_, error)) << error;
    ASSERT_TRUE(b.load(path_, error)) << error;
    const std::optional<int> first = a.add(draftOrder("2026-12-10 12:00", 100), error);
    ASSERT_TRUE(first) << error;
    const std::optional<int> second = b.add(draftOrder("2026-12-10 12:01", 200), error);
    ASSERT_TRUE(second) << error;
    EXPECT_NE(*first, *second);
    EXPECT_NE(b.find(*first), nullptr);  // B 存檔前先重新讀檔，沒有用舊資料蓋掉 A 的訂單
    customer_orders::OrderStore reloaded;
    ASSERT_TRUE(reloaded.load(path_, error)) << error;
    EXPECT_EQ(reloaded.of(ME).size(), 2U);
}

// 店家視窗接單後，顧客視窗重新讀檔就看到外送中；顧客之後確認收餐也不會把狀態蓋回已付款
TEST_F(CustomerOrdersFileTest, StoreAcceptsInOtherWindowAndCustomerSeesIt) {
    customer_orders::OrderStore customer;
    customer_orders::OrderStore shop;
    std::string error;
    ASSERT_TRUE(customer.load(path_, error)) << error;
    ASSERT_TRUE(shop.load(path_, error)) << error;
    const std::optional<int> orderId = customer.add(draftOrder("2026-12-10 12:00", 100, 1), error);
    ASSERT_TRUE(orderId) << error;
    const int storeOrderId = customer.find(*orderId)->stores.front().id;
    ASSERT_TRUE(shop.markDelivering(storeOrderId, 1, error)) << error;  // 店家視窗啟動後才有這筆訂單
    EXPECT_EQ(customer.find(*orderId)->stores.front().status, customer_orders::OrderStatus::Paid);
    ASSERT_TRUE(customer.refresh(error)) << error;
    EXPECT_EQ(customer.find(*orderId)->stores.front().status, customer_orders::OrderStatus::Delivering);
    ASSERT_TRUE(customer.setMonthlyBudget(ME, 500, error)) << error;
    customer_orders::OrderStore reloaded;
    ASSERT_TRUE(reloaded.load(path_, error)) << error;
    EXPECT_EQ(reloaded.find(*orderId)->stores.front().status, customer_orders::OrderStatus::Delivering);
    EXPECT_EQ(reloaded.monthlyBudgetOf(ME), 500);
}

// 4 個視窗同時各下 10 筆訂單：40 筆都在，交易編號和店家訂單編號都不重複
TEST_F(CustomerOrdersFileTest, ConcurrentWindowsNeverLoseOrDuplicateOrders) {
    {
        customer_orders::OrderStore init;
        std::string error;
        ASSERT_TRUE(init.load(path_, error)) << error;
    }
    std::vector<std::thread> windows;
    std::vector<int> failures(4, 0);
    for (int w = 0; w < 4; ++w) {
        windows.emplace_back([this, w, &failures] {
            customer_orders::OrderStore store;
            std::string error;
            if (!store.load(path_, error)) {
                failures[static_cast<std::size_t>(w)] = 10;
                return;
            }
            for (int i = 0; i < 10; ++i) {
                if (!store.add(draftOrder("2026-12-10 12:00", 100 + i), error)) {
                    ++failures[static_cast<std::size_t>(w)];
                }
            }
        });
    }
    for (auto& window : windows) {
        window.join();
    }
    for (int failed : failures) {
        EXPECT_EQ(failed, 0);
    }
    customer_orders::OrderStore reloaded;
    std::string error;
    ASSERT_TRUE(reloaded.load(path_, error)) << error;
    const auto all = reloaded.of(ME);
    ASSERT_EQ(all.size(), 40U);
    std::vector<int> ids;
    for (const auto* order : all) {
        ids.push_back(order->id);
        for (const auto& store : order->stores) {
            ids.push_back(store.id);
        }
    }
    std::sort(ids.begin(), ids.end());
    EXPECT_EQ(std::adjacent_find(ids.begin(), ids.end()), ids.end());
    EXPECT_FALSE(std::filesystem::exists(common::lockPathOf(path_)));
    EXPECT_FALSE(std::filesystem::exists(dir_ / "customer_orders.txt.tmp"));
}

TEST_F(CustomerOrdersFileTest, RejectsInvalidOrderWithoutChangingStore) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;

    customer_orders::OrderRecord invalid = draftOrder("2026-12-10 12:00", 180);
    invalid.itemDiscount = 1;
    invalid.totalPaid = 179;
    EXPECT_FALSE(store.add(invalid, error).has_value());
    EXPECT_EQ(store.of(ME).size(), 0U);
}

TEST_F(CustomerOrdersFileTest, SummarizesDayWeekMonthAndBudgetThresholds) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;
    ASSERT_TRUE(store.add(draftOrder("2026-12-09 12:00", 100), error).has_value()) << error;
    ASSERT_TRUE(store.add(draftOrder("2026-12-10 12:00", 200), error).has_value()) << error;
    ASSERT_TRUE(store.setMonthlyBudget(ME, 500, error)) << error;

    customer_orders::SpendingSummary summary;
    ASSERT_TRUE(store.spendingSummary(ME, at("2026-12-10 18:00"), summary, error)) << error;
    EXPECT_EQ(summary.today, 200);
    EXPECT_EQ(summary.thisWeek, 300);
    EXPECT_EQ(summary.thisMonth, 300);
    EXPECT_EQ(store.budgetState(ME, 399), customer_orders::BudgetState::WithinLimit);
    EXPECT_EQ(store.budgetState(ME, 400), customer_orders::BudgetState::NearLimit);
    EXPECT_EQ(store.budgetState(ME, 500), customer_orders::BudgetState::LimitReached);
}

TEST_F(CustomerOrdersFileTest, MarksOnlyTheMatchingStoreCompleted) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;
    const std::optional<int> orderId =
        store.add(draftOrder("2026-12-10 12:00", 180), error);
    ASSERT_TRUE(orderId.has_value()) << error;

    const customer_orders::OrderRecord* order = store.find(*orderId);
    ASSERT_NE(order, nullptr);
    ASSERT_FALSE(order->stores.empty());
    EXPECT_FALSE(store.markCompleted(order->stores.front().id, "B12902002", error));
    EXPECT_TRUE(store.markCompleted(order->stores.front().id, ME, error)) << error;
    EXPECT_EQ(store.find(*orderId)->stores.front().status, customer_orders::OrderStatus::Completed);
}

TEST_F(CustomerOrdersFileTest, MarksDeliveringForItsStoreAndPersistsStatus) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;
    const std::optional<int> orderId =
        store.add(draftOrder("2026-12-10 12:00", 180), error);
    ASSERT_TRUE(orderId.has_value()) << error;

    const int storeOrderId = store.find(*orderId)->stores.front().id;
    EXPECT_FALSE(store.markDelivering(storeOrderId, 2, error));
    ASSERT_TRUE(store.markDelivering(storeOrderId, 1, error)) << error;
    EXPECT_FALSE(store.markDelivering(storeOrderId, 1, error));

    customer_orders::OrderStore reloaded;
    ASSERT_TRUE(reloaded.load(path_, error)) << error;
    EXPECT_EQ(reloaded.findStoreOrder(storeOrderId)->status, customer_orders::OrderStatus::Delivering);
    EXPECT_TRUE(reloaded.markCompleted(storeOrderId, ME, error)) << error;
    EXPECT_FALSE(reloaded.markDelivering(storeOrderId, 1, error));
}

TEST_F(CustomerOrdersFileTest, EstimatesEveryDeliveringStoreOrderAndReportsUnavailableEta) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;
    const std::optional<int> earlierOrder =
        store.add(draftOrder("2026-12-10 12:00", 180, 1), error);
    ASSERT_TRUE(earlierOrder.has_value()) << error;
    const std::optional<int> laterOrder =
        store.add(draftOrder("2026-12-10 13:00", 180, 2), error);
    ASSERT_TRUE(laterOrder.has_value()) << error;
    ASSERT_TRUE(store.markDelivering(store.find(*earlierOrder)->stores.front().id, 1, error)) << error;
    ASSERT_TRUE(store.markDelivering(store.find(*laterOrder)->stores.front().id, 2, error)) << error;

    const std::vector<customer_orders::DeliveryEstimate> estimates =
        customer_orders::deliveryEstimates(store.of(ME), [](int storeId) -> std::optional<int> {
            return storeId == 1 ? std::optional<int>{25} : std::nullopt;
        });

    ASSERT_EQ(estimates.size(), 2U);
    EXPECT_EQ(estimates.front().orderId, *laterOrder);
    EXPECT_FALSE(estimates.front().eta.has_value());
    EXPECT_FALSE(estimates.front().error.empty());
    EXPECT_EQ(estimates.back().eta, at("2026-12-10 12:25"));
    EXPECT_TRUE(estimates.back().error.empty());
}

TEST_F(CustomerOrdersFileTest, OrderDetailsShowCustomerNotePerStore) {
    order_notes::setDataPath(dir_ / "order_notes.txt");
    struct NotesPathReset {
        ~NotesPathReset() { order_notes::setDataPath(order_notes::DEFAULT_PATH); }
    } notesPathReset;

    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;
    // 一筆交易兩家店：只有第一家寫了備註
    customer_orders::OrderRecord order = draftOrder("2026-12-10 12:00", 100, 1);
    customer_orders::OrderRecord second = draftOrder("2026-12-10 12:00", 80, 2);
    second.stores.front().storeName = "測試麵店";
    order.stores.push_back(second.stores.front());
    order.itemSubtotal = order.totalPaid = 180;
    const std::optional<int> orderId = store.add(order, error);
    ASSERT_TRUE(orderId.has_value()) << error;
    const customer_orders::OrderRecord* saved = store.find(*orderId);
    ASSERT_NE(saved, nullptr);
    ASSERT_EQ(saved->stores.size(), 2u);
    ASSERT_TRUE(order_notes::save(saved->stores[0].id, "不要香菜", error)) << error;

    account::setCurrentUser({ME, "小明", "資工系"});
    // 1 是設定月上限，2 是這筆訂單 → 看明細 → 返回 → 離開
    std::istringstream in("2\n0\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    customer_orders::runCustomerOrders(io, store, [] { return at("2026-12-10 13:00"); });
    const std::string text = out.str();
    EXPECT_NE(text.find("📝 備註：不要香菜"), std::string::npos);
    // 第二家沒寫備註：明細裡從它的標題到它的「店家實付」之間沒有備註
    const std::size_t secondStore = text.find("#" + std::to_string(saved->stores[1].id) + "  測試麵店");
    ASSERT_NE(secondStore, std::string::npos);
    const std::size_t secondTotal = text.find("店家實付", secondStore);
    ASSERT_NE(secondTotal, std::string::npos);
    EXPECT_EQ(text.substr(secondStore, secondTotal - secondStore).find("📝"), std::string::npos);
}

}  // namespace
