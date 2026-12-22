#include <filesystem>
#include <algorithm>
#include <thread>
#include <mutex>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "account/account.h"
#include "cart/cart.h"
#include "cart/screen.h"
#include "customer_orders/customer_orders.h"
#include "customer_orders/screen.h"
#include "menu/menu.h"
#include "order_notes/order_notes.h"
#include "payment/payment.h"
#include "pickup/screen.h"
#include "ranking/ranking.h"
#include "payment/screen.h"
#include "schedule/schedule.h"
#include "schedule/screen.h"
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
class ScheduleFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_schedule_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        path_ = dir_ / "data" / "schedules.txt";
        catalog_.load(dir_ / "data" / "stores.txt");
        ui::setLang(ui::Lang::Zh);
        account::logout();
    }
    void TearDown() override {
        account::logout();
        ui::setLang(ui::Lang::Zh);
        std::filesystem::remove_all(dir_);
    }

    void writeFile(const std::string& content) {
        std::filesystem::create_directories(path_.parent_path());
        std::ofstream(path_) << content;
    }

    // 用固定時間執行預約畫面，回傳畫面輸出。付款用假函式：記下扣款金額，payOk_ 決定成功或失敗
    std::string run(schedule::ScheduleStore& store, const std::string& input) {
        std::istringstream in(input);
        std::ostringstream out;
        ui::Io io{in, out};
        schedule::runSchedule(io, store, catalog_, [] { return at(NOW); },
                              [this](ui::Io&, const std::string& studentId, int amount, std::string& notice) {
                                  charged_.push_back(amount);
                                  payers_.push_back(studentId);
                                  if (!payOk_) {
                                      notice = "尚未綁定信用卡，請先到「付款」功能新增。";
                                  }
                                  return payOk_;
                              });
        return out.str();
    }

    std::vector<int> charged_;
    std::vector<std::string> payers_;
    bool payOk_ = true;
    std::filesystem::path dir_;
    std::filesystem::path path_;
    menu::StoreCatalog catalog_;
};

}  // namespace

TEST(ScheduleTimeTest, FormatAndParseRoundTrip) {
    const auto time = schedule::parseTime("2026-12-08 09:05");
    ASSERT_TRUE(time.has_value());
    EXPECT_EQ(schedule::formatTime(*time), "2026-12-08 09:05");
    EXPECT_EQ(schedule::formatTime(at("2028-02-29 23:59")), "2028-02-29 23:59");  // 閏年
}

TEST(ScheduleTimeTest, RejectsBadTimes) {
    EXPECT_FALSE(schedule::parseTime("2026-02-30 12:00"));  // 沒有 2 月 30 日
    EXPECT_FALSE(schedule::parseTime("2027-02-29 12:00"));  // 不是閏年
    EXPECT_FALSE(schedule::parseTime("2026-13-01 12:00"));
    EXPECT_FALSE(schedule::parseTime("2026-12-08 24:00"));
    EXPECT_FALSE(schedule::parseTime("2026-12-08 12:60"));
    EXPECT_FALSE(schedule::parseTime("2026/12/08 12:00"));
    EXPECT_FALSE(schedule::parseTime("2026-12-08"));
    EXPECT_FALSE(schedule::parseTime(""));
}

TEST(ScheduleTimeTest, ParsesClock) {
    EXPECT_EQ(schedule::parseClock("12:30"), 750);
    EXPECT_EQ(schedule::parseClock("9:05"), 545);
    EXPECT_EQ(schedule::parseClock("00:00"), 0);
    EXPECT_EQ(schedule::parseClock("23:59"), 1439);
    EXPECT_EQ(schedule::parseClock(" 7:00 "), 420);
    EXPECT_EQ(schedule::parseClock("12：30"), 750);  // 全形冒號
    for (const std::string bad : {"", "   ", "25:00", "24:00", "12:60", "1230", "12:3", "123:00", ":30", "ab:cd", "-1:00",
                                  "12:30pm"}) {
        EXPECT_FALSE(schedule::parseClock(bad)) << bad;
    }
}

TEST(ScheduleTimeTest, ChecksLeadTimeAndRange) {
    const auto now = at(NOW);
    EXPECT_FALSE(schedule::checkTime(at("2026-12-07 10:29"), now).empty());  // 不到 30 分鐘
    EXPECT_FALSE(schedule::checkTime(at("2026-12-07 09:00"), now).empty());  // 已經過去
    EXPECT_TRUE(schedule::checkTime(at("2026-12-07 10:30"), now).empty());
    EXPECT_TRUE(schedule::checkTime(at("2026-12-13 23:59"), now).empty());  // 第 7 天的最後一分鐘
    EXPECT_FALSE(schedule::checkTime(at("2026-12-14 00:00"), now).empty());
}

TEST(ScheduleTimeTest, NowIsTaipeiTime) {
    // 台灣時間比 UTC 快 8 小時
    const auto utc = std::chrono::floor<std::chrono::minutes>(std::chrono::system_clock::now());
    const auto diff = schedule::nowTaipei().time_since_epoch() - utc.time_since_epoch();
    EXPECT_GE(diff, std::chrono::minutes{8 * 60});
    EXPECT_LE(diff, std::chrono::minutes{8 * 60 + 1});
}

