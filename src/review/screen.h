#ifndef REVIEW_SCREEN_H
#define REVIEW_SCREEN_H

#include <filesystem>

#include "customer_orders/customer_orders.h"
#include "menu/menu.h"
#include "review/review.h"
#include "schedule/screen.h"
#include "ui/widgets.h"

namespace review {

// 前台「💬 評論」：寫評論（只能評已確認收餐的訂單）、看店家評論（可排序）、看自己寫過的評論
void runReviews(ui::Io& io, ReviewStore& store, const customer_orders::OrderStore& orders,
                const menu::StoreCatalog& catalog, const schedule::Clock& clock);

// main 一開始呼叫一次（要在 menu 之後）：讀入評論、接上前台「💬 評論」。
// 後台「回覆評論」由負責後台的組員用 reviews() 的 ofStore、summary、reply 接
void registerReviewFeature(const std::filesystem::path& path = DEFAULT_PATH);

}  // namespace review

#endif
