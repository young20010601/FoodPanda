#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <regex>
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
#include "customer_orders/screen.h"
#include "ui/app.h"
#include "ui/features.h"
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
    // 店家還沒接單：不能確認收餐
    EXPECT_FALSE(store.markCompleted(order->stores.front().id, ME, error));
    EXPECT_EQ(error, "店家還沒接單，不能確認收餐。");
    EXPECT_EQ(store.find(*orderId)->stores.front().status, customer_orders::OrderStatus::Paid);
    ASSERT_TRUE(store.markDelivering(store.find(*orderId)->stores.front().id, 1, error)) << error;
    EXPECT_FALSE(store.markCompleted(store.find(*orderId)->stores.front().id, "B12902002", error));
    EXPECT_TRUE(store.markCompleted(store.find(*orderId)->stores.front().id, ME, error)) << error;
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
    // 從店家接單（開始外送）的時間起算，不是下單時間：店家晚接單，倒數也不會一接單就變成已送達
    const std::string startedAt = store.find(*earlierOrder)->stores.front().deliveringAt;
    ASSERT_TRUE(schedule::parseTime(startedAt).has_value());
    EXPECT_EQ(estimates.back().eta, *schedule::parseTime(startedAt) + std::chrono::minutes{25});
    EXPECT_TRUE(estimates.back().error.empty());

    // 接單時間有存進檔案；舊資料沒有第 13 欄時改用下單時間
    customer_orders::OrderStore reloaded;
    ASSERT_TRUE(reloaded.load(path_, error)) << error;
    EXPECT_EQ(reloaded.find(*earlierOrder)->stores.front().deliveringAt, startedAt);
    customer_orders::OrderRecord old = *reloaded.find(*earlierOrder);
    old.stores.front().deliveringAt.clear();
    const auto oldEstimates = customer_orders::deliveryEstimates({&old}, [](int) { return std::optional<int>{25}; });
    ASSERT_EQ(oldEstimates.size(), 1U);
    EXPECT_EQ(oldEstimates.front().eta, at("2026-12-10 12:25"));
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
    // 第二家沒寫備註：明細裡從它的標題到它的「店家應付」（現金、還沒送達）之間沒有備註
    const std::size_t secondStore = text.find("#" + std::to_string(saved->stores[1].id) + "  測試麵店");
    ASSERT_NE(secondStore, std::string::npos);
    const std::size_t secondTotal = text.find("店家應付", secondStore);
    ASSERT_NE(secondTotal, std::string::npos);
    EXPECT_EQ(text.substr(secondStore, secondTotal - secondStore).find("📝"), std::string::npos);
}

}  // namespace

