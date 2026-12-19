#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "customer_chat/customer_chat.h"
#include "customer_chat/screen.h"
#include "customer_orders/customer_orders.h"
#include "payment/payment.h"
#include "pickup/pickup.h"
#include "ui/widgets.h"

namespace {

const std::string ME = "B12902001";
const std::string OTHER = "B12902002";

std::string repeat(const std::string& text, int times) {
    std::string result;
    for (int i = 0; i < times; ++i) {
        result += text;
    }
    return result;
}

// 一筆只有一家店的顧客訂單
customer_orders::OrderRecord draftOrder(const std::string& studentId, int storeId) {
    customer_orders::OrderRecord order;
    order.studentId = studentId;
    order.orderedAt = "2026-12-19 12:00";
    order.paymentMethod = payment::PaymentMethod::Cash;
    order.itemSubtotal = 100;
    order.totalPaid = 100;

    customer_orders::StoreOrder store;
    store.storeId = storeId;
    store.storeName = "測試便當店";
    store.itemSubtotal = 100;
    store.totalPaid = 100;
    store.items.push_back({101, "雞腿便當", 100, 1});
    order.stores.push_back(std::move(store));
    return order;
}

class CustomerChatTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_customer_chat_" +
                std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        std::filesystem::create_directories(dir_);
        customer_chat::setDataPath(dir_ / "customer_chat.txt");
        std::string error;
        ASSERT_TRUE(orders_.load(dir_ / "customer_orders.txt", error)) << error;
        pickup::notices().load(dir_ / "pickup.txt");
        ui::setLang(ui::Lang::Zh);
        ui::setAnimationsEnabled(false);
        ui::setFullScreenEnabled(false);
    }

    void TearDown() override {
        customer_chat::setDataPath(customer_chat::DEFAULT_PATH);
        std::filesystem::remove_all(dir_);
    }

    // 新增一筆訂單，回傳那家店的逐店訂單編號
    int addOrder(const std::string& studentId, int storeId) {
        std::string error;
        const std::optional<int> id = orders_.add(draftOrder(studentId, storeId), error);
        EXPECT_TRUE(id.has_value()) << error;
        const customer_orders::OrderRecord* order = id ? orders_.find(*id) : nullptr;
        return order == nullptr ? 0 : order->stores.front().id;
    }

    void complete(int storeOrderId, int storeId, const std::string& studentId) {
        std::string error;
        ASSERT_TRUE(orders_.markDelivering(storeOrderId, storeId, error)) << error;
        ASSERT_TRUE(orders_.markCompleted(storeOrderId, studentId, error)) << error;
    }

    std::vector<customer_chat::Message> all() {
        std::string error;
        const auto messages = customer_chat::loadAll(error);
        EXPECT_TRUE(messages.has_value()) << error;
        return messages.value_or(std::vector<customer_chat::Message>{});
    }

    std::string fileContent() {
        std::ifstream in(customer_chat::dataPath(), std::ios::binary);
        std::ostringstream content;
        content << in.rdbuf();
        return content.str();
    }

    std::filesystem::path dir_;
    customer_orders::OrderStore orders_;
};

TEST_F(CustomerChatTest, ValidateTrimsAndRejectsBadText) {
    std::string error;
    EXPECT_EQ(customer_chat::validate("  請問要加辣嗎 \t", error), "請問要加辣嗎");
    EXPECT_FALSE(customer_chat::validate("   ", error).has_value());
    EXPECT_FALSE(customer_chat::validate("少冰|去糖", error).has_value());
    EXPECT_FALSE(customer_chat::validate("第一行\n第二行", error).has_value());
    EXPECT_FALSE(customer_chat::validate("紅字\x1b[31m", error).has_value());
}

TEST_F(CustomerChatTest, ValidateCountsUtf8CharactersUpToHundred) {
    std::string error;
    const std::string hundred = repeat("辣a", 50);
    EXPECT_EQ(customer_chat::validate(hundred, error), hundred);
    EXPECT_FALSE(customer_chat::validate(hundred + "x", error).has_value());
    EXPECT_NE(error.find("100"), std::string::npos);
}

TEST_F(CustomerChatTest, EnsureDataFileCreatesHeaderOnly) {
    std::string error;
    ASSERT_TRUE(customer_chat::ensureDataFile(error)) << error;
    EXPECT_EQ(fileContent(), "CUSTOMER_CHAT|1\n");
    EXPECT_TRUE(all().empty());
}

