#include "cart/cart.h"

#include <limits>
#include <map>
#include <set>
#include <type_traits>
#include <utility>

namespace cart {

namespace {

bool validLine(const CartLine& line) {
    return line.storeId > 0 && !line.storeName.empty() && line.itemId > 0 && !line.itemName.empty() &&
           line.unitPrice > 0 && line.quantity > 0;
}

bool checkedAdd(int left, int right, int& result) {
    if (left < 0 || right < 0 || left > std::numeric_limits<int>::max() - right) {
        return false;
    }
    result = left + right;
    return true;
}

bool checkedMultiply(int left, int right, int& result) {
    if (left < 0 || right < 0 ||
        (left != 0 && right > std::numeric_limits<int>::max() / left)) {
        return false;
    }
    result = left * right;
    return true;
}

int roundedPercent(int amount, int percent) {
    const int whole = (amount / 100) * percent;
    const int remainder = ((amount % 100) * percent + 50) / 100;
    return whole + remainder;
}

bool validPromotion(const Promotion& promotion) {
    return std::visit(
        [](const auto& rule) {
            using Rule = std::decay_t<decltype(rule)>;
            if (rule.name.empty()) {
                return false;
            }
            if constexpr (std::is_same_v<Rule, StorePercentPromotion>) {
                return rule.storeId > 0 && rule.percentOff > 0 && rule.percentOff <= 100;
            } else if constexpr (std::is_same_v<Rule, ItemPercentPromotion>) {
                return rule.itemId > 0 && rule.percentOff > 0 && rule.percentOff <= 100;
            } else if constexpr (std::is_same_v<Rule, OrderPercentPromotion>) {
                return rule.percentOff > 0 && rule.percentOff <= 100;
            } else if constexpr (std::is_same_v<Rule, BuyXGetYPromotion>) {
                return rule.itemId > 0 && rule.buyQuantity > 0 && rule.freeQuantity > 0 &&
                       rule.buyQuantity <= std::numeric_limits<int>::max() - rule.freeQuantity;
            } else {
                return true;
            }
        },
        promotion);
}

struct Totals {
    std::map<int, int> storeItems;
    std::map<int, int> storeFees;
    std::map<int, std::string> storeNames;
    std::map<int, int> itemTotals;
    std::map<int, int> itemPrices;
    int itemSubtotal = 0;
    int deliveryFee = 0;
};

PricingError buildTotals(const std::vector<CartLine>& items,
                         const std::vector<DeliveryCharge>& deliveryCharges, Totals& totals) {
    if (items.empty()) {
        return PricingError::EmptyCart;
    }

    std::set<int> seenItems;
    for (const CartLine& line : items) {
        if (!validLine(line)) {
            return PricingError::InvalidCartLine;
        }
        const auto storeName = totals.storeNames.find(line.storeId);
        if (storeName != totals.storeNames.end() && storeName->second != line.storeName) {
            return PricingError::InvalidCartLine;
        }
        if (!seenItems.insert(line.itemId).second) {
            return PricingError::DuplicateItem;
        }

        int lineTotal = 0;
        if (!checkedMultiply(line.unitPrice, line.quantity, lineTotal) ||
            !checkedAdd(totals.itemSubtotal, lineTotal, totals.itemSubtotal) ||
            !checkedAdd(totals.storeItems[line.storeId], lineTotal, totals.storeItems[line.storeId]) ||
            !checkedAdd(totals.itemTotals[line.itemId], lineTotal, totals.itemTotals[line.itemId])) {
            return PricingError::AmountOverflow;
        }
        totals.storeNames[line.storeId] = line.storeName;
        totals.itemPrices[line.itemId] = line.unitPrice;
    }

    std::set<int> seenStores;
    for (const DeliveryCharge& charge : deliveryCharges) {
        if (charge.storeId <= 0 || charge.amount < 0 || !seenStores.insert(charge.storeId).second) {
            return PricingError::InvalidDeliveryCharge;
        }
        if (!totals.storeItems.contains(charge.storeId)) {
            return PricingError::UnexpectedDeliveryCharge;
        }
        totals.storeFees[charge.storeId] = charge.amount;
        if (!checkedAdd(totals.deliveryFee, charge.amount, totals.deliveryFee)) {
            return PricingError::AmountOverflow;
        }
    }

    if (totals.storeFees.size() != totals.storeItems.size()) {
        return PricingError::MissingDeliveryCharge;
    }
    return PricingError::None;
}

PricingError calculatePromotion(const Promotion& promotion, const Totals& totals, int& itemDiscount,
                                int& deliveryDiscount) {
    itemDiscount = 0;
    deliveryDiscount = 0;

    return std::visit(
        [&totals, &itemDiscount, &deliveryDiscount](const auto& rule) {
            using Rule = std::decay_t<decltype(rule)>;
            if constexpr (std::is_same_v<Rule, StorePercentPromotion>) {
                const auto it = totals.storeItems.find(rule.storeId);
                if (it != totals.storeItems.end()) {
                    itemDiscount = roundedPercent(it->second, rule.percentOff);
                }
            } else if constexpr (std::is_same_v<Rule, ItemPercentPromotion>) {
                const auto it = totals.itemTotals.find(rule.itemId);
                if (it != totals.itemTotals.end()) {
                    itemDiscount = roundedPercent(it->second, rule.percentOff);
                }
            } else if constexpr (std::is_same_v<Rule, OrderPercentPromotion>) {
                itemDiscount = roundedPercent(totals.itemSubtotal, rule.percentOff);
            } else if constexpr (std::is_same_v<Rule, BuyXGetYPromotion>) {
                const auto it = totals.itemTotals.find(rule.itemId);
                if (it != totals.itemTotals.end()) {
                    const int quantity = it->second / totals.itemPrices.at(rule.itemId);
                    const int groupSize = rule.buyQuantity + rule.freeQuantity;
                    const int freeCount = (quantity / groupSize) * rule.freeQuantity;
                    if (!checkedMultiply(freeCount, totals.itemPrices.at(rule.itemId), itemDiscount)) {
                        return PricingError::AmountOverflow;
                    }
                }
            } else {
                for (const auto& [storeId, subtotal] : totals.storeItems) {
                    if (subtotal >= FREE_SHIPPING_THRESHOLD &&
                        !checkedAdd(deliveryDiscount, totals.storeFees.at(storeId), deliveryDiscount)) {
                        return PricingError::AmountOverflow;
                    }
                }
            }
            return PricingError::None;
        },
        promotion);
}

CheckoutQuote makeQuote(const Totals& totals, const std::string& promotionName, int itemDiscount,
                        int deliveryDiscount) {
    CheckoutQuote quote;
    quote.itemSubtotal = totals.itemSubtotal;
    quote.deliveryFee = totals.deliveryFee;
    quote.originalTotal = totals.itemSubtotal + totals.deliveryFee;
    quote.promotionName = promotionName;
    quote.itemDiscount = itemDiscount;
    quote.deliveryDiscount = deliveryDiscount;
    quote.totalDiscount = itemDiscount + deliveryDiscount;
    quote.amountDue = quote.originalTotal - quote.totalDiscount;

    for (const auto& [storeId, subtotal] : totals.storeItems) {
        const int fee = totals.storeFees.at(storeId);
        const bool freeShipping = subtotal >= FREE_SHIPPING_THRESHOLD &&
                                  promotionName.size() > 0 && deliveryDiscount > 0;
        quote.stores.push_back(
            {storeId, totals.storeNames.at(storeId), subtotal, fee, freeShipping ? 0 : fee});
    }
    return quote;
}

}  // namespace

CartChangeResult Cart::addItem(const CartLine& line, int availableStock) {
    if (!validLine(line) || availableStock < -1) {
        return CartChangeResult::InvalidItem;
    }
    if (availableStock == 0) {
        return CartChangeResult::SoldOut;
    }

    for (CartLine& current : items_) {
        if (current.itemId != line.itemId) {
            continue;
        }
        if (current.storeId != line.storeId) {
            return CartChangeResult::InvalidItem;
        }
        if (line.quantity > std::numeric_limits<int>::max() - current.quantity) {
            return CartChangeResult::QuantityOverflow;
        }
        const int newQuantity = current.quantity + line.quantity;
        if (availableStock > 0 && newQuantity > availableStock) {
            return CartChangeResult::InsufficientStock;
        }
        current.storeName = line.storeName;
        current.itemName = line.itemName;
        current.unitPrice = line.unitPrice;
        current.quantity = newQuantity;
        return CartChangeResult::Ok;
    }

    if (availableStock > 0 && line.quantity > availableStock) {
        return CartChangeResult::InsufficientStock;
    }
    items_.push_back(line);
    return CartChangeResult::Ok;
}

CartChangeResult Cart::setQuantity(int itemId, int quantity, int availableStock) {
    if (itemId <= 0 || quantity <= 0 || availableStock < -1) {
        return CartChangeResult::InvalidItem;
    }
    if (availableStock == 0) {
        return CartChangeResult::SoldOut;
    }
    for (CartLine& line : items_) {
        if (line.itemId != itemId) {
            continue;
        }
        if (availableStock > 0 && quantity > availableStock) {
            return CartChangeResult::InsufficientStock;
        }
        line.quantity = quantity;
        return CartChangeResult::Ok;
    }
    return CartChangeResult::ItemNotFound;
}

bool Cart::removeItem(int itemId) {
    for (auto it = items_.begin(); it != items_.end(); ++it) {
        if (it->itemId == itemId) {
            items_.erase(it);
            return true;
        }
    }
    return false;
}

void Cart::clear() { items_.clear(); }

PricingResult findBestPrice(const std::vector<CartLine>& items,
                            const std::vector<DeliveryCharge>& deliveryCharges,
                            const std::vector<Promotion>& promotions) {
    Totals totals;
    const PricingError totalsError = buildTotals(items, deliveryCharges, totals);
    if (totalsError != PricingError::None) {
        return {totalsError, std::nullopt};
    }
    if (totals.itemSubtotal > std::numeric_limits<int>::max() - totals.deliveryFee) {
        return {PricingError::AmountOverflow, std::nullopt};
    }

    CheckoutQuote best = makeQuote(totals, "", 0, 0);
    for (const Promotion& promotion : promotions) {
        if (!validPromotion(promotion)) {
            return {PricingError::InvalidPromotion, std::nullopt};
        }

        int itemDiscount = 0;
        int deliveryDiscount = 0;
        const PricingError promotionError =
            calculatePromotion(promotion, totals, itemDiscount, deliveryDiscount);
        if (promotionError != PricingError::None) {
            return {promotionError, std::nullopt};
        }

        const std::string name = std::visit([](const auto& rule) { return rule.name; }, promotion);
        CheckoutQuote candidate = makeQuote(totals, name, itemDiscount, deliveryDiscount);
        if (candidate.totalDiscount > best.totalDiscount ||
            (candidate.totalDiscount == best.totalDiscount && candidate.totalDiscount > 0 &&
             (best.promotionName.empty() || candidate.promotionName < best.promotionName))) {
            best = std::move(candidate);
        }
    }

    return {PricingError::None, std::move(best)};
}

}  // namespace cart
