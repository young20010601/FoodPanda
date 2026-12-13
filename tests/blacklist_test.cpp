#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "blacklist/blacklist.h"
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
