#include <chrono>
#include <filesystem>
#include <functional>
#include <optional>
#include <sstream>
#include <streambuf>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "accept_orders/accept_orders.h"
#include "accept_orders/screen.h"
#include "customer_orders/customer_orders.h"
#include "menu/screen.h"
#include "payment/payment.h"
#include "pickup/pickup.h"
#include "schedule/schedule.h"
#include "store_account/screen.h"
#include "store_account/store_account.h"
#include "ui/app.h"
#include "ui/features.h"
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

// 照順序一行一行給輸入；給第 i 行之前先執行 before(i)：模擬使用者看著畫面時，另一個視窗做了事
class ScriptedInput : public std::streambuf {
public:
    ScriptedInput(std::vector<std::string> lines, std::function<void(std::size_t)> before)
        : lines_(std::move(lines)), before_(std::move(before)) {}

protected:
    int_type underflow() override {
        if (gptr() < egptr()) {
            return traits_type::to_int_type(*gptr());
        }
        if (next_ >= lines_.size()) {
            return traits_type::eof();
        }
        before_(next_);
        current_ = lines_[next_++] + "\n";
        setg(current_.data(), current_.data(), current_.data() + current_.size());
        return traits_type::to_int_type(*gptr());
    }

private:
    std::vector<std::string> lines_;
    std::function<void(std::size_t)> before_;
    std::size_t next_ = 0;
    std::string current_;
};

class AcceptOrdersTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_accept_orders_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        std::string error;
        ASSERT_TRUE(orders_.load(dir_ / "customer_orders.txt", error)) << error;
        pickup::notices().load(dir_ / "pickups.txt");  // 接單、拒單會送通知：寫到暫存檔
        ui::setLang(ui::Lang::Zh);
    }

    void TearDown() override {
        pickup::notices() = pickup::NoticeStore{};  // 全域的通知不要留著已經刪掉的暫存路徑
        std::filesystem::remove_all(dir_);
    }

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

// 接單後不按 0、直接輸入「~」回首頁：顧客一樣收得到 🔔 通知，而且只有一則；沒接單就按 0 不通知
TEST_F(AcceptOrdersTest, AcceptNotifiesCustomerEvenWhenLeavingWithTilde) {
    const int id = addOrder("2026-12-14 12:00", 1);
    const auto runFromHome = [&](const std::string& input) {
        std::istringstream in(input);
        std::ostringstream out;
        ui::Io io{in, out};
        ui::setAnimationsEnabled(false);
        ui::runHome(io, [&](ui::Hotkeys& keys) {
            return ui::Block{keys.add([&](ui::Io& inner) {
                accept_orders::runAcceptOrder(inner, orders_, 1, "#" + std::to_string(id),
                                              [](const std::string&) { return std::string("小明"); });
            }) + " 接單"};
        }, {"後台首頁", "Dashboard"});
    };
    runFromHome("1\n0\n0\n");  // 進接單畫面、返回、離開首頁
    EXPECT_TRUE(pickup::notices().of(ME).empty());

    runFromHome("1\n1\n~\n0\n");  // 進接單畫面、接單、~ 回首頁、離開首頁
    EXPECT_EQ(orders_.findStoreOrder(id)->status, customer_orders::OrderStatus::Delivering);
    pickup::NoticeStore customer;  // 顧客視窗重新讀檔
    customer.load(dir_ / "pickups.txt");
    ASSERT_EQ(customer.of(ME).size(), 1U);
    EXPECT_EQ(customer.of(ME).front()->storeName, "測試便當店");
    EXPECT_EQ(customer.of(ME).front()->message, "店家已接單，餐點外送中");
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
    std::size_t added = 0;
    const auto accepted = accept_orders::runAcceptOrder(io, orders_, 1, "#" + std::to_string(id),
                                                        [&](const std::string&) {
                                                            // 畫接單畫面時（還沒按接單）顧客視窗下了一筆
                                                            if (customer.add(draftOrder("2026-12-14 12:05", 1), error)) {
                                                                ++added;
                                                            }
                                                            return std::string("小明");
                                                        });
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->order->studentId, ME);
    EXPECT_EQ(accepted->store->id, id);
    EXPECT_EQ(accepted->store->status, customer_orders::OrderStatus::Delivering);
    ASSERT_GE(added, 1U);
    EXPECT_EQ(accept_orders::pendingOrders(orders_, 1).size(), added);  // 顧客新下的單都沒有被蓋掉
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

