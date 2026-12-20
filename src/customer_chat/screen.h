#ifndef CUSTOMER_CHAT_SCREEN_H
#define CUSTOMER_CHAT_SCREEN_H

#include <optional>
#include <string>

#include "ui/widgets.h"

namespace customer_chat {

// 後台「📩 顧客訊息」畫面：第 1 號群發，後面每號一筆訂單的聊天室（有未讀的在前）。
// 每次重畫都重新讀訂單和訊息檔，直接按 Enter 就看得到顧客剛傳的訊息；storeId 是空的時只顯示提示
void runCustomerChatScreen(ui::Io& io, std::optional<int> storeId);

// 前台「📩 店家訊息」畫面：列出 studentId 這位顧客進行中的訂單和有訊息的已完成訂單（有未讀的在前），
// 點進去是那筆訂單的聊天室（自己的訊息靠右、店家的靠左，待接單、外送中可以傳）。
// 每次重畫都重新讀訂單和訊息檔，直接按 Enter 就看得到店家剛傳的訊息；studentId 是空的時只顯示請先登入
void runStoreMessagesScreen(ui::Io& io, const std::string& studentId);

// main 一開始呼叫一次（要在 customer_orders、pickup 之後）：建立資料檔（不存在時）、
// 接上後台「📩 顧客訊息」（卡片顯示真的未讀數），以及前台「📩 店家訊息」（首頁按鈕顯示顧客的未讀數）
void registerCustomerChatFeature();

}  // namespace customer_chat

#endif
