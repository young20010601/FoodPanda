#ifndef CART_SCREEN_H
#define CART_SCREEN_H

#include <filesystem>

namespace cart {

inline const std::filesystem::path DEFAULT_PATH{"data/cart_data.txt"};
inline const std::filesystem::path GROUP_ORDER_DEFAULT_PATH{"data/group_orders.txt"};

// 載入個人購物車與拼單資料，接上購物車、折價試算、併單及結帳摘要。
void registerCartFeatures(const std::filesystem::path& path = DEFAULT_PATH,
                          const std::filesystem::path& groupOrderPath = GROUP_ORDER_DEFAULT_PATH);

}  // namespace cart

#endif