TEST(ScheduleTotalTest, UsesCurrentMenuAndSkipsRemovedItems) {
    const common::Store store{1, "店", "便當", "公館", {{101, "雞腿飯", 110, -1}, {102, "滷蛋", 15, -1}}};
    const schedule::Reservation r{1, ME.studentId, at(NOW), 1, {{101, 2}, {102, 3}, {999, 1}}};
    EXPECT_EQ(schedule::totalPrice(r, &store), 110 * 2 + 15 * 3);
    EXPECT_EQ(schedule::totalPrice(r, nullptr), 0);
}

TEST_F(ScheduleFileTest, MissingFileMeansNoBookings) {
    schedule::ScheduleStore store;
    EXPECT_EQ(store.load(path_), 0);
    EXPECT_TRUE(store.of(ME.studentId).empty());
    EXPECT_FALSE(std::filesystem::exists(path_));  // 還沒有預約就不建立檔案
}

TEST_F(ScheduleFileTest, AddSavesAndReloads) {
    schedule::ScheduleStore store;
    store.load(path_);
    const int first = store.add({0, ME.studentId, at("2026-12-08 12:30"), 7, {{701, 2}, {702, 1}}});
    const int second = store.add({0, ME.studentId, at("2026-12-07 18:00"), 3, {{301, 1}}});
    EXPECT_NE(first, second);
    EXPECT_TRUE(std::filesystem::exists(path_));

    schedule::ScheduleStore reloaded;
    EXPECT_EQ(reloaded.load(path_), 0);
    const auto mine = reloaded.of(ME.studentId);
    ASSERT_EQ(mine.size(), 2u);
    EXPECT_EQ(mine[0]->id, second);  // 依時間排序，18:00 那筆比較早
    EXPECT_EQ(mine[1]->id, first);
    EXPECT_EQ(schedule::formatTime(mine[1]->time), "2026-12-08 12:30");
    EXPECT_EQ(mine[1]->storeId, 7);
    ASSERT_EQ(mine[1]->lines.size(), 2u);
    EXPECT_EQ(mine[1]->lines[0].itemId, 701);
    EXPECT_EQ(mine[1]->lines[0].quantity, 2);

    // 重新讀檔後新的編號不會跟舊的重複
    const int third = reloaded.add({0, ME.studentId, at("2026-12-09 12:00"), 7, {{701, 1}}});
    EXPECT_GT(third, std::max(first, second));
}

TEST_F(ScheduleFileTest, EachUserSeesOnlyOwnBookings) {
    schedule::ScheduleStore store;
    store.load(path_);
    store.add({0, ME.studentId, at("2026-12-08 12:30"), 7, {{701, 1}}});
    store.add({0, OTHER.studentId, at("2026-12-08 12:30"), 7, {{701, 1}}});
    EXPECT_EQ(store.of(ME.studentId).size(), 1u);
    EXPECT_EQ(store.of(OTHER.studentId).size(), 1u);
    EXPECT_TRUE(store.of("B00000000").empty());
}

TEST_F(ScheduleFileTest, RemoveAndDueCount) {
    schedule::ScheduleStore store;
    store.load(path_);
    const int past = store.add({0, ME.studentId, at("2026-12-07 09:00"), 7, {{701, 1}}});
    store.add({0, ME.studentId, at("2026-12-07 10:00"), 7, {{701, 1}}});  // 剛好到時間也算
    store.add({0, ME.studentId, at("2026-12-07 12:00"), 7, {{701, 1}}});
    store.add({0, OTHER.studentId, at("2026-12-07 09:00"), 7, {{701, 1}}});
    EXPECT_EQ(store.dueCount(ME.studentId, at(NOW)), 2);
    EXPECT_TRUE(store.remove(past));
    EXPECT_FALSE(store.remove(past));
    EXPECT_EQ(store.dueCount(ME.studentId, at(NOW)), 1);

    schedule::ScheduleStore reloaded;
    reloaded.load(path_);
    EXPECT_EQ(reloaded.find(past), nullptr);
    EXPECT_EQ(reloaded.of(ME.studentId).size(), 2u);
}

TEST_F(ScheduleFileTest, SkipsBrokenLines) {
    writeFile("R|1|B12902001|2026-12-08 12:30|7\r\n"  // Windows 換行也要能讀
              "L|1|701|2\n"
              "\n"                                    // 空行不算錯
              "亂七八糟\n"                            // 1 不認得的開頭
              "R|1|B12902001|2026-12-09 12:30|7\n"    // 2 預約編號重複
              "R|2|B12902001|2026-02-30 12:30|7\n"    // 3 日期不存在
              "R|3||2026-12-09 12:30|7\n"             // 4 沒有學號
              "R|4|B12902001|2026-12-09 12:30|abc\n"  // 5 店家編號不是數字
              "R|5|B12902001|2026-12-09 12:30\n"      // 6 欄位不夠
              "L|9|701|1\n"                           // 7 預約不存在
              "L|1|702|0\n"                           // 8 數量要至少 1
              "L|1|703|21\n"                          // 9 數量最多 20
              "L|1|abc|1\n"                           // 10 餐點編號不是數字
              "R|6|B12902001|2026-12-10 12:00|3\n"    // 沒有任何餐點的預約不保留（不算壞掉的行）
              "R|7|B11201001|2026-12-10 12:00|3\n"
              "L|7|301|1\n");
    schedule::ScheduleStore store;
    EXPECT_EQ(store.load(path_), 10);
    const auto mine = store.of(ME.studentId);
    ASSERT_EQ(mine.size(), 1u);
    ASSERT_EQ(mine[0]->lines.size(), 1u);
    EXPECT_EQ(mine[0]->lines[0].quantity, 2);
    EXPECT_EQ(store.find(6), nullptr);
    EXPECT_NE(store.find(7), nullptr);
}

