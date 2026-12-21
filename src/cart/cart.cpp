#include "cart/cart.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <type_traits>
#include <utility>

#include "account/account.h"
#include "common/input.h"
#include "common/safe_file.h"
#include "schedule/schedule.h"

namespace cart {

namespace {

constexpr char GROUP_SEPARATOR = '|';
constexpr const char* GROUP_FILE_HEADER = "GROUP_ORDERS|1";
// 版本 2 的刊登列多了「刊登時間」，版本 3 再多最後一欄「來源店家訂單編號」；版本 1、2 的檔案照樣讀得懂
constexpr const char* ABANDONED_MEAL_FILE_HEADER = "ABANDONED_MEALS|3";

bool validLine(const CartLine& line) {
    return line.storeId > 0 && !line.storeName.empty() && line.itemId > 0 && !line.itemName.empty() &&
           line.unitPrice > 0 && line.quantity > 0 && line.abandonedMealId >= 0 &&
           (line.abandonedMealId == 0 || line.quantity == 1);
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

std::vector<std::string> splitFields(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream stream(line);
    while (std::getline(stream, field, GROUP_SEPARATOR)) {
        fields.push_back(field);
    }
    if (!line.empty() && line.back() == GROUP_SEPARATOR) {
        fields.emplace_back();
    }
    return fields;
}

bool validAbandonedMealText(const std::string& text) {
    return !text.empty() && text.find_first_of("|\r\n") == std::string::npos;
}

bool validGroupCode(const std::string& code) {
    if (code.size() != 6) {
        return false;
    }
    return std::all_of(code.begin(), code.end(), [](unsigned char ch) {
        return ch >= '0' && ch <= '9';
    });
}

std::string formatGroupCode(int value) {
    std::ostringstream stream;
    stream << std::setw(6) << std::setfill('0') << value;
    return stream.str();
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
            } else if constexpr (std::is_same_v<Rule, StoreSetPercentPromotion>) {
                if (rule.storeIds.empty() || rule.percentOff <= 0 || rule.percentOff > 100) {
                    return false;
                }
                std::set<int> storeIds;
                return std::all_of(rule.storeIds.begin(), rule.storeIds.end(),
                                   [&storeIds](int storeId) {
                                       return storeId > 0 && storeIds.insert(storeId).second;
                                   });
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
    std::map<int, int> discountableStoreItems;
    std::map<int, int> storeFees;
    std::map<int, std::string> storeNames;
    std::map<int, int> itemTotals;
    std::map<int, int> itemPrices;
    std::map<int, int> itemQuantities;
    int itemSubtotal = 0;
    int discountableSubtotal = 0;
    int deliveryFee = 0;
};

PricingError buildTotals(const std::vector<CartLine>& items,
                         const std::vector<DeliveryCharge>& deliveryCharges, Totals& totals) {
    if (items.empty()) {
        return PricingError::EmptyCart;
    }

    std::set<std::pair<int, int>> seenItems;
    for (const CartLine& line : items) {
        if (!validLine(line)) {
            return PricingError::InvalidCartLine;
        }
        const auto storeName = totals.storeNames.find(line.storeId);
        if (storeName != totals.storeNames.end() && storeName->second != line.storeName) {
            return PricingError::InvalidCartLine;
        }
        if (!seenItems.emplace(line.itemId, line.abandonedMealId).second) {
            return PricingError::DuplicateItem;
        }

        int lineTotal = 0;
        if (!checkedMultiply(line.unitPrice, line.quantity, lineTotal) ||
            !checkedAdd(totals.itemSubtotal, lineTotal, totals.itemSubtotal) ||
            !checkedAdd(totals.storeItems[line.storeId], lineTotal, totals.storeItems[line.storeId]) ||
            (line.abandonedMealId == 0 &&
             (!checkedAdd(totals.discountableSubtotal, lineTotal, totals.discountableSubtotal) ||
              !checkedAdd(totals.discountableStoreItems[line.storeId], lineTotal,
                          totals.discountableStoreItems[line.storeId]) ||
              !checkedAdd(totals.itemTotals[line.itemId], lineTotal, totals.itemTotals[line.itemId]) ||
              !checkedAdd(totals.itemQuantities[line.itemId], line.quantity,
                          totals.itemQuantities[line.itemId])))) {
            return PricingError::AmountOverflow;
        }
        totals.storeNames[line.storeId] = line.storeName;
        if (line.abandonedMealId == 0) {
            totals.itemPrices[line.itemId] = line.unitPrice;
        }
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
                                std::vector<int>& itemDiscountStoreIds, int& deliveryDiscount) {
    itemDiscount = 0;
    itemDiscountStoreIds.clear();
    deliveryDiscount = 0;

    return std::visit(
        [&totals, &itemDiscount, &itemDiscountStoreIds, &deliveryDiscount](const auto& rule) {
            using Rule = std::decay_t<decltype(rule)>;
            if constexpr (std::is_same_v<Rule, StorePercentPromotion>) {
                const auto it = totals.discountableStoreItems.find(rule.storeId);
                if (it != totals.discountableStoreItems.end()) {
                    itemDiscount = roundedPercent(it->second, rule.percentOff);
                }
            } else if constexpr (std::is_same_v<Rule, StoreSetPercentPromotion>) {
                int subtotal = 0;
                for (int storeId : rule.storeIds) {
                    const auto it = totals.discountableStoreItems.find(storeId);
                    if (it == totals.discountableStoreItems.end()) {
                        continue;
                    }
                    if (!checkedAdd(subtotal, it->second, subtotal)) {
                        return PricingError::AmountOverflow;
                    }
                    itemDiscountStoreIds.push_back(storeId);
                }
                itemDiscount = roundedPercent(subtotal, rule.percentOff);
            } else if constexpr (std::is_same_v<Rule, ItemPercentPromotion>) {
                const auto it = totals.itemTotals.find(rule.itemId);
                if (it != totals.itemTotals.end()) {
                    itemDiscount = roundedPercent(it->second, rule.percentOff);
                }
            } else if constexpr (std::is_same_v<Rule, OrderPercentPromotion>) {
                itemDiscount = roundedPercent(totals.discountableSubtotal, rule.percentOff);
            } else if constexpr (std::is_same_v<Rule, BuyXGetYPromotion>) {
                const auto quantityIt = totals.itemQuantities.find(rule.itemId);
                if (quantityIt != totals.itemQuantities.end()) {
                    const int quantity = quantityIt->second;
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
                        const std::vector<int>& itemDiscountStoreIds, int deliveryDiscount) {
    CheckoutQuote quote;
    quote.itemSubtotal = totals.itemSubtotal;
    quote.deliveryFee = totals.deliveryFee;
    quote.originalTotal = totals.itemSubtotal + totals.deliveryFee;
    quote.promotionName = promotionName;
    quote.itemDiscount = itemDiscount;
    quote.itemDiscountStoreIds = itemDiscountStoreIds;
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
        if (current.itemId != line.itemId || current.abandonedMealId != line.abandonedMealId) {
            continue;
        }
        if (current.storeId != line.storeId) {
            return CartChangeResult::InvalidItem;
        }
        if (line.quantity > MAX_ITEM_QUANTITY - current.quantity) {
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

    if (line.quantity > MAX_ITEM_QUANTITY) {
        return CartChangeResult::QuantityOverflow;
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
        if (line.itemId != itemId || line.abandonedMealId != 0) {
            continue;
        }
        if (quantity > MAX_ITEM_QUANTITY) {
            return CartChangeResult::QuantityOverflow;
        }
        if (availableStock > 0 && quantity > availableStock) {
            return CartChangeResult::InsufficientStock;
        }
        line.quantity = quantity;
        return CartChangeResult::Ok;
    }
    return CartChangeResult::ItemNotFound;
}

bool Cart::updateMenuItem(int itemId, const std::string& itemName, int unitPrice) {
    if (itemName.empty() || unitPrice <= 0) {
        return false;
    }
    for (CartLine& line : items_) {
        if (line.itemId != itemId || line.abandonedMealId != 0) {
            continue;
        }
        if (line.itemName == itemName && line.unitPrice == unitPrice) {
            return false;
        }
        line.itemName = itemName;
        line.unitPrice = unitPrice;
        return true;
    }
    return false;
}

bool Cart::removeItem(int itemId) {
    return removeItem(itemId, 0);
}

bool Cart::removeItem(int itemId, int abandonedMealId) {
    for (auto it = items_.begin(); it != items_.end(); ++it) {
        if (it->itemId == itemId && it->abandonedMealId == abandonedMealId) {
            items_.erase(it);
            return true;
        }
    }
    return false;
}

void Cart::clear() { items_.clear(); }

bool AbandonedMealStore::load(const std::filesystem::path& path, std::string& error) {
    path_ = path;
    offers_.clear();
    nextOfferId_ = 1;
    storageReady_ = false;
    error.clear();

    std::error_code fileError;
    const bool exists = std::filesystem::exists(path_, fileError);
    if (fileError) {
        error = "無法檢查棄單餐點資料檔。";
        return false;
    }
    if (!exists) {
        if (path_.has_parent_path()) {
            std::filesystem::create_directories(path_.parent_path(), fileError);
            if (fileError) {
                error = "無法建立棄單餐點資料夾。";
                return false;
            }
        }
        storageReady_ = true;
        if (!save()) {
            storageReady_ = false;
            error = "無法建立棄單餐點資料檔。";
            return false;
        }
        return true;
    }

    // 快照要在解析之前讀：檔案剛好被另一個視窗換掉時，快照只會比解析的資料舊（下次多重新讀一次），不會比較新而漏讀
    const std::string snapshot = common::readFile(path_).value_or("");
    std::ifstream file(path_);
    if (!file) {
        error = "無法讀取棄單餐點資料檔。";
        return false;
    }

    std::string line;
    if (!std::getline(file, line)) {
        error = "棄單餐點資料檔格式無法辨識，原檔未覆寫。";
        return false;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    const std::vector<std::string> header = splitFields(line);
    if (header.size() != 3 || header[0] != "ABANDONED_MEALS" ||
        (header[1] != "1" && header[1] != "2" && header[1] != "3")) {
        error = "棄單餐點資料檔格式無法辨識，原檔未覆寫。";
        return false;
    }
    // 版本 1 每列 9 欄（沒有刊登時間）；版本 2 每列 10 欄，第 10 欄是刊登時間（舊刊登存回去時是空的）；
    // 版本 3 每列 11 欄，最後一欄是來源店家訂單編號（舊刊登是 0）
    const std::size_t offerFields = header[1] == "1" ? 9 : (header[1] == "2" ? 10 : 11);
    const auto parsedNextOfferId = common::parseInt(header[2]);
    if (!parsedNextOfferId || *parsedNextOfferId < 1) {
        error = "棄單餐點資料檔的編號無效，原檔未覆寫。";
        return false;
    }

    std::vector<AbandonedMealOffer> loadedOffers;
    std::set<int> seenIds;
    int maximumId = 0;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }

        const std::vector<std::string> fields = splitFields(line);
        if (fields.size() != offerFields || fields[0] != "M") {
            error = "棄單餐點資料列無效，原檔未覆寫。";
            return false;
        }
        const auto id = common::parseInt(fields[1]);
        const auto storeId = common::parseInt(fields[4]);
        const auto itemId = common::parseInt(fields[5]);
        const auto originalPrice = common::parseInt(fields[6]);
        if (!id || *id <= 0 || !account::isValidStudentId(fields[2]) ||
            (!fields[3].empty() && !account::isValidStudentId(fields[3])) || !storeId ||
            *storeId <= 0 || !itemId || *itemId <= 0 || !originalPrice || *originalPrice <= 0 ||
            !validAbandonedMealText(fields[7]) || !validAbandonedMealText(fields[8]) ||
            (!fields[3].empty() && fields[3] == fields[2]) || !seenIds.insert(*id).second) {
            error = "棄單餐點資料列無效，原檔未覆寫。";
            return false;
        }
        const std::string publishedAt = offerFields >= 10 ? fields[9] : "";
        if (!publishedAt.empty() && !schedule::parseTime(publishedAt)) {
            error = "棄單餐點的刊登時間無效，原檔未覆寫。";
            return false;
        }
        const auto sourceStoreOrderId = offerFields >= 11 ? common::parseInt(fields[10]) : std::optional<int>{0};
        if (!sourceStoreOrderId || *sourceStoreOrderId < 0) {
            error = "棄單餐點的來源訂單編號無效，原檔未覆寫。";
            return false;
        }
        loadedOffers.push_back({*id, fields[2], fields[3], *storeId, fields[7], *itemId, fields[8],
                                *originalPrice, publishedAt, *sourceStoreOrderId});
        maximumId = std::max(maximumId, *id);
    }
    if (file.bad()) {
        error = "讀取棄單餐點資料時發生錯誤，原檔未覆寫。";
        return false;
    }
    if (*parsedNextOfferId <= maximumId) {
        error = "棄單餐點資料的下一個編號無效，原檔未覆寫。";
        return false;
    }

    offers_ = std::move(loadedOffers);
    nextOfferId_ = *parsedNextOfferId;
    storageReady_ = true;
    snapshot_ = snapshot;
    return true;
}

bool AbandonedMealStore::reload() {
    if (!storageReady_) {
        return false;
    }
    const std::optional<std::string> current = common::readFile(path_);
    if (!current || *current == snapshot_) {
        return false;
    }
    // 讀進另一份再換掉：格式錯誤時 load 會中途停下，手上的資料不能被清空
    AbandonedMealStore fresh;
    std::string error;
    if (!fresh.load(path_, error)) {
        return false;
    }
    *this = std::move(fresh);
    return true;
}

bool AbandonedMealStore::save() const {
    if (!storageReady_) {
        return false;
    }
    std::error_code error;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), error);
        if (error) {
            return false;
        }
    }

    std::ostringstream file;
    file << ABANDONED_MEAL_FILE_HEADER << GROUP_SEPARATOR << nextOfferId_ << '\n';
    for (const AbandonedMealOffer& offer : offers_) {
        file << "M" << GROUP_SEPARATOR << offer.id << GROUP_SEPARATOR << offer.sellerStudentId
             << GROUP_SEPARATOR << offer.buyerStudentId << GROUP_SEPARATOR << offer.storeId
             << GROUP_SEPARATOR << offer.itemId << GROUP_SEPARATOR << offer.originalPrice
             << GROUP_SEPARATOR << offer.storeName << GROUP_SEPARATOR << offer.itemName << GROUP_SEPARATOR
             << offer.publishedAt << GROUP_SEPARATOR << offer.sourceStoreOrderId << '\n';
    }
    if (!common::writeFileAtomically(path_, file.str())) {
        return false;
    }
    snapshot_ = file.str();
    return true;
}

std::optional<int> AbandonedMealStore::publish(const std::string& sellerStudentId, int storeId,
                                               const std::string& storeName, int itemId,
                                               const std::string& itemName, int originalPrice,
                                               const std::string& publishedAt, int sourceStoreOrderId,
                                               int sourceQuantity) {
    if (!storageReady_ || !account::isValidStudentId(sellerStudentId) || storeId <= 0 || itemId <= 0 ||
        !validAbandonedMealText(storeName) || !validAbandonedMealText(itemName) || originalPrice <= 0 ||
        !schedule::parseTime(publishedAt) || sourceStoreOrderId <= 0 || sourceQuantity <= 0 ||
        nextOfferId_ == std::numeric_limits<int>::max()) {
        return std::nullopt;
    }
    // 每份訂過的餐點只能刊登一次：同一筆訂單的這個餐點刊登滿訂購份數就不能再刊登
    if (listedFromOrder(sourceStoreOrderId, itemId) >= sourceQuantity) {
        return std::nullopt;
    }
    // 每月次數限制放在這裡（不只在畫面檢查）：兩個視窗同時刊登時，鎖內重讀後再算一次才準
    if (publishedInMonth(sellerStudentId, publishedAt.substr(0, 7)) >= MAX_ABANDONED_MEALS_PER_MONTH) {
        return std::nullopt;
    }
    const int id = nextOfferId_++;
    offers_.push_back(
        {id, sellerStudentId, "", storeId, storeName, itemId, itemName, originalPrice, publishedAt, sourceStoreOrderId});
    return id;
}

int AbandonedMealStore::listedFromOrder(int storeOrderId, int itemId) const {
    return static_cast<int>(std::count_if(offers_.begin(), offers_.end(), [&](const AbandonedMealOffer& offer) {
        return offer.sourceStoreOrderId == storeOrderId && offer.itemId == itemId;
    }));
}

int AbandonedMealStore::publishedInMonth(const std::string& sellerStudentId, const std::string& yearMonth) const {
    // 「YYYY-MM-DD HH:MM」的前 7 個字就是「YYYY-MM」；舊刊登沒有時間，不算
    return static_cast<int>(std::count_if(offers_.begin(), offers_.end(), [&](const AbandonedMealOffer& offer) {
        return offer.sellerStudentId == sellerStudentId && offer.publishedAt.size() >= 7 &&
               offer.publishedAt.compare(0, 7, yearMonth) == 0;
    }));
}

AbandonedMealResult AbandonedMealStore::purchase(int offerId, const std::string& buyerStudentId) {
    if (!storageReady_) {
        return AbandonedMealResult::StorageUnavailable;
    }
    if (!account::isValidStudentId(buyerStudentId)) {
        return AbandonedMealResult::InvalidBuyer;
    }
    AbandonedMealOffer* offer = nullptr;
    for (AbandonedMealOffer& candidate : offers_) {
        if (candidate.id == offerId) {
            offer = &candidate;
            break;
        }
    }
    if (offer == nullptr) {
        return AbandonedMealResult::NotFound;
    }
    if (offer->sellerStudentId == buyerStudentId) {
        return AbandonedMealResult::OwnOffer;
    }
    if (!offer->available()) {
        return AbandonedMealResult::NotAvailable;
    }
    offer->buyerStudentId = buyerStudentId;
    return AbandonedMealResult::Ok;
}

AbandonedMealResult AbandonedMealStore::cancelPurchase(int offerId, const std::string& buyerStudentId) {
    if (!storageReady_) {
        return AbandonedMealResult::StorageUnavailable;
    }
    if (!account::isValidStudentId(buyerStudentId)) {
        return AbandonedMealResult::InvalidBuyer;
    }
    for (AbandonedMealOffer& offer : offers_) {
        if (offer.id != offerId) {
            continue;
        }
        if (offer.buyerStudentId != buyerStudentId) {
            return AbandonedMealResult::NotOwner;
        }
        offer.buyerStudentId.clear();
        return AbandonedMealResult::Ok;
    }
    return AbandonedMealResult::NotFound;
}

AbandonedMealResult AbandonedMealStore::remove(int offerId, const std::string& sellerStudentId) {
    if (!storageReady_) {
        return AbandonedMealResult::StorageUnavailable;
    }
    for (auto it = offers_.begin(); it != offers_.end(); ++it) {
        if (it->id != offerId) {
            continue;
        }
        if (it->sellerStudentId != sellerStudentId) {
            return AbandonedMealResult::NotOwner;
        }
        if (!it->available()) {
            return AbandonedMealResult::NotAvailable;
        }
        offers_.erase(it);
        return AbandonedMealResult::Ok;
    }
    return AbandonedMealResult::NotFound;
}

const AbandonedMealOffer* AbandonedMealStore::find(int offerId) const {
    for (const AbandonedMealOffer& offer : offers_) {
        if (offer.id == offerId) {
            return &offer;
        }
    }
    return nullptr;
}

int abandonedMealPrice(int originalPrice) {
    if (originalPrice <= 0) {
        return 0;
    }
    return originalPrice - roundedPercent(originalPrice, 20);
}

bool GroupOrderStore::load(const std::filesystem::path& path, std::string& error) {
    path_ = path;
    groups_.clear();
    nextCode_ = 1;
    storageReady_ = false;
    error.clear();

    std::error_code fileError;
    const bool exists = std::filesystem::exists(path_, fileError);
    if (fileError) {
        error = "無法檢查併單資料檔。";
        return false;
    }
    if (!exists) {
        if (path_.has_parent_path()) {
            std::filesystem::create_directories(path_.parent_path(), fileError);
            if (fileError) {
                error = "無法建立併單資料夾。";
                return false;
            }
        }
        storageReady_ = true;
        if (!save()) {
            storageReady_ = false;
            error = "無法建立併單資料檔。";
            return false;
        }
        return true;
    }

    // 快照要在解析之前讀：檔案剛好被另一個視窗換掉時，快照只會比解析的資料舊（下次多重新讀一次），不會比較新而漏讀
    const std::string snapshot = common::readFile(path_).value_or("");
    std::ifstream file(path_);
    if (!file) {
        error = "無法讀取併單資料檔。";
        return false;
    }

    std::string line;
    if (!std::getline(file, line)) {
        error = "併單資料檔格式無法辨識，原檔未覆寫。";
        return false;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    const std::vector<std::string> header = splitFields(line);
    if (header.size() != 3 || header[0] != "GROUP_ORDERS" || header[1] != "1") {
        error = "併單資料檔格式無法辨識，原檔未覆寫。";
        return false;
    }
    const auto parsedNextCode = common::parseInt(header[2]);
    if (!parsedNextCode || *parsedNextCode < 1 || *parsedNextCode > 1000000) {
        error = "併單資料檔的代碼序號無效，原檔未覆寫。";
        return false;
    }

    std::vector<GroupOrder> loadedGroups;
    std::set<std::string> allParticipants;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }

        const std::vector<std::string> fields = splitFields(line);
        if (fields[0] == "G" && fields.size() == 4) {
            const auto storeId = common::parseInt(fields[3]);
            const auto codeValue = common::parseInt(fields[1]);
            if (!validGroupCode(fields[1]) || !codeValue || *codeValue <= 0 ||
                *codeValue >= *parsedNextCode ||
                !account::isValidStudentId(fields[2]) || !storeId || *storeId <= 0 ||
                std::any_of(loadedGroups.begin(), loadedGroups.end(), [&fields](const GroupOrder& group) {
                    return group.code == fields[1];
                })) {
                error = "併單資料列無效，原檔未覆寫。";
                return false;
            }
            loadedGroups.push_back({fields[1], fields[2], *storeId, {}, {}});
            continue;
        }

        if (fields[0] == "M" && fields.size() == 3) {
            const auto group = std::find_if(
                loadedGroups.begin(), loadedGroups.end(), [&fields](const GroupOrder& candidate) {
                    return candidate.code == fields[1];
                });
            if (group == loadedGroups.end() || !account::isValidStudentId(fields[2]) ||
                !allParticipants.insert(fields[2]).second) {
                error = "併單成員資料列無效，原檔未覆寫。";
                return false;
            }
            group->participants.push_back(fields[2]);
            continue;
        }

        if (fields[0] == "C" && fields.size() == 2) {
            const auto group = std::find_if(
                loadedGroups.begin(), loadedGroups.end(), [&fields](const GroupOrder& candidate) {
                    return candidate.code == fields[1];
                });
            if (group == loadedGroups.end() || group->checkedOut) {
                error = "併單結帳狀態資料列無效，原檔未覆寫。";
                return false;
            }
            group->checkedOut = true;
            continue;
        }

        if (fields[0] == "I" && fields.size() == 5) {
            const auto group = std::find_if(
                loadedGroups.begin(), loadedGroups.end(), [&fields](const GroupOrder& candidate) {
                    return candidate.code == fields[1];
                });
            const auto itemId = common::parseInt(fields[3]);
            const auto quantity = common::parseInt(fields[4]);
            if (group == loadedGroups.end() ||
                std::find(group->participants.begin(), group->participants.end(), fields[2]) ==
                    group->participants.end() ||
                !itemId || *itemId <= 0 || !quantity || *quantity <= 0 ||
                std::any_of(group->items.begin(), group->items.end(), [&fields, itemId](const GroupOrderLine& item) {
                    return item.studentId == fields[2] && item.itemId == *itemId;
                })) {
                error = "併單餐點資料列無效，原檔未覆寫。";
                return false;
            }
            group->items.push_back({fields[2], *itemId, *quantity});
            continue;
        }

        error = "併單資料列無效，原檔未覆寫。";
        return false;
    }
    if (file.bad()) {
        error = "讀取併單資料時發生錯誤，原檔未覆寫。";
        return false;
    }

    for (const GroupOrder& group : loadedGroups) {
        if (std::find(group.participants.begin(), group.participants.end(), group.creatorStudentId) ==
            group.participants.end()) {
            error = "併單建立者資料缺漏，原檔未覆寫。";
            return false;
        }
    }

    groups_ = std::move(loadedGroups);
    nextCode_ = *parsedNextCode;
    storageReady_ = true;
    snapshot_ = snapshot;
    return true;
}

bool GroupOrderStore::reload() {
    if (!storageReady_) {
        return false;
    }
    const std::optional<std::string> current = common::readFile(path_);
    if (!current || *current == snapshot_) {
        return false;
    }
    GroupOrderStore fresh;
    std::string error;
    if (!fresh.load(path_, error)) {
        return false;
    }
    *this = std::move(fresh);
    return true;
}

bool GroupOrderStore::save() const {
    if (!storageReady_) {
        return false;
    }
    std::error_code error;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), error);
        if (error) {
            return false;
        }
    }