TEST_F(CustomerChatTest, StoreMessageIsSavedAndNotifiesCustomer) {
    const int order = addOrder(ME, 1);
    std::string error;
    ASSERT_TRUE(customer_chat::sendFromStore(orders_, order, 1, " 請問不要辣是完全不要嗎？ ", error)) << error;

    const auto messages = all();
    ASSERT_EQ(messages.size(), 1u);
    EXPECT_EQ(messages[0].storeOrderId, order);
    EXPECT_EQ(messages[0].sender, customer_chat::Sender::Store);
    EXPECT_EQ(messages[0].text, "請問不要辣是完全不要嗎？");
    EXPECT_FALSE(messages[0].readByOther);
    EXPECT_EQ(pickup::notices().unreadCount(ME), 1);
}

TEST_F(CustomerChatTest, StoreCannotSendToOtherStoreOrCompletedOrder) {
    const int otherStore = addOrder(ME, 2);
    const int done = addOrder(ME, 1);
    complete(done, 1, ME);
    std::string error;
    EXPECT_FALSE(customer_chat::sendFromStore(orders_, otherStore, 1, "你好", error));
    EXPECT_FALSE(customer_chat::sendFromStore(orders_, done, 1, "你好", error));
    EXPECT_NE(error.find("已完成"), std::string::npos);
    EXPECT_FALSE(customer_chat::sendFromStore(orders_, 999, 1, "你好", error));
    EXPECT_TRUE(all().empty());
}

TEST_F(CustomerChatTest, CustomerCanOnlySendToOwnOrder) {
    const int mine = addOrder(ME, 1);
    std::string error;
    EXPECT_FALSE(customer_chat::sendFromCustomer(orders_, mine, OTHER, "可以快一點嗎", error));
    ASSERT_TRUE(customer_chat::sendFromCustomer(orders_, mine, ME, "可以快一點嗎", error)) << error;
    const auto messages = all();
    ASSERT_EQ(messages.size(), 1u);
    EXPECT_EQ(messages[0].sender, customer_chat::Sender::Customer);
}

TEST_F(CustomerChatTest, UnreadCountsAndMarkReadForBothSides) {
    const int order = addOrder(ME, 1);
    std::string error;
    ASSERT_TRUE(customer_chat::sendFromCustomer(orders_, order, ME, "可以快一點嗎", error)) << error;
    ASSERT_TRUE(customer_chat::sendFromCustomer(orders_, order, ME, "謝謝", error)) << error;
    ASSERT_TRUE(customer_chat::sendFromStore(orders_, order, 1, "好的", error)) << error;
    EXPECT_EQ(customer_chat::unreadForStore(orders_, 1), 2);
    EXPECT_EQ(customer_chat::unreadForCustomer(orders_, ME), 1);
    EXPECT_EQ(customer_chat::unreadForStore(orders_, 2), 0);

    EXPECT_FALSE(customer_chat::markReadByStore(orders_, order, 2, error));  // 別家店不能標
    ASSERT_TRUE(customer_chat::markReadByStore(orders_, order, 1, error)) << error;
    EXPECT_EQ(customer_chat::unreadForStore(orders_, 1), 0);
    EXPECT_EQ(customer_chat::unreadForCustomer(orders_, ME), 1);  // 店家看過不影響顧客那邊

    EXPECT_FALSE(customer_chat::markReadByCustomer(orders_, order, OTHER, error));
    ASSERT_TRUE(customer_chat::markReadByCustomer(orders_, order, ME, error)) << error;
    EXPECT_EQ(customer_chat::unreadForCustomer(orders_, ME), 0);
}

TEST_F(CustomerChatTest, BroadcastReachesOnlyActiveOrdersOfThisStore) {
    const int waiting = addOrder(ME, 1);
    const int delivering = addOrder(OTHER, 1);
    std::string error;
    ASSERT_TRUE(orders_.markDelivering(delivering, 1, error)) << error;
    const int done = addOrder(ME, 1);
    complete(done, 1, ME);
    addOrder(ME, 2);  // 別家店

    EXPECT_EQ(customer_chat::activeOrderCount(orders_, 1), 2);
    const std::optional<int> sent = customer_chat::broadcast(orders_, 1, "本店今日休息，造成不便請見諒", error);
    ASSERT_TRUE(sent.has_value()) << error;
    EXPECT_EQ(*sent, 2);

    const auto messages = all();
    ASSERT_EQ(messages.size(), 2u);
    EXPECT_EQ(customer_chat::messagesOf(messages, waiting).size(), 1u);
    EXPECT_EQ(customer_chat::messagesOf(messages, delivering).size(), 1u);
    EXPECT_TRUE(customer_chat::messagesOf(messages, done).empty());
    EXPECT_NE(messages[0].id, messages[1].id);
    EXPECT_EQ(pickup::notices().unreadCount(ME), 1);
    EXPECT_EQ(pickup::notices().unreadCount(OTHER), 1);
}

