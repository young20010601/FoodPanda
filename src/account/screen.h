#ifndef ACCOUNT_SCREEN_H
#define ACCOUNT_SCREEN_H

#include <filesystem>

#include "account/account.h"
#include "ui/widgets.h"

namespace account {

// 把「帳號」功能（前台右上角 👤，ui::Feature::Register）接到介面上，
// 並設定前台登入：選「我是顧客」後要先登入，離開前台自動登出。
// 第一次用到時才從 path 讀帳號資料；main 一開始呼叫一次即可。
void registerAccountFeature(const std::filesystem::path& path = DEFAULT_PATH);

// 帳號畫面：沒登入時可以登入或註冊，登入後顯示個人資料（登出是離開前台時自動做）。
// 測試時可以傳自己的 store 和假輸入。
void runAccountScreen(ui::Io& io, AccountStore& store);

// 前台登入畫面：已經登入直接回傳 true；否則讓使用者登入或註冊，成功回傳 true，
// 按 0 返回或輸入結束（EOF）回傳 false。
bool runLoginGate(ui::Io& io, AccountStore& store);

}  // namespace account

#endif