namespace {

std::string orderAgainPlain(const std::string& text) { return std::regex_replace(text, std::regex("\x1b\\[[0-9;]*m"), ""); }

// 前台首頁「再點一次」那一區（標題到廣告前），去掉顏色碼
std::string orderAgainSection(const std::string& screen) {
    const std::string text = orderAgainPlain(screen);
    const std::size_t start = text.rfind("再點一次");
    if (start == std::string::npos) {
        return "";
    }
    const std::size_t end = text.find("AD", start);
    return text.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

std::string renderHomeText() {
    ui::Hotkeys keys;
    std::string text;
    for (const auto& line : ui::renderFrontend(keys)) {
        text += line + "\n";
    }
    return text;
}

// 照真的流程跑首頁：第一次畫完後 change（另一個視窗改資料），再直接按 Enter 重新整理；回傳兩次畫面的「再點一次」區
std::vector<std::string> orderAgainBeforeAndAfterEnter(const std::function<void()>& change) {
    std::istringstream in("\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    std::vector<std::string> frames;
    ui::runHome(io, [&](ui::Hotkeys& keys) {
        ui::Block screen = ui::renderFrontend(keys);
        std::string text;
        for (const auto& line : screen) {
            text += line + "\n";
        }
        frames.push_back(orderAgainSection(text));
        if (frames.size() == 1) {
            change();
        }
        return screen;
    }, {"首頁", "Home"});
    return frames;
}

customer_orders::OrderRecord oneStoreOrder(const std::string& studentId, const std::string& orderedAt, int storeId,
                                           const std::string& storeName, const std::string& item, int price,
                                           int quantity) {
    customer_orders::OrderRecord order;
    order.studentId = studentId;
    order.orderedAt = orderedAt;
    order.paymentMethod = payment::PaymentMethod::Cash;
    order.itemSubtotal = price * quantity;
    order.totalPaid = price * quantity;
    customer_orders::StoreOrder store;
    store.storeId = storeId;
    store.storeName = storeName;
    store.itemSubtotal = price * quantity;
    store.totalPaid = price * quantity;
    store.items.push_back({storeId * 100 + 1, item, price, quantity});
    order.stores.push_back(store);
    return order;
}

struct OrderAgainFixture {
    std::filesystem::path dir;
    explicit OrderAgainFixture(const std::string& name)
        : dir(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        ui::setLang(ui::Lang::Zh);
        ui::setAnimationsEnabled(false);
    }
    ~OrderAgainFixture() {
        account::logout();
        ui::setAnimationsEnabled(true);
        std::filesystem::remove_all(dir);
    }
};

}  // namespace

// 首頁「再點一次」：最近點過的店（同店不重複、最多 4 家），店名、餐點、金額跟「訂單與記帳」明細頁一樣
TEST(OrderAgainHomeTest, ShowsRecentStoresAndMatchesOrderDetails) {
    OrderAgainFixture fixture("foodpanda_order_again_data");
    customer_orders::registerCustomerOrdersFeature(fixture.dir / "customer_orders.txt");
    std::string error;
    const std::string alice = "B12902031";
    auto add = [&](const std::string& at, int storeId, const std::string& store, const std::string& item, int price,
                   int quantity) {
        const auto id = customer_orders::orders().add(oneStoreOrder(alice, at, storeId, store, item, price, quantity),
                                                      error);
        EXPECT_TRUE(id.has_value()) << error;
        return id.value_or(0);
    };
    add("2026-12-10 12:00", 1, "甲店", "舊的便當", 80, 1);  // 甲店較舊的一筆：不會再出現
    add("2026-12-11 12:00", 2, "乙店", "乙麵", 60, 1);
    add("2026-12-12 12:00", 3, "丙店", "丙飯", 70, 1);
    add("2026-12-13 12:00", 4, "丁店", "丁湯", 40, 1);
    add("2026-12-14 12:00", 5, "戊店", "戊茶", 30, 1);
    const int newest = add("2026-12-15 12:00", 1, "甲店", "雞腿便當", 100, 2);

    account::setCurrentUser({alice, "顧客甲", "資工系"});
    const std::string section = orderAgainSection(renderHomeText());
    // 由新到舊：甲、戊、丁、丙；乙是第 5 家所以不顯示，甲店舊的那筆也不顯示
    const std::size_t a = section.find("甲店"), e = section.find("戊店"), d = section.find("丁店"),
                      c = section.find("丙店");
    ASSERT_NE(a, std::string::npos) << section;
    ASSERT_NE(c, std::string::npos) << section;
    EXPECT_LT(a, e);
    EXPECT_LT(e, d);
    EXPECT_LT(d, c);
    EXPECT_EQ(section.find("乙店"), std::string::npos);
    EXPECT_EQ(section.find("舊的便當"), std::string::npos);
    EXPECT_NE(section.find("雞腿便當×2 $200"), std::string::npos) << section;
    EXPECT_EQ(section.find("還沒有訂單"), std::string::npos);

    // 跟「訂單與記帳」明細頁比對：點進最新那筆，店家金額和餐點一樣（現金還沒送達，寫「應付」）
    std::istringstream listIn("0\n");
    std::ostringstream listOut;
    ui::Io listIo{listIn, listOut};
    ui::openFeature(listIo, ui::Feature::OrderHistory);
    std::smatch match;
    const std::string list = orderAgainPlain(listOut.str());
    ASSERT_TRUE(std::regex_search(list, match, std::regex("(\\d+) #" + std::to_string(newest) + "\\b")));
    std::istringstream detailIn(match[1].str() + "\n0\n0\n");
    std::ostringstream detailOut;
    ui::Io detailIo{detailIn, detailOut};
    ui::openFeature(detailIo, ui::Feature::OrderHistory);
    const std::string detail = orderAgainPlain(detailOut.str());
    EXPECT_NE(detail.find("甲店"), std::string::npos);
    EXPECT_NE(detail.find("雞腿便當 ×2"), std::string::npos);
    EXPECT_NE(detail.find("店家應付：$200"), std::string::npos);
}

// 沒有訂單、沒登入、檔案不存在、檔案有壞行：都顯示「還沒有訂單」，不會當掉；兩個顧客互不影響
TEST(OrderAgainHomeTest, EmptyMissingBrokenFileAndOtherCustomer) {
    OrderAgainFixture fixture("foodpanda_order_again_empty");
    const std::filesystem::path path = fixture.dir / "customer_orders.txt";
    customer_orders::registerCustomerOrdersFeature(path);  // 檔案不存在：自動建立
    EXPECT_NE(orderAgainSection(renderHomeText()).find("還沒有訂單"), std::string::npos);  // 沒登入
    account::setCurrentUser({"B12902032", "新顧客", "資工系"});
    EXPECT_NE(orderAgainSection(renderHomeText()).find("還沒有訂單"), std::string::npos);  // 新顧客

    std::string error;
    ASSERT_TRUE(customer_orders::orders()
                    .add(oneStoreOrder("B12902033", "2026-12-15 12:00", 7, "別人的店", "別人的飯", 90, 1), error)
                    .has_value())
        << error;
    EXPECT_NE(orderAgainSection(renderHomeText()).find("還沒有訂單"), std::string::npos);  // 看不到別人的
    account::setCurrentUser({"B12902033", "顧客丙", "資工系"});
    EXPECT_NE(orderAgainSection(renderHomeText()).find("別人的店"), std::string::npos);

    // 檔案有壞行：讀不進來就沿用手上的資料，不會當掉；重新註冊（程式重開）時沒有可用的資料，顯示「還沒有訂單」
    const std::string good = common::readFile(path).value_or("");
    ASSERT_TRUE(common::writeFileAtomically(path, good + "這一行壞掉了|||\n"));
    EXPECT_NE(orderAgainSection(renderHomeText()).find("別人的店"), std::string::npos);
    customer_orders::registerCustomerOrdersFeature(path);
    const std::string broken = orderAgainSection(renderHomeText());
    EXPECT_NE(broken.find("還沒有訂單"), std::string::npos) << broken;
    EXPECT_EQ(common::readFile(path).value_or(""), good + "這一行壞掉了|||\n");  // 壞掉的檔案不會被覆蓋
}

// 另一個視窗（另一個程式）下了單，首頁直接按 Enter 就出現在「再點一次」
TEST(OrderAgainHomeTest, BlankEnterShowsOrderFromOtherWindow) {
    OrderAgainFixture fixture("foodpanda_order_again_refresh");
    const std::filesystem::path path = fixture.dir / "customer_orders.txt";
    customer_orders::registerCustomerOrdersFeature(path);
    account::setCurrentUser({"B12902034", "顧客丁", "資工系"});
    const std::vector<std::string> frames = orderAgainBeforeAndAfterEnter([&] {
        customer_orders::OrderStore otherWindow;
        std::string error;
        ASSERT_TRUE(otherWindow.load(path, error)) << error;
        ASSERT_TRUE(otherWindow.add(oneStoreOrder("B12902034", "2026-12-15 12:00", 9, "新開的店", "招牌麵", 75, 1), error)
                        .has_value())
            << error;
    });
    ASSERT_EQ(frames.size(), 2u);
    EXPECT_NE(frames[0].find("還沒有訂單"), std::string::npos);
    EXPECT_NE(frames[1].find("新開的店"), std::string::npos) << frames[1];
    EXPECT_NE(frames[1].find("招牌麵×1 $75"), std::string::npos) << frames[1];
}

// 店家還沒接單：明細頁不顯示確認收餐按鈕、提示要等店家接單；店家接單（外送中）後才出現按鈕，按下去改成已完成
TEST(CustomerOrdersScreenTest, ConfirmReceiptOnlyAfterRestaurantAccepts) {
    OrderAgainFixture fixture("foodpanda_confirm_receipt_after_accept");
    customer_orders::registerCustomerOrdersFeature(fixture.dir / "customer_orders.txt");
    const std::string alice = "B12902041";
    std::string error;
    const auto orderId =
        customer_orders::orders().add(oneStoreOrder(alice, "2026-12-20 12:00", 1, "甲店", "雞腿便當", 100, 1), error);
    ASSERT_TRUE(orderId.has_value()) << error;
    const int storeOrderId = customer_orders::orders().find(*orderId)->stores.front().id;
    account::setCurrentUser({alice, "顧客甲", "資工系"});

    // 從訂單列表找到這筆訂單的按鈕號碼，打開明細頁，再執行 extraInput
    auto openDetail = [&](const std::string& extraInput) {
        std::istringstream listIn("0\n");
        std::ostringstream listOut;
        ui::Io listIo{listIn, listOut};
        ui::openFeature(listIo, ui::Feature::OrderHistory);
        std::smatch match;
        const std::string list = orderAgainPlain(listOut.str());
        EXPECT_TRUE(std::regex_search(list, match, std::regex("(\\d+) #" + std::to_string(*orderId) + "\\b")));
        std::istringstream detailIn(match[1].str() + "\n" + extraInput + "0\n0\n");
        std::ostringstream detailOut;
        ui::Io detailIo{detailIn, detailOut};
        ui::openFeature(detailIo, ui::Feature::OrderHistory);
        return orderAgainPlain(detailOut.str());
    };

    const std::string waiting = openDetail("");
    EXPECT_NE(waiting.find("等待店家接單（現金，送達時付款）"), std::string::npos) << waiting;
    EXPECT_EQ(waiting.find("已付款"), std::string::npos) << waiting;  // 現金還沒收
    EXPECT_NE(waiting.find("應付總額：$100"), std::string::npos) << waiting;
    EXPECT_NE(waiting.find("店家接單後才能確認收餐"), std::string::npos);
    EXPECT_EQ(waiting.find("確認已收到這家店的餐點"), std::string::npos);

    ASSERT_TRUE(customer_orders::orders().markDelivering(storeOrderId, 1, error)) << error;
    const std::string delivering = openDetail("");
    std::smatch button;
    ASSERT_TRUE(std::regex_search(delivering, button, std::regex("(\\d+) 確認已收到這家店的餐點"))) << delivering;
    const std::string confirmed = openDetail(button[1].str() + "\n");
    EXPECT_NE(confirmed.find("已確認收到餐點"), std::string::npos);
    EXPECT_EQ(customer_orders::orders().findStoreOrder(storeOrderId)->status,
              customer_orders::OrderStatus::Completed);
    // 收到餐點時已經付現：改成「實付」
    const std::string completed = openDetail("");
    EXPECT_NE(completed.find("實付總額：$100"), std::string::npos) << completed;
    EXPECT_NE(completed.find("店家實付：$100"), std::string::npos) << completed;
    EXPECT_EQ(completed.find("應付總額"), std::string::npos) << completed;
}

// 取消還沒接的單：現金還沒付，寫「不需付款」；信用卡已經付了，寫「款項已退回」。
// 一筆現金訂單有兩家店、取消其中一家：應付總額只剩另一家
TEST_F(CustomerOrdersFileTest, CashOrderNeverShowsPaidOrRefundedBeforeDelivery) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;
    account::setCurrentUser({ME, "小明", "資工系"});
    // 「2」是最新那筆訂單；明細裡「1」是第一個取消按鈕
    const auto cancelFirst = [&store] {
        std::istringstream in("2\n1\n0\n0\n");
        std::ostringstream out;
        ui::Io io{in, out};
        customer_orders::runCustomerOrders(io, store, [] { return at("2026-12-10 13:00"); });
        return orderAgainPlain(out.str());
    };

    customer_orders::OrderRecord twoStores = draftOrder("2026-12-10 12:00", 100, 1);
    twoStores.stores.push_back(draftOrder("2026-12-10 12:00", 80, 2).stores.front());
    twoStores.itemSubtotal = twoStores.totalPaid = 180;
    ASSERT_TRUE(store.add(twoStores, error)) << error;
    const std::string partial = cancelFirst();
    EXPECT_NE(partial.find("應付總額：$180"), std::string::npos) << partial;  // 取消前
    EXPECT_NE(partial.find("應付總額：$80"), std::string::npos) << partial;   // 取消一家後
    EXPECT_NE(partial.find("已取消這家店的訂單，不需付款。"), std::string::npos) << partial;

    ASSERT_TRUE(store.add(draftOrder("2026-12-10 12:10", 100, 1), error)) << error;
    const std::string cash = cancelFirst();
    EXPECT_NE(cash.find("已取消，不需付款  原訂單金額 $100"), std::string::npos) << cash;
    for (const std::string wrong : {"已付款", "款項已退回", "實付"}) {
        EXPECT_EQ(cash.find(wrong), std::string::npos) << wrong << "\n" << cash;
    }

    customer_orders::OrderRecord card = draftOrder("2026-12-10 12:20", 100, 1);
    card.paymentMethod = payment::PaymentMethod::CreditCard;
    ASSERT_TRUE(store.add(card, error)) << error;
    const std::string cardText = cancelFirst();
    EXPECT_NE(cardText.find("已付款，等待店家接單"), std::string::npos) << cardText;
    EXPECT_NE(cardText.find("實付總額：$100"), std::string::npos) << cardText;
    EXPECT_NE(cardText.find("已取消這家店的訂單，款項已退回"), std::string::npos) << cardText;
    account::logout();
}

// 店家接單前：顧客可以取消、店家可以拒單；改成 CANCELLED 後支出不算這筆，接過的單不能取消
TEST_F(CustomerOrdersFileTest, CancelOrRejectOnlyBeforeAcceptedAndExcludesFromSpending) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;
    const std::optional<int> first = store.add(draftOrder("2026-12-10 12:00", 180, 1), error);
    const std::optional<int> second = store.add(draftOrder("2026-12-10 12:30", 100, 2), error);
    const std::optional<int> third = store.add(draftOrder("2026-12-10 13:00", 50, 1), error);
    ASSERT_TRUE(first && second && third) << error;
    const int firstStore = store.find(*first)->stores.front().id;
    const int secondStore = store.find(*second)->stores.front().id;
    const int thirdStore = store.find(*third)->stores.front().id;

