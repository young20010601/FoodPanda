#ifndef PREP_TIME_PREP_TIME_H
#define PREP_TIME_PREP_TIME_H

#include <filesystem>
#include <optional>
#include <string>

namespace prep_time {

// 資料檔的預設位置，每行「店家編號|分鐘」
inline const std::filesystem::path DEFAULT_PATH = "data/prep_times.txt";

constexpr int DEFAULT_MINUTES = 15;  // 店家沒設定時的備餐時間
constexpr int MIN_MINUTES = 1;
constexpr int MAX_MINUTES = 120;

// 換掉資料檔位置（測試用暫存檔），一般不用呼叫
void setDataPath(const std::filesystem::path& path);
const std::filesystem::path& dataPath();

// 查店家設定的平均備餐時間（分鐘）。每次都重新讀檔，後台一改前台馬上看得到；
// 沒設定、檔案不存在或那一行壞掉時回傳 nullopt，呼叫端自己決定預設值
std::optional<int> minutesOf(int storeId);

// 設定店家的平均備餐時間，同一家店再設定會覆蓋。minutes 要在 MIN_MINUTES～MAX_MINUTES，
// 失敗時回傳 false，原因寫進 error
bool setMinutes(int storeId, int minutes, std::string& error);

}  // namespace prep_time

#endif
