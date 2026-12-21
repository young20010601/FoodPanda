#ifndef CART_CART_H
#define CART_CART_H

#include <filesystem>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace cart {

constexpr int FREE_SHIPPING_THRESHOLD = 179;
constexpr int MAX_ITEM_QUANTITY = 99;  // 購物車和拼單中同一道餐點最多 99 份
constexpr int MAX_ABANDONED_MEALS_PER_MONTH = 3;  // 每位顧客每個月（台灣時間的日曆月）最多刊登幾份棄單餐點

struct CartLine {
    int storeId = 0;
    std::string storeName;
    int itemId = 0;
    std::string itemName;
    int unitPrice = 0;
    int quantity = 0;
    int abandonedMealId = 0;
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

struct StoreSetPercentPromotion {
    std::string name;
    std::vector<int> storeIds;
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
    std::variant<StorePercentPromotion, StoreSetPercentPromotion, ItemPercentPromotion,
                 OrderPercentPromotion, BuyXGetYPromotion, FreeShippingPromotion>;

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
    std::vector<int> itemDiscountStoreIds;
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
    // 把一般餐點的名稱和單價改成菜單目前的（店家改價、設特價）；棄單餐點的 8 折價是刊登時定的，不改。
    // 有改到才回傳 true；價格不合理（不是正數）不改
    bool updateMenuItem(int itemId, const std::string& itemName, int unitPrice);
    bool removeItem(int itemId);
    bool removeItem(int itemId, int abandonedMealId);
    void clear();

    const std::vector<CartLine>& items() const { return items_; }
    bool empty() const { return items_.empty(); }

private:
    std::vector<CartLine> items_;
};

struct AbandonedMealOffer {
    int id = 0;
    std::string sellerStudentId;
    std::string buyerStudentId;
    int storeId = 0;
    std::string storeName;
    int itemId = 0;
    std::string itemName;
    int originalPrice = 0;
    // 刊登時間（台灣時間「YYYY-MM-DD HH:MM」），用來算每月刊登次數；加上次數限制前的舊刊登是空字串、不算次數
    std::string publishedAt{};
    // 從哪一筆店家訂單（customer_orders 的逐店訂單編號）刊登出來；改成只能刊登自己訂過的餐點之前的舊刊登是 0
    int sourceStoreOrderId = 0;

    bool available() const { return buyerStudentId.empty(); }
};

enum class AbandonedMealResult {
    Ok,
    InvalidBuyer,
    NotFound,
    NotAvailable,
    OwnOffer,
    NotOwner,
    StorageUnavailable,
};

class AbandonedMealStore {
public:
    bool load(const std::filesystem::path& path, std::string& error);
    // 原子寫入（先寫 .tmp 再換掉），另一個視窗不會讀到寫一半的檔
    bool save() const;
    // 呼叫前要先拿到資料檔的鎖：檔案內容跟上次讀到／寫出的不一樣才重新讀；讀不到或格式錯誤時沿用手上的資料。
    // 有重新讀回傳 true（之前拿到的 AbandonedMealOffer 指標會失效）
    bool reload();

    // 刊登一份棄單餐點；publishedAt 是台灣時間「YYYY-MM-DD HH:MM」。
    // sourceStoreOrderId 是這份餐點來自的店家訂單編號，sourceQuantity 是那筆訂單裡這個餐點的份數
    // （呼叫端要先確認訂單是這位顧客的、店家已接單）。以下情況不刊登，回傳 nullopt：
    // 這位顧客在 publishedAt 那個月已經刊登 MAX_ABANDONED_MEALS_PER_MONTH 份；
    // 同一筆訂單的這個餐點已經刊登 sourceQuantity 份（每份訂過的餐點只能刊登一次）
    std::optional<int> publish(const std::string& sellerStudentId, int storeId, const std::string& storeName,
                               int itemId, const std::string& itemName, int originalPrice,
                               const std::string& publishedAt, int sourceStoreOrderId, int sourceQuantity);
    // 某筆店家訂單的某個餐點已經刊登幾份（已被買走的也算）
    int listedFromOrder(int storeOrderId, int itemId) const;
    // 這位顧客在 yearMonth（「YYYY-MM」）刊登了幾份（已被買走的也算）
    int publishedInMonth(const std::string& sellerStudentId, const std::string& yearMonth) const;
    AbandonedMealResult purchase(int offerId, const std::string& buyerStudentId);
    AbandonedMealResult cancelPurchase(int offerId, const std::string& buyerStudentId);
    AbandonedMealResult remove(int offerId, const std::string& sellerStudentId);