    EXPECT_FALSE(store.cancelByCustomer(firstStore, "B12902099", error));  // 別人的訂單
    EXPECT_TRUE(store.cancelByCustomer(firstStore, ME, error)) << error;
    EXPECT_FALSE(store.cancelByCustomer(firstStore, ME, error));  // 已經取消
    EXPECT_FALSE(store.rejectByStore(secondStore, 1, error));  // 不是這家店的單
    EXPECT_TRUE(store.rejectByStore(secondStore, 2, error)) << error;
    ASSERT_TRUE(store.markDelivering(thirdStore, 1, error)) << error;
    EXPECT_FALSE(store.cancelByCustomer(thirdStore, ME, error));  // 店家已接單
    EXPECT_FALSE(store.markDelivering(firstStore, 1, error));      // 取消的單不能再接

    customer_orders::OrderStore reloaded;  // 狀態有存進檔案
    ASSERT_TRUE(reloaded.load(path_, error)) << error;
    EXPECT_EQ(reloaded.findStoreOrder(firstStore)->status, customer_orders::OrderStatus::Cancelled);
    EXPECT_EQ(reloaded.findStoreOrder(secondStore)->status, customer_orders::OrderStatus::Cancelled);
    customer_orders::SpendingSummary summary;
    ASSERT_TRUE(reloaded.spendingSummary(ME, at("2026-12-10 18:00"), summary, error)) << error;
    EXPECT_EQ(summary.today, reloaded.find(*third)->totalPaid);
}

