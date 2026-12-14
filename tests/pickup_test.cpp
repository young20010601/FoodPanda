#include <chrono>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "account/account.h"
#include "menu/menu.h"
#include "pickup/pickup.h"
#include "pickup/screen.h"
#include "schedule/schedule.h"
#include "schedule/screen.h"
#include "ui/app.h"
#include "ui/features.h"
#include "ui/widgets.h"

namespace {

schedule::Minutes at(const std::string& text) {
    const auto time = schedule::parseTime(text);
    EXPECT_TRUE(time.has_value()) << text;
    return time.value_or(schedule::Minutes{});
}

// 固定的「現在」：2026-12-07（一）10:00
const std::string NOW = "2026-12-07 10:00";

const common::User ME{"B12902001", "小明", "資工系"};
const common::User OTHER{"B11201001", "小華", "經濟系"};

// 每個測試用自己的暫存資料夾，跑完刪掉，不會碰到 repo 裡的 data/
class PickupFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_pickup_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        path_ = dir_ / "data" / "pickups.txt";
        catalog_.load(dir_ / "data" / "stores.txt");
        reservations_.load(dir_ / "data" / "schedules.txt");
        ui::setLang(ui::Lang::Zh);
        account::logout();
    }
    void TearDown() override {
        account::logout();
        ui::setLang(ui::Lang::Zh);
        std::filesystem::remove_all(dir_);
    }

    // 用固定時間執行取餐提醒畫面，回傳畫面輸出
    std::string run(pickup::NoticeStore& store, const std::string& input = "\n") {
        std::istringstream in(input);
        std::ostringstream out;
        ui::Io io{in, out};
        pickup::runPickup(io, store, reservations_, catalog_, [] { return at(NOW); });
        return out.str();
    }

    std::filesystem::path dir_;
    std::filesystem::path path_;
    menu::StoreCatalog catalog_;
    schedule::ScheduleStore reservations_;
};

TEST(PickupTextTest, Validates) {
    EXPECT_TRUE(pickup::isValidText("餐點好了，請到櫃台取餐"));
    EXPECT_FALSE(pickup::isValidText(""));
    EXPECT_FALSE(pickup::isValidText("a|b"));
    EXPECT_FALSE(pickup::isValidText("第一行\n第二行"));
    EXPECT_FALSE(pickup::isValidText(std::string(pickup::MAX_TEXT_BYTES + 1, 'a')));
    EXPECT_TRUE(pickup::isValidText(std::string(pickup::MAX_TEXT_BYTES, 'a')));
}

TEST_F(PickupFileTest, NotifySavesAndReloads) {
    pickup::NoticeStore store;
    EXPECT_EQ(store.load(path_), 0);  // 檔案不存在：沒有通知
    const int first = store.notify(ME.studentId, "笑嘻嘻", "餐點好了，請到櫃台取餐", at("2026-12-07 09:00"));
    const int second = store.notify(ME.studentId, "麥當勞", "請在 10 分鐘內取餐", at("2026-12-07 09:30"));
    store.notify(OTHER.studentId, "笑嘻嘻", "餐點好了", at("2026-12-07 09:40"));
    EXPECT_GT(first, 0);
    EXPECT_GT(second, first);

    pickup::NoticeStore again;
    EXPECT_EQ(again.load(path_), 0);
    const auto mine = again.of(ME.studentId);
    ASSERT_EQ(mine.size(), 2u);
    EXPECT_EQ(mine[0]->storeName, "麥當勞");  // 由新到舊
    EXPECT_EQ(mine[1]->message, "餐點好了，請到櫃台取餐");
    EXPECT_EQ(again.unreadCount(ME.studentId), 2);
    EXPECT_EQ(again.unreadCount(OTHER.studentId), 1);
}

// 店家視窗送出通知後，顧客視窗 refresh() 就看得到；兩邊各自通知，編號不重複也不互相蓋掉
TEST_F(PickupFileTest, TwoWindowsSeeEachOthersNoticesWithDistinctIds) {
    pickup::NoticeStore customer;
    pickup::NoticeStore shop;
    customer.load(path_);
    shop.load(path_);
    const int fromShop = shop.notify(ME.studentId, "笑嘻嘻", "店家已接單，外送中", at("2026-12-07 09:00"));
    EXPECT_EQ(customer.unreadCount(ME.studentId), 0);
    customer.refresh();
    EXPECT_EQ(customer.unreadCount(ME.studentId), 1);

    const int fromCustomer = customer.notify(ME.studentId, "麥當勞", "預約的訂單已送出", at("2026-12-07 09:10"));
    EXPECT_NE(fromShop, fromCustomer);
    customer.markAllRead(ME.studentId);
    pickup::NoticeStore reloaded;
    reloaded.load(path_);
    EXPECT_EQ(reloaded.of(ME.studentId).size(), 2u);
    EXPECT_EQ(reloaded.unreadCount(ME.studentId), 0);
}