TEST_F(CustomerChatTest, BroadcastWithNoActiveOrdersFails) {
    std::string error;
    EXPECT_FALSE(customer_chat::broadcast(orders_, 1, "本店今日休息", error).has_value());
    EXPECT_NE(error.find("沒有進行中"), std::string::npos);
}

TEST_F(CustomerChatTest, StoreThreadsListActiveAndCompletedWithMessagesUnreadFirst) {
    const int older = addOrder(ME, 1);
    const int newer = addOrder(OTHER, 1);
    const int doneQuiet = addOrder(ME, 1);
    const int doneTalked = addOrder(ME, 1);
    std::string error;
    ASSERT_TRUE(customer_chat::sendFromCustomer(orders_, doneTalked, ME, "請問好了嗎", error)) << error;
    ASSERT_TRUE(customer_chat::markReadByStore(orders_, doneTalked, 1, error)) << error;
    complete(doneQuiet, 1, ME);
    complete(doneTalked, 1, ME);
    ASSERT_TRUE(customer_chat::sendFromCustomer(orders_, older, ME, "可以快一點嗎", error)) << error;

    const auto threads = customer_chat::threadsOfStore(orders_, 1, all());
    std::vector<int> ids;
    for (const auto& thread : threads) {
        ids.push_back(thread.store->id);
    }
    // 有未讀的 older 排第一，其他新到舊；已完成又沒訊息的 doneQuiet 不列
    EXPECT_EQ(ids, (std::vector<int>{older, doneTalked, newer}));
    EXPECT_EQ(threads[0].unread, 1);
    ASSERT_TRUE(threads[1].last.has_value());
    EXPECT_EQ(threads[1].last->text, "請問好了嗎");
    EXPECT_FALSE(threads[2].last.has_value());
}

TEST_F(CustomerChatTest, CustomerThreadsOnlyShowOwnOrders) {
    const int mine = addOrder(ME, 1);
    addOrder(OTHER, 1);
    const auto threads = customer_chat::threadsOfCustomer(orders_, ME, all());
    ASSERT_EQ(threads.size(), 1u);
    EXPECT_EQ(threads[0].store->id, mine);
}

TEST_F(CustomerChatTest, ThreadLinesPutViewersOwnMessagesOnTheRight) {
    const int order = addOrder(ME, 1);
    std::string error;
    ASSERT_TRUE(customer_chat::sendFromCustomer(orders_, order, ME, "可以快一點嗎", error)) << error;
    ASSERT_TRUE(customer_chat::sendFromStore(orders_, order, 1, "好的", error)) << error;
    const auto messages = all();
    constexpr std::size_t WIDTH = 60;

    // 店家在看：顧客的靠左、有未讀「●」，店家的靠右
    const ui::Block store = customer_chat::threadLines(messages, order, customer_chat::Sender::Store, WIDTH);
    ASSERT_EQ(store.size(), 5u);  // 標題、內容、空行、標題、內容
    EXPECT_NE(store[0].find("●"), std::string::npos);
    EXPECT_NE(store[0].find("顧客"), std::string::npos);
    EXPECT_EQ(store[1], "可以快一點嗎");
    EXPECT_EQ(store[4], std::string(WIDTH - 4, ' ') + "好的");
    EXPECT_EQ(ui::displayWidth(store[3]), WIDTH);

    // 顧客在看：反過來，自己的靠右
    const ui::Block customer = customer_chat::threadLines(messages, order, customer_chat::Sender::Customer, WIDTH);
    EXPECT_EQ(customer[1], std::string(WIDTH - 12, ' ') + "可以快一點嗎");
    EXPECT_EQ(customer[4], "好的");
    EXPECT_NE(customer[3].find("●"), std::string::npos);
}