TEST_F(ScheduleFileTest, AsksToLogInFirst) {
    schedule::ScheduleStore store;
    store.load(path_);
    const std::string out = run(store, "0\n");
    EXPECT_NE(out.find("要先登入"), std::string::npos);
    EXPECT_EQ(out.find("新增預約"), std::string::npos);
}

TEST_F(ScheduleFileTest, BooksStepByStep) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    // 新增 → 麵食 → 第 1 家 → 第 1 道 ×2 → 打錯字 → 第 1 道再 ×1 → 選好了 → 明天 → 時間打錯、太早、正確 → 確認 →
    // 備註含「|」被拒、改打「 不要香菜 」→ 小費打錯字、負數、$30 → 返回
    const std::string out = run(store, "1\n2\n1\n1\n2\nabc\n1\n1\n\n2\n25:00\n1\n12:30\n1\n少|辣\n 不要香菜 \nabc\n-5\n30\n0\n");
    const common::Store* shop = catalog_.storesIn("麵食").front();
    const auto mine = store.of(ME.studentId);
    ASSERT_EQ(mine.size(), 1u);
    EXPECT_EQ(mine[0]->storeId, shop->id);
    EXPECT_EQ(schedule::formatTime(mine[0]->time), "2026-12-08 12:30");
    ASSERT_EQ(mine[0]->lines.size(), 1u);
    EXPECT_EQ(mine[0]->lines[0].itemId, shop->items[0].id);
    EXPECT_EQ(mine[0]->lines[0].quantity, 3);
    EXPECT_NE(out.find("請輸入 1～"), std::string::npos);
    EXPECT_NE(out.find("時間格式"), std::string::npos);
    EXPECT_NE(out.find("12/08（二）"), std::string::npos);
    EXPECT_NE(out.find("預約成功"), std::string::npos);
    // 確認後先付款：金額跟購物車結帳用同一套規則算（運費、優惠），付款的人是登入的顧客，明細存進預約
    EXPECT_NE(out.find("確認後選擇小費，再用信用卡付款"), std::string::npos);
    EXPECT_NE(out.find("已用信用卡付款"), std::string::npos);
    EXPECT_NE(out.find("時間到了會自動送出訂單"), std::string::npos);
    const std::vector<cart::CartLine> lines = {
        {shop->id, shop->name, shop->items[0].id, shop->items[0].name, shop->items[0].price, 3, 0}};
    const auto quote =
        cart::findBestPrice(lines, cart::checkoutDeliveryCharges(lines), cart::checkoutPromotions(lines)).quote;
    ASSERT_TRUE(quote.has_value());
    // 小費打錯字、負數都要重新輸入，最後給 $30：刷卡金額 = 結帳金額 + 小費
    EXPECT_NE(out.find("輸入小費整數金額"), std::string::npos);
    EXPECT_EQ(charged_, (std::vector<int>{quote->amountDue + 30}));
    EXPECT_EQ(payers_, (std::vector<std::string>{ME.studentId}));
    EXPECT_EQ(mine[0]->paid, quote->amountDue + 30);
    EXPECT_EQ(mine[0]->tip, 30);
    EXPECT_EQ(mine[0]->itemSubtotal, shop->items[0].price * 3);
    EXPECT_EQ(mine[0]->deliveryFee, quote->deliveryFee);
    EXPECT_EQ(mine[0]->storeName, shop->name);
    EXPECT_EQ(mine[0]->lines[0].unitPrice, shop->items[0].price);
    EXPECT_EQ(mine[0]->lines[0].name, shop->items[0].name);
    // 備註：含「|」要重打，前後空白去掉後存進預約
    EXPECT_NE(out.find("第 7 步：要給店家的備註嗎？"), std::string::npos);
    EXPECT_NE(out.find("備註不能含「|」，請重新輸入。"), std::string::npos);
    EXPECT_EQ(mine[0]->note, "不要香菜");
}

TEST_F(ScheduleFileTest, LimitedItemCapsQuantityAndTakesStock) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    const int itemId = catalog_.storesIn("麵食").front()->items[0].id;
    ASSERT_EQ(catalog_.setStock(itemId, 2), menu::EditResult::Ok);
    // 份數打 3 超過剩下的 2 份要重打，改 2 份 → 選好了 → 明天 12:30 → 確認 → 不寫備註 → 不給小費
    const std::string out = run(store, "1\n2\n1\n1\n3\n2\n\n2\n12:30\n1\n\n0\n0\n");
    EXPECT_NE(out.find("要幾份（1～2）"), std::string::npos);
    ASSERT_EQ(store.of(ME.studentId).size(), 1u);
    EXPECT_EQ(catalog_.findItem(itemId)->stock, 0);  // 付款時扣掉

    run(store, "2\n1\n1\n0\n");  // 取消預約，庫存加回去
    EXPECT_TRUE(store.of(ME.studentId).empty());
    EXPECT_EQ(catalog_.findItem(itemId)->stock, 2);
}

