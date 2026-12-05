#ifndef COMMON_INPUT_H
#define COMMON_INPUT_H

#include <iosfwd>
#include <optional>
#include <string>

namespace common {

// 用 std::getline 從 in 讀一整行，去掉結尾的 \r（Windows 換行留下的）。
// 輸入結束（EOF）時回傳 std::nullopt。
std::optional<std::string> readLine(std::istream& in);

// 把一行文字轉成整數，前後空白會忽略。
// 空字串、夾雜其他字元、超出 int 範圍時回傳 std::nullopt。
std::optional<int> parseInt(const std::string& text);

// 顯示提示文字並讀一整行，直到使用者輸入 min 到 max 之間的整數為止。
// 輸入結束（例如按 Ctrl+D 或輸入重導向讀完）時回傳 std::nullopt，呼叫端應該結束程式。
std::optional<int> readInt(const std::string& prompt, int min, int max);

}  // namespace common

#endif
