#ifndef CART_SCREEN_H
#define CART_SCREEN_H

#include <filesystem>
#include <string>
#include <vector>

#include "cart/cart.h"

namespace cart {

inline const std::filesystem::path DEFAULT_PATH{"data/cart_data.txt"};
inline const std::filesystem::path GROUP_ORDER_DEFAULT_PATH{"data/group_orders.txt"};
inline const std::filesystem::path ABANDONED_MEAL_DEFAULT_PATH{"data/abandoned_meals.txt"};

struct CartImportResult {
    std::vector<CartLine> added;
    std::vector<CartLine> skipped;
    std::string error;

    bool succeeded() const { return error.empty(); }
};

// 載入購物車、拼單與棄單餐點資料，並接上相關前台功能。
void registerCartFeatures(const std::filesystem::path& path = DEFAULT_PATH,
                          const std::filesystem::path& groupOrderPath = GROUP_ORDER_DEFAULT_PATH,
                          const std::filesystem::path& abandonedMealPath = ABANDONED_MEAL_DEFAULT_PATH);

// 將舊訂單品項以目前菜單價格加入登入者購物車；缺貨或庫存不足的品項會整項略過。
CartImportResult addCurrentMenuItems(const std::vector<CartLine>& items);

}  // namespace cart

#endif