TEST_F(CustomerOrdersFileTest, StoreMarksOnlyItsDeliveringOrderAsDelivered) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;
    const std::optional<int> paid = store.add(draftOrder("2026-12-10 12:00", 180, 1), error);
    const std::optional<int> delivering = store.add(draftOrder("2026-12-10 12:30", 100, 1), error);
    ASSERT_TRUE(paid && delivering) << error;
    const int paidStore = store.find(*paid)->stores.front().id;
    const int deliveringStore = store.find(*delivering)->stores.front().id;
    ASSERT_TRUE(store.markDelivering(deliveringStore, 1, error)) << error;

    EXPECT_FALSE(store.markDeliveredByStore(paidStore, 1, error));        // 還沒接單
    EXPECT_FALSE(store.markDeliveredByStore(deliveringStore, 2, error));  // 不是這家店的單
    EXPECT_TRUE(store.markDeliveredByStore(deliveringStore, 1, error)) << error;
    EXPECT_FALSE(store.markDeliveredByStore(deliveringStore, 1, error));  // 已經完成
    ASSERT_TRUE(store.cancelByCustomer(paidStore, ME, error)) << error;
    EXPECT_FALSE(store.markCompleted(paidStore, ME, error));              // 取消的單不能變成完成

    customer_orders::OrderStore reloaded;
    ASSERT_TRUE(reloaded.load(path_, error)) << error;
    EXPECT_EQ(reloaded.findStoreOrder(deliveringStore)->status, customer_orders::OrderStatus::Completed);
    EXPECT_EQ(reloaded.findStoreOrder(paidStore)->status, customer_orders::OrderStatus::Cancelled);
}

