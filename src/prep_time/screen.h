#ifndef PREP_TIME_SCREEN_H
#define PREP_TIME_SCREEN_H

#include <optional>
#include <vector>

#include "customer_orders/customer_orders.h"
#include "ui/widgets.h"

namespace prep_time {

// 後台「⏰ 備餐時間」畫面：顯示 storeId 這家店目前的平均備餐時間，按 1 修改。
// storeId 是空的（沒登入店家）時只顯示提示
void runPrepTimeScreen(ui::Io& io, std::optional<int> storeId);

// 算最新一筆外送中訂單的預計送達時刻；沒有可用 ETA 時回傳 nullopt。
std::optional<ui::DeliveryStatus> arrivalOf(const std::vector<const customer_orders::OrderRecord*>& orders,
                                            const customer_orders::DeliveryTimeEstimator& estimateMinutes);

// main 一開始呼叫一次（要在 menu、customer_orders 之後）：接上後台「⏰ 備餐時間」，
// 並註冊前台 🛵 外送倒數的資料來源
void registerPrepTimeFeature();

}  // namespace prep_time

#endif
