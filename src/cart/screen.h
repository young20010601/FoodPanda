#ifndef CART_SCREEN_H
#define CART_SCREEN_H

#include <filesystem>
#include <string>
#include <vector>

#include "cart/cart.h"
#include "ui/widgets.h"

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

// 結帳時每家店的運費、目前可用的優惠、計價失敗的說明，跟購物車結帳用的是同一套規則。
// 給其他也要收錢的功能（例如 schedule 預約付款）用 findBestPrice 算出跟結帳一致的金額。
std::vector<DeliveryCharge> checkoutDeliveryCharges(const std::vector<CartLine>& items);
std::vector<Promotion> checkoutPromotions(const std::vector<CartLine>& items);
std::string checkoutPricingError(PricingError error);
// 付款前檢查月餐費上限：有設上限、而且這筆 amount 付下去本月餐費會超過上限時，先提醒並問要不要繼續
// （1 繼續、0 取消；輸入結束當成取消）。沒設上限、沒超過，或算不出本月餐費時直接回傳 true。
// 個人結帳和預約付款共用；問的時候沒有拿著任何鎖
bool confirmMonthlyBudget(ui::Io& io, const std::string& studentId, int amount);

}  // namespace cart

#endif
