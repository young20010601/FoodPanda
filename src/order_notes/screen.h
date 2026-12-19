#ifndef ORDER_NOTES_SCREEN_H
#define ORDER_NOTES_SCREEN_H

#include <optional>

#include "ui/widgets.h"

namespace order_notes {

// 後台「📝 訂單備註」畫面：列出 storeId 這家店還沒完成、有備註的訂單（新的在前）。
// 每次重畫都重新讀訂單和備註檔，直接按 Enter 就看得到顧客剛寫的備註；storeId 是空的時只顯示提示
void runOrderNotesScreen(ui::Io& io, std::optional<int> storeId);

// main 一開始呼叫一次：建立資料檔（不存在時），並接上後台「📝 訂單備註」
void registerOrderNotesFeature();

}  // namespace order_notes

#endif
