#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "blacklist/blacklist.h"
#include "blacklist/screen.h"
#include "menu/screen.h"
#include "store_account/screen.h"
#include "store_account/store_account.h"
#include "ui/widgets.h"
#include "schedule/schedule.h"

namespace {

class TemporaryBlacklist {
public:
    TemporaryBlacklist() {
        const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("foodpanda_blacklist_" + std::to_string(ticks) + ".txt");
    }

    ~TemporaryBlacklist() {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }

    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

}  // namespace

TEST(BlacklistTest, LimitsAliasesPerCustomerAndRejectsDuplicateNames) {
    TemporaryBlacklist file;
    blacklist::BlacklistStore store;
    std::string error;

    ASSERT_TRUE(store.load(file.path(), error)) << error;
    for (int i = 1; i <= 5; ++i) {
        EXPECT_EQ(store.addAlias("B12902001", "奧客" + std::to_string(i)),
                  blacklist::AddResult::Ok);
    }
    EXPECT_EQ(store.addAlias("B12902001", "奧客6"), blacklist::AddResult::AliasLimit);
    EXPECT_EQ(store.addAlias("B12902001", "  奧客1  "), blacklist::AddResult::AliasExists);
}

TEST(BlacklistTest, SavesRecordAndReloadsIt) {
    TemporaryBlacklist file;
    blacklist::BlacklistStore store;
    std::string error;

    ASSERT_TRUE(store.load(file.path(), error)) << error;
    ASSERT_EQ(store.addAlias("B12902001", "暴怒哥"), blacklist::AddResult::Ok);
    const auto aliases = store.aliasesOf("B12902001");
    ASSERT_EQ(aliases.size(), 1u);
    EXPECT_EQ(store.addRecord("B12902001", aliases.front().id, 1,
                              "店內大聲吵架", "2026-12-08 18:30"),
              blacklist::AddResult::Ok);

    blacklist::BlacklistStore reloaded;
    ASSERT_TRUE(reloaded.load(file.path(), error)) << error;
    const auto records = reloaded.recordsOf("B12902001");
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records.front().aliasId, aliases.front().id);
    EXPECT_EQ(records.front().storeId, 1);
    EXPECT_EQ(records.front().behavior, "店內大聲吵架");
}

// 兩家店的後台視窗各自讀進紀錄後各加一筆：兩筆都在、編號不重複；另一邊 refresh() 後看得到
TEST(BlacklistTest, TwoStoreWindowsKeepBothRecords) {
    TemporaryBlacklist file;
    blacklist::BlacklistStore shopA;
    blacklist::BlacklistStore shopB;
    std::string error;
    ASSERT_TRUE(shopA.load(file.path(), error)) << error;
    ASSERT_TRUE(shopB.load(file.path(), error)) << error;

    ASSERT_EQ(shopA.addAlias("B12902001", "暴怒哥"), blacklist::AddResult::Ok);
    const int alias = shopA.aliasesOf("B12902001").front().id;
    ASSERT_EQ(shopA.addRecord("B12902001", alias, 1, "店內大聲吵架", "2026-12-08 18:30"), blacklist::AddResult::Ok);
    // shopB 手上還是舊資料，但新增前會重新讀檔，所以找得到 A 店剛建的奧客名
    ASSERT_EQ(shopB.addRecord("B12902001", alias, 2, "訂了不取", "2026-12-09 12:00"), blacklist::AddResult::Ok);

    EXPECT_EQ(shopA.recordCount("B12902001"), 1u);
    shopA.refresh();
    const auto records = shopA.recordsOf("B12902001");
    ASSERT_EQ(records.size(), 2u);
    EXPECT_NE(records[0].id, records[1].id);
}

