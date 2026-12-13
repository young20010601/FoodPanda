#ifndef COMPLAINT_REVIEW_SCREEN_H
#define COMPLAINT_REVIEW_SCREEN_H

#include <cstddef>
#include <optional>

#include "complaint/complaint.h"
#include "ui/widgets.h"

namespace complaint_review {

constexpr std::size_t PAGE_SIZE = 10;  // 一頁最多列幾筆客訴

// 後台「💵 客訴退款」畫面：列出 storeId 這家店收到的客訴（最新在前、一頁 PAGE_SIZE 筆），
// 按號碼看內容，待處理的可以同意（退款）或駁回並回覆。storeId 是空的（沒登入店家）時只顯示提示
void runComplaintReview(ui::Io& io, complaint::ComplaintStore& store, std::optional<int> storeId);

// main 一開始呼叫一次（要在 complaint::registerComplaintFeature 之後，客訴才已經讀檔）：
// 接上後台「💵 客訴退款」，並讓儀表板卡片顯示登入店家的真實待審核件數
void registerComplaintReviewFeature();

}  // namespace complaint_review

#endif