// 拒單：現金訂單顧客還沒付錢，畫面和 🔔 通知都不能寫「退款」；信用卡訂單照舊寫全額退款
TEST_F(AcceptOrdersTest, RejectMentionsRefundOnlyForCardOrders) {
    for (const auto method : {payment::PaymentMethod::Cash, payment::PaymentMethod::CreditCard}) {
        customer_orders::OrderRecord draft = draftOrder("2026-12-14 12:00", 1);
        draft.paymentMethod = method;
        std::string error;
        const auto orderId = orders_.add(draft, error);
        ASSERT_TRUE(orderId.has_value()) << error;
        const int id = orders_.find(*orderId)->stores.front().id;
        std::istringstream in("2\n0\n");
        std::ostringstream out;
        ui::Io io{in, out};
        EXPECT_FALSE(accept_orders::runAcceptOrder(io, orders_, 1, "#" + std::to_string(id),
                                                   [](const std::string&) { return std::string("小明"); }));
        EXPECT_EQ(orders_.findStoreOrder(id)->status, customer_orders::OrderStatus::Cancelled);
        ASSERT_FALSE(pickup::notices().of(ME).empty());
        const std::string message = pickup::notices().of(ME).front()->message;
        if (method == payment::PaymentMethod::Cash) {
            EXPECT_NE(out.str().find("顧客還沒付款，不需退款"), std::string::npos);
            EXPECT_EQ(out.str().find("全額退"), std::string::npos);
            EXPECT_EQ(message, "店家無法接單，訂單已取消，不需付款");
        } else {
            EXPECT_NE(out.str().find("款項已全額退回顧客"), std::string::npos);
            EXPECT_EQ(message, "店家無法接單，訂單已取消並全額退款");
        }
    }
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

// 接單畫面開著時，另一個店家視窗先接走了這筆單：直接按 Enter 重新整理就看到「已處理」，不能再接；最後更新時間會變
TEST_F(AcceptOrdersTest, BlankEnterOnAcceptScreenShowsOrderTakenByOtherWindow) {
    const int id = addOrder("2026-12-14 12:00", 1);
    const auto first = std::chrono::system_clock::now();
    const auto later = first + std::chrono::seconds{75};
    auto now = first;
    ui::setClock([&now] { return now; });
    const std::string firstText = ui::lastUpdatedText();
    now = later;
    const std::string laterText = ui::lastUpdatedText();
    now = first;
    ASSERT_NE(firstText, laterText);

    ScriptedInput script({"", "1", "0"}, [&](std::size_t line) {
        if (line == 0) {  // 店家看著畫面時，另一個視窗接走這筆單
            customer_orders::OrderStore otherWindow;
            std::string error;
            ASSERT_TRUE(otherWindow.load(dir_ / "customer_orders.txt", error)) << error;
            ASSERT_TRUE(otherWindow.markDelivering(id, 1, error)) << error;
            now = later;
        }
    });
    std::istream in(&script);
    std::ostringstream out;
    ui::Io io{in, out};
    const auto accepted = accept_orders::runAcceptOrder(io, orders_, 1, "#" + std::to_string(id),
                                                        [](const std::string&) { return std::string("小明"); });
    ui::setClock({});

    EXPECT_FALSE(accepted.has_value());
    const std::string text = out.str();
    const std::size_t shown = text.find(firstText);
    const std::size_t refreshed = text.find(laterText);
    ASSERT_NE(shown, std::string::npos);
    ASSERT_NE(refreshed, std::string::npos);
    EXPECT_LT(text.find("接單並開始外送"), shown);  // 一開始可以接
    EXPECT_GT(text.find("這筆訂單已處理或不存在"), shown);  // 重新整理後才看到已被接走
    EXPECT_LT(refreshed, text.find("畫面上沒有這個號碼"));  // 空白 Enter 沒有錯誤；之後按 1 才因為沒有接單按鈕而提示
    EXPECT_NE(text.find("重新整理"), std::string::npos);
}

// 店家後台首頁開著時，顧客視窗下了新的單：直接按 Enter 重新整理，待接訂單就出現新的單；最後更新時間會變
TEST_F(AcceptOrdersTest, BlankEnterOnDashboardShowsOrderFromOtherWindow) {
    ui::setLang(ui::Lang::Zh);
    menu::catalog().load(dir_ / "stores.txt");
    store_account::StoreAccountStore accounts(menu::catalog());
    int skippedRows = 0;
    std::string error;
    ASSERT_TRUE(accounts.load(dir_ / "store_accounts.txt", skippedRows, error)) << error;
    ASSERT_EQ(accounts.createAccount(1, "owner.one", "secret1"), store_account::Result::Ok);
    std::istringstream loginInput("1\nowner.one\nsecret1\n");
    std::ostringstream loginOutput;
    ui::Io loginIo{loginInput, loginOutput};
    ASSERT_TRUE(store_account::runStoreAccountScreen(loginIo, accounts));
    ASSERT_EQ(store_account::currentStoreId(), 1);

    ASSERT_TRUE(customer_orders::orders().load(dir_ / "customer_orders.txt", error)) << error;
    accept_orders::registerAcceptOrdersFeature();
    ui::setBackendAccessHandlers([](ui::Io&) { return true; }, [] {});
    const int firstId = addOrder("2026-12-14 12:00", 1);
    int newId = 0;
    const auto first = std::chrono::system_clock::now();
    auto now = first;
    ui::setClock([&now] { return now; });
    const std::string firstText = ui::lastUpdatedText();

    ScriptedInput script({"", "0"}, [&](std::size_t line) {
        if (line == 0) {  // 店家看著首頁時，顧客視窗下了一筆新的單
            customer_orders::OrderStore customerWindow;
            std::string addError;
            ASSERT_TRUE(customerWindow.load(dir_ / "customer_orders.txt", addError)) << addError;
            const std::optional<int> orderId = customerWindow.add(draftOrder("2026-12-14 12:05", 1), addError);
            ASSERT_TRUE(orderId.has_value()) << addError;
            newId = customerWindow.find(*orderId)->stores.front().id;
            now = first + std::chrono::seconds{75};
        }
    });
    std::istream in(&script);
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runBackend(io);
    const std::string laterText = ui::lastUpdatedText();

    ui::setClock({});
    ui::setBackendAccessHandlers({}, {});
    ui::setPendingOrdersProvider({});
    ui::setOrderCountCounter({});
    store_account::logout();

    const std::string text = out.str();
    ASSERT_NE(firstText, laterText);
    const std::size_t refreshed = text.find(laterText);
    ASSERT_NE(text.find(firstText), std::string::npos);
    ASSERT_NE(refreshed, std::string::npos);  // 重新整理後畫面上是新的時間
    ASSERT_LT(firstId, 10);  // 只有個位數編號，「#2」不會誤認成「#20」
    ASSERT_LT(newId, 10);
    const std::string oldOrder = "#" + std::to_string(firstId);
    const std::string newOrder = "#" + std::to_string(newId);
    // 最後更新時間在每一頁的說明列（頁面最下面）：用清畫面的位置找出重新整理後那一頁從哪裡開始
    const std::size_t refreshedFrame = text.rfind("\x1b[2J", refreshed);
    ASSERT_NE(refreshedFrame, std::string::npos);
    EXPECT_LT(text.find(oldOrder), refreshedFrame);
    EXPECT_GT(text.find(newOrder), refreshedFrame);  // 新的單只出現在重新整理之後
    EXPECT_EQ(text.find("畫面上沒有這個號碼"), std::string::npos);  // 空白 Enter 不再顯示錯誤
    EXPECT_NE(text.find("重新整理"), std::string::npos);
}

}  // namespace

// 接單畫面標出「店家訂單 #」和顧客那邊的「交易 #」，跟顧客畫面對得上
TEST_F(AcceptOrdersTest, ScreenLabelsStoreOrderAndCustomerTransaction) {
    const int id = addOrder("2026-12-14 12:00", 1, 200, 2);
    const customer_orders::OrderRecord* order = nullptr;
    for (const auto& entry : accept_orders::pendingOrders(orders_, 1)) {
        order = entry.order;
    }
    ASSERT_NE(order, nullptr);
    const int transaction = order->id;
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    accept_orders::runAcceptOrder(io, orders_, 1, "#" + std::to_string(id),
                                  [](const std::string&) { return std::string("小明"); });
    EXPECT_NE(out.str().find("店家訂單 "), std::string::npos);
    EXPECT_NE(out.str().find("#" + std::to_string(id)), std::string::npos);
    EXPECT_NE(out.str().find("（顧客交易 #" + std::to_string(transaction) + "）"), std::string::npos) << out.str();
}
