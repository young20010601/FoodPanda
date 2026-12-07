#ifndef CART_SCREEN_H
#define CART_SCREEN_H

#include <filesystem>

namespace cart {

inline const std::filesystem::path DEFAULT_PATH{"data/cart_data.txt"};

// 接上前台購物車、折價試算、棄單優惠及結帳摘要。
void registerCartFeatures(const std::filesystem::path& path = DEFAULT_PATH);

}  // namespace cart

#endif