// 4 個後台視窗同時各加 5 筆紀錄：20 筆都在、編號不重複
TEST(BlacklistTest, ConcurrentWindowsKeepEveryRecord) {
    TemporaryBlacklist file;
    int alias = 0;
    {
        blacklist::BlacklistStore setup;
        std::string error;
        ASSERT_TRUE(setup.load(file.path(), error)) << error;
        ASSERT_EQ(setup.addAlias("B12902001", "暴怒哥"), blacklist::AddResult::Ok);
        alias = setup.aliasesOf("B12902001").front().id;
    }
    std::vector<std::thread> windows;
    for (int w = 1; w <= 4; ++w) {
        windows.emplace_back([&file, alias, w] {
            blacklist::BlacklistStore window;
            std::string error;
            EXPECT_TRUE(window.load(file.path(), error)) << error;
            for (int i = 0; i < 5; ++i) {
                EXPECT_EQ(window.addRecord("B12902001", alias, w, "第" + std::to_string(i) + "次", "2026-12-08 18:30"),
                          blacklist::AddResult::Ok);
            }
        });
    }
    for (auto& window : windows) {
        window.join();
    }
    blacklist::BlacklistStore reloaded;
    std::string error;
    ASSERT_TRUE(reloaded.load(file.path(), error)) << error;
    std::set<int> ids;
    for (const auto& record : reloaded.recordsOf("B12902001")) {
        ids.insert(record.id);
    }
    EXPECT_EQ(ids.size(), 20u);
}

TEST(BlacklistTest, CreatedAtIsTaipeiTime) {
    TemporaryBlacklist file;
    blacklist::BlacklistStore store;
    std::string error;

    ASSERT_TRUE(store.load(file.path(), error)) << error;
    ASSERT_EQ(store.addAlias("B12902001", "暴怒哥"), blacklist::AddResult::Ok);
    const auto aliasId = store.aliasesOf("B12902001").front().id;
    // 建立時間要跟其他模組一樣是台灣時間（UTC+8），不是 UTC；前後各取一次，跨分鐘也不會失敗
    const std::string before = schedule::formatTime(schedule::nowTaipei());
    ASSERT_EQ(store.addRecord("B12902001", aliasId, 1, "店內大聲吵架", "2026-12-08 18:30"),
              blacklist::AddResult::Ok);
    const std::string after = schedule::formatTime(schedule::nowTaipei());
    const auto records = store.recordsOf("B12902001");
    ASSERT_EQ(records.size(), 1u);
    EXPECT_TRUE(blacklist::validTimestamp(records.front().createdAt));
    EXPECT_GE(records.front().createdAt, before);
    EXPECT_LE(records.front().createdAt, after);
}

TEST(BlacklistTest, OnlyAllowsOwningStoreToDeleteRecord) {
    TemporaryBlacklist file;
    blacklist::BlacklistStore store;
    std::string error;

    ASSERT_TRUE(store.load(file.path(), error)) << error;
    ASSERT_EQ(store.addAlias("B12902001", "催餐王"), blacklist::AddResult::Ok);
    const auto aliases = store.aliasesOf("B12902001");
    ASSERT_EQ(store.addRecord("B12902001", aliases.front().id, 7,
                              "要求立即退款", "2026-12-08 12:00"),
              blacklist::AddResult::Ok);
    const auto records = store.recordsOf("B12902001");
    ASSERT_EQ(records.size(), 1u);
    EXPECT_FALSE(store.removeRecord(records.front().id, 8));
    EXPECT_TRUE(store.removeRecord(records.front().id, 7));
}

TEST(BlacklistTest, ListsOnlyRecordsCreatedByTheSelectedStoreNewestFirst) {
    TemporaryBlacklist file;
    blacklist::BlacklistStore store;
    std::string error;

    ASSERT_TRUE(store.load(file.path(), error)) << error;
    ASSERT_EQ(store.addAlias("B12902001", "暴怒哥"), blacklist::AddResult::Ok);
    const auto aliases = store.aliasesOf("B12902001");
    ASSERT_EQ(store.addRecord("B12902001", aliases.front().id, 7,
                              "較早紀錄", "2026-12-08 12:00"),
              blacklist::AddResult::Ok);
    ASSERT_EQ(store.addRecord("B12902001", aliases.front().id, 7,
                              "較新紀錄", "2026-12-10 12:00"),
              blacklist::AddResult::Ok);
    ASSERT_EQ(store.addRecord("B12902001", aliases.front().id, 8,
                              "別店紀錄", "2026-12-11 12:00"),
              blacklist::AddResult::Ok);

    const std::vector<blacklist::BehaviorRecord> records = store.recordsOfStore(7);
    ASSERT_EQ(records.size(), 2u);
    EXPECT_EQ(records.front().behavior, "較新紀錄");
    EXPECT_EQ(records.back().behavior, "較早紀錄");
}

