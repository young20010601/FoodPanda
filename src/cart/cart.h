#ifndef CART_CART_H
#define CART_CART_H

#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace cart {

constexpr int FREE_SHIPPING_THRESHOLD = 179;

struct CartLine {
    int storeId = 0;
    std::string storeName;
    int itemId = 0;
    std::string itemName;
    int unitPrice = 0;
    int quantity = 0;
};

struct DeliveryCharge {
    int storeId = 0;
    int amount = 0;
};

struct StorePercentPromotion {
    std::string name;
    int storeId = 0;
    int percentOff = 0;
};

struct ItemPercentPromotion {
    std::string name;
    int itemId = 0;
    int percentOff = 0;
};

struct OrderPercentPromotion {
    std::string name;
    int percentOff = 0;
};

struct BuyXGetYPromotion {
    std::string name;
    int itemId = 0;
    int buyQuantity = 0;
    int freeQuantity = 0;
};

struct FreeShippingPromotion {
    std::string name;
};

using Promotion =
    std::variant<StorePercentPromotion, ItemPercentPromotion, OrderPercentPromotion, BuyXGetYPromotion,
                 FreeShippingPromotion>;

struct StoreQuote {
    int storeId = 0;
    std::string storeName;
    int itemSubtotal = 0;
    int deliveryFee = 0;
    int deliveryPayable = 0;
};

struct CheckoutQuote {
    int itemSubtotal = 0;
    int deliveryFee = 0;
    int originalTotal = 0;
    std::string promotionName;
    int itemDiscount = 0;
    int deliveryDiscount = 0;
    int totalDiscount = 0;
    int amountDue = 0;
    std::vector<StoreQuote> stores;
};

enum class PricingError {
    None,
    EmptyCart,
    InvalidCartLine,
    DuplicateItem,
    InvalidDeliveryCharge,
    MissingDeliveryCharge,
    UnexpectedDeliveryCharge,
    InvalidPromotion,
    AmountOverflow,
};

struct PricingResult {
    PricingError error = PricingError::None;
    std::optional<CheckoutQuote> quote;
};

enum class CartChangeResult {
    Ok,
    InvalidItem,
    SoldOut,
    InsufficientStock,
    QuantityOverflow,
    ItemNotFound,
};

class Cart {
public:
    CartChangeResult addItem(const CartLine& line, int availableStock = -1);
    CartChangeResult setQuantity(int itemId, int quantity, int availableStock = -1);
    bool removeItem(int itemId);
    void clear();

    const std::vector<CartLine>& items() const { return items_; }
    bool empty() const { return items_.empty(); }

private:
    std::vector<CartLine> items_;
};

// 運費必須為購物車內每家店各提供一筆；只會套用一種優惠。
PricingResult findBestPrice(const std::vector<CartLine>& items,
                            const std::vector<DeliveryCharge>& deliveryCharges,
                            const std::vector<Promotion>& promotions);

}  // namespace cart

#endif