TEST_F(ScheduleFileTest, TooEarlyTimeIsRejected) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    // 今天 10:10（現在 10:00，不到 30 分鐘）→ 被拒絕 → 改 10:30
    run(store, "1\n2\n1\n1\n1\n\n1\n10:10\n10:30\n1\n\n0\n0\n");
    const auto mine = store.of(ME.studentId);
    ASSERT_EQ(mine.size(), 1u);
    EXPECT_EQ(schedule::formatTime(mine[0]->time), "2026-12-07 10:30");
}

TEST_F(ScheduleFileTest, EnterCancelsWithoutSaving) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    // 每一步都試一次直接按 Enter，都不會新增預約
    for (const std::string input : {"1\n\n0\n", "1\n2\n\n0\n", "1\n2\n1\n\n0\n", "1\n2\n1\n1\n1\n\n\n0\n",
                                    "1\n2\n1\n1\n1\n\n2\n\n0\n", "1\n2\n1\n1\n1\n\n2\n12:30\n\n0\n"}) {
        const std::string out = run(store, input);
        EXPECT_NE(out.find("已取消"), std::string::npos) << input;
    }
    EXPECT_TRUE(store.of(ME.studentId).empty());
    EXPECT_FALSE(std::filesystem::exists(path_));
}

TEST_F(ScheduleFileTest, EofDoesNotHang) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    for (const std::string input : {"", "1\n", "1\n2\n", "1\n2\n1\n1\n", "1\n2\n1\n1\n1\n\n2\n", "1\n2\n1\n1\n1\n\n2\n12:30\n"}) {
        run(store, input);  // 輸入讀完就結束，不會卡住
    }
    EXPECT_TRUE(store.of(ME.studentId).empty());
}

TEST_F(ScheduleFileTest, DetailShowsDueAndCancels) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    const common::Store* shop = catalog_.storesIn("麵食").front();
    store.add({0, ME.studentId, at("2026-12-07 09:30"), shop->id, {{shop->items[0].id, 1}}});
    store.add({0, ME.studentId, at("2026-12-08 12:00"), shop->id, {{shop->items[0].id, 1}}});
    // 按 2（第一筆預約，已到時間）→ 1 取消 → Enter 不取消；再按 2 → 1 → 1 確定取消 → 返回
    const std::string out = run(store, "2\n1\n\n2\n1\n1\n0\n");
    EXPECT_NE(out.find("到時間了"), std::string::npos);
    EXPECT_NE(out.find("等待中"), std::string::npos);
    EXPECT_NE(out.find("已取消預約"), std::string::npos);
    const auto mine = store.of(ME.studentId);
    ASSERT_EQ(mine.size(), 1u);
    EXPECT_EQ(schedule::formatTime(mine[0]->time), "2026-12-08 12:00");
}

TEST_F(ScheduleFileTest, RemovedStoreAndItemDoNotCrash) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    store.add({0, ME.studentId, at("2026-12-08 12:00"), 9999, {{999901, 1}}});
    const std::string out = run(store, "2\n\n0\n");
    EXPECT_NE(out.find("已下架"), std::string::npos);
}

TEST_F(ScheduleFileTest, ScreensFitBoxWidth) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    for (const auto* shop : catalog_.storesIn("麵食")) {
        store.add({0, ME.studentId, at("2026-12-08 12:00"), shop->id, {{shop->items[0].id, 20}}});
    }
    for (const auto lang : {ui::Lang::Zh, ui::Lang::En}) {
        ui::setLang(lang);
        const std::string out = run(store, "1\n2\n1\n1\n20\n\n2\n12:30\n\n2\n\n0\n");
        std::istringstream lines(out);
        std::string line;
        while (std::getline(lines, line)) {
            // 只檢查框線裡的行（提示文字不在框裡）
            const auto start = line.find("│");
            if (start == std::string::npos) {
                continue;
            }
            const std::string boxed = line.substr(start);
            EXPECT_EQ(ui::displayWidth(boxed), ui::screenWidth()) << boxed;
        }
    }
}

TEST_F(ScheduleFileTest, PaymentFailureDoesNotBook) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    payOk_ = false;
    // 一路選到確認 → 不寫備註 → 小費 0 → 付款失敗（沒綁卡）→ 返回
    const std::string out = run(store, "1\n2\n1\n1\n1\n\n2\n12:30\n1\n\n0\n0\n");
    EXPECT_EQ(charged_.size(), 1u);  // 有試著付款
    EXPECT_TRUE(store.of(ME.studentId).empty());
    EXPECT_FALSE(std::filesystem::exists(path_));  // 什麼都沒存
    EXPECT_NE(out.find("尚未綁定信用卡"), std::string::npos);
    EXPECT_NE(out.find("沒有新增預約"), std::string::npos);
    EXPECT_EQ(out.find("預約成功"), std::string::npos);
}

TEST_F(ScheduleFileTest, CancelBeforePaymentDoesNotCharge) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    // 確認那一步直接按 Enter：不付款、不預約
    run(store, "1\n2\n1\n1\n1\n\n2\n12:30\n\n0\n");
    EXPECT_TRUE(charged_.empty());
    EXPECT_TRUE(store.of(ME.studentId).empty());
}