TEST(BlacklistTest, MasksOnlyNicknameAndKeepsBehaviorValidation) {
    EXPECT_EQ(blacklist::maskedNickname("張無忌"), "張O忌");
    EXPECT_EQ(blacklist::maskedNickname("張三"), "張O");
    EXPECT_EQ(blacklist::maskedNickname("王"), "O");
    EXPECT_FALSE(blacklist::isValidBehavior(""));
    EXPECT_FALSE(blacklist::isValidBehavior("含|分隔符"));
    EXPECT_TRUE(blacklist::isValidBehavior("要求重做一次"));
}

// 資料檔中間有一行壞掉：不能用讀到一半的資料存檔，否則壞行後面別家店的紀錄會被刪掉
TEST(BlacklistTest, BrokenLineBlocksSavingInsteadOfDroppingOtherRecords) {
    TemporaryBlacklist file;
    std::string error;
    {
        blacklist::BlacklistStore setup;
        ASSERT_TRUE(setup.load(file.path(), error)) << error;
        ASSERT_EQ(setup.addAlias("B12902001", "暴怒哥"), blacklist::AddResult::Ok);
        const int alias = setup.aliasesOf("B12902001").front().id;
        ASSERT_EQ(setup.addRecord("B12902001", alias, 2, "訂了不取", "2026-12-09 12:00"), blacklist::AddResult::Ok);
    }
    std::string content;
    {
        std::ifstream in(file.path(), std::ios::binary);
        content.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const std::size_t firstLineEnd = content.find('\n');
    ASSERT_NE(firstLineEnd, std::string::npos);
    const std::string broken = content.substr(0, firstLineEnd + 1) + "BADLINE\n" + content.substr(firstLineEnd + 1);
    {
        std::ofstream out(file.path(), std::ios::binary | std::ios::trunc);
        out << broken;
    }

    blacklist::BlacklistStore store;
    EXPECT_FALSE(store.load(file.path(), error));
    EXPECT_EQ(store.addAlias("B12902002", "催餐王"), blacklist::AddResult::SaveFailed);
    std::ifstream in(file.path(), std::ios::binary);
    const std::string after((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_EQ(after, broken);  // 原檔一個字都沒少
}

// 英文模式：奧客紀錄清單和顧客紀錄頁都是英文
TEST(BlacklistScreenTest, ShowsEnglishInEnglishMode) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "foodpanda_blacklist_english_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    menu::catalog().load(dir / "stores.txt");
    store_account::StoreAccountStore accounts(menu::catalog());
    int skippedRows = 0;
    std::string error;
    ASSERT_TRUE(accounts.load(dir / "store_accounts.txt", skippedRows, error)) << error;
    ASSERT_EQ(accounts.createAccount(1, "owner.one", "secret1"), store_account::Result::Ok);
    std::istringstream loginInput("1\nowner.one\nsecret1\n");
    std::ostringstream loginOutput;
    ui::Io loginIo{loginInput, loginOutput};
    ASSERT_TRUE(store_account::runStoreAccountScreen(loginIo, accounts));

    ui::setLang(ui::Lang::En);
    std::istringstream input("0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    blacklist::runBlacklistScreen(io);
    std::istringstream recordInput("0\n");
    std::ostringstream recordOutput;
    ui::Io recordIo{recordInput, recordOutput};
    blacklist::runCustomerRecordScreen(recordIo, "B12902001", "", "2026-12-22 12:00");
    ui::setLang(ui::Lang::Zh);
    store_account::logout();
    std::filesystem::remove_all(dir);

    EXPECT_NE(output.str().find("Problem-customer records"), std::string::npos);
    EXPECT_EQ(output.str().find("奧客"), std::string::npos);
    EXPECT_NE(recordOutput.str().find("Alias: None"), std::string::npos);
    EXPECT_NE(recordOutput.str().find("No behavior records yet."), std::string::npos);
    EXPECT_NE(recordOutput.str().find("Add a record"), std::string::npos);
    EXPECT_EQ(recordOutput.str().find("奧客"), std::string::npos);
}
