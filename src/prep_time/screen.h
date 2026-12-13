#ifndef PREP_TIME_SCREEN_H
#define PREP_TIME_SCREEN_H

#include <functional>
#include <optional>
#include <vector>

#include "customer_orders/customer_orders.h"
#include "ui/widgets.h"

namespace prep_time {

// 後台「⏰ 備餐時間」畫面：顯示 storeId 這家店目前的平均備餐時間，按 1 修改。
// storeId 是空的（沒登入店家）時只顯示提示
void runPrepTimeScreen(ui::Io& io, std::optional<int> storeId);

// 算顧客進行中外送的預計送達時刻：取編號最大、還有店家訂單沒確認收餐的那一筆，
// 送達 = 下單時間 + 各家沒收餐的店「備餐＋外送」分鐘的最大值（等最慢的一家送到）。
// minutesForStore(店家編號) 回傳那家店的備餐＋外送分鐘。沒有進行中的訂單回傳 nullopt
std::optional<ui::DeliveryStatus> arrivalOf(const std::vector<const customer_orders::OrderRecord*>& orders,
                                            const std::function<int(int)>& minutesForStore);

// main 一開始呼叫一次（要在 menu、customer_orders 之後）：接上後台「⏰ 備餐時間」，
// 並註冊前台 🛵 外送倒數的資料來源
void registerPrepTimeFeature();

}  // namespace prep_time

#endif