namespace {

// 一筆已付款的預約：拉麵 2 碗（$260），滿 $179 免運（運費原價 $15），實付 $520
schedule::Reservation paidReservation(const std::string& studentId, const std::string& time) {
    schedule::Reservation r;
    r.studentId = studentId;
    r.time = at(time);
    r.storeId = 7;
    r.lines = {{701, 2, 260, "東京醬油拉麵"}};
    r.paid = 520;
    r.itemSubtotal = 520;
    r.deliveryFee = 15;
    r.deliveryPayable = 0;
    r.itemDiscount = 0;
    r.storeName = "鷹流東京醬油拉麵";
    return r;
}

}  // namespace

TEST_F(ScheduleFileTest, PaidBookingIsSavedAndOldFormatMeansUnpaid) {
    schedule::ScheduleStore store;
    store.load(path_);
    store.add(paidReservation(ME.studentId, "2026-12-08 12:30"));
    store.add({0, ME.studentId, at("2026-12-09 12:30"), 7, {{701, 1}}});  // 沒付款的舊預約
    schedule::ScheduleStore reloaded;
    EXPECT_EQ(reloaded.load(path_), 0);
    const schedule::Reservation* paid = reloaded.find(1);
    ASSERT_NE(paid, nullptr);
    EXPECT_EQ(paid->paid, 520);
    EXPECT_EQ(paid->itemSubtotal, 520);
    EXPECT_EQ(paid->deliveryFee, 15);
    EXPECT_EQ(paid->deliveryPayable, 0);
    EXPECT_EQ(paid->storeName, "鷹流東京醬油拉麵");
    ASSERT_EQ(paid->lines.size(), 1u);
    EXPECT_EQ(paid->lines[0].unitPrice, 260);
    EXPECT_EQ(paid->lines[0].name, "東京醬油拉麵");
    const schedule::Reservation* old = reloaded.find(2);
    ASSERT_NE(old, nullptr);
    EXPECT_EQ(old->paid, 0);
    EXPECT_EQ(old->lines[0].unitPrice, 0);

    // 檔案格式：已付款的寫付款明細，舊的維持原本的欄位
    std::ifstream file(path_);
    const std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    EXPECT_NE(content.find("R|1|B12902001|2026-12-08 12:30|7|520|520|15|0|0|0|鷹流東京醬油拉麵|\n"), std::string::npos);
    EXPECT_NE(content.find("L|1|701|2|260|東京醬油拉麵\n"), std::string::npos);
    EXPECT_NE(content.find("R|2|B12902001|2026-12-09 12:30|7\nL|2|701|1\n"), std::string::npos);
}

TEST_F(ScheduleFileTest, BrokenPaymentRecordsAreSkipped) {
    writeFile("R|1|B12902001|2026-12-08 12:30|7|500|520|15|0|0|店\n"  // 1 實付對不上明細
              "L|1|701|2|260|麵\n"                                    // 2 預約被略過，餐點也略過
              "R|2|B12902001|2026-12-08 12:30|7|520|520|15|20|0|店\n"  // 3 應付運費比運費多
              "R|3|B12902001|2026-12-08 12:30|7|520|520|15|0|0|\n"     // 4 沒有店名
              "R|4|B12902001|2026-12-08 12:30|7|520|520|15|0|0|店\n"
              "L|4|701|2\n"                                           // 5 已付款的預約少了單價和名稱
              "L|4|701|2|0|麵\n"                                      // 6 單價是 0
              "L|4|701|2|260|麵\n"                                    // 正確
              "R|5|B12902001|2026-12-08 12:30|7|520|520|15|0|0|店\n"
              "L|5|701|1|260|麵\n"                                    // 7 餐點加起來 260，對不上小計 520（整筆不保留）
              "R|6|B12902001|2026-12-08 12:30|7\n"
              "L|6|701|1|260|麵\n");                                  // 8 沒付款的預約不該有單價
    schedule::ScheduleStore store;
    EXPECT_EQ(store.load(path_), 8);
    EXPECT_NE(store.find(4), nullptr);
    EXPECT_EQ(store.find(5), nullptr);
    EXPECT_EQ(store.find(6), nullptr);  // 沒有任何餐點
}

TEST_F(ScheduleFileTest, CancelPaidBookingShowsRefund) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    store.add(paidReservation(ME.studentId, "2026-12-08 12:00"));
    // 按 2 看內容 → 1 取消 → 1 確定 → 返回
    const std::string out = run(store, "2\n1\n1\n0\n");
    EXPECT_NE(out.find("已用信用卡付款 $520"), std::string::npos);
    EXPECT_NE(out.find("運費（原 $15，免運）"), std::string::npos);
    EXPECT_NE(out.find("取消這筆預約（退款 $520）"), std::string::npos);
    EXPECT_NE(out.find("$520 已退回信用卡"), std::string::npos);
    EXPECT_TRUE(store.of(ME.studentId).empty());
}