    std::ostringstream file;
    file << GROUP_FILE_HEADER << GROUP_SEPARATOR << nextCode_ << '\n';
    for (const GroupOrder& group : groups_) {
        file << "G" << GROUP_SEPARATOR << group.code << GROUP_SEPARATOR << group.creatorStudentId
             << GROUP_SEPARATOR << group.storeId << '\n';
        if (group.checkedOut) {
            file << "C" << GROUP_SEPARATOR << group.code << '\n';
        }
        for (const std::string& studentId : group.participants) {
            file << "M" << GROUP_SEPARATOR << group.code << GROUP_SEPARATOR << studentId << '\n';
        }
        for (const GroupOrderLine& item : group.items) {
            file << "I" << GROUP_SEPARATOR << group.code << GROUP_SEPARATOR << item.studentId
                 << GROUP_SEPARATOR << item.itemId << GROUP_SEPARATOR << item.quantity << '\n';
        }
    }
    if (!common::writeFileAtomically(path_, file.str())) {
        return false;
    }
    snapshot_ = file.str();
    return true;
}

std::optional<std::string> GroupOrderStore::create(const std::string& studentId, int storeId) {
    if (!storageReady_ || !account::isValidStudentId(studentId) || storeId <= 0 ||
        forStudent(studentId) != nullptr ||
        nextCode_ > 999999) {
        return std::nullopt;
    }

    const std::string code = formatGroupCode(nextCode_++);
    groups_.push_back({code, studentId, storeId, {studentId}, {}});
    return code;
}

GroupOrderResult GroupOrderStore::join(const std::string& code, const std::string& studentId) {
    if (!storageReady_ || !validGroupCode(code) || !account::isValidStudentId(studentId)) {
        return GroupOrderResult::InvalidCode;
    }
    if (forStudent(studentId) != nullptr) {
        return GroupOrderResult::AlreadyInGroup;
    }
    const auto group = std::find_if(groups_.begin(), groups_.end(), [&code](const GroupOrder& candidate) {
        return candidate.code == code;
    });
    if (group == groups_.end()) {
        return GroupOrderResult::InvalidCode;
    }
    if (group->checkedOut) {
        return GroupOrderResult::AlreadyCheckedOut;
    }
    group->participants.push_back(studentId);
    return GroupOrderResult::Ok;
}

GroupOrderResult GroupOrderStore::leave(const std::string& studentId) {
    if (!storageReady_) {
        return GroupOrderResult::NotParticipant;
    }
    for (auto group = groups_.begin(); group != groups_.end(); ++group) {
        const auto participant =
            std::find(group->participants.begin(), group->participants.end(), studentId);
        if (participant == group->participants.end()) {
            continue;
        }
        if (group->creatorStudentId == studentId) {
            return GroupOrderResult::CreatorMustDisband;
        }
        group->participants.erase(participant);
        std::erase_if(group->items, [&studentId](const GroupOrderLine& item) {
            return item.studentId == studentId;
        });
        return GroupOrderResult::Ok;
    }
    return GroupOrderResult::NotParticipant;
}

GroupOrderResult GroupOrderStore::disband(const std::string& studentId) {
    if (!storageReady_) {
        return GroupOrderResult::NotCreator;
    }
    for (auto group = groups_.begin(); group != groups_.end(); ++group) {
        if (group->creatorStudentId != studentId) {
            continue;
        }
        groups_.erase(group);
        return GroupOrderResult::Ok;
    }
    return GroupOrderResult::NotCreator;
}

GroupOrderResult GroupOrderStore::addItem(const std::string& studentId, int storeId, int itemId,
                                          int quantity, int availableStock) {
    if (!storageReady_ || storeId <= 0 || itemId <= 0 || quantity <= 0 || availableStock < -1) {
        return GroupOrderResult::InvalidItem;
    }
    const GroupOrder* group = forStudent(studentId);
    if (group == nullptr) {
        return GroupOrderResult::NotParticipant;
    }
    if (group->checkedOut) {
        return GroupOrderResult::AlreadyCheckedOut;
    }
    if (group->storeId != storeId) {
        return GroupOrderResult::StoreMismatch;
    }
    if (availableStock == 0) {
        return GroupOrderResult::SoldOut;
    }

    GroupOrder& mutableGroup = *std::find_if(
        groups_.begin(), groups_.end(), [group](const GroupOrder& candidate) {
            return candidate.code == group->code;
        });
    for (GroupOrderLine& current : mutableGroup.items) {
        if (current.studentId != studentId || current.itemId != itemId) {
            continue;
        }
        if (quantity > MAX_ITEM_QUANTITY - current.quantity) {
            return GroupOrderResult::QuantityOverflow;
        }
        const int newQuantity = current.quantity + quantity;
        if (availableStock > 0 && newQuantity > availableStock) {
            return GroupOrderResult::InsufficientStock;
        }
        current.quantity = newQuantity;
        return GroupOrderResult::Ok;
    }
    if (quantity > MAX_ITEM_QUANTITY) {
        return GroupOrderResult::QuantityOverflow;
    }
    if (availableStock > 0 && quantity > availableStock) {
        return GroupOrderResult::InsufficientStock;
    }
    mutableGroup.items.push_back({studentId, itemId, quantity});
    return GroupOrderResult::Ok;
}

GroupOrderResult GroupOrderStore::setQuantity(const std::string& studentId, int itemId, int quantity,
                                              int availableStock) {
    if (!storageReady_ || itemId <= 0 || quantity <= 0 || availableStock < -1) {
        return GroupOrderResult::InvalidItem;
    }
    if (availableStock == 0) {
        return GroupOrderResult::SoldOut;
    }
    GroupOrder* group = nullptr;
    for (GroupOrder& candidate : groups_) {
        if (std::find(candidate.participants.begin(), candidate.participants.end(), studentId) !=
            candidate.participants.end()) {
            group = &candidate;
            break;
        }
    }
    if (group == nullptr) {
        return GroupOrderResult::NotParticipant;
    }
    if (group->checkedOut) {
        return GroupOrderResult::AlreadyCheckedOut;
    }
    const auto item = std::find_if(group->items.begin(), group->items.end(),
                                   [&studentId, itemId](const GroupOrderLine& line) {
                                       return line.studentId == studentId && line.itemId == itemId;
                                   });
    if (item == group->items.end()) {
        return GroupOrderResult::ItemNotFound;
    }
    if (quantity > MAX_ITEM_QUANTITY) {
        return GroupOrderResult::QuantityOverflow;
    }
    if (availableStock > 0 && quantity > availableStock) {
        return GroupOrderResult::InsufficientStock;
    }
    item->quantity = quantity;
    return GroupOrderResult::Ok;
}

bool GroupOrderStore::removeItem(const std::string& studentId, int itemId) {
    if (!storageReady_) {
        return false;
    }
    GroupOrder* group = nullptr;
    for (GroupOrder& candidate : groups_) {
        if (std::find(candidate.participants.begin(), candidate.participants.end(), studentId) !=
            candidate.participants.end()) {
            group = &candidate;
            break;
        }
    }
    if (group == nullptr || group->checkedOut) {
        return false;
    }
    const auto item = std::find_if(group->items.begin(), group->items.end(),
                                   [&studentId, itemId](const GroupOrderLine& line) {
                                       return line.studentId == studentId && line.itemId == itemId;
                                   });
    if (item == group->items.end()) {
        return false;
    }
    group->items.erase(item);
    return true;
}

GroupOrderResult GroupOrderStore::checkout(const std::string& studentId) {
    for (GroupOrder& group : groups_) {
        if (group.creatorStudentId != studentId) {
            continue;
        }
        if (group.checkedOut) {
            return GroupOrderResult::AlreadyCheckedOut;
        }
        if (group.items.empty()) {
            return GroupOrderResult::EmptyGroup;
        }
        group.checkedOut = true;
        return GroupOrderResult::Ok;
    }
    return GroupOrderResult::NotCreator;
}

const GroupOrder* GroupOrderStore::forStudent(const std::string& studentId) const {
    const auto group = std::find_if(groups_.begin(), groups_.end(),
                                    [&studentId](const GroupOrder& candidate) {
                                        return std::find(candidate.participants.begin(),
                                                         candidate.participants.end(), studentId) !=
                                               candidate.participants.end();
                                    });
    return group == groups_.end() ? nullptr : &*group;
}

const GroupOrder* GroupOrderStore::find(const std::string& code) const {
    const auto group = std::find_if(groups_.begin(), groups_.end(), [&code](const GroupOrder& candidate) {
        return candidate.code == code;
    });
    return group == groups_.end() ? nullptr : &*group;
}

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

    CheckoutQuote best = makeQuote(totals, "", 0, {}, 0);
    for (const Promotion& promotion : promotions) {
        if (!validPromotion(promotion)) {
            return {PricingError::InvalidPromotion, std::nullopt};
        }

        int itemDiscount = 0;
        std::vector<int> itemDiscountStoreIds;
        int deliveryDiscount = 0;
        const PricingError promotionError =
            calculatePromotion(promotion, totals, itemDiscount, itemDiscountStoreIds,
                               deliveryDiscount);
        if (promotionError != PricingError::None) {
            return {promotionError, std::nullopt};
        }

        const std::string name = std::visit([](const auto& rule) { return rule.name; }, promotion);
        CheckoutQuote candidate =
            makeQuote(totals, name, itemDiscount, itemDiscountStoreIds, deliveryDiscount);
        if (candidate.totalDiscount > best.totalDiscount ||
            (candidate.totalDiscount == best.totalDiscount && candidate.totalDiscount > 0 &&
             (best.promotionName.empty() || candidate.promotionName < best.promotionName))) {
            best = std::move(candidate);
        }
    }

    return {PricingError::None, std::move(best)};
}

}  // namespace cart
