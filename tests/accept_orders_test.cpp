#include <filesystem>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

#include <gtest/gtest.h>

#include "accept_orders/accept_orders.h"
#include "accept_orders/screen.h"
#include "customer_orders/customer_orders.h"
#include "payment/payment.h"
#include "schedule/schedule.h"
#include "ui/widgets.h"

namespace {

const std::string ME = "B12902001";

// 一筆只有一家店的顧客訂單
customer_orders::OrderRecord draftOrder(const std::string& orderedAt, int storeId, int total = 100,
                                        int quantity = 1) {
    customer_orders::OrderRecord order;
    order.studentId = ME;
    order.orderedAt = orderedAt;
    order.paymentMethod = payment::PaymentMethod::Cash;
    order.itemSubtotal = total;
    order.totalPaid = total;

    customer_orders::StoreOrder store;
    store.storeId = storeId;
    store.storeName = "測試便當店";
    store.itemSubtotal = total;
    store.totalPaid = total;
    store.items.push_back({101, "雞腿便當", total / quantity, quantity});
    order.stores.push_back(std::move(store));
    return order;
}

class AcceptOrdersTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_accept_orders_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        std::string error;
        ASSERT_TRUE(orders_.load(dir_ / "customer_orders.txt", error)) << error;
        ui::setLang(ui::Lang::Zh);
    }

    void TearDown() override { std::filesystem::remove_all(dir_); }

    // 新增一筆訂單，回傳那家店的逐店訂單編號
    int addOrder(const std::string& orderedAt, int storeId, int total = 100, int quantity = 1) {
        std::string error;
        const std::optional<int> id = orders_.add(draftOrder(orderedAt, storeId, total, quantity), error);
        EXPECT_TRUE(id.has_value()) << error;
        const customer_orders::OrderRecord* order = id ? orders_.find(*id) : nullptr;
        return order == nullptr ? 0 : order->stores.front().id;
    }

    std::filesystem::path dir_;
    customer_orders::OrderStore orders_;
};

TEST_F(AcceptOrdersTest, ListsOnlyThisStoresPaidOrdersOldestFirst) {
    const int later = addOrder("2026-12-14 12:30", 1);
    const int earlier = addOrder("2026-12-14 12:00", 1);
    addOrder("2026-12-14 11:00", 2);  // 別家店
    const int delivering = addOrder("2026-12-14 10:00", 1);
    std::string error;
    ASSERT_TRUE(orders_.markDelivering(delivering, 1, error)) << error;

    const auto pending = accept_orders::pendingOrders(orders_, 1);
    ASSERT_EQ(pending.size(), 2U);
    EXPECT_EQ(pending[0].store->id, earlier);
    EXPECT_EQ(pending[1].store->id, later);
    EXPECT_EQ(pending[0].order->studentId, ME);
}

TEST_F(AcceptOrdersTest, FindPendingRejectsOtherStoreAndAcceptedOrders) {
    const int mine = addOrder("2026-12-14 12:00", 1);
    const int other = addOrder("2026-12-14 12:00", 2);
    EXPECT_TRUE(accept_orders::findPending(orders_, 1, mine).has_value());
    EXPECT_FALSE(accept_orders::findPending(orders_, 1, other).has_value());
    EXPECT_FALSE(accept_orders::findPending(orders_, 1, 9999).has_value());

    std::string error;
    ASSERT_TRUE(orders_.markDelivering(mine, 1, error)) << error;
    EXPECT_FALSE(accept_orders::findPending(orders_, 1, mine).has_value());
}

TEST_F(AcceptOrdersTest, ParsesOrderIdFromDashboard) {
    EXPECT_EQ(accept_orders::parseOrderId("#12"), 12);
    EXPECT_FALSE(accept_orders::parseOrderId("12").has_value());
    EXPECT_FALSE(accept_orders::parseOrderId("#").has_value());
    EXPECT_FALSE(accept_orders::parseOrderId("#abc").has_value());
    EXPECT_FALSE(accept_orders::parseOrderId("#0").has_value());
    EXPECT_FALSE(accept_orders::parseOrderId("").has_value());
}

TEST_F(AcceptOrdersTest, ItemSummaryShowsQuantityAboveOne) {
    customer_orders::StoreOrder store;
    store.items = {{101, "雞腿便當", 100, 2}, {102, "滷蛋", 15, 1}};
    EXPECT_EQ(accept_orders::itemSummary(store), "雞腿便當 ×2、滷蛋");
}