TEST_F(ScheduleFileTest, ToOrderPassesCustomerOrdersChecks) {
    schedule::Reservation r = paidReservation(ME.studentId, "2026-12-08 12:30");
    r.itemDiscount = 52;  // 合作店 9 折
    r.paid = 468;
    const auto order = schedule::toOrder(r);
    ASSERT_TRUE(order.has_value());
    EXPECT_EQ(order->studentId, ME.studentId);
    EXPECT_EQ(order->orderedAt, "2026-12-08 12:30");  // 訂單時間是預約時間
    EXPECT_EQ(order->paymentMethod, payment::PaymentMethod::CreditCard);
    EXPECT_EQ(order->deliveryDiscount, 15);
    EXPECT_EQ(order->totalPaid, 468);
    ASSERT_EQ(order->stores.size(), 1u);
    EXPECT_EQ(order->stores[0].storeName, "鷹流東京醬油拉麵");
    EXPECT_EQ(order->stores[0].items[0].itemName, "東京醬油拉麵");

    // 用 customer_orders 自己的檢查存進去：金額和明細一致才存得進去
    customer_orders::OrderStore orders;
    std::string error;
    ASSERT_TRUE(orders.load(dir_ / "data" / "customer_orders.txt", error)) << error;
    EXPECT_TRUE(orders.add(*order, error).has_value()) << error;
    ASSERT_EQ(orders.of(ME.studentId).size(), 1u);

    // 沒付款的舊預約轉不出訂單
    EXPECT_FALSE(schedule::toOrder({0, ME.studentId, at(NOW), 7, {{701, 1}}}).has_value());
}

// 兩個視窗各自讀進預約後各新增一筆：兩筆都在、編號不同
TEST_F(ScheduleFileTest, TwoWindowsAddingBookingsKeepBothWithDistinctIds) {
    schedule::ScheduleStore a;
    schedule::ScheduleStore b;
    a.load(path_);
    b.load(path_);
    const int first = a.add(paidReservation(ME.studentId, "2026-12-07 12:00"));
    const int second = b.add(paidReservation(OTHER.studentId, "2026-12-07 12:30"));
    EXPECT_NE(first, second);
    schedule::ScheduleStore reloaded;
    reloaded.load(path_);
    EXPECT_NE(reloaded.find(first), nullptr);
    EXPECT_NE(reloaded.find(second), nullptr);
}

// 顧客視窗和店家視窗同時啟動，都去送出到期的預約：每一筆只會送出一次
TEST_F(ScheduleFileTest, TwoProgramsSubmittingDueBookingsSendEachOnce) {
    {
        schedule::ScheduleStore setup;
        setup.load(path_);
        for (int i = 0; i < 20; ++i) {
            setup.add(paidReservation(ME.studentId, "2026-12-07 09:30"));
        }
    }
    std::mutex mutex;
    std::vector<int> sent;
    const auto program = [&] {
        schedule::ScheduleStore store;
        store.load(path_);
        schedule::submitDue(store, at(NOW), [&](const schedule::Reservation& r, std::string&) {
            const std::lock_guard<std::mutex> guard(mutex);
            sent.push_back(r.id);
            return true;
        });
    };
    std::thread customer(program);
    std::thread shop(program);
    customer.join();
    shop.join();
    std::sort(sent.begin(), sent.end());
    EXPECT_EQ(sent.size(), 20u);
    EXPECT_EQ(std::adjacent_find(sent.begin(), sent.end()), sent.end());
    schedule::ScheduleStore reloaded;
    reloaded.load(path_);
    EXPECT_TRUE(reloaded.duePaid(at(NOW)).empty());
}

TEST_F(ScheduleFileTest, SubmitDueSendsOnlyDuePaidBookings) {
    schedule::ScheduleStore store;
    store.load(path_);
    const int mineDue = store.add(paidReservation(ME.studentId, "2026-12-07 09:30"));
    const int otherDue = store.add(paidReservation(OTHER.studentId, "2026-12-07 10:00"));  // 剛好到時間
    const int future = store.add(paidReservation(ME.studentId, "2026-12-07 10:01"));
    const int unpaid = store.add({0, ME.studentId, at("2026-12-07 09:00"), 7, {{701, 1}}});

    // 送出失敗：預約都留著
    std::vector<int> tried;
    EXPECT_EQ(schedule::submitDue(store, at(NOW),
                                  [&tried](const schedule::Reservation& r, std::string& error) {
                                      tried.push_back(r.id);
                                      error = "存不進去";
                                      return false;
                                  }),
              0);
    EXPECT_EQ(tried, (std::vector<int>{mineDue, otherDue}));
    EXPECT_NE(store.find(mineDue), nullptr);

    // 送出成功：所有人到時間、已付款的都送出並移除；還沒到時間的、沒付款的舊預約留著
    std::vector<int> sent;
    EXPECT_EQ(schedule::submitDue(store, at(NOW),
                                  [&sent](const schedule::Reservation& r, std::string&) {
                                      sent.push_back(r.id);
                                      return true;
                                  }),
              2);
    EXPECT_EQ(sent, (std::vector<int>{mineDue, otherDue}));
    EXPECT_EQ(store.find(mineDue), nullptr);
    EXPECT_EQ(store.find(otherDue), nullptr);
    EXPECT_NE(store.find(future), nullptr);
    EXPECT_NE(store.find(unpaid), nullptr);

    // 存檔也移除了
    schedule::ScheduleStore reloaded;
    reloaded.load(path_);
    EXPECT_EQ(reloaded.find(mineDue), nullptr);
    EXPECT_NE(reloaded.find(future), nullptr);
}

