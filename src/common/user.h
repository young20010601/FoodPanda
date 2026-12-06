#ifndef COMMON_USER_H
#define COMMON_USER_H

#include <string>

namespace common {

// 一位顧客（台大學生）。購物車、訂單、系所排行榜等模組都用這個結構認人。
// 密碼雜湊只存在帳號模組裡，不放在這裡，其他模組拿不到。
struct User {
    std::string studentId;   // 學號，一律大寫，例如 "B12902001"；每個人不重複
    std::string nickname;    // 暱稱，畫面上顯示用
    std::string department;  // 系所，例如 "資工系"，名稱來自 account::departments()
};

}  // namespace common

#endif
