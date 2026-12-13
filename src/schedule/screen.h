#ifndef SCHEDULE_SCREEN_H
#define SCHEDULE_SCREEN_H

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include "customer_orders/customer_orders.h"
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

// ── 時間到了自動送出訂單 ──

// 把一筆已付款的預約轉成一般訂單（跟購物車結帳存的格式一樣：信用卡付款、逐店明細、運費、折扣），
// 訂單時間是預約時間。沒付款的舊預約轉不出來，回傳 nullopt
std::optional<customer_orders::OrderRecord> toOrder(const Reservation& reservation);

// 送出一筆預約：成功回傳 true；失敗回傳 false 並把原因寫進 error（這筆預約會留著，下次再試）
using Submitter = std::function<bool(const Reservation& reservation, std::string& error)>;

// 正式的送出：存進 customer_orders（訂單與記帳、確認收餐、評論、客訴都看得到）、系所排行榜 +1、
// 🔔 通知顧客「預約的訂單已送出」
bool submitAsOrder(const Reservation& reservation, std::string& error);

// 把 store 裡所有人已經到時間、已付款的預約用 submit 送出，送出成功的從預約移除。回傳送出幾筆
int submitDue(ScheduleStore& store, Minutes now, const Submitter& submit);

// submitDue(reservations(), nowTaipei(), submitAsOrder)。程式啟動、畫前台首頁、打開預約畫面時呼叫，
// 所以只要程式開著，時間到了就會送出；程式關著時，下次打開就補送
int submitDueReservations();

// main 一開始呼叫一次（要在 menu::registerMenuFeature 之後）：
// 讀入預約、接上首頁「⏰ 預約訂餐」（首頁 🔔 的數字由 pickup 模組算，會用到 dueCount）
void registerScheduleFeature(const std::filesystem::path& path = DEFAULT_PATH);

}  // namespace schedule

#endif