TEST(SchedulePayByCardTest, NeedsBoundCardAndChargesIt) {
    const auto dir = std::filesystem::temp_directory_path() / "foodpanda_schedule_pay_by_card";
    std::filesystem::remove_all(dir);
    std::string error;
    ASSERT_TRUE(payment::cardStore().load(dir / "cards.txt", error)) << error;
    ui::setLang(ui::Lang::Zh);

    // 沒綁卡：不能付款
    {
        std::istringstream in("1\n");
        std::ostringstream out;
        ui::Io io{in, out};
        std::string notice;
        EXPECT_FALSE(schedule::payByCard(io, ME.studentId, 200, notice));
        EXPECT_NE(notice.find("尚未綁定信用卡"), std::string::npos);
    }

    ASSERT_EQ(payment::cardStore().addCard(ME.studentId, "4111111111111234", "12/99", "987").error,
              payment::CardError::None);
    // 選卡時打錯 → 0 返回：取消付款
    {
        std::istringstream in("9\n0\n");
        std::ostringstream out;
        ui::Io io{in, out};
        std::string notice;
        EXPECT_FALSE(schedule::payByCard(io, ME.studentId, 200, notice));
        EXPECT_NE(notice.find("已取消付款"), std::string::npos);
    }
    // 選第 1 張卡：付款成功
    {
        std::istringstream in("1\n");
        std::ostringstream out;
        ui::Io io{in, out};
        std::string notice;
        EXPECT_TRUE(schedule::payByCard(io, ME.studentId, 200, notice));
        EXPECT_NE(out.str().find("****-****-****-1234"), std::string::npos);
    }

    // 不留下測試資料：換回一個空的暫存卡片檔
    std::filesystem::remove_all(dir);
    payment::cardStore().load(dir / "cards.txt", error);
    std::filesystem::remove_all(dir);
}

TEST_F(ScheduleFileTest, TipIsSavedShownAndSentWithOrder) {
    // 加小費前的 11 欄格式仍可讀（小費當 0）；12 欄的小費要算進實付
    writeFile("R|1|B12902001|2026-12-08 12:30|7|520|520|15|0|0|店\n"
              "L|1|701|2|260|麵\n"
              "R|2|B12902001|2026-12-08 12:30|7|550|520|15|0|0|30|店\n"
              "L|2|701|2|260|麵\n"
              "R|3|B12902001|2026-12-08 12:30|7|520|520|15|0|0|30|店\n"  // 實付沒加小費：略過
              "L|3|701|2|260|麵\n"
              "R|4|B12902001|2026-12-08 12:30|7|490|520|15|0|0|-30|店\n"  // 小費是負的：略過
              "L|4|701|2|260|麵\n");
    schedule::ScheduleStore store;
    EXPECT_EQ(store.load(path_), 4);
    ASSERT_NE(store.find(1), nullptr);
    EXPECT_EQ(store.find(1)->tip, 0);
    ASSERT_NE(store.find(2), nullptr);
    EXPECT_EQ(store.find(2)->tip, 30);

    // 預約內容列出小費
    account::setCurrentUser(ME);
    const std::string out = run(store, "3\n\n0\n");
    EXPECT_NE(out.find("小費"), std::string::npos);
    EXPECT_NE(out.find("$550"), std::string::npos);

    // 轉成訂單：小費跟著訂單，通過 customer_orders 的檢查
    const auto order = schedule::toOrder(*store.find(2));
    ASSERT_TRUE(order.has_value());
    EXPECT_EQ(order->tip, 30);
    EXPECT_EQ(order->stores[0].tip, 30);
    EXPECT_EQ(order->totalPaid, 550);
    customer_orders::OrderStore orders;
    std::string error;
    ASSERT_TRUE(orders.load(dir_ / "data" / "customer_orders.txt", error)) << error;
    EXPECT_TRUE(orders.add(*order, error).has_value()) << error;
}

TEST_F(ScheduleFileTest, EofAtTipCancelsWithoutCharging) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    run(store, "1\n2\n1\n1\n1\n\n2\n12:30\n1\n\n");  // 不寫備註後輸入就結束了，還沒選小費
    EXPECT_TRUE(charged_.empty());
    EXPECT_TRUE(store.of(ME.studentId).empty());
}

TEST_F(ScheduleFileTest, EofAtNoteCancelsWithoutCharging) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    const std::string out = run(store, "1\n2\n1\n1\n1\n\n2\n12:30\n1\n");  // 確認後輸入就結束了，還沒寫備註
    EXPECT_NE(out.find("已取消"), std::string::npos);
    EXPECT_TRUE(charged_.empty());
    EXPECT_TRUE(store.of(ME.studentId).empty());
}

TEST_F(ScheduleFileTest, NoteIsSavedLoadedAndShown) {
    // 13 欄有備註；12 欄（加備註前）當作沒寫；備註含前後空白或超過 50 字的整行略過
    writeFile("R|1|B12902001|2026-12-08 12:30|7|520|520|15|0|0|0|店|不要香菜\n"
              "L|1|701|2|260|麵\n"
              "R|2|B12902001|2026-12-08 12:30|7|520|520|15|0|0|0|店\n"
              "L|2|701|2|260|麵\n"
              "R|3|B12902001|2026-12-08 12:30|7|520|520|15|0|0|0|店| 前面有空白\n"
              "L|3|701|2|260|麵\n"
              "R|4|B12902001|2026-12-08 12:30|7|520|520|15|0|0|0|店|" + std::string(51, 'a') + "\n"
              "L|4|701|2|260|麵\n");
    schedule::ScheduleStore store;
    EXPECT_EQ(store.load(path_), 4);  // 3、4 的預約行和它們的餐點行
    ASSERT_NE(store.find(1), nullptr);
    EXPECT_EQ(store.find(1)->note, "不要香菜");
    ASSERT_NE(store.find(2), nullptr);
    EXPECT_EQ(store.find(2)->note, "");

    // 存檔讀回備註不變；沒寫備註的寫空的最後一欄
    store.add(paidReservation(ME.studentId, "2026-12-09 12:30"));
    schedule::ScheduleStore reloaded;
    EXPECT_EQ(reloaded.load(path_), 0);
    ASSERT_NE(reloaded.find(1), nullptr);
    EXPECT_EQ(reloaded.find(1)->note, "不要香菜");
    std::ifstream file(path_);
    const std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    EXPECT_NE(content.find("|0|店|不要香菜\n"), std::string::npos);
    EXPECT_NE(content.find("|0|店|\n"), std::string::npos);

    // 預約內容顯示備註
    account::setCurrentUser(ME);
    const std::string out = run(reloaded, "2\n\n0\n");
    EXPECT_NE(out.find("不要香菜"), std::string::npos);  // 「備註」標籤是灰字，這裡只看備註內容
}