    const AbandonedMealOffer* find(int offerId) const;
    const std::vector<AbandonedMealOffer>& offers() const { return offers_; }
    bool ready() const { return storageReady_; }

private:
    std::filesystem::path path_;
    int nextOfferId_ = 1;
    std::vector<AbandonedMealOffer> offers_;
    bool storageReady_ = false;
    mutable std::string snapshot_;
};

int abandonedMealPrice(int originalPrice);

struct GroupOrderLine {
    std::string studentId;
    int itemId = 0;
    int quantity = 0;
};

struct GroupOrder {
    std::string code;
    std::string creatorStudentId;
    int storeId = 0;
    std::vector<std::string> participants;
    std::vector<GroupOrderLine> items;
    // 發起人已經把拼單餐點移到自己的購物車結帳：之後不能再加、改餐點，也不能再移一次或有人加入
    bool checkedOut = false;
};

enum class GroupOrderResult {
    Ok,
    InvalidCode,
    AlreadyInGroup,
    NotParticipant,
    CreatorMustDisband,
    NotCreator,
    InvalidItem,
    StoreMismatch,
    SoldOut,
    InsufficientStock,
    QuantityOverflow,
    ItemNotFound,
    EmptyGroup,
    AlreadyCheckedOut,
};

class GroupOrderStore {
public:
    bool load(const std::filesystem::path& path, std::string& error);
    // 原子寫入（先寫 .tmp 再換掉），另一個視窗不會讀到寫一半的檔
    bool save() const;
    // 呼叫前要先拿到資料檔的鎖：檔案內容跟上次讀到／寫出的不一樣才重新讀；讀不到或格式錯誤時沿用手上的資料。
    // 有重新讀回傳 true（之前拿到的 GroupOrder 指標會失效）
    bool reload();

    std::optional<std::string> create(const std::string& studentId, int storeId);
    GroupOrderResult join(const std::string& code, const std::string& studentId);
    GroupOrderResult leave(const std::string& studentId);
    GroupOrderResult disband(const std::string& studentId);
    GroupOrderResult addItem(const std::string& studentId, int storeId, int itemId, int quantity,
                             int availableStock = -1);
    GroupOrderResult setQuantity(const std::string& studentId, int itemId, int quantity,
                                 int availableStock = -1);
    bool removeItem(const std::string& studentId, int itemId);
    // 發起人把拼單標成「已由發起人結帳」：不是發起人回傳 NotCreator、沒有餐點回傳 EmptyGroup、
    // 已經標過回傳 AlreadyCheckedOut。只改記憶體，呼叫端要拿著鎖、重讀過，再 save
    GroupOrderResult checkout(const std::string& studentId);

    const GroupOrder* forStudent(const std::string& studentId) const;
    const GroupOrder* find(const std::string& code) const;
    const std::vector<GroupOrder>& groups() const { return groups_; }
    bool ready() const { return storageReady_; }

private:
    std::filesystem::path path_;
    int nextCode_ = 1;
    std::vector<GroupOrder> groups_;
    bool storageReady_ = false;
    mutable std::string snapshot_;
};

// 運費必須為購物車內每家店各提供一筆；只會套用一種優惠。
PricingResult findBestPrice(const std::vector<CartLine>& items,
                            const std::vector<DeliveryCharge>& deliveryCharges,
                            const std::vector<Promotion>& promotions);

}  // namespace cart

#endif