TEST_F(CustomerChatTest, ThreadLinesWrapLongMessagesAndShowLatestFifteen) {
    const int order = addOrder(ME, 1);
    std::string error;
    for (int i = 1; i <= 20; ++i) {
        ASSERT_TRUE(customer_chat::sendFromCustomer(orders_, order, ME, "第" + std::to_string(i) + "則", error));
    }
    ASSERT_TRUE(customer_chat::sendFromCustomer(orders_, order, ME, repeat("長", 40), error)) << error;
    const ui::Block lines = customer_chat::threadLines(all(), order, customer_chat::Sender::Store, 100);
    std::string text;
    for (const std::string& line : lines) {
        EXPECT_LE(ui::displayWidth(line), 100u);
        text += line + '\n';
    }
    EXPECT_EQ(text.find("第6則"), std::string::npos);  // 21 則只顯示最新 15 則（第 7 則起）
    EXPECT_NE(text.find("第7則"), std::string::npos);
    EXPECT_NE(text.find(repeat("長", 30) + "\n" + repeat("長", 10)), std::string::npos);  // 60 格換行

    // 顧客自己看：整塊靠右，換行後的短行跟第一行左邊對齊，不是各自貼右邊
    const ui::Block own = customer_chat::threadLines(all(), order, customer_chat::Sender::Customer, 100);
    ASSERT_GE(own.size(), 2u);
    EXPECT_EQ(own[own.size() - 2], std::string(40, ' ') + repeat("長", 30));
    EXPECT_EQ(own.back(), std::string(40, ' ') + repeat("長", 10));
}

TEST_F(CustomerChatTest, BrokenFileIsNeverOverwritten) {
    const int order = addOrder(ME, 1);
    const std::string broken = "CUSTOMER_CHAT|1\nM|1|壞掉的行\n";
    {
        std::ofstream out(customer_chat::dataPath(), std::ios::binary);
        out << broken;
    }
    std::string error;
    EXPECT_FALSE(customer_chat::loadAll(error).has_value());
    EXPECT_FALSE(customer_chat::sendFromStore(orders_, order, 1, "你好", error));
    EXPECT_NE(error.find("第 2 行"), std::string::npos);
    EXPECT_EQ(fileContent(), broken);
    EXPECT_EQ(customer_chat::unreadForStore(orders_, 1), 0);
}

