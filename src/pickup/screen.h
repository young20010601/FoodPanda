#ifndef PICKUP_SCREEN_H
#define PICKUP_SCREEN_H

#include <filesystem>

#include "menu/menu.h"
#include "pickup/pickup.h"
#include "schedule/schedule.h"
#include "schedule/screen.h"
#include "ui/widgets.h"

namespace pickup {

// 某位使用者首頁 🔔 要顯示的數字：還沒看過的取餐通知 + 已經到時間的預約
int bellCount(const std::string& studentId, const NoticeStore& store, const schedule::ScheduleStore& reservations,
              schedule::Minutes now);

// 取餐提醒畫面：列出到時間的預約和最近的取餐通知，看完把通知標成看過，按 Enter 返回。
// 測試時可以傳自己的資料、假輸入和固定的時鐘。
void runPickup(ui::Io& io, NoticeStore& store, const schedule::ScheduleStore& reservations,
               const menu::StoreCatalog& catalog, const schedule::Clock& clock);

// 讀入通知資料，把取餐提醒接到首頁 🔔（ui::Feature::PickupReminder），並讓 🔔 顯示 bellCount。
// 要在 schedule 之後呼叫；main 一開始呼叫一次即可。
void registerPickupFeature(const std::filesystem::path& path = DEFAULT_PATH);

}  // namespace pickup

#endif
