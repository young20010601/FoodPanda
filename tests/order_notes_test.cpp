#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>

#include <gtest/gtest.h>

#include "common/safe_file.h"
#include "customer_orders/customer_orders.h"
#include "order_notes/order_notes.h"
#include "order_notes/screen.h"
#include "payment/payment.h"

namespace {

class OrderNotesTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_order_notes_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        std::filesystem::create_directories(dir_);
        order_notes::setDataPath(dir_ / "order_notes.txt");
    }

    void TearDown() override {
        order_notes::setDataPath(order_notes::DEFAULT_PATH);
        std::filesystem::remove_all(dir_);
    }

    void writeRaw(const std::string& content) {
        std::ofstream out(order_notes::dataPath(), std::ios::binary);
        out << content;
    }

    std::filesystem::path dir_;
};

std::string repeat(const std::string& text, int times) {
    std::string result;
    for (int i = 0; i < times; ++i) {
        result += text;
    }
    return result;
}

TEST_F(OrderNotesTest, ValidateTrimsSpacesAndAllowsEmpty) {
    std::string error;
    EXPECT_EQ(order_notes::validate("  不要香菜 \t", error), "不要香菜");
    EXPECT_EQ(order_notes::validate("", error), "");
    EXPECT_EQ(order_notes::validate("   ", error), "");
}

TEST_F(OrderNotesTest, ValidateCountsUtf8CharactersUpToFifty) {
    std::string error;
    const std::string fifty = repeat("辣a", 25);  // 中英混合剛好 50 個字（75 個位元組）
    EXPECT_EQ(order_notes::validate(fifty, error), fifty);
    EXPECT_FALSE(order_notes::validate(fifty + "x", error).has_value());
    EXPECT_NE(error.find("50"), std::string::npos);
}

TEST_F(OrderNotesTest, ValidateRejectsSeparatorNewlineAndControlCharacters) {
    std::string error;
    EXPECT_FALSE(order_notes::validate("少冰|去糖", error).has_value());
    EXPECT_FALSE(order_notes::validate("第一行\n第二行", error).has_value());
    EXPECT_FALSE(order_notes::validate("紅字\x1b[31m", error).has_value());
}

TEST_F(OrderNotesTest, SavedNoteIsReadBackFromFile) {
    std::string error;
    ASSERT_TRUE(order_notes::save(12, " 不要香菜 ", error)) << error;
    EXPECT_EQ(order_notes::noteOf(12), "不要香菜");
    EXPECT_EQ(order_notes::noteOf(13), "");

    // 直接看檔案內容：真的存進檔案，另一個視窗讀得到
    std::ifstream in(order_notes::dataPath(), std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    EXPECT_EQ(content.str(), "ORDER_NOTES|1\nN|12|不要香菜\n");
}

TEST_F(OrderNotesTest, SavingAgainOverwritesAndEmptyRemoves) {
    std::string error;
    ASSERT_TRUE(order_notes::save(5, "少冰", error)) << error;
    ASSERT_TRUE(order_notes::save(6, "放門口", error)) << error;
    ASSERT_TRUE(order_notes::save(5, "去冰", error)) << error;
    EXPECT_EQ(order_notes::noteOf(5), "去冰");

    ASSERT_TRUE(order_notes::save(5, "  ", error)) << error;
    const auto all = order_notes::loadAll(error);
    ASSERT_TRUE(all.has_value()) << error;
    EXPECT_EQ(*all, (std::map<int, std::string>{{6, "放門口"}}));
}

TEST_F(OrderNotesTest, SaveRejectsInvalidInputWithoutWriting) {
    std::string error;
    EXPECT_FALSE(order_notes::save(0, "少冰", error));
    EXPECT_FALSE(order_notes::save(3, "a|b", error));
    EXPECT_FALSE(std::filesystem::exists(order_notes::dataPath()));
}

TEST_F(OrderNotesTest, MissingFileIsCreatedWithHeader) {
    order_notes::setDataPath(dir_ / "sub" / "order_notes.txt");  // 資料夾也不存在
    std::string error;
    const auto empty = order_notes::loadAll(error);
    ASSERT_TRUE(empty.has_value()) << error;
    EXPECT_TRUE(empty->empty());

    ASSERT_TRUE(order_notes::ensureDataFile(error)) << error;
    EXPECT_EQ(common::readFile(order_notes::dataPath()), "ORDER_NOTES|1\n");
    ASSERT_TRUE(order_notes::save(1, "多一雙筷子", error)) << error;
    ASSERT_TRUE(order_notes::ensureDataFile(error)) << error;  // 已經存在就不動
    EXPECT_EQ(order_notes::noteOf(1), "多一雙筷子");
}

TEST_F(OrderNotesTest, HandEditedFileWithBlankLinesAndCrlfLoads) {
    writeRaw("ORDER_NOTES|1\r\nN|7|  加辣 \r\n\r\n");
    std::string error;
    const auto all = order_notes::loadAll(error);
    ASSERT_TRUE(all.has_value()) << error;
    EXPECT_EQ(*all, (std::map<int, std::string>{{7, "加辣"}}));
}

TEST_F(OrderNotesTest, BrokenFileFailsToLoadAndIsNotOverwritten) {
    const std::string broken = "ORDER_NOTES|1\nN|abc|少冰\n";
    writeRaw(broken);
    std::string error;
    EXPECT_FALSE(order_notes::loadAll(error).has_value());
    EXPECT_NE(error.find("第 2 行"), std::string::npos);
    EXPECT_EQ(order_notes::noteOf(1), "");

    EXPECT_FALSE(order_notes::save(1, "去冰", error));
    EXPECT_EQ(common::readFile(order_notes::dataPath()), broken);

    writeRaw("WRONG|1\n");
    EXPECT_FALSE(order_notes::loadAll(error).has_value());
}

// ── activeNotes：後台「📝 訂單備註」要列哪些 ──
class ActiveNotesTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_active_notes_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        std::string error;
        ASSERT_TRUE(orders_.load(dir_ / "customer_orders.txt", error)) << error;
    }

    void TearDown() override { std::filesystem::remove_all(dir_); }

    // 新增一筆只有一家店的訂單，回傳逐店訂單編號
    int addOrder(int storeId) {
        customer_orders::OrderRecord order;
        order.studentId = "B12902001";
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
        order.stores.push_back(store);
        std::string error;
        const std::optional<int> id = orders_.add(order, error);
        EXPECT_TRUE(id.has_value()) << error;
        const customer_orders::OrderRecord* saved = id ? orders_.find(*id) : nullptr;
        return saved == nullptr ? 0 : saved->stores.front().id;
    }

    std::filesystem::path dir_;
    customer_orders::OrderStore orders_;
};

