#ifndef SCHEDULE_SCREEN_H
#define SCHEDULE_SCREEN_H

#include <filesystem>
#include <functional>
#include <string>

#include "menu/menu.h"
#include "schedule/schedule.h"
#include "ui/widgets.h"

namespace schedule {

// 取得「現在時間」的函式；正式執行用 nowTaipei，測試可以換成固定時間
using Clock = std::function<Minutes()>;

// 全域的預約資料
ScheduleStore& reservations();

// 完成預約前的付款：成功回傳 true；失敗或取消回傳 false，並把原因寫進 notice。
// 正式執行用 payByCard，測試可以換成不用真的選卡的假函式
using Payer = std::function<bool(ui::Io& io, const std::string& studentId, int amount, std::string& notice)>;

// 用信用卡付款：用 payment 模組選這位顧客綁定的卡（payment::chooseCard），再完成離線模擬付款
// （payment::completePayment）。沒有綁卡、選卡時取消或付款失敗都回傳 false
bool payByCard(ui::Io& io, const std::string& studentId, int amount, std::string& notice);

// 預約訂餐畫面：沒登入時請使用者先登入；登入後可以新增（確認後要先用 payer 付款才算預約成功）、
// 查看、取消自己的預約
void runSchedule(ui::Io& io, ScheduleStore& store, const menu::StoreCatalog& catalog, const Clock& clock,
                 const Payer& payer = payByCard);

// main 一開始呼叫一次（要在 menu::registerMenuFeature 之後）：
// 讀入預約、接上首頁「⏰ 預約訂餐」（首頁 🔔 的數字由 pickup 模組算，會用到 dueCount）
void registerScheduleFeature(const std::filesystem::path& path = DEFAULT_PATH);

}  // namespace schedule

#endif