// 棄單轉賣：買家的消費加上棄單價，原顧客的消費當成退款扣掉；同一份棄單只能記一次（另一個視窗也一樣）；
// 存檔讀回來還在；不改任何店家訂單
TEST(CustomerOrdersResaleTest, ResaleCountsForBuyerRefundsSellerAndIsRecordedOnce) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "foodpanda_resale_record_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};
    const std::filesystem::path path = dir / "customer_orders.txt";
    const std::string BUYER = "B12902002";

    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path, error)) << error;
    ASSERT_TRUE(store.add(draftOrder("2026-12-10 12:00", 100), error).has_value()) << error;
    customer_orders::OrderStore otherWindow;
    ASSERT_TRUE(otherWindow.load(path, error)) << error;

    const customer_orders::ResaleRecord resale{7, BUYER, ME, "2026-12-10 12:30", "測試便當店", "招牌便當", 80};
    ASSERT_TRUE(store.recordResale(resale, error)) << error;
    EXPECT_FALSE(store.recordResale(resale, error));
    EXPECT_EQ(error, "這份棄單已經轉賣過了。");
    EXPECT_FALSE(otherWindow.recordResale(resale, error));  // 另一個視窗手上是舊資料：鎖內重讀後一樣擋下
    customer_orders::ResaleRecord own = resale;
    own.abandonedMealId = 8;
    own.buyerStudentId = ME;
    EXPECT_FALSE(store.recordResale(own, error));  // 不能買自己的棄單

    customer_orders::SpendingSummary buyer;
    customer_orders::SpendingSummary seller;
    ASSERT_TRUE(store.spendingSummary(BUYER, at("2026-12-10 18:00"), buyer, error)) << error;
    ASSERT_TRUE(store.spendingSummary(ME, at("2026-12-10 18:00"), seller, error)) << error;
    EXPECT_EQ(buyer.today, 80);
    EXPECT_EQ(buyer.thisMonth, 80);
    EXPECT_EQ(seller.today, 20);
    EXPECT_EQ(seller.thisWeek, 20);
    EXPECT_EQ(seller.thisMonth, 20);
    EXPECT_TRUE(store.of(BUYER).empty());  // 買家沒有店家訂單
    ASSERT_EQ(store.ofStore(1).size(), 1u);
    EXPECT_EQ(store.ofStore(1).front()->totalPaid, 100);  // 原店家的訂單不變

    customer_orders::OrderStore reloaded;
    ASSERT_TRUE(reloaded.load(path, error)) << error;
    ASSERT_EQ(reloaded.resalesOf(BUYER).size(), 1u);
    ASSERT_EQ(reloaded.resalesOf(ME).size(), 1u);
    EXPECT_EQ(reloaded.resalesOf(ME).front()->amount, 80);
    EXPECT_TRUE(reloaded.resalesOf("B12902003").empty());

    // 同一份棄單出現兩次的檔案是壞資料：不讀
    std::ofstream(path, std::ios::app) << "R|7|B12902003|B12902001|2026-12-10 13:00|80|測試便當店|招牌便當\n";
    customer_orders::OrderStore broken;
    EXPECT_FALSE(broken.load(path, error));
}

