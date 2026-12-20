#ifndef ORDER_NOTES_SCREEN_H
#define ORDER_NOTES_SCREEN_H

#include <cstddef>
#include <optional>
#include <string>

#include "ui/widgets.h"

namespace order_notes {

// 後台「📝 訂單備註」畫面：列出 storeId 這家店還沒完成、有備註的訂單（新的在前）。
// 每次重畫都重新讀訂單和備註檔，直接按 Enter 就看得到顧客剛寫的備註；storeId 是空的時只顯示提示
void runOrderNotesScreen(ui::Io& io, std::optional<int> storeId);

// main 一開始呼叫一次：建立資料檔（不存在時），並接上後台「📝 訂單備註」
void registerOrderNotesFeature();

// 前台下單時讓顧客輸入一句備註：用 ui::readLine 讀一行再 validate，不合規定（太長、含「|」等）
// 就印出紅字原因請顧客重打。回傳整理好的備註，直接按 Enter 回傳空字串（不寫備註）；輸入結束（EOF）回傳 nullopt
std::optional<std::string> askNote(ui::Io& io, const std::string& prompt);

// 把備註切成每行不超過 width 個顯示寬度（中文字寬 2），放進框裡時長備註不會撐破框線
ui::Block wrapNote(const std::string& text, std::size_t width);

}  // namespace order_notes

#endif