// 4 個視窗同時各送 10 則通知（給不同的人）：40 則都在、編號不重複
TEST_F(PickupFileTest, ConcurrentWindowsKeepEveryNoticeWithDistinctIds) {
    std::vector<std::thread> windows;
    for (int w = 0; w < 4; ++w) {
        windows.emplace_back([this, w] {
            pickup::NoticeStore window;
            window.load(path_);
            for (int i = 0; i < 10; ++i) {
                window.notify("B1290200" + std::to_string(w), "笑嘻嘻", "第 " + std::to_string(i) + " 則",
                              at("2026-12-07 09:00"));
            }
        });
    }
    for (auto& window : windows) {
        window.join();
    }
    pickup::NoticeStore reloaded;
    reloaded.load(path_);
    std::set<int> ids;
    for (int w = 0; w < 4; ++w) {
        const auto list = reloaded.of("B1290200" + std::to_string(w));
        EXPECT_EQ(list.size(), 10u);
        for (const auto* n : list) {
            ids.insert(n->id);
        }
    }
    EXPECT_EQ(ids.size(), 40u);
}

TEST_F(PickupFileTest, InvalidNotifyChangesNothing) {
    pickup::NoticeStore store;
    store.load(path_);
    EXPECT_EQ(store.notify("", "笑嘻嘻", "好了", at(NOW)), 0);
    EXPECT_EQ(store.notify(ME.studentId, "", "好了", at(NOW)), 0);
    EXPECT_EQ(store.notify(ME.studentId, "笑嘻嘻", "a|b", at(NOW)), 0);
    EXPECT_TRUE(store.of(ME.studentId).empty());
    EXPECT_FALSE(std::filesystem::exists(path_));
}

TEST_F(PickupFileTest, MarkAllReadOnlyAffectsThatUserAndIsSaved) {
    pickup::NoticeStore store;
    store.load(path_);
    store.notify(ME.studentId, "笑嘻嘻", "好了", at(NOW));
    store.notify(OTHER.studentId, "笑嘻嘻", "好了", at(NOW));
    store.markAllRead(ME.studentId);
    EXPECT_EQ(store.unreadCount(ME.studentId), 0);
    EXPECT_EQ(store.unreadCount(OTHER.studentId), 1);

    pickup::NoticeStore again;
    again.load(path_);
    EXPECT_EQ(again.unreadCount(ME.studentId), 0);
    EXPECT_EQ(again.unreadCount(OTHER.studentId), 1);
}

TEST_F(PickupFileTest, KeepsOnlyNewestPerUser) {
    pickup::NoticeStore store;
    store.load(path_);
    for (std::size_t i = 0; i < pickup::MAX_NOTICES_PER_USER + 5; ++i) {
        store.notify(ME.studentId, "笑嘻嘻", "第" + std::to_string(i) + "則", at(NOW) + std::chrono::minutes{i});
    }
    store.notify(OTHER.studentId, "笑嘻嘻", "好了", at(NOW));
    const auto mine = store.of(ME.studentId);
    ASSERT_EQ(mine.size(), pickup::MAX_NOTICES_PER_USER);
    EXPECT_EQ(mine.front()->message, "第" + std::to_string(pickup::MAX_NOTICES_PER_USER + 4) + "則");
    EXPECT_EQ(store.of(OTHER.studentId).size(), 1u);
}

TEST_F(PickupFileTest, SkipsBrokenLines) {
    std::filesystem::create_directories(path_.parent_path());
    std::ofstream(path_) << "N|1|B12902001|2026-12-07 09:00|0|笑嘻嘻|好了\n"
                            "N|1|B12902001|2026-12-07 09:00|0|重複編號|好了\n"
                            "N|2|B12902001|2026-02-30 09:00|0|日期不存在|好了\n"
                            "N|3|B12902001|2026-12-07 09:00|2|看過欄位錯|好了\n"
                            "N|4|B12902001|2026-12-07 09:00|1|欄位太少\n"
                            "X|5|B12902001|2026-12-07 09:00|1|不認識|好了\n"
                            "\n"
                            "N|6|B12902001|2026-12-07 09:10|1|麥當勞|好了\r\n";
    pickup::NoticeStore store;
    EXPECT_EQ(store.load(path_), 5);
    EXPECT_EQ(store.of(ME.studentId).size(), 2u);
    EXPECT_EQ(store.unreadCount(ME.studentId), 1);
    // 新編號接在最大的後面
    EXPECT_EQ(store.notify(ME.studentId, "笑嘻嘻", "好了", at(NOW)), 7);
}