TEST_F(AcceptOrdersTest, TodayOrderCountCountsOnlyTodayForThisStore) {
    addOrder("2026-12-14 09:00", 1);
    const int delivering = addOrder("2026-12-14 12:00", 1);
    addOrder("2026-12-13 23:59", 1);  // 昨天
    addOrder("2026-12-14 12:00", 2);  // 別家店
    std::string error;
    ASSERT_TRUE(orders_.markDelivering(delivering, 1, error)) << error;  // 已接的單也算

    const auto now = schedule::parseTime("2026-12-14 18:00");
    ASSERT_TRUE(now.has_value());
    EXPECT_EQ(accept_orders::todayOrderCount(orders_, 1, *now), 2);
    EXPECT_EQ(accept_orders::todayOrderCount(orders_, 3, *now), 0);
}

TEST_F(AcceptOrdersTest, ScreenAcceptsOrderAndItLeavesPendingList) {
    const int id = addOrder("2026-12-14 12:00", 1, 200, 2);
    std::istringstream in("1\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};

    const auto accepted = accept_orders::runAcceptOrder(io, orders_, 1, "#" + std::to_string(id),
                                                        [](const std::string&) { return std::string("小明"); });
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->order->studentId, ME);
    EXPECT_EQ(orders_.findStoreOrder(id)->status, customer_orders::OrderStatus::Delivering);
    EXPECT_TRUE(accept_orders::pendingOrders(orders_, 1).empty());
    EXPECT_NE(out.str().find("小明"), std::string::npos);
    EXPECT_NE(out.str().find("雞腿便當 ×2"), std::string::npos);
    EXPECT_NE(out.str().find("已接單"), std::string::npos);

    // 存檔後重新讀檔，狀態還是外送中
    customer_orders::OrderStore reloaded;
    std::string error;
    ASSERT_TRUE(reloaded.load(dir_ / "customer_orders.txt", error)) << error;
    EXPECT_EQ(reloaded.findStoreOrder(id)->status, customer_orders::OrderStatus::Delivering);
}

// 店家打開接單畫面後，顧客視窗又下了一筆單（檔案被改過）：接單時重新讀檔，
// 回傳的訂單用編號重新找過，學號和店名正確，顧客新下的單也還在
TEST_F(AcceptOrdersTest, AcceptAfterOtherWindowAddedOrderReturnsFreshEntry) {
    const int id = addOrder("2026-12-14 12:00", 1, 200, 2);
    customer_orders::OrderStore customer;
    std::string error;
    ASSERT_TRUE(customer.load(dir_ / "customer_orders.txt", error)) << error;
    std::istringstream in("1\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    const auto accepted = accept_orders::runAcceptOrder(io, orders_, 1, "#" + std::to_string(id),
                                                        [&](const std::string&) {
                                                            // 畫接單畫面時（還沒按接單）顧客視窗下了一筆
                                                            customer.add(draftOrder("2026-12-14 12:05", 1), error);
                                                            return std::string("小明");
                                                        });
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->order->studentId, ME);
    EXPECT_EQ(accepted->store->id, id);
    EXPECT_EQ(accepted->store->status, customer_orders::OrderStatus::Delivering);
    EXPECT_EQ(accept_orders::pendingOrders(orders_, 1).size(), 1U);  // 顧客新下的單沒有被蓋掉
}

TEST_F(AcceptOrdersTest, ScreenBackWithoutAcceptingKeepsOrderPending) {
    const int id = addOrder("2026-12-14 12:00", 1);
    std::istringstream in("abc\n9\n0\n");  // 打錯字、超出範圍都要能重新輸入
    std::ostringstream out;
    ui::Io io{in, out};

    const auto accepted = accept_orders::runAcceptOrder(io, orders_, 1, "#" + std::to_string(id),
                                                        [](const std::string&) { return std::string("小明"); });
    EXPECT_FALSE(accepted.has_value());
    EXPECT_EQ(orders_.findStoreOrder(id)->status, customer_orders::OrderStatus::Paid);
}

TEST_F(AcceptOrdersTest, ScreenShowsMessageForOtherStoreOrMissingOrder) {
    const int other = addOrder("2026-12-14 12:00", 2);
    for (const std::string& selected : {"#" + std::to_string(other), std::string("#9999"), std::string("")}) {
        std::istringstream in("\n");
        std::ostringstream out;
        ui::Io io{in, out};
        const auto accepted = accept_orders::runAcceptOrder(io, orders_, 1, selected,
                                                            [](const std::string&) { return std::string("小明"); });
        EXPECT_FALSE(accepted.has_value());
        EXPECT_NE(out.str().find("這筆訂單已處理或不存在"), std::string::npos);
    }
    EXPECT_EQ(orders_.findStoreOrder(other)->status, customer_orders::OrderStatus::Paid);
}

}  // namespace
