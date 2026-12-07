#ifndef SCHEDULE_SCREEN_H
#define SCHEDULE_SCREEN_H

#include <filesystem>
#include <functional>

#include "menu/menu.h"
#include "schedule/schedule.h"
#include "ui/widgets.h"

namespace schedule {

// 取得「現在時間」的函式；正式執行用 nowTaipei，測試可以換成固定時間
using Clock = std::function<Minutes()>;

// 全域的預約資料
ScheduleStore& reservations();

// 預約訂餐畫面：沒登入時請使用者先登入；登入後可以新增、查看、取消自己的預約
void runSchedule(ui::Io& io, ScheduleStore& store, const menu::StoreCatalog& catalog, const Clock& clock);

// main 一開始呼叫一次（要在 menu::registerMenuFeature 之後）：
// 讀入預約、接上首頁「⏰ 預約訂餐」（首頁 🔔 的數字由 pickup 模組算，會用到 dueCount）
void registerScheduleFeature(const std::filesystem::path& path = DEFAULT_PATH);

}  // namespace schedule

#endif
