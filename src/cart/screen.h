#ifndef CART_SCREEN_H
#define CART_SCREEN_H

#include <filesystem>

namespace cart {

inline const std::filesystem::path DEFAULT_PATH{"data/cart_data.txt"};
inline const std::filesystem::path GROUP_ORDER_DEFAULT_PATH{"data/group_orders.txt"};
inline const std::filesystem::path ABANDONED_MEAL_DEFAULT_PATH{"data/abandoned_meals.txt"};

// 載入購物車、拼單與棄單餐點資料，並接上相關前台功能。
void registerCartFeatures(const std::filesystem::path& path = DEFAULT_PATH,
                          const std::filesystem::path& groupOrderPath = GROUP_ORDER_DEFAULT_PATH,
                          const std::filesystem::path& abandonedMealPath = ABANDONED_MEAL_DEFAULT_PATH);

}  // namespace cart

#endif