// 同一筆訂單在顧客畫面要對得上店家、客訴、棄單的號碼：列表標「#交易（交易）」和每家店的「店家訂單 #」，
// 明細標「交易 #」和每家店的「店家訂單 #」
TEST_F(CustomerOrdersFileTest, ListAndDetailsLabelTransactionAndStoreOrderNumbers) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;
    const std::optional<int> orderId = store.add(draftOrder("2026-12-10 12:00", 100, 1), error);
    ASSERT_TRUE(orderId.has_value()) << error;
    const int storeOrderId = store.find(*orderId)->stores.front().id;

    account::setCurrentUser({ME, "小明", "資工系"});
    std::istringstream in("2\n0\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    customer_orders::runCustomerOrders(io, store, [] { return at("2026-12-10 13:00"); });
    const std::string text = out.str();
    const std::string tx = std::to_string(*orderId);
    const std::string so = std::to_string(storeOrderId);
    EXPECT_NE(text.find("#" + tx + "（交易）"), std::string::npos) << text;
    EXPECT_NE(text.find("（店家訂單 #" + so + "）"), std::string::npos) << text;
    EXPECT_NE(text.find("交易 #" + tx), std::string::npos) << text;
    EXPECT_NE(text.find("店家訂單 #" + so + "  "), std::string::npos) << text;
}