TEST_F(PickupFileTest, ScreenShowsDueReservationsAndNoticesThenMarksRead) {
    account::setCurrentUser(ME);
    const common::Store* shop = catalog_.findStore(7);
    ASSERT_NE(shop, nullptr);
    reservations_.add({0, ME.studentId, at("2026-12-07 09:50"), 7, {{701, 2}}});  // 到時間了
    reservations_.add({0, ME.studentId, at("2026-12-07 12:00"), 7, {{701, 1}}});  // 還沒到

    pickup::NoticeStore store;
    store.load(path_);
    store.notify(ME.studentId, "笑嘻嘻", "餐點好了，請到櫃台取餐", at("2026-12-07 09:55"));
    store.notify(OTHER.studentId, "別人的店", "別人的通知", at("2026-12-07 09:55"));

    const std::string out = run(store);
    EXPECT_NE(out.find("12-07 09:50"), std::string::npos);
    EXPECT_EQ(out.find("12-07 12:00"), std::string::npos);
    EXPECT_NE(out.find(shop->name), std::string::npos);
    EXPECT_NE(out.find("笑嘻嘻：餐點好了，請到櫃台取餐"), std::string::npos);
    EXPECT_NE(out.find("[新]"), std::string::npos);
    EXPECT_EQ(out.find("別人的通知"), std::string::npos);
    EXPECT_EQ(store.unreadCount(ME.studentId), 0);
    EXPECT_EQ(store.unreadCount(OTHER.studentId), 1);

    // 第二次打開：通知還在，但不再標「新」
    const std::string second = run(store);
    EXPECT_NE(second.find("笑嘻嘻：餐點好了"), std::string::npos);
    EXPECT_EQ(second.find("[新]"), std::string::npos);
}

TEST_F(PickupFileTest, ScreenEmptyAndNotLoggedIn) {
    pickup::NoticeStore store;
    store.load(path_);
    EXPECT_NE(run(store).find("請先登入"), std::string::npos);

    account::setCurrentUser(ME);
    const std::string out = run(store, "");  // 輸入結束（EOF）也要能離開
    EXPECT_NE(out.find("沒有到時間的預約"), std::string::npos);
    EXPECT_NE(out.find("還沒有取餐通知"), std::string::npos);
}

TEST_F(PickupFileTest, ScreenLinesFitInBox) {
    account::setCurrentUser(ME);
    reservations_.add({0, ME.studentId, at("2026-12-07 09:50"), 7, {{701, 2}}});
    pickup::NoticeStore store;
    store.load(path_);
    store.notify(ME.studentId, "一家名字非常非常非常長的店", std::string(60, 'x'), at(NOW));
    for (const auto lang : {ui::Lang::Zh, ui::Lang::En}) {
        ui::setLang(lang);
        std::istringstream lines(run(store));
        std::string line;
        while (std::getline(lines, line)) {
            const auto start = line.find("│");
            if (start != std::string::npos) {
                EXPECT_EQ(ui::displayWidth(line.substr(start)), ui::screenWidth()) << line;
            }
        }
    }
}

TEST_F(PickupFileTest, BellCountsUnreadNoticesAndDueReservations) {
    pickup::NoticeStore store;
    store.load(path_);
    reservations_.add({0, ME.studentId, at("2026-12-07 09:50"), 7, {{701, 1}}});
    reservations_.add({0, ME.studentId, at("2026-12-07 12:00"), 7, {{701, 1}}});
    store.notify(ME.studentId, "笑嘻嘻", "好了", at(NOW));
    EXPECT_EQ(pickup::bellCount(ME.studentId, store, reservations_, at(NOW)), 2);
    store.markAllRead(ME.studentId);
    EXPECT_EQ(pickup::bellCount(ME.studentId, store, reservations_, at(NOW)), 1);
    EXPECT_EQ(pickup::bellCount(OTHER.studentId, store, reservations_, at(NOW)), 0);
}

TEST_F(PickupFileTest, HomeBellShowsCountAndOpensPickup) {
    schedule::registerScheduleFeature(dir_ / "data" / "global_schedules.txt");
    pickup::registerPickupFeature(path_);
    const auto bellLine = [] {
        ui::Hotkeys keys;
        for (const auto& line : ui::renderFrontend(keys)) {
            if (line.find("🔔") != std::string::npos) {
                return line;
            }
        }
        return std::string();
    };
    // 沒登入：不顯示數字（不是示範資料的 2）
    EXPECT_EQ(bellLine().find(ui::paint("2", ui::color::RED)), std::string::npos);

    account::setCurrentUser(ME);
    const auto now = schedule::nowTaipei();
    schedule::reservations().add({0, ME.studentId, now - std::chrono::minutes{5}, 7, {{701, 1}}});
    schedule::reservations().add({0, ME.studentId, now + std::chrono::hours{2}, 7, {{701, 1}}});
    EXPECT_TRUE(pickup::notify(ME.studentId, "笑嘻嘻", "餐點好了"));
    EXPECT_NE(bellLine().find(ui::paint("2", ui::color::RED)), std::string::npos);

    // 按 🔔 打開取餐提醒，看過通知後只剩到時間的預約
    std::istringstream in("\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::openFeature(io, ui::Feature::PickupReminder);
    EXPECT_NE(out.str().find("取餐提醒"), std::string::npos);
    EXPECT_NE(bellLine().find(ui::paint("1", ui::color::RED)), std::string::npos);

    // 換一個沒有提醒的人登入就沒有數字
    account::setCurrentUser(OTHER);
    EXPECT_EQ(bellLine().find(ui::paint("1", ui::color::RED)), std::string::npos);
    // 測完清空全域資料
    schedule::reservations().load(dir_ / "none.txt");
    pickup::notices().load(dir_ / "none.txt");
}

}  // namespace