TEST_F(ActiveNotesTest, ListsOnlyThisStoresUnfinishedOrdersWithNotesNewestFirst) {
    const int paid = addOrder(1);
    addOrder(1);  // 沒有備註的不列
    const int delivering = addOrder(1);
    const int completed = addOrder(1);
    const int otherStore = addOrder(2);
    std::string error;
    ASSERT_TRUE(orders_.markDelivering(delivering, 1, error)) << error;
    ASSERT_TRUE(orders_.markDelivering(completed, 1, error)) << error;
    ASSERT_TRUE(orders_.markCompleted(completed, "B12902001", error)) << error;

    const std::map<int, std::string> notes = {
        {paid, "不要香菜"}, {delivering, "放門口"}, {completed, "已完成"}, {otherStore, "別家店"}};
    const auto entries = order_notes::activeNotes(orders_, 1, notes);
    ASSERT_EQ(entries.size(), 2U);
    EXPECT_EQ(entries[0].store->id, delivering);
    EXPECT_EQ(entries[0].note, "放門口");
    EXPECT_EQ(entries[1].store->id, paid);
    EXPECT_EQ(entries[1].note, "不要香菜");
    EXPECT_EQ(entries[1].order->studentId, "B12902001");
}

TEST_F(OrderNotesTest, AskNoteRetriesInvalidInputAndTrims) {
    ui::setLang(ui::Lang::Zh);
    // 含「|」、超過 50 字都要重打，最後一行去掉前後空白後回傳
    std::istringstream in("a|b\n" + repeat("字", 51) + "\n  不要香菜  \n");
    std::ostringstream out;
    ui::Io io{in, out};
    EXPECT_EQ(order_notes::askNote(io, "備註 > "), std::optional<std::string>{"不要香菜"});
    EXPECT_NE(out.str().find("備註不能含「|」，請重新輸入。"), std::string::npos);
    EXPECT_NE(out.str().find("備註最多 50 個字，請重新輸入。"), std::string::npos);
}

TEST_F(OrderNotesTest, AskNoteEnterMeansNoNoteAndEofReturnsNullopt) {
    std::istringstream enter("\n");
    std::ostringstream out;
    ui::Io enterIo{enter, out};
    EXPECT_EQ(order_notes::askNote(enterIo, "> "), std::optional<std::string>{""});

    std::istringstream empty("");
    ui::Io eofIo{empty, out};
    EXPECT_FALSE(order_notes::askNote(eofIo, "> ").has_value());  // 輸入結束不會卡住
}

TEST_F(OrderNotesTest, WrapNoteSplitsByDisplayWidth) {
    // 中文字寬 2：寬度 6 一行放 3 個字
    EXPECT_EQ(order_notes::wrapNote("不要香菜飯少", 6), (ui::Block{"不要香", "菜飯少"}));
    EXPECT_EQ(order_notes::wrapNote("abc", 6), (ui::Block{"abc"}));
    EXPECT_TRUE(order_notes::wrapNote("", 6).empty());
}

}  // namespace