TEST_F(ScheduleFileTest, SubmittedBookingSavesNoteForStoreOrder) {
    // 全域的訂單、備註、排行榜、通知都換成暫存檔，不碰 repo 的 data/
    customer_orders::registerCustomerOrdersFeature(dir_ / "data" / "customer_orders.txt");
    order_notes::setDataPath(dir_ / "data" / "order_notes.txt");
    ranking::registerRankingFeature(dir_ / "data" / "dept_orders.txt");
    pickup::registerPickupFeature(dir_ / "data" / "pickup.txt");

    schedule::Reservation withNote = paidReservation(ME.studentId, "2026-12-08 12:30");
    withNote.note = "放一樓警衛室";
    std::string error;
    ASSERT_TRUE(schedule::submitAsOrder(withNote, error)) << error;
    ASSERT_TRUE(schedule::submitAsOrder(paidReservation(ME.studentId, "2026-12-08 13:00"), error)) << error;

    const auto mine = customer_orders::orders().of(ME.studentId);
    ASSERT_EQ(mine.size(), 2u);
    const auto noted = std::find_if(mine.begin(), mine.end(), [](const customer_orders::OrderRecord* order) {
        return order->orderedAt == "2026-12-08 12:30";
    });
    const auto plain = std::find_if(mine.begin(), mine.end(), [](const customer_orders::OrderRecord* order) {
        return order->orderedAt == "2026-12-08 13:00";
    });
    ASSERT_NE(noted, mine.end());
    ASSERT_NE(plain, mine.end());
    // 備註存在逐店訂單編號底下；沒寫備註的訂單沒有備註
    EXPECT_EQ(order_notes::noteOf((*noted)->stores.front().id), "放一樓警衛室");
    EXPECT_EQ(order_notes::noteOf((*plain)->stores.front().id), "");

    order_notes::setDataPath(order_notes::DEFAULT_PATH);
}

// 第 14 項：預約付款前也檢查月餐費上限；超過時 0 取消（不扣款、不預約），1 繼續付款
TEST_F(ScheduleFileTest, MonthlyBudgetIsCheckedBeforeBookingPayment) {
    customer_orders::registerCustomerOrdersFeature(dir_ / "data" / "customer_orders.txt");
    std::string error;
    ASSERT_TRUE(customer_orders::orders().setMonthlyBudget(ME.studentId, 1, error)) << error;
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    // 一路選到確認 → 不寫備註 → 小費 0 → 提醒超過上限 → 0 取消 → 返回
    const std::string cancelled = run(store, "1\n2\n1\n1\n1\n\n2\n12:30\n1\n\n0\n0\n0\n0\n");
    EXPECT_NE(cancelled.find("超過月上限"), std::string::npos);
    EXPECT_TRUE(charged_.empty());
    EXPECT_TRUE(store.of(ME.studentId).empty());
    // 這次選 1 繼續：照常付款、預約成功
    const std::string paid = run(store, "1\n2\n1\n1\n1\n\n2\n12:30\n1\n\n0\n1\n0\n0\n");
    EXPECT_NE(paid.find("超過月上限"), std::string::npos);
    EXPECT_EQ(charged_.size(), 1u);
    EXPECT_NE(paid.find("預約成功"), std::string::npos);
    // 換成空的訂單資料：這裡設的月上限不能留給之後的測試
    customer_orders::registerCustomerOrdersFeature(dir_ / "empty_orders.txt");
}

// 第 3 步（選餐點）直接按 Enter 是「選好了」：那一步不顯示「直接按 Enter 取消預約」，其他步驟照樣顯示
TEST_F(ScheduleFileTest, StepThreeHasNoEnterToCancelHint) {
    account::setCurrentUser(ME);
    schedule::ScheduleStore store;
    store.load(path_);
    const std::string out = run(store, "1\n2\n1\n1\n1\n\n2\n12:30\n\n0\n");
    const auto step3 = out.find("第 3 步");
    const auto step4 = out.find("第 4 步");
    ASSERT_NE(step3, std::string::npos);
    ASSERT_NE(step4, std::string::npos);
    EXPECT_EQ(out.substr(step3, step4 - step3).find("直接按 Enter 取消預約"), std::string::npos);
    EXPECT_NE(out.substr(0, step3).find("直接按 Enter 取消預約"), std::string::npos);
    EXPECT_NE(out.substr(step4).find("直接按 Enter 取消預約"), std::string::npos);
}
