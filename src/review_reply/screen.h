#ifndef REVIEW_REPLY_SCREEN_H
#define REVIEW_REPLY_SCREEN_H

#include <cstddef>
#include <optional>

#include "review/review.h"
#include "ui/widgets.h"

namespace review_reply {

constexpr std::size_t PAGE_SIZE = 10;  // 一頁最多列幾則評論

// 某家店還沒回覆的評論數
int pendingCount(const review::ReviewStore& store, int storeId);

// 後台「回覆評論」畫面：列出 storeId 這家店的評論（最新在前、一頁 PAGE_SIZE 則），按號碼回覆或修改回覆。
// storeId 是空的（沒登入店家）時只顯示提示
void runReviewReply(ui::Io& io, review::ReviewStore& store, std::optional<int> storeId);

// main 一開始呼叫一次（要在 review::registerReviewFeature 之後，評論才已經讀檔）：
// 接上後台「回覆評論」，並讓儀表板「⭐ 店家評分」卡片顯示登入店家的真實評分與待回覆數
void registerReviewReplyFeature();

}  // namespace review_reply

#endif
