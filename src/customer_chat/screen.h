#ifndef CUSTOMER_CHAT_SCREEN_H
#define CUSTOMER_CHAT_SCREEN_H

#include <optional>

#include "ui/widgets.h"

namespace customer_chat {

// 後台「📩 顧客訊息」畫面：第 1 號群發，後面每號一筆訂單的聊天室（有未讀的在前）。
// 每次重畫都重新讀訂單和訊息檔，直接按 Enter 就看得到顧客剛傳的訊息；storeId 是空的時只顯示提示
void runCustomerChatScreen(ui::Io& io, std::optional<int> storeId);

// main 一開始呼叫一次（要在 customer_orders、pickup 之後）：建立資料檔（不存在時）、
// 接上後台「📩 顧客訊息」，並讓那張卡片顯示真的未讀數
void registerCustomerChatFeature();

}  // namespace customer_chat

#endif