TEST_F(CustomerChatTest, BackendScreenSendsTypedMessageAndMarksRead) {
    std::string error;
    ASSERT_TRUE(customer_orders::orders().load(dir_ / "global_orders.txt", error)) << error;
    const std::optional<int> id = customer_orders::orders().add(draftOrder(ME, 1), error);
    ASSERT_TRUE(id.has_value()) << error;
    const int order = customer_orders::orders().find(*id)->stores.front().id;
    ASSERT_TRUE(customer_chat::sendFromCustomer(customer_orders::orders(), order, ME, "可以快一點嗎", error));

    // 2 進聊天室（1 是群發）→ 1 輸入訊息 → 先打錯（含 |）再打對 → 0 返回清單 → 0 離開
    std::istringstream in("2\n1\n不要|辣\n馬上好\n0\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    customer_chat::runCustomerChatScreen(io, 1);

    const auto messages = all();
    ASSERT_EQ(messages.size(), 2u);
    EXPECT_TRUE(messages[0].readByOther);  // 店家點進去看過了
    EXPECT_EQ(messages[1].text, "馬上好");
    EXPECT_EQ(messages[1].sender, customer_chat::Sender::Store);
    EXPECT_NE(out.str().find("訊息不能含「|」"), std::string::npos);
    EXPECT_NE(out.str().find("已送出"), std::string::npos);
}

TEST_F(CustomerChatTest, BackendScreenBroadcastAsksForConfirmation) {
    std::string error;
    ASSERT_TRUE(customer_orders::orders().load(dir_ / "global_orders.txt", error)) << error;
    ASSERT_TRUE(customer_orders::orders().add(draftOrder(ME, 1), error).has_value()) << error;
    ASSERT_TRUE(customer_orders::orders().add(draftOrder(OTHER, 1), error).has_value()) << error;

    // 1 群發 → 2 範本「請問備註…」→ 0 取消 → 3 範本「今日休息」→ 1 確定 → 0 → 0
    std::istringstream in("1\n2\n0\n3\n1\n0\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    customer_chat::runCustomerChatScreen(io, 1);

    const auto messages = all();
    ASSERT_EQ(messages.size(), 2u);
    EXPECT_EQ(messages[0].text, customer_chat::templates()[1]);
    EXPECT_EQ(messages[1].text, customer_chat::templates()[1]);
    EXPECT_NE(out.str().find("已取消群發"), std::string::npos);
    EXPECT_NE(out.str().find("已群發給 2 筆訂單"), std::string::npos);
}

// ── 前台（顧客）──

TEST_F(CustomerChatTest, FrontendScreenListsOwnThreadsAndSendsTypedMessage) {
    std::string error;
    ASSERT_TRUE(customer_orders::orders().load(dir_ / "global_orders.txt", error)) << error;
    const std::optional<int> mine = customer_orders::orders().add(draftOrder(ME, 1), error);
    ASSERT_TRUE(mine.has_value()) << error;
    ASSERT_TRUE(customer_orders::orders().add(draftOrder(OTHER, 2), error).has_value()) << error;
    const int order = customer_orders::orders().find(*mine)->stores.front().id;
    ASSERT_TRUE(customer_chat::sendFromStore(customer_orders::orders(), order, 1, "請問飯要少一點嗎", error)) << error;

    // 1 進自己唯一的聊天室 → 1 輸入訊息 → 先打錯（含 |）再打對 → 0 返回清單 → 0 離開
    std::istringstream in("1\n1\n要|少\n要，謝謝\n0\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    customer_chat::runStoreMessagesScreen(io, ME);

    const std::string text = out.str();
    EXPECT_NE(text.find("📩 店家訊息"), std::string::npos);
    EXPECT_NE(text.find("未讀 1"), std::string::npos);  // 清單上看得到店家傳來還沒讀的
    EXPECT_NE(text.find("訊息不能含「|」"), std::string::npos);
    EXPECT_NE(text.find("已送出"), std::string::npos);
    const auto messages = all();
    ASSERT_EQ(messages.size(), 2u);
    EXPECT_TRUE(messages[0].readByOther);  // 顧客點進去看過店家的訊息
    EXPECT_EQ(messages[1].text, "要，謝謝");
    EXPECT_EQ(messages[1].sender, customer_chat::Sender::Customer);
    EXPECT_EQ(messages[1].storeOrderId, order);
    EXPECT_EQ(customer_chat::unreadForCustomer(customer_orders::orders(), ME), 0);
    EXPECT_EQ(customer_chat::unreadForStore(customer_orders::orders(), 1), 1);  // 店家那邊多一則未讀
}

TEST_F(CustomerChatTest, FrontendScreenCompletedOrderIsReadOnly) {
    std::string error;
    ASSERT_TRUE(customer_orders::orders().load(dir_ / "global_orders.txt", error)) << error;
    const std::optional<int> id = customer_orders::orders().add(draftOrder(ME, 1), error);
    ASSERT_TRUE(id.has_value()) << error;
    const int order = customer_orders::orders().find(*id)->stores.front().id;
    ASSERT_TRUE(customer_chat::sendFromStore(customer_orders::orders(), order, 1, "已出餐", error)) << error;
    ASSERT_TRUE(customer_orders::orders().markDelivering(order, 1, error)) << error;
    ASSERT_TRUE(customer_orders::orders().markCompleted(order, ME, error)) << error;

    // 1 進聊天室 → 沒有輸入按鈕，1 不是有效號碼要重輸 → 0 返回 → 0 離開
    std::istringstream in("1\n1\n0\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    customer_chat::runStoreMessagesScreen(io, ME);

    EXPECT_NE(out.str().find("已出餐"), std::string::npos);
    EXPECT_NE(out.str().find("這筆訂單已完成，只能看紀錄。"), std::string::npos);
    EXPECT_EQ(out.str().find("輸入訊息"), std::string::npos);
    EXPECT_EQ(all().size(), 1u);
}

TEST_F(CustomerChatTest, FrontendScreenNeedsLoginAndHandlesEof) {
    std::istringstream in("");
    std::ostringstream out;
    ui::Io io{in, out};
    customer_chat::runStoreMessagesScreen(io, "");  // 沒登入；輸入結束不會卡住
    EXPECT_NE(out.str().find("請先登入顧客帳號。"), std::string::npos);
}

}  // namespace
