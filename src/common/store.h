#ifndef COMMON_STORE_H
#define COMMON_STORE_H

#include <string>
#include <vector>

namespace common {

// 店家菜單上的一道餐點。購物車、訂單用 id 指到餐點。
struct MenuItem {
    int id = 0;        // 所有店家的餐點都不重複，預設資料是「店家編號 × 100 + 序號」
    std::string name;
    int price = 0;     // 新台幣元
    int stock = -1;    // -1 表示不限量，0 表示售完（之後後台菜單庫存使用）
};

// 一家餐廳
struct Store {
    int id = 0;            // 每家店不重複
    std::string name;
    std::string category;  // 店家種類，跟首頁分類一樣：便當、麵食、速食、飲料、輕食、甜點、早餐、火鍋
    std::string area;      // 所在商圈，例如 "公館"、"溫州街"、"118巷"
    std::vector<MenuItem> items;
};

}  // namespace common

#endif
