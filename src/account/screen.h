#ifndef ACCOUNT_SCREEN_H
#define ACCOUNT_SCREEN_H

#include <filesystem>

#include "account/account.h"
#include "ui/widgets.h"

namespace account {

// 把「帳號」功能（前台右上角 👤，ui::Feature::Register）接到介面上。
// 第一次開啟時才從 path 讀帳號資料；main 一開始呼叫一次即可。
void registerAccountFeature(const std::filesystem::path& path = DEFAULT_PATH);

// 帳號畫面：沒登入時可以登入或註冊，登入後顯示個人資料、可以登出。
// 測試時可以傳自己的 store 和假輸入。
void runAccountScreen(ui::Io& io, AccountStore& store);

}  // namespace account

#endif
