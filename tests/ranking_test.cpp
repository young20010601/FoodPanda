#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "ranking/ranking.h"
#include "ui/app.h"
#include "ui/features.h"
#include "ui/widgets.h"

namespace {

// 每個測試用自己的暫存資料夾，跑完刪掉，不會碰到 repo 裡的 data/
class RankingTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_ranking_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        path_ = dir_ / "data" / "dept_orders.txt";
        ui::setLang(ui::Lang::Zh);
    }
    void TearDown() override {
        std::filesystem::remove_all(dir_);
        ui::setLang(ui::Lang::Zh);  // 有些測試會切到英文，測完切回來，免得影響其他測試
    }

    void writeFile(const std::string& content) {
        std::filesystem::create_directories(path_.parent_path());
        std::ofstream(path_) << content;
    }

    std::filesystem::path dir_;
    std::filesystem::path path_;
};

common::User userOf(const std::string& department) { return {"B11902099", "小明", department}; }

bool contains(const ui::Block& block, const std::string& text) {
    for (const auto& line : block) {
        if (line.find(text) != std::string::npos) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_F(RankingTest, MissingFileCreatesDemoCounts) {
    ranking::RankingStore store;
    EXPECT_EQ(store.load(path_), 0);
    EXPECT_TRUE(std::filesystem::exists(path_));
    EXPECT_EQ(store.ordersOf("資工系"), 128);
    const auto list = store.ranking();
    ASSERT_FALSE(list.empty());
    EXPECT_EQ(list.front().department, "資工系");
    EXPECT_EQ(list.front().rank, 1);
}

TEST_F(RankingTest, RecordOrderAddsOneAndSaves) {
    writeFile("森林系|4\n");
    {
        ranking::RankingStore store;
        store.load(path_);
        EXPECT_TRUE(store.recordOrder(userOf("森林系")));
        EXPECT_TRUE(store.recordOrder(userOf("森林系")));
        EXPECT_TRUE(store.recordOrder(userOf("生機系")));  // 原本沒有單的系
        EXPECT_EQ(store.ordersOf("森林系"), 6);
    }
    ranking::RankingStore reloaded;
    EXPECT_EQ(reloaded.load(path_), 0);
    EXPECT_EQ(reloaded.ordersOf("森林系"), 6);
    EXPECT_EQ(reloaded.ordersOf("生機系"), 1);
}

// 顧客視窗和店家視窗（自動送出預約）同時記訂單：4 個執行緒各記 10 筆，一筆都不少；另一個視窗 refresh() 看得到
TEST_F(RankingTest, ConcurrentWindowsNeverLoseOrders) {
    writeFile("森林系|4\n");
    ranking::RankingStore other;
    other.load(path_);
    std::vector<std::thread> windows;
    for (int w = 0; w < 4; ++w) {
        windows.emplace_back([this] {
            ranking::RankingStore window;
            window.load(path_);
            for (int i = 0; i < 10; ++i) {
                EXPECT_TRUE(window.recordOrder(userOf("森林系")));
            }
        });
    }
    for (auto& window : windows) {
        window.join();
    }
    ranking::RankingStore reloaded;
    reloaded.load(path_);
    EXPECT_EQ(reloaded.ordersOf("森林系"), 44);
    EXPECT_TRUE(other.refresh());
    EXPECT_EQ(other.ordersOf("森林系"), 44);
}

TEST_F(RankingTest, RecordOrderRejectsUnknownDepartment) {
    writeFile("資工系|3\n");
    ranking::RankingStore store;
    store.load(path_);
    EXPECT_FALSE(store.recordOrder(userOf("其他")));
    EXPECT_FALSE(store.recordOrder(userOf("")));
    EXPECT_EQ(store.ranking().size(), 1u);
}

TEST_F(RankingTest, RecordOrderWithoutFileFails) {
    ranking::RankingStore store;  // 沒有 load，不知道要存到哪裡
    EXPECT_FALSE(store.recordOrder(userOf("資工系")));
    EXPECT_EQ(store.ordersOf("資工系"), 0);
    EXPECT_TRUE(store.ranking().empty());
}

TEST_F(RankingTest, SortsByOrdersAndSharesRankOnTies) {
    writeFile("資工系|5\n電機系|5\n經濟系|9\n法律系|0\n化工系|1\n");
    ranking::RankingStore store;
    store.load(path_);
    const auto list = store.ranking();
    ASSERT_EQ(list.size(), 4u);  // 0 單的法律系不列
    EXPECT_EQ(list[0].department, "經濟系");
    EXPECT_EQ(list[0].rank, 1);
    // 同單數同名次，先後依系所清單順序（電機系在資工系前面）
    EXPECT_EQ(list[1].department, "電機系");
    EXPECT_EQ(list[1].rank, 2);
    EXPECT_EQ(list[2].department, "資工系");
    EXPECT_EQ(list[2].rank, 2);
    EXPECT_EQ(list[3].department, "化工系");
    EXPECT_EQ(list[3].rank, 4);
}

TEST_F(RankingTest, SkipsBrokenLines) {
    writeFile("壞掉的一行\n其他|3\n資工系|abc\n資工系|-1\n資工系|7\n資工系|8\n\n電機系| 4 \r\n");
    ranking::RankingStore store;
    EXPECT_EQ(store.load(path_), 5);
    EXPECT_EQ(store.ordersOf("資工系"), 7);  // 重複的第二行略過
    EXPECT_EQ(store.ordersOf("電機系"), 4);  // 前後空白和 \r 可以接受
}

TEST_F(RankingTest, EmptyFileHasNoRanking) {
    writeFile("");
    ranking::RankingStore store;
    EXPECT_EQ(store.load(path_), 0);
    EXPECT_TRUE(store.ranking().empty());
    EXPECT_TRUE(contains(ranking::renderRanking(store, nullptr), "還沒有任何訂單"));
}

TEST_F(RankingTest, RenderMarksMyDepartment) {
    writeFile("資工系|10\n電機系|20\n");
    ranking::RankingStore store;
    store.load(path_);

    const auto loggedOut = ranking::renderRanking(store, nullptr);
    EXPECT_TRUE(contains(loggedOut, "登入後"));
    EXPECT_FALSE(contains(loggedOut, "← 你"));

    const common::User me = userOf("資工系");
    const auto mine = ranking::renderRanking(store, &me);
    EXPECT_TRUE(contains(mine, "← 你"));
    EXPECT_TRUE(contains(mine, "第 2 名"));

    const common::User other = userOf("森林系");
    EXPECT_TRUE(contains(ranking::renderRanking(store, &other), "還沒有訂單"));
}

TEST_F(RankingTest, RenderShowsMyDepartmentOutsideTop) {
    // 12 個系，森林系 1 單排最後（第 12 名），不在前 10 名也要顯示
    writeFile("中文系|20\n外文系|19\n歷史系|18\n哲學系|17\n人類系|16\n圖資系|15\n"
              "日文系|14\n戲劇系|13\n數學系|12\n物理系|11\n化學系|10\n森林系|1\n");
    ranking::RankingStore store;
    store.load(path_);
    const common::User me = userOf("森林系");
    const auto screen = ranking::renderRanking(store, &me);
    EXPECT_FALSE(contains(screen, "化學系"));  // 第 11 名不顯示
    EXPECT_TRUE(contains(screen, "⋮"));
    EXPECT_TRUE(contains(screen, "第 12 名"));
}

TEST_F(RankingTest, RenderFitsBox) {
    ranking::RankingStore store;
    store.load(path_);  // 示範資料
    const common::User me = userOf("森林系");
    for (const auto lang : {ui::Lang::Zh, ui::Lang::En}) {
        ui::setLang(lang);
        for (const auto& line : ranking::renderRanking(store, &me)) {
            EXPECT_EQ(ui::displayWidth(line), ui::screenWidth()) << line;
        }
    }
}

TEST_F(RankingTest, HomeCardUpdatesWhenOrderIsRecorded) {
    writeFile("電機系|2\n資工系|1\n");
    ranking::registerRankingFeature(path_);

    ui::Hotkeys keys;
    EXPECT_TRUE(contains(ui::renderFrontend(keys), "🥇 電機系"));

    // 資工系連續兩單，超過電機系，首頁第一名立刻換人
    EXPECT_TRUE(ranking::recordOrder(userOf("資工系")));
    EXPECT_TRUE(ranking::recordOrder(userOf("資工系")));
    ui::Hotkeys keys2;
    const auto home = ui::renderFrontend(keys2);
    EXPECT_TRUE(contains(home, "🥇 資工系"));
    EXPECT_TRUE(contains(home, "🥈 電機系"));
    EXPECT_EQ(ranking::store().ordersOf("資工系"), 3);
}

TEST_F(RankingTest, FeatureOpensFromHome) {
    writeFile("資工系|1\n");
    ranking::registerRankingFeature(path_);
    EXPECT_TRUE(ui::isRegistered(ui::Feature::DeptRanking));
    std::istringstream in("abc\n0\n");  // 打錯一次再返回，不會卡住
    std::ostringstream out;
    ui::Io io{in, out};
    ui::openFeature(io, ui::Feature::DeptRanking);
    EXPECT_NE(out.str().find("系所排行榜"), std::string::npos);
    EXPECT_NE(out.str().find("資工系"), std::string::npos);
}
