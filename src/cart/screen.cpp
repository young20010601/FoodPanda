#include "cart/screen.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

#include "account/account.h"
#include "cart/cart.h"
#include "common/input.h"
#include "common/safe_file.h"
#include "menu/screen.h"
#include "order_notes/order_notes.h"
#include "order_notes/screen.h"
#include "payment/screen.h"
#include "ranking/ranking.h"
#include "customer_orders/customer_orders.h"
#include "complaint/complaint.h"
#include "customer_orders/screen.h"
#include "partners/partners.h"
#include "schedule/schedule.h"
#include "ui/app.h"
#include "ui/features.h"

namespace cart {

namespace {

struct CustomerCart {
    Cart cart;
};

struct GroupSummary {
    std::vector<CartLine> items;
    std::map<std::string, int> participantSubtotals;
    PricingResult pricing;
    std::string error;
};

constexpr char SEPARATOR = '|';
constexpr const char* FILE_HEADER = "CART|2";
constexpr const char* LEGACY_FILE_HEADER = "CART|1";

std::map<std::string, CustomerCart>& customerCarts() {
    static std::map<std::string, CustomerCart> carts;
    return carts;
}

// 上次讀到／寫出的購物車資料檔內容：重新讀檔時用來判斷另一個視窗有沒有改過
std::string& cartSnapshot() {
    static std::string snapshot;
    return snapshot;
}

std::filesystem::path& cartDataPath() {
    static std::filesystem::path path = DEFAULT_PATH;
    return path;
}

std::filesystem::path& groupOrdersDataPath() {
    static std::filesystem::path path;
    return path;
}

std::filesystem::path& abandonedMealsDataPath() {
    static std::filesystem::path path = ABANDONED_MEAL_DEFAULT_PATH;
    return path;
}

std::string& cartStorageNotice() {
    static std::string notice;
    return notice;
}

AbandonedMealStore& abandonedMeals() {
    static AbandonedMealStore offers;
    return offers;
}

std::string& abandonedMealsNotice() {
    static std::string notice;
    return notice;
}

bool& abandonedMealsStorageReady() {
    static bool ready = true;
    return ready;
}

bool& cartStorageReady() {
    static bool ready = true;
    return ready;
}

GroupOrderStore& groupOrders() {
    static GroupOrderStore orders;
    return orders;
}

std::string& groupOrderNotice() {
    static std::string notice;
    return notice;
}

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream stream(line);
    while (std::getline(stream, field, SEPARATOR)) {
        fields.push_back(field);
    }
    if (!line.empty() && line.back() == SEPARATOR) {
        fields.emplace_back();
    }
    return fields;
}

bool saveCustomerCarts() {
    if (!cartStorageReady()) {
        cartStorageNotice() =
            ui::t("購物車資料檔無法讀取，這次變更只保留在執行期間。",
                  "The cart data file could not be read; this change is only kept for this session.");
        return false;
    }

    std::error_code error;
    const std::filesystem::path& path = cartDataPath();
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
        if (error) {
            cartStorageNotice() =
                ui::t("無法建立購物車資料夾，購物車尚未保存。",
                      "Could not create the cart data directory; the cart was not saved.");
            return false;
        }
    }

    std::ostringstream file;
    file << FILE_HEADER << '\n';
    for (const auto& [studentId, customerCart] : customerCarts()) {
        for (const CartLine& line : customerCart.cart.items()) {
            if (line.abandonedMealId > 0) {
                file << 'A' << SEPARATOR << studentId << SEPARATOR << line.abandonedMealId << '\n';
            } else {
                file << 'I' << SEPARATOR << studentId << SEPARATOR << line.storeId << SEPARATOR
                     << line.itemId << SEPARATOR << line.quantity << '\n';
            }
        }
    }
    // 先寫暫存檔再整個換掉，另一個視窗不會讀到寫一半的檔
    if (!common::writeFileAtomically(path, file.str())) {
        cartStorageNotice() =
            ui::t("寫入購物車資料時發生錯誤，購物車尚未保存。",
                  "An error occurred while writing cart data; the cart was not saved.");
        return false;
    }
    cartSnapshot() = file.str();
    cartStorageNotice().clear();
    return true;
}

bool saveAbandonedMeals() {
    if (!abandonedMealsStorageReady()) {
        abandonedMealsNotice() =
            ui::t("棄單餐點資料檔無法讀取，這次變更未保存。",
                  "The abandoned-meal data file could not be read; this change was not saved.");
        return false;
    }
    if (!abandonedMeals().save()) {
        abandonedMealsNotice() =
            ui::t("無法保存棄單餐點資料，請確認資料夾可寫入。",
                  "Could not save abandoned-meal data; check that the directory is writable.");
        return false;
    }
    abandonedMealsNotice().clear();
    return true;
}

void loadAbandonedMeals() {
    abandonedMealsNotice().clear();
    std::string error;
    abandonedMealsStorageReady() =
        abandonedMeals().load(abandonedMealsDataPath(), error);
    if (!abandonedMealsStorageReady()) {
        abandonedMealsNotice() = ui::t(error, "Could not load abandoned-meal data.");
    }
}

void loadCustomerCarts() {
    customerCarts().clear();
    cartStorageNotice().clear();
    cartStorageReady() = true;

    const std::filesystem::path& path = cartDataPath();
    std::error_code error;
    const bool exists = std::filesystem::exists(path, error);
    if (error) {
        cartStorageReady() = false;
        cartStorageNotice() =
            ui::t("無法檢查購物車資料檔，購物車資料未載入。",
                  "Could not inspect the cart data file; cart data was not loaded.");
        return;
    }
    if (!exists) {
        saveCustomerCarts();
        return;
    }

    // 快照要在解析之前讀：檔案剛好被另一個視窗換掉時，快照只會比解析的資料舊，不會比較新而漏讀
    cartSnapshot() = common::readFile(path).value_or("");
    std::ifstream file(path);
    if (!file) {
        cartStorageReady() = false;
        cartStorageNotice() =
            ui::t("無法讀取購物車資料檔，購物車資料未載入。",
                  "Could not read the cart data file; cart data was not loaded.");
        return;
    }

    const auto header = common::readLine(file);
    if (!header || (*header != FILE_HEADER && *header != LEGACY_FILE_HEADER)) {
        cartStorageReady() = false;
        cartStorageNotice() =
            ui::t("購物車資料格式無法辨識，原檔未覆寫。",
                  "The cart data format is not recognized; the original file was not overwritten.");
        return;
    }

    int skippedRows = 0;
    std::set<std::tuple<std::string, int, int>> seenItems;
    std::set<std::pair<std::string, int>> seenOffers;
    while (const auto line = common::readLine(file)) {
        if (line->empty()) {
            continue;
        }
        const std::vector<std::string> fields = split(*line);
        if (fields.size() == 3 && fields[0] == "A" && *header == FILE_HEADER &&
            account::isValidStudentId(fields[1])) {
            const auto offerId = common::parseInt(fields[2]);
            const AbandonedMealOffer* offer = offerId ? abandonedMeals().find(*offerId) : nullptr;
            if (!offerId || *offerId <= 0 || offer == nullptr ||
                offer->buyerStudentId != fields[1] ||
                !seenOffers.emplace(fields[1], *offerId).second ||
                !seenItems.emplace(fields[1], offer->itemId, offer->id).second) {
                ++skippedRows;
                continue;
            }
            const CartLine cartLine{offer->storeId, offer->storeName, offer->itemId, offer->itemName,
                                    abandonedMealPrice(offer->originalPrice), 1, offer->id};
            if (customerCarts()[fields[1]].cart.addItem(cartLine) != CartChangeResult::Ok) {
                ++skippedRows;
            }
            continue;
        }
        if (fields.size() != 5 || fields[0] != "I" || !account::isValidStudentId(fields[1])) {
            ++skippedRows;
            continue;
        }

        const auto storeId = common::parseInt(fields[2]);
        const auto itemId = common::parseInt(fields[3]);
        const auto quantity = common::parseInt(fields[4]);
        if (!storeId || !itemId || !quantity || *storeId <= 0 || *itemId <= 0 || *quantity <= 0 ||
            !seenItems.emplace(fields[1], *itemId, 0).second) {
            ++skippedRows;
            continue;
        }

        const common::Store* store = menu::catalog().findStore(*storeId);
        if (store == nullptr) {
            ++skippedRows;
            continue;
        }
        const auto item = std::find_if(store->items.begin(), store->items.end(),
                                       [itemId](const common::MenuItem& candidate) {
                                           return candidate.id == *itemId;
                                       });
        if (item == store->items.end()) {
            ++skippedRows;
            continue;
        }

        const CartLine cartLine{store->id, store->name, item->id, item->name, item->price, *quantity};
        if (customerCarts()[fields[1]].cart.addItem(cartLine, item->stock) != CartChangeResult::Ok) {
            ++skippedRows;
        }
    }

    if (file.bad()) {
        cartStorageReady() = false;
        cartStorageNotice() =
            ui::t("讀取購物車資料時發生錯誤，部分資料可能未載入。",
                  "An error occurred while reading cart data; some data may not have loaded.");
    } else if (skippedRows > 0) {
        cartStorageNotice() =
            ui::t("購物車資料有 ", "Cart data contained ") + std::to_string(skippedRows) +
            ui::t(" 筆無效或已不可購買的餐點，已略過。",
                  " invalid or unavailable item(s), which were skipped.");
    }
}

// 呼叫前要先拿到購物車資料檔的鎖（棄單餐點要先重新讀過：購物車裡的棄單餐點要對得上）。
// 檔案被另一個視窗改過才重新讀；目前登入的顧客的購物車保留記憶體裡的版本（只有這個視窗會改它，
// 存檔失敗時的變更也不會丟），而且用 extract／insert 放回原本的節點，畫面手上的參考不會失效
void reloadCustomerCartsLocked() {
    const std::optional<std::string> current = common::readFile(cartDataPath());
    if (!cartStorageReady() || !current || *current == cartSnapshot()) {
        return;
    }
    const common::User* user = account::currentUser();
    auto mine = user == nullptr ? std::map<std::string, CustomerCart>::node_type{}
                                : customerCarts().extract(user->studentId);
    loadCustomerCarts();
    if (!mine.empty()) {
        customerCarts().erase(mine.key());
        customerCarts().insert(std::move(mine));
    }
}

// 三個資料檔的鎖，物件活著的期間都拿著
struct CartFileLocks {
    std::optional<common::FileLock> meals;
    std::optional<common::FileLock> carts;
    std::optional<common::FileLock> groups;
};

// 修改購物車、併單或棄單餐點之前呼叫（使用者輸入完之後，不要拿著鎖等輸入）：
// 依固定順序（棄單餐點 → 購物車 → 併單）鎖住三個資料檔並重新讀檔，另一個視窗剛存的資料不會被蓋掉。
// 搶不到鎖時 notice 設成「存檔失敗，請再試一次」並回傳 nullopt，呼叫端什麼都不要改
std::optional<CartFileLocks> lockCartFiles(std::string& notice) {
    CartFileLocks locks;
    locks.meals = common::FileLock::acquire(abandonedMealsDataPath());
    locks.carts = locks.meals ? common::FileLock::acquire(cartDataPath()) : std::nullopt;
    locks.groups = locks.carts && groupOrders().ready() ? common::FileLock::acquire(groupOrdersDataPath())
                                                        : std::nullopt;
    if (!locks.meals || !locks.carts || (groupOrders().ready() && !locks.groups)) {
        notice = ui::t("購物車資料正在被另一個視窗使用，存檔失敗，請再試一次。",
                       "Cart data is in use by another window. Not saved; please try again.");
        return std::nullopt;
    }
    abandonedMeals().reload();
    reloadCustomerCartsLocked();
    groupOrders().reload();
    return locks;
}

CustomerCart* currentCart();

// 目前顧客購物車裡的一般餐點改用手上菜單的名稱和價格：購物車留在記憶體裡，不更新的話店家改價後還是舊價。
// 菜單上已經沒有的餐點不動，付款扣庫存時會擋下來。有改到價格或名稱才回傳 true。
// 購物車檔只存餐點編號和份數，價格變了不用存檔
bool syncMenuPrices() {
    CustomerCart* customerCart = currentCart();
    if (customerCart == nullptr) {
        return false;
    }
    bool changed = false;
    const std::vector<CartLine> lines = customerCart->cart.items();  // 複製一份：迴圈裡會改購物車
    for (const CartLine& line : lines) {
        const common::MenuItem* item = line.abandonedMealId == 0 ? menu::catalog().findItem(line.itemId) : nullptr;
        if (item != nullptr && customerCart->cart.updateMenuItem(line.itemId, item->name, item->price)) {
            changed = true;
        }
    }
    return changed;
}

// 進入購物車、結帳畫面前：先重新讀菜單（店家視窗可能剛改價），再更新購物車裡的價格
void refreshMenuPrices() {
    menu::catalog().refresh();
    syncMenuPrices();
}

// 進入畫面前重新讀檔（看得到另一個視窗剛加的併單餐點、剛上架的棄單餐點）；搶不到鎖就沿用手上的資料。
// 也登記成 refresher：菜單的 refresher 先登記、先執行，所以這裡看到的是剛重讀的菜單
void refreshCartFiles() {
    {
        std::string ignored;
        const auto locks = lockCartFiles(ignored);
    }
    syncMenuPrices();
}

std::string takeCartStorageNotice() {
    std::string notice = std::move(cartStorageNotice());
    cartStorageNotice().clear();
    return notice;
}

CustomerCart* currentCart() {
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        return nullptr;
    }
    return &customerCarts()[user->studentId];
}

int availableStock(int itemId) {
    const common::MenuItem* item = menu::catalog().findItem(itemId);
    return item == nullptr ? 0 : item->stock;
}

std::string pricingErrorMessage(PricingError error);
void runGroupItemsScreen(ui::Io& io, std::string& notice);

bool saveGroupOrders() {
    if (!groupOrders().save()) {
        groupOrderNotice() =
            ui::t("無法保存併單資料，請確認資料夾可寫入。",
                  "Could not save group-order data; check that the data directory is writable.");
        return false;
    }
    groupOrderNotice().clear();
    return true;
}

std::string groupOrderResultMessage(GroupOrderResult result) {
    switch (result) {
        case GroupOrderResult::Ok: return "";
        case GroupOrderResult::InvalidCode:
            return ui::t("拼單代碼無效或已不存在。", "The group-order code is invalid or no longer active.");
        case GroupOrderResult::AlreadyInGroup:
            return ui::t("你已經在另一筆拼單中，請先離開或解散目前拼單。",
                         "You are already in another group order. Leave or disband it first.");
        case GroupOrderResult::NotParticipant:
            return ui::t("你目前不在這筆拼單中。", "You are not a participant in this group order.");
        case GroupOrderResult::CreatorMustDisband:
            return ui::t("建立者不能直接退出，請解散拼單。", "The creator must disband the group instead of leaving.");
        case GroupOrderResult::NotCreator:
            return ui::t("只有建立者可以解散這筆拼單。", "Only the creator can disband this group order.");
        case GroupOrderResult::InvalidItem:
            return ui::t("餐點資料無效。", "The menu item is invalid.");
        case GroupOrderResult::StoreMismatch:
            return ui::t("這筆拼單只能加入指定店家的餐點。", "Only items from this group's restaurant can be added.");
        case GroupOrderResult::SoldOut:
            return ui::t("餐點已售完，無法加入。", "This item is sold out and cannot be added.");
        case GroupOrderResult::InsufficientStock:
            return ui::t("拼單份數已超過目前庫存。", "The group quantity exceeds available stock.");
        case GroupOrderResult::QuantityOverflow:
            return ui::t("每道餐點最多 " + std::to_string(MAX_ITEM_QUANTITY) + " 份。", "Each item is limited to " + std::to_string(MAX_ITEM_QUANTITY) + ".");
        case GroupOrderResult::ItemNotFound:
            return ui::t("找不到你的這項拼單餐點。", "Your group-order item could not be found.");
        case GroupOrderResult::EmptyGroup:
            return ui::t("拼單裡還沒有餐點，不能結帳。", "The group order has no items yet, so it cannot be checked out.");
        case GroupOrderResult::AlreadyCheckedOut:
            return ui::t("這筆拼單已由發起人結帳，不能再加餐點或再移一次。",
                         "Already checked out by the creator; no more changes.");
    }
    return ui::t("拼單操作失敗。", "The group-order action failed.");
}

// 英文名稱要跟中文一樣排在合作店 9 折之後（findBestPrice 金額相同時比名稱），兩種語言才會選同一個優惠
std::string freeShippingPromotionName() { return ui::t("滿 $179 免運", "Over $179: free delivery"); }

GroupSummary buildGroupSummary(const GroupOrder& group) {
    GroupSummary summary;
    for (const std::string& studentId : group.participants) {
        summary.participantSubtotals.emplace(studentId, 0);
    }
    const common::Store* store = menu::catalog().findStore(group.storeId);
    if (store == nullptr) {
        summary.error = ui::t("拼單店家已不存在，無法計算摘要。", "The group restaurant no longer exists.");
        return summary;
    }

    std::map<int, CartLine> combinedItems;
    for (const GroupOrderLine& groupLine : group.items) {
        const auto item = std::find_if(store->items.begin(), store->items.end(),
                                       [&groupLine](const common::MenuItem& candidate) {
                                           return candidate.id == groupLine.itemId;
                                       });
        if (item == store->items.end() || item->stock == 0 ||
            (item->stock > 0 && groupLine.quantity > item->stock)) {
            summary.error = ui::t("拼單含有已下架、售完或超出庫存的餐點，請移除後再查看摘要。",
                                  "The group contains an unavailable or over-stock item; remove it before checkout.");
            return summary;
        }

        int lineTotal = 0;
        int participantSubtotal = 0;
        if (item->price <= 0 ||
            groupLine.quantity > std::numeric_limits<int>::max() / item->price) {
            summary.error = ui::t("餐點金額超出可計算範圍。", "The item amount exceeds the supported range.");
            return summary;
        }
        lineTotal = item->price * groupLine.quantity;
        const auto currentSubtotal = summary.participantSubtotals.find(groupLine.studentId);
        if (currentSubtotal != summary.participantSubtotals.end()) {
            participantSubtotal = currentSubtotal->second;
        }
        if (participantSubtotal > std::numeric_limits<int>::max() - lineTotal) {
            summary.error = ui::t("參與者小計超出可計算範圍。", "A participant subtotal exceeds the supported range.");
            return summary;
        }
        summary.participantSubtotals[groupLine.studentId] = participantSubtotal + lineTotal;

        auto combined = combinedItems.find(item->id);
        if (combined == combinedItems.end()) {
            combinedItems.emplace(item->id, CartLine{store->id, store->name, item->id, item->name,
                                                     item->price, groupLine.quantity});
        } else {
            if (groupLine.quantity > std::numeric_limits<int>::max() - combined->second.quantity) {
                summary.error = ui::t("合併餐點份數超出可計算範圍。",
                                      "The combined item quantity exceeds the supported range.");
                return summary;
            }
            combined->second.quantity += groupLine.quantity;
        }
    }

    for (const auto& [itemId, line] : combinedItems) {
        const common::MenuItem* item = menu::catalog().findItem(itemId);
        if (item == nullptr || (item->stock > 0 && line.quantity > item->stock)) {
            summary.error = ui::t("拼單合併份數超過目前庫存，請調整餐點數量。",
                                  "The combined group quantity exceeds stock; adjust item quantities.");
            return summary;
        }
        summary.items.push_back(line);
    }

    if (summary.items.empty()) {
        return summary;
    }
    const int deliveryFee = store->area == "溫州街" || store->area == "公館" ? 15 : 25;
    summary.pricing = findBestPrice(summary.items, {{store->id, deliveryFee}},
                                    {FreeShippingPromotion{freeShippingPromotionName()}});
    if (!summary.pricing.quote) {
        summary.error = pricingErrorMessage(summary.pricing.error);
    }
    return summary;
}

std::vector<DeliveryCharge> deliveryCharges(const std::vector<CartLine>& items) {
    std::map<int, const common::Store*> stores;
    for (const CartLine& line : items) {
        stores[line.storeId] = menu::catalog().findStore(line.storeId);
    }

    std::vector<DeliveryCharge> charges;
    for (const auto& [storeId, store] : stores) {
        if (store == nullptr) {
            continue;
        }
        // 棄單餐點是原顧客面交，不外送：這家店只有棄單餐點時不收運費
        const bool delivered = std::any_of(items.begin(), items.end(), [storeId](const CartLine& line) {
            return line.storeId == storeId && line.abandonedMealId == 0;
        });
        const int fee = !delivered ? 0 : store->area == "溫州街" || store->area == "公館" ? 15 : 25;
        charges.push_back({storeId, fee});
    }
    return charges;
}

std::string studentPartnerPromotionName() {
    return ui::t("台大學生合作店 9 折（示範）",
                 "NTU student partner-store 10% off (demo)");
}

std::vector<Promotion> availablePromotions(const std::vector<CartLine>& items) {
    std::vector<Promotion> promotions = {FreeShippingPromotion{freeShippingPromotionName()}};
    if (account::currentUser() == nullptr) {
        return promotions;
    }

    std::set<int> eligibleStoreIds;
    for (const CartLine& line : items) {
        if (line.abandonedMealId == 0 && partners::isPartnerStore(line.storeId)) {
            eligibleStoreIds.insert(line.storeId);
        }
    }
    if (!eligibleStoreIds.empty()) {
        promotions.emplace_back(StoreSetPercentPromotion{
            studentPartnerPromotionName(),
            std::vector<int>(eligibleStoreIds.begin(), eligibleStoreIds.end()),
            10,
        });
    }
    return promotions;
}

std::string pricingErrorMessage(PricingError error) {
    switch (error) {
        case PricingError::None: return "";
        case PricingError::EmptyCart: return ui::t("購物車是空的。", "The cart is empty.");
        case PricingError::InvalidCartLine: return ui::t("購物車餐點資料無效。", "A cart item is invalid.");
        case PricingError::DuplicateItem: return ui::t("購物車有重複餐點資料。", "Duplicate cart items were found.");
        case PricingError::InvalidDeliveryCharge:
            return ui::t("店家運費資料無效。", "A delivery charge is invalid.");
        case PricingError::MissingDeliveryCharge:
            return ui::t("有店家缺少運費資料。", "A store is missing a delivery charge.");
        case PricingError::UnexpectedDeliveryCharge:
            return ui::t("運費資料包含購物車以外的店家。", "A delivery charge has no matching store.");
        case PricingError::InvalidPromotion:
            return ui::t("優惠規則無效，無法計算。", "A promotion rule is invalid.");
        case PricingError::AmountOverflow:
            return ui::t("金額超出可計算範圍，請減少數量。", "The amount exceeds the supported range.");
    }
    return ui::t("無法計算結帳金額。", "Unable to calculate the checkout amount.");
}

std::string abandonedMealResultMessage(AbandonedMealResult result) {
    switch (result) {
        case AbandonedMealResult::Ok: return "";
        case AbandonedMealResult::InvalidBuyer:
            return ui::t("請先登入顧客帳號。", "Log in to your customer account first.");
        case AbandonedMealResult::NotFound:
            return ui::t("找不到這筆棄單餐點。", "The abandoned-meal offer could not be found.");
        case AbandonedMealResult::NotAvailable:
            return ui::t("這份餐點已被其他顧客購買或無法再刊登。",
                         "This meal has already been purchased or is no longer available.");
        case AbandonedMealResult::OwnOffer:
            return ui::t("不能購買自己刊登的餐點。", "You cannot purchase your own offer.");
        case AbandonedMealResult::NotOwner:
            return ui::t("只有刊登者或購買者能執行這項操作。",
                         "Only the seller or buyer can perform this action.");
        case AbandonedMealResult::StorageUnavailable:
            return abandonedMealsNotice().empty()
                       ? ui::t("棄單餐點資料目前無法使用。", "Abandoned-meal data is unavailable.")
                       : abandonedMealsNotice();
    }
    return ui::t("棄單餐點操作失敗。", "The abandoned-meal action failed.");
}

std::string money(int amount) { return "$" + std::to_string(amount); }

// 現在的台灣時間是哪個月（「YYYY-MM」），棄單每月刊登次數用日曆月算，每月 1 日重新計算
std::string currentYearMonth() { return schedule::formatTime(schedule::nowTaipei()).substr(0, 7); }

std::string monthlyLimitNotice() {
    return ui::t("本月已刊登 " + std::to_string(MAX_ABANDONED_MEALS_PER_MONTH) + " 次棄單餐點，下個月 1 日才能再刊登。",
                 "You have listed " + std::to_string(MAX_ABANDONED_MEALS_PER_MONTH) +
                     " meals this month. You can list again on the 1st of next month.");
}

// 一份可以刊登成棄單的餐點（來自自己的某筆店家訂單）
struct ListableMeal {
    int storeOrderId = 0;
    int storeId = 0;
    std::string storeName;
    int itemId = 0;
    std::string itemName;
    int unitPrice = 0;  // 訂購時的單價，棄單用它當原價打 8 折
    int quantity = 0;   // 這筆訂單裡這個餐點共訂了幾份
    int remaining = 0;  // 還可以刊登幾份（訂購份數扣掉已經刊登的）
};

// 這位顧客現在可以刊登的餐點：只看自己的訂單，而且要同時符合
// 1. 今天（台灣時間）下的單：棄單是做好的熟食，隔天以後不能再賣
// 2. 店家已接單（外送中或已完成）：還沒接單的餐點根本還沒做
// 3. 那筆店家訂單沒有客訴或退款申請：不能拿了退款又把餐點賣掉
// 4. 每份訂過的餐點只能刊登一次：訂 2 份最多刊登 2 次
// 呼叫前先重讀訂單、客訴和棄單資料
std::vector<ListableMeal> listableMeals(const std::string& studentId) {
    const std::string today = schedule::formatTime(schedule::nowTaipei()).substr(0, 10);
    std::vector<ListableMeal> meals;
    for (const customer_orders::OrderRecord* order : customer_orders::orders().of(studentId)) {
        if (order->orderedAt.size() < 10 || order->orderedAt.compare(0, 10, today) != 0) {
            continue;
        }
        for (const customer_orders::StoreOrder& store : order->stores) {
            if (store.status == customer_orders::OrderStatus::Paid ||
                store.status == customer_orders::OrderStatus::Cancelled ||
                complaint::complaints().ofOrder(store.id) != nullptr) {
                continue;
            }
            for (const customer_orders::OrderLine& line : store.items) {
                if (line.quantity <= 0 || line.unitPrice <= 0) {
                    continue;
                }
                // 同一筆訂單裡同一個餐點分成多列（例如一列原價、一列買來的棄單）：份數合併，單價取最低，不會賣得比付的貴
                const auto existing = std::find_if(meals.begin(), meals.end(), [&](const ListableMeal& meal) {
                    return meal.storeOrderId == store.id && meal.itemId == line.itemId;
                });
                if (existing != meals.end()) {
                    if (existing->quantity <= std::numeric_limits<int>::max() - line.quantity) {
                        existing->quantity += line.quantity;
                    }
                    existing->unitPrice = std::min(existing->unitPrice, line.unitPrice);
                    continue;
                }
                meals.push_back({store.id, store.storeId, store.storeName, line.itemId, line.itemName, line.unitPrice,
                                 line.quantity, 0});
            }
        }
    }
    for (ListableMeal& meal : meals) {
        meal.remaining = meal.quantity - abandonedMeals().listedFromOrder(meal.storeOrderId, meal.itemId);
    }
    std::erase_if(meals, [](const ListableMeal& meal) { return meal.remaining <= 0; });
    return meals;
}

// 重讀訂單和客訴（各自短暫上鎖，讀完就放掉），刊登前一定要用最新的資料判斷
void refreshListingSources() {
    std::string ignored;
    customer_orders::orders().refresh(ignored);
    complaint::complaints().reload();
}

std::vector<int> allocateProportionally(int amount, const std::vector<int>& weights,
                                        const std::vector<int>& storeIds) {
    std::vector<int> allocations(weights.size(), 0);
    if (amount <= 0 || weights.empty()) {
        return allocations;
    }

    std::int64_t totalWeight = 0;
    for (int weight : weights) {
        totalWeight += weight;
    }
    if (totalWeight == 0) {
        allocations.front() = amount;
        return allocations;
    }

    std::vector<std::pair<std::int64_t, std::size_t>> remainders;
    int allocated = 0;
    for (std::size_t i = 0; i < weights.size(); ++i) {
        const std::int64_t weightedAmount = static_cast<std::int64_t>(amount) * weights[i];
        allocations[i] = static_cast<int>(weightedAmount / totalWeight);
        allocated += allocations[i];
        remainders.emplace_back(weightedAmount % totalWeight, i);
    }
    std::sort(remainders.begin(), remainders.end(), [&storeIds](const auto& left, const auto& right) {
        if (left.first != right.first) {
            return left.first > right.first;
        }
        return storeIds[left.second] < storeIds[right.second];
    });
    for (int i = 0; i < amount - allocated; ++i) {
        ++allocations[remainders[static_cast<std::size_t>(i)].second];
    }
    return allocations;
}

}  // namespace

bool confirmMonthlyBudget(ui::Io& io, const std::string& studentId, int amount) {
    customer_orders::OrderStore& store = customer_orders::orders();
    std::string error;
    store.refresh(error);  // 另一個視窗剛付的錢也算進去；讀失敗時沿用手上的資料
    const std::optional<int> budget = store.monthlyBudgetOf(studentId);
    customer_orders::SpendingSummary summary;
    if (!budget || !store.spendingSummary(studentId, schedule::nowTaipei(), summary, error) ||
        summary.thisMonth > std::numeric_limits<int>::max() - amount || summary.thisMonth + amount <= *budget) {
        return true;
    }
    io.out << ui::paint(ui::t("提醒：這筆付款 ", "Reminder: after this payment of ") + money(amount) +
                            ui::t(" 付完後，本月餐費會是 ", ", this month's spending will be ") +
                            money(summary.thisMonth + amount) + ui::t("，超過月上限 ", ", over your monthly limit of ") +
                            money(*budget) + ui::t("。", "."),
                        ui::color::YELLOW)
           << '\n';
    const std::optional<int> choice =
        ui::readInt(io, ui::t("仍要付款嗎？（1 繼續付款，0 取消）> ", "Pay anyway? (1 continue, 0 cancel) > "), 0, 1);
    return choice && *choice == 1;
}

namespace {

// notes：店家編號 → 給那家店的備註（結帳畫面每家店分開問），訂單存好後依逐店訂單編號存進 order_notes
void completeCheckoutPayment(ui::Io& io, CustomerCart& customerCart,
                             payment::PaymentMethod method, int tipAmount,
                             const std::map<int, std::string>& notes, std::string& notice) {
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        notice = ui::t("請先登入顧客帳號。", "Log in to your customer account first.");
        return;
    }

    const PricingResult pricing =
        findBestPrice(customerCart.cart.items(), deliveryCharges(customerCart.cart.items()),
                      availablePromotions(customerCart.cart.items()));
    if (!pricing.quote) {
        notice = pricingErrorMessage(pricing.error);
        return;
    }
    // 棄單餐點是轉賣：原顧客面交，不進店家訂單。只買棄單時沒有外送員，不收小費
    const bool delivered = std::any_of(customerCart.cart.items().begin(), customerCart.cart.items().end(),
                                       [](const CartLine& line) { return line.abandonedMealId == 0; });
    if (!delivered && tipAmount > 0) {
        notice = ui::t("只買棄單是面交，不收小費；請把小費改成 0。",
                       "Abandoned meals are handed over in person, so there is no tip; set the tip to 0.");
        return;
    }
    const std::optional<int> amount =
        payment::totalWithTip(pricing.quote->amountDue, tipAmount);
    if (!amount) {
        notice = payment::paymentErrorMessage(payment::PaymentError::InvalidAmount);
        return;
    }
    // 付款前就檢查月餐費上限，超過時讓顧客決定要不要繼續
    if (!confirmMonthlyBudget(io, user->studentId, *amount)) {
        notice = ui::t("已取消付款，購物車沒有變動。", "Payment cancelled; your cart is unchanged.");
        return;
    }

    std::optional<int> cardId;
    if (method == payment::PaymentMethod::CreditCard) {
        cardId = payment::chooseCard(io, user->studentId, notice);
        if (!cardId) {
            return;
        }
    }

    // 付款前先確認訂單檔讀得到：讀不到（格式錯誤、另一個視窗正在存）就不付款，免得付了錢訂單卻存不進去
    std::string orderError;  // 後面存訂單時也用這個變數接錯誤訊息
    if (!customer_orders::orders().refresh(orderError) || !customer_orders::orders().ready()) {
        notice = ui::t("訂單資料暫時無法使用，這次沒有付款：", "Order data is unavailable; you were not charged: ") +
                 orderError;
        return;
    }

    // 付款前先扣庫存：另一個視窗可能剛把餐點改成售完，或別的顧客剛買走最後幾份；棄單餐點不佔店家庫存
    std::vector<std::pair<int, int>> stockItems;
    for (const CartLine& line : customerCart.cart.items()) {
        if (line.abandonedMealId == 0) {
            stockItems.emplace_back(line.itemId, line.quantity);
        }
    }
    const menu::EditResult stockResult = menu::catalog().takeStock(stockItems);
    if (stockResult != menu::EditResult::Ok) {
        notice = menu::editMessage(stockResult);
        return;
    }
    const auto returnStock = [&stockItems] {
        for (auto& item : stockItems) {
            item.second = -item.second;  // 沒有付款，把剛扣的庫存加回去
        }
        menu::catalog().takeStock(stockItems);
    };
    // takeStock 在鎖內重讀了菜單：店家剛改價的話，畫面上的金額已經過時，先不付款，讓顧客看過新金額再決定
    if (syncMenuPrices()) {
        returnStock();
        notice = ui::t("店家剛更新了菜單，這次沒有付款；請確認新的金額後再付款。",
                       "The restaurant just updated its menu. You were not charged; please review the new amount.");
        return;
    }

    const payment::PaymentResult result =
        payment::completePayment(payment::cardStore(), user->studentId, method, cardId,
                                 *amount);
    if (!result.succeeded()) {
        returnStock();
        notice = payment::paymentErrorMessage(result.error);
        return;
    }

    // 棄單餐點不進店家訂單（原顧客面交，店家不用重做）：店家訂單只算外送的一般餐點，棄單另外記成轉賣
    std::map<int, int> deliveredSubtotals;  // 店家編號 → 一般餐點小計；findBestPrice 已確認不會溢位
    int resaleTotal = 0;
    for (const CartLine& line : customerCart.cart.items()) {
        (line.abandonedMealId == 0 ? deliveredSubtotals[line.storeId] : resaleTotal) += line.unitPrice * line.quantity;
    }
    const std::string paidAt = schedule::formatTime(schedule::nowTaipei());
    customer_orders::OrderRecord order;
    order.studentId = user->studentId;
    order.orderedAt = paidAt;
    order.paymentMethod = method;
    order.itemSubtotal = pricing.quote->itemSubtotal - resaleTotal;
    order.deliveryFee = pricing.quote->deliveryFee;
    order.itemDiscount = pricing.quote->itemDiscount;
    order.deliveryDiscount = pricing.quote->deliveryDiscount;
    order.tip = tipAmount;
    order.totalPaid = *amount - resaleTotal;
    std::vector<std::size_t> deliveredStores;  // quote.stores 裡有一般餐點的店
    for (std::size_t i = 0; i < pricing.quote->stores.size(); ++i) {
        if (deliveredSubtotals.contains(pricing.quote->stores[i].storeId)) {
            deliveredStores.push_back(i);
        }
    }
    std::vector<int> storeIds;
    std::vector<int> itemSubtotals;
    std::vector<std::size_t> discountStoreIndexes;
    for (std::size_t i : deliveredStores) {
        const StoreQuote& quote = pricing.quote->stores[i];
        if (!pricing.quote->itemDiscountStoreIds.empty() &&
            std::find(pricing.quote->itemDiscountStoreIds.begin(),
                      pricing.quote->itemDiscountStoreIds.end(), quote.storeId) ==
                pricing.quote->itemDiscountStoreIds.end()) {
            continue;
        }
        storeIds.push_back(quote.storeId);
        itemSubtotals.push_back(deliveredSubtotals.at(quote.storeId));
        discountStoreIndexes.push_back(i);
    }
    const std::vector<int> allocatedDiscounts =
        allocateProportionally(pricing.quote->itemDiscount, itemSubtotals, storeIds);
    std::vector<int> storeItemDiscounts(pricing.quote->stores.size(), 0);
    for (std::size_t i = 0; i < allocatedDiscounts.size(); ++i) {
        storeItemDiscounts[discountStoreIndexes[i]] = allocatedDiscounts[i];
    }
    std::vector<int> tipStoreIds;
    std::vector<int> storeTipWeights;
    for (std::size_t i : deliveredStores) {
        const StoreQuote& quote = pricing.quote->stores[i];
        tipStoreIds.push_back(quote.storeId);
        storeTipWeights.push_back(deliveredSubtotals.at(quote.storeId) - storeItemDiscounts[i] + quote.deliveryPayable);
    }
    const std::vector<int> storeTips = allocateProportionally(tipAmount, storeTipWeights, tipStoreIds);
    for (std::size_t k = 0; k < deliveredStores.size(); ++k) {
        const std::size_t i = deliveredStores[k];
        const StoreQuote& quote = pricing.quote->stores[i];
        customer_orders::StoreOrder storeOrder;
        storeOrder.storeId = quote.storeId;
        storeOrder.storeName = quote.storeName;
        storeOrder.itemSubtotal = deliveredSubtotals.at(quote.storeId);
        storeOrder.deliveryFee = quote.deliveryFee;
        storeOrder.deliveryPayable = quote.deliveryPayable;
        storeOrder.itemDiscount = storeItemDiscounts[i];
        storeOrder.tip = storeTips[k];
        const std::int64_t storeTotal = static_cast<std::int64_t>(storeOrder.itemSubtotal) -
                                        storeOrder.itemDiscount + storeOrder.deliveryPayable + storeOrder.tip;
        if (storeTotal < 0 || storeTotal > std::numeric_limits<int>::max()) {
            notice = ui::t("店家訂單金額超出可計算範圍，無法保存訂單。",
                           "Store order total exceeds the supported range; the order was not saved.");
            return;
        }
        storeOrder.totalPaid = static_cast<int>(storeTotal);
        for (const CartLine& line : customerCart.cart.items()) {
            if (line.storeId == quote.storeId && line.abandonedMealId == 0) {
                storeOrder.items.push_back(
                    {line.itemId, line.itemName, line.unitPrice, line.quantity});
            }
        }
        order.stores.push_back(std::move(storeOrder));
    }

    // 只買棄單時沒有店家訂單，不呼叫 add
    std::optional<int> orderId;
    if (!order.stores.empty()) {
        orderId = customer_orders::orders().add(std::move(order), orderError);
        if (!orderId) {
            notice = ui::t("模擬付款成功，但訂單紀錄無法保存；購物車保留。請先確認資料檔，不要再次結帳。",
                           "The simulated payment succeeded, but the order could not be saved. The cart was kept; "
                           "check the data file and do not check out again.") +
                     " " + orderError;
            return;
        }
    }

    // 棄單：記成轉賣（算進買家的消費、退給原顧客）；同一份棄單 recordResale 只會記一次
    std::string resaleNotice;
    for (const CartLine& line : customerCart.cart.items()) {
        if (line.abandonedMealId == 0) {
            continue;
        }
        const AbandonedMealOffer* offer = abandonedMeals().find(line.abandonedMealId);
        std::string resaleError;
        if (offer == nullptr ||
            !customer_orders::orders().recordResale({line.abandonedMealId, user->studentId, offer->sellerStudentId,
                                                     paidAt, line.storeName, line.itemName, line.unitPrice},
                                                    resaleError)) {
            resaleNotice += " " + ui::t("但棄單「", "The resale of ") + line.itemName +
                            ui::t("」的轉賣紀錄沒有存到。", " was not recorded.") + resaleError;
        }
    }

    // 訂單已經成立，才存備註：add 回傳的是交易編號，備註要用每家店的逐店訂單編號。
    // 備註存失敗不影響訂單，只在結果裡提醒，不要讓顧客重新結帳
    std::string noteNotice = resaleNotice;
    if (const customer_orders::OrderRecord* saved = orderId ? customer_orders::orders().find(*orderId) : nullptr) {
        for (const customer_orders::StoreOrder& store : saved->stores) {
            const auto note = notes.find(store.storeId);
            if (note == notes.end() || note->second.empty()) {
                continue;
            }
            std::string noteError;
            if (!order_notes::save(store.id, note->second, noteError)) {
                noteNotice += " " + ui::t("但「", "The note for ") + store.storeName +
                              ui::t("」的備註沒有存到。", " was not saved.");
            }
        }
    } else if (orderId && std::any_of(notes.begin(), notes.end(), [](const auto& entry) { return !entry.second.empty(); })) {
        noteNotice += " " + ui::t("但備註沒有存到。", "The notes were not saved.");
    }

    const bool rankingUpdated = !orderId || ranking::recordOrder(*user);  // 只買棄單不算一筆店家訂單
    std::string lockNotice;
    const auto locks = lockCartFiles(lockNotice);  // 搶不到鎖時跟存檔失敗一樣，提醒不要重複結帳
    customerCart.cart.clear();
    const bool cartSaved = locks && saveCustomerCarts();
    // 現金是外送員到了才收，不能寫「付款成功」；只改顯示文字，訂單狀態照舊
    notice = (method == payment::PaymentMethod::Cash
                  ? (delivered ? ui::t("已選擇現金付款，請在外送員抵達時進行現金付款。",
                                       "Cash payment selected. Please pay the courier in cash on arrival.")
                               : ui::t("已選擇現金付款，請在面交時把錢交給原顧客。",
                                       "Cash payment selected. Pay the original customer at the hand-over."))
                  : payment::paymentErrorMessage(payment::PaymentError::None)) +
             noteNotice;
    const std::string budgetNotice = customer_orders::budgetAlert(user->studentId, schedule::nowTaipei());
    if (!budgetNotice.empty()) {
        notice += " " + budgetNotice;
    }
    if (!rankingUpdated) {
        notice += " " + ui::t("但系所排行榜更新失敗。", "Department ranking could not be updated.");
    }
    if (!cartSaved) {
        notice += " " + ui::t("購物車資料清除失敗，請勿重複結帳。",
                               "Cart storage could not be cleared; do not check out again.");
    }
}

ui::Block renderCart(CustomerCart& customerCart, ui::Hotkeys& keys, std::string& notice) {
    ui::Block content;
    if (!notice.empty()) {
        content.push_back(ui::paint(notice, ui::color::GRAY));
        content.push_back("");
    }
    if (customerCart.cart.empty()) {
        content.push_back(ui::t("購物車目前是空的，請先從菜單選餐。", "Your cart is empty. Choose items from a menu."));
    } else {
        for (const CartLine& line : customerCart.cart.items()) {
            const CartLine selectedLine = line;
            std::string changeKey;
            if (line.abandonedMealId == 0) {
                changeKey = keys.add([&customerCart, &notice, itemId = line.itemId](ui::Io& io) {
                    const int stock = availableStock(itemId);
                    if (stock == 0) {
                        io.out << ui::paint(ui::t("餐點已售完，請移除後再選其他餐點。",
                                                  "This item is sold out. Remove it and choose another item."),
                                            ui::color::RED)
                               << '\n';
                        ui::waitEnter(io);
                        return;
                    }
                    const int maximum = stock < 0 ? MAX_ITEM_QUANTITY : std::min(stock, MAX_ITEM_QUANTITY);
                    const auto quantity = ui::readInt(
                        io, ui::t("輸入新的份數 > ", "Enter the new quantity > "), 1, maximum);
                    if (!quantity) {
                        return;
                    }
                    const auto locks = lockCartFiles(notice);
                    if (!locks) {
                        return;
                    }
                    const CartChangeResult result = customerCart.cart.setQuantity(itemId, *quantity, stock);
                    if (result != CartChangeResult::Ok) {
                        // 不在拿著鎖時等使用者按 Enter，錯誤改成下次重畫時顯示
                        notice = ui::t("份數超出目前庫存或餐點已售完。",
                                       "Quantity exceeds stock or item is sold out.");
                    } else if (!saveCustomerCarts()) {
                        notice = cartStorageNotice();
                    }
                });
            }
            const std::string removeKey =
                keys.add([&customerCart, &notice, selectedLine](ui::Io&) {
                    const auto locks = lockCartFiles(notice);
                    if (!locks) {
                        return;
                    }
                    const common::User* user = account::currentUser();
                    if (selectedLine.abandonedMealId > 0) {
                        const AbandonedMealResult result =
                            user == nullptr
                                ? AbandonedMealResult::InvalidBuyer
                                : abandonedMeals().cancelPurchase(selectedLine.abandonedMealId,
                                                                  user->studentId);
                        if (result != AbandonedMealResult::Ok) {
                            notice = abandonedMealResultMessage(result);
                            return;
                        }
                        if (!saveAbandonedMeals()) {
                            abandonedMeals().purchase(selectedLine.abandonedMealId, user->studentId);
                            notice = abandonedMealsNotice();
                            return;
                        }
                    }
                    if (!customerCart.cart.removeItem(selectedLine.itemId,
                                                      selectedLine.abandonedMealId)) {
                        notice = ui::t("找不到要移除的餐點。", "The item to remove could not be found.");
                        return;
                    }
                    if (!saveCustomerCarts()) {
                        customerCart.cart.addItem(selectedLine);
                        if (selectedLine.abandonedMealId > 0 && user != nullptr) {
                            abandonedMeals().purchase(selectedLine.abandonedMealId, user->studentId);
                            if (!saveAbandonedMeals()) {
                                notice = cartStorageNotice() + " " + abandonedMealsNotice();
                                return;
                            }
                        }
                        notice = cartStorageNotice();
                    }
                });
            const std::string adjustText = line.abandonedMealId == 0 ? changeKey + " " : "";
            const std::string offerText =
                line.abandonedMealId > 0 ? ui::t("（棄單餐點 8 折）", " (abandoned meal -20%)") : "";
            content.push_back(adjustText + line.storeName + "｜" + line.itemName + offerText + " ×" +
                              std::to_string(line.quantity) + "  " + money(line.unitPrice) + "／份  " +
                              removeKey + " " + ui::t("移除", "Remove"));
        }
        content.push_back("");
        const auto result =
            findBestPrice(customerCart.cart.items(), deliveryCharges(customerCart.cart.items()),
                          availablePromotions(customerCart.cart.items()));
        if (result.quote) {
            content.push_back(ui::t("餐點小計：", "Items: ") + money(result.quote->itemSubtotal));
        } else {
            content.push_back(ui::paint(pricingErrorMessage(result.error), ui::color::RED));
        }
    }

    content.push_back("");
    content.push_back(keys.add(ui::opener(ui::Feature::Menu)) + " " + ui::t("繼續選餐", "Browse menus"));
    if (!customerCart.cart.empty()) {
        content.push_back(keys.add(ui::opener(ui::Feature::Discount)) + " " +
                          ui::t("查看結帳明細", "View checkout"));
        content.push_back(keys.add([&customerCart, &notice](ui::Io& io) {
                              const auto confirmed =
                                  ui::readInt(io, ui::t("清空購物車？（1 確認，0 取消）> ",
                                                   "Clear the cart? (1 yes, 0 no) > "),
                                          0, 1);
                              if (confirmed && *confirmed == 1) {
                                  const auto locks = lockCartFiles(notice);
                                  if (!locks) {
                                      return;
                                  }
                                  const std::vector<CartLine> oldItems = customerCart.cart.items();
                                  const common::User* user = account::currentUser();
                                  std::vector<int> releasedOfferIds;
                                  for (const CartLine& line : oldItems) {
                                      if (line.abandonedMealId == 0) {
                                          continue;
                                      }
                                      const AbandonedMealResult result =
                                          user == nullptr
                                              ? AbandonedMealResult::InvalidBuyer
                                              : abandonedMeals().cancelPurchase(line.abandonedMealId,
                                                                                user->studentId);
                                      if (result != AbandonedMealResult::Ok) {
                                          for (int offerId : releasedOfferIds) {
                                              abandonedMeals().purchase(offerId, user->studentId);
                                          }
                                          notice = abandonedMealResultMessage(result);
                                          return;
                                      }
                                      releasedOfferIds.push_back(line.abandonedMealId);
                                  }
                                  if (!releasedOfferIds.empty() && !saveAbandonedMeals()) {
                                      for (int offerId : releasedOfferIds) {
                                          abandonedMeals().purchase(offerId, user->studentId);
                                      }
                                      notice = abandonedMealsNotice();
                                      return;
                                  }
                                  customerCart.cart.clear();
                                  if (!saveCustomerCarts()) {
                                      for (const CartLine& line : oldItems) {
                                          customerCart.cart.addItem(line);
                                      }
                                      for (int offerId : releasedOfferIds) {
                                          abandonedMeals().purchase(offerId, user->studentId);
                                      }
                                      if (!releasedOfferIds.empty() && !saveAbandonedMeals()) {
                                          notice = cartStorageNotice() + " " + abandonedMealsNotice();
                                          return;
                                      }
                                      notice = cartStorageNotice();
                                  }
                              }
                          }) +
                          " " + ui::t("清空購物車", "Clear cart"));
    }
    return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("🛒 購物車", "🛒 Cart"));
}

ui::Block renderCheckout(CustomerCart& customerCart, ui::Hotkeys& keys, std::string& notice,
                         int& tipAmount, bool& tipSelected, std::map<int, std::string>& notes) {
    ui::Block content;
    if (!notice.empty()) {
        content.push_back(ui::paint(notice, ui::color::GRAY));
        content.push_back("");
    }

    const auto charges = deliveryCharges(customerCart.cart.items());
    const auto promotions = availablePromotions(customerCart.cart.items());
    const bool studentPromotionAvailable =
        std::any_of(promotions.begin(), promotions.end(), [](const Promotion& promotion) {
            return std::holds_alternative<StoreSetPercentPromotion>(promotion);
        });
    const auto result = findBestPrice(customerCart.cart.items(), charges, promotions);
    if (!result.quote) {
        content.push_back(ui::paint(pricingErrorMessage(result.error), ui::color::RED));
        return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("結帳明細", "Checkout"));
    }

    const CheckoutQuote& quote = *result.quote;
    for (const StoreQuote& store : quote.stores) {
        content.push_back(ui::paint(store.storeName, ui::color::BOLD) + "  " +
                          ui::t("餐點小計 ", "Items ") + money(store.itemSubtotal) + "  " +
                          ui::t("運費 ", "Delivery ") + money(store.deliveryFee) +
                          (store.deliveryPayable < store.deliveryFee
                               ? ui::paint(" → " + money(store.deliveryPayable) + ui::t("（免運）", " (free)"),
                                           ui::color::GREEN)
                               : ""));
        // 給這家店的備註（每家店分開寫），長備註切成好幾行才不會撐破框
        const auto note = notes.find(store.storeId);
        if (note != notes.end() && !note->second.empty()) {
            const std::size_t noteWidth = ui::screenWidth() > 16 ? ui::screenWidth() - 16 : 1;
            const ui::Block noteLines = order_notes::wrapNote(note->second, noteWidth);
            for (std::size_t i = 0; i < noteLines.size(); ++i) {
                content.push_back((i == 0 ? "  📝 " : "     ") + noteLines[i]);
            }
        }
    }
    const std::vector<CartLine>& cartItems = customerCart.cart.items();
    // 只買棄單：面交沒有外送員，小費固定 0、直接可以付款（跳過選小費）
    const bool resaleOnly = !cartItems.empty() && std::all_of(cartItems.begin(), cartItems.end(),
                                        [](const CartLine& line) { return line.abandonedMealId > 0; });
    if (resaleOnly) {
        tipAmount = 0;
        tipSelected = true;
    }
    if (std::any_of(cartItems.begin(), cartItems.end(), [](const CartLine& line) { return line.abandonedMealId > 0; })) {
        content.push_back(ui::paint(ui::t("棄單餐點由原顧客親手面交，不外送、不收運費。",
                                          "Abandoned meals are handed over by the original customer; no delivery fee."),
                                    ui::color::GRAY));
        if (resaleOnly) {
            content.push_back(ui::paint(ui::t("只買棄單是面交，不收小費（固定 $0），可以直接付款。",
                                              "Abandoned meals only: handed over in person, no tip (fixed $0); pay directly."),
                                        ui::color::GRAY));
        }
    }
    content.push_back("");
    content.push_back(ui::t("原價（餐點＋運費）：", "Original (items + delivery): ") +
                      money(quote.originalTotal));
    content.push_back(ui::t("套用優惠：", "Promotion: ") +
                      (quote.promotionName.empty() ? ui::t("無", "None") : quote.promotionName));
    content.push_back(ui::t("折抵金額：", "Discount: ") + money(quote.totalDiscount));
    if (studentPromotionAvailable &&
        quote.promotionName != studentPartnerPromotionName()) {
        if (quote.promotionName.empty()) {
            content.push_back(ui::paint(
                ui::t("符合資格，但本次學生折扣計算後沒有折抵金額。",
                      "You qualify, but the student discount rounded to zero this time."),
                ui::color::GRAY));
        } else {
            content.push_back(ui::paint(
                ui::t("符合學生折扣資格；本次採用「", "Eligible for the student discount; applied \"") +
                    quote.promotionName +
                    ui::t("」，優惠不疊加。", "\" instead; offers do not stack."),
                ui::color::GRAY));
        }
    }
    content.push_back(ui::paint(ui::t("折後應付：", "Amount due: ") + money(quote.amountDue),
                                ui::color::BOLD));
    content.push_back(ui::t("小費：", "Tip: ") +
                      (tipSelected ? money(tipAmount) : ui::t("尚未選擇", "Not selected")));
    if (tipSelected) {
        const std::optional<int> finalAmount = payment::totalWithTip(quote.amountDue, tipAmount);
        if (!finalAmount) {
            content.push_back(ui::paint(
                payment::paymentErrorMessage(payment::PaymentError::InvalidAmount), ui::color::RED));
            return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("結帳明細", "Checkout"));
        }
        content.push_back(ui::paint(ui::t("最終應付：", "Final amount: ") + money(*finalAmount),
                                    ui::color::BOLD));
    }
    content.push_back("");
    const int amountDue = quote.amountDue;
    content.push_back(keys.add([amountDue, resaleOnly, &tipAmount, &tipSelected](ui::Io& io) {
                          if (resaleOnly) {
                              // 號碼位置不變（後面的現金、信用卡還是 3、4），只說明不收小費
                              io.out << ui::paint(ui::t("只買棄單是面交，不收小費（固定 $0）。",
                                                        "Abandoned meals only: no tip (fixed $0)."),
                                                  ui::color::GRAY)
                                     << '\n';
                              ui::readInt(io, ui::t("輸入 0 返回 > ", "Enter 0 to go back > "), 0, 0);
                              return;
                          }
                          const std::optional<int> selectedTip = payment::chooseTip(io, amountDue);
                          if (selectedTip) {
                              tipAmount = *selectedTip;
                              tipSelected = true;
                          }
                      }) +
                      " " + (resaleOnly ? ui::t("小費（只買棄單不收）", "Tip (none for abandoned meals)")
                                        : ui::t("選擇／修改小費", "Choose / change tip")));
    // 每家店一個備註選項（可以不寫）；直接按 Enter 清掉原本的備註，輸入結束（EOF）保留原本的
    for (const StoreQuote& store : quote.stores) {
        const bool hasNote = notes.count(store.storeId) > 0 && !notes.at(store.storeId).empty();
        content.push_back(keys.add([&notes, storeId = store.storeId, storeName = store.storeName](ui::Io& io) {
                              io.out << ui::paint(ui::t("給「", "Note for ") + storeName +
                                                      ui::t("」的備註，最多 ", ", up to ") +
                                                      std::to_string(order_notes::MAX_CHARS) +
                                                      ui::t(" 個字；直接按 Enter 表示不寫",
                                                            " characters; press Enter for no note"),
                                                  ui::color::GRAY)
                                     << '\n';
                              const std::optional<std::string> note =
                                  order_notes::askNote(io, ui::t("備註 > ", "Note > "));
                              if (note) {
                                  notes[storeId] = *note;
                              }
                          }) +
                          " " + (hasNote ? ui::t("修改給「", "Change note for ") : ui::t("寫備註給「", "Add a note for ")) +
                          store.storeName + ui::t("」", ""));
    }
    if (tipSelected) {
        content.push_back(keys.add([&customerCart, tipAmount, &notes, &notice](ui::Io& io) {
                              completeCheckoutPayment(io, customerCart, payment::PaymentMethod::Cash,
                                                      tipAmount, notes, notice);
                          }) +
                          " " + ui::t("現金付款", "Pay with cash"));
        content.push_back(keys.add([&customerCart, tipAmount, &notes, &notice](ui::Io& io) {
                              completeCheckoutPayment(io, customerCart,
                                                      payment::PaymentMethod::CreditCard,
                                                      tipAmount, notes, notice);
                          }) +
                          " " + ui::t("信用卡付款", "Pay with credit card"));
    }
    content.push_back(keys.add([](ui::Io& io) {
                          ui::openFeature(io, ui::Feature::Payment);
                      }) +
                      " " + ui::t("管理信用卡", "Manage cards"));
    content.push_back(keys.add(ui::opener(ui::Feature::Cart)) + " " + ui::t("返回購物車", "Back to cart"));
    return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("🧾 結帳明細", "🧾 Checkout"));
}

void runCheckoutScreen(ui::Io& io, CustomerCart& customerCart, std::string notice);

// 發起人把整筆拼單的餐點加進自己的購物車（照購物車原本的規則：別家店的餐點可以同時放，
// 份數或庫存超過就整筆不移），再把拼單標成「已由發起人結帳」。三個資料檔全程鎖著、先重讀，
// 成員同時加餐點時不是先存進拼單一起移走，就是在拼單標記之後被擋下，不會遺失或重複。
// 成功回傳 true（鎖已放掉），呼叫端接著打開一般結帳畫面
bool moveGroupToCart(std::string& notice) {
    const auto locks = lockCartFiles(notice);
    if (!locks) {
        return false;
    }
    const common::User* user = account::currentUser();
    const GroupOrder* group = user == nullptr ? nullptr : groupOrders().forStudent(user->studentId);
    if (group == nullptr) {
        notice = groupOrderResultMessage(GroupOrderResult::NotParticipant);
        return false;
    }
    if (group->creatorStudentId != user->studentId) {
        notice = ui::t("只有發起人可以結帳。", "Only the group creator can check out.");
        return false;
    }
    if (group->checkedOut || group->items.empty()) {
        notice = groupOrderResultMessage(group->checkedOut ? GroupOrderResult::AlreadyCheckedOut
                                                           : GroupOrderResult::EmptyGroup);
        return false;
    }
    const GroupSummary summary = buildGroupSummary(*group);
    if (!summary.error.empty()) {
        notice = summary.error;
        return false;
    }
    CustomerCart& customerCart = customerCarts()[user->studentId];
    const Cart previousCart = customerCart.cart;
    const GroupOrderStore previousGroups = groupOrders();
    for (const CartLine& line : summary.items) {
        if (customerCart.cart.addItem(line, availableStock(line.itemId)) != CartChangeResult::Ok) {
            customerCart.cart = previousCart;
            notice = ui::t("購物車原有份數加上拼單會超過庫存或每道 " + std::to_string(MAX_ITEM_QUANTITY) +
                               " 份上限，沒有移動；請先調整購物車。",
                           "Cart quantities plus the group exceed stock or the " +
                               std::to_string(MAX_ITEM_QUANTITY) + "-per-item limit; nothing moved.");
            return false;
        }
    }
    // 先存拼單標記再存購物車；任何一個存不了就兩邊都還原，不會只移一半
    if (groupOrders().checkout(user->studentId) != GroupOrderResult::Ok || !saveGroupOrders()) {
        customerCart.cart = previousCart;
        groupOrders() = previousGroups;
        notice = groupOrderNotice().empty() ? groupOrderResultMessage(GroupOrderResult::AlreadyCheckedOut)
                                            : groupOrderNotice();
        return false;
    }
    if (!saveCustomerCarts()) {
        customerCart.cart = previousCart;
        groupOrders() = previousGroups;
        saveGroupOrders();
        notice = cartStorageNotice();
        return false;
    }
    notice = ui::t("拼單餐點已移到你的購物車，拼單已標成「已由發起人結帳」。",
                   "Group items moved to your cart; the group is marked as checked out.");
    return true;
}

// 打開目前登入顧客所在拼單那家店的菜單（建立或加入拼單後直接選餐）；
// 店家不存在或不在拼單中時打開完整店家列表。呼叫前要先放掉資料檔的鎖，菜單會等使用者輸入
void openGroupStoreMenu(ui::Io& io) {
    const common::User* user = account::currentUser();
    const GroupOrder* group = user == nullptr ? nullptr : groupOrders().forStudent(user->studentId);
    const common::Store* store = group == nullptr ? nullptr : menu::catalog().findStore(group->storeId);
    ui::openFeature(io, ui::Feature::Menu, store == nullptr ? std::string{} : store->name);
}

ui::Block renderGroupOrder(const GroupOrder& group, ui::Hotkeys& keys, std::string& notice) {
    ui::Block content;
    if (!notice.empty()) {
        content.push_back(ui::paint(notice, ui::color::GRAY));
        content.push_back("");
    }

    const common::Store* store = menu::catalog().findStore(group.storeId);
    if (store == nullptr) {
        content.push_back(ui::paint(ui::t("拼單店家已不存在，無法計算摘要。", "The group restaurant no longer exists."),
                                    ui::color::RED));
    } else {
        // 這一頁只是試算：寫清楚要怎麼下單，免得以為已經送出訂單
        if (group.checkedOut) {
            content.push_back(ui::paint(ui::t("✔ 這筆拼單已由發起人結帳：餐點已移到發起人的購物車，不能再加餐點。",
                                              "✔ Checked out by the creator: items moved to their cart; no more changes."),
                                        ui::color::GREEN));
        } else {
            content.push_back(ui::paint(ui::t("⚠ 拼單金額試算；要下單請由發起人按「移到我的購物車結帳」一次付清。",
                                              "⚠ Estimate only. To order, the creator picks \"Move to my cart and check out\"."),
                                        ui::color::YELLOW));
        }
        content.push_back("");
        content.push_back(ui::t("拼單代碼：", "Join code: ") + group.code);
        content.push_back(ui::t("餐廳：", "Restaurant: ") + store->name);
        content.push_back(ui::t("參與者餐點明細：", "Participant items:"));
        const GroupSummary summary = buildGroupSummary(group);
        for (const std::string& studentId : group.participants) {
            const auto subtotal = summary.participantSubtotals.find(studentId);
            const int amount = subtotal == summary.participantSubtotals.end() ? 0 : subtotal->second;
            content.push_back("  " + studentId + "  " + ui::t("小計 ", "Subtotal ") +
                              (summary.error.empty() ? money(amount)
                                                     : ui::t("無法計算", "unavailable")));
            bool hasItems = false;
            for (const GroupOrderLine& groupLine : group.items) {
                if (groupLine.studentId != studentId) {
                    continue;
                }
                hasItems = true;
                const auto item = std::find_if(
                    store->items.begin(), store->items.end(), [&groupLine](const common::MenuItem& candidate) {
                        return candidate.id == groupLine.itemId;
                    });
                if (item == store->items.end()) {
                    content.push_back("    " + ui::paint(ui::t("不可用餐點編號 ", "Unavailable item #") +
                                                               std::to_string(groupLine.itemId),
                                                           ui::color::RED));
                } else {
                    content.push_back("    " + item->name + " ×" + std::to_string(groupLine.quantity) + "  " +
                                      money(item->price) + ui::t("／份", "/each"));
                }
            }
            if (!hasItems) {
                content.push_back("    " + ui::t("尚未加入餐點", "No items added yet"));
            }
        }

        if (!group.items.empty()) {
            content.push_back("");
            if (!summary.error.empty()) {
                content.push_back(ui::paint(summary.error, ui::color::RED));
            } else if (summary.pricing.quote) {
                const CheckoutQuote& quote = *summary.pricing.quote;
                const StoreQuote& storeQuote = quote.stores.front();
                content.push_back(ui::t("拼單餐點總小計：", "Group item subtotal: ") +
                                  money(quote.itemSubtotal));
                content.push_back(ui::t("外送費（整筆只計一次）：", "Delivery (charged once): ") +
                                  money(storeQuote.deliveryFee) +
                                  (storeQuote.deliveryPayable < storeQuote.deliveryFee
                                       ? ui::paint(" → " + money(storeQuote.deliveryPayable) +
                                                       ui::t("（免運）", " (free)"),
                                                   ui::color::GREEN)
                                       : ""));
                content.push_back(ui::t("套用優惠：", "Promotion: ") +
                                  (quote.promotionName.empty()
                                       ? ui::t("無", "None")
                                       : quote.promotionName));
                content.push_back(ui::paint(ui::t("拼單試算應付：", "Estimated group total: ") +
                                                money(quote.amountDue),
                                            ui::color::BOLD));
                content.push_back(ui::paint(ui::t("（這裡只是試算；發起人移到購物車結帳後才會付款、送單）",
                                                  "(Estimate only; you pay when the creator checks out from the cart)"),
                                            ui::color::GRAY));
            }
        } else {
            content.push_back("");
            content.push_back(ui::t("尚無餐點；請從菜單選擇同一家店的餐點。",
                                    "No items yet. Choose items from this restaurant's menu."));
        }
    }

    content.push_back("");
    // 已結帳的拼單不能再加改餐點：只留退出／解散
    if (!group.checkedOut) {
        content.push_back(keys.add(ui::opener(ui::Feature::Menu, store == nullptr ? std::string{} : store->name)) +
                          " " +
                          (store == nullptr ? ui::t("瀏覽菜單／加入拼單餐點", "Browse menus / add group items")
                                            : ui::t("瀏覽「", "Browse ") + store->name +
                                                  ui::t("」菜單／加入拼單餐點", " menu / add group items")));
        content.push_back(keys.add([&notice](ui::Io& io) {
                              runGroupItemsScreen(io, notice);
                          }) +
                          " " + ui::t("管理我的拼單餐點", "Manage my group items"));
    }
    const common::User* user = account::currentUser();
    const bool isCreator = user != nullptr && user->studentId == group.creatorStudentId;
    if (!isCreator) {
        content.push_back(keys.add([&notice](ui::Io& io) {
                              const auto confirmed =
                                  ui::readInt(io, ui::t("確定退出拼單？（1 確認，0 取消）> ",
                                                   "Leave this group? (1 yes, 0 no) > "),
                                          0, 1);
                              if (!confirmed || *confirmed != 1) {
                                  return;
                              }
                              const auto locks = lockCartFiles(notice);
                              if (!locks) {
                                  return;
                              }
                              const common::User* currentUser = account::currentUser();
                              const GroupOrderResult result =
                                  currentUser == nullptr ? GroupOrderResult::NotParticipant
                                                         : groupOrders().leave(currentUser->studentId);
                              if (result == GroupOrderResult::Ok) {
                                  if (saveGroupOrders()) {
                                      notice = ui::t("已退出拼單。", "You left the group order.");
                                  } else {
                                      notice = groupOrderNotice();
                                  }
                              } else {
                                  notice = groupOrderResultMessage(result);
                              }
                          }) +
                          " " + ui::t("退出拼單", "Leave group"));
    } else {
        content.push_back(keys.add([&notice](ui::Io& io) {
                              const auto confirmed =
                                  ui::readInt(io, ui::t("解散後所有成員的拼單餐點都會刪除，確定嗎？（1 確認，0 取消）> ",
                                                   "Disbanding deletes all group items. Continue? (1 yes, 0 no) > "),
                                          0, 1);
                              if (!confirmed || *confirmed != 1) {
                                  return;
                              }
                              const auto locks = lockCartFiles(notice);
                              if (!locks) {
                                  return;
                              }
                              const common::User* user = account::currentUser();
                              const GroupOrderResult result =
                                  user == nullptr ? GroupOrderResult::NotCreator
                                                  : groupOrders().disband(user->studentId);
                              if (result == GroupOrderResult::Ok) {
                                  if (saveGroupOrders()) {
                                      notice = ui::t("拼單已解散。", "The group order was disbanded.");
                                  } else {
                                      notice = groupOrderNotice();
                                  }
                              } else {
                                  notice = groupOrderResultMessage(result);
                              }
                          }) +
                          " " + ui::t("解散拼單", "Disband group"));
    }
    // 放在最後，原本的按鍵編號不變
    if (isCreator && !group.checkedOut) {
        content.push_back(keys.add([&notice](ui::Io& io) {
                              if (moveGroupToCart(notice)) {
                                  CustomerCart* customerCart = currentCart();
                                  runCheckoutScreen(io, *customerCart, notice);
                                  notice.clear();
                              }
                          }) +
                          " " + ui::t("移到我的購物車結帳", "Move to my cart and check out"));
    }
    return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("👥 多人拼單（金額試算）", "👥 Group order (estimate)"));
}

void runCreateGroupFlow(ui::Io& io, std::string& notice) {
    const std::vector<common::Store>& stores = menu::catalog().stores();
    ui::runScreen(io, [&stores, &notice](ui::Hotkeys& keys) {
        // 建好拼單、從菜單回來之後，這一頁改顯示拼單內容（代碼、餐點），不再列出店家
        const common::User* currentUser = account::currentUser();
        const GroupOrder* group =
            currentUser == nullptr ? nullptr : groupOrders().forStudent(currentUser->studentId);
        if (group != nullptr) {
            return renderGroupOrder(*group, keys, notice);
        }
        ui::Block content;
        if (!notice.empty()) {
            content.push_back(ui::paint(notice, ui::color::GRAY));
            content.push_back("");
        }
        content.push_back(ui::t("選擇這筆拼單的餐廳：", "Choose the restaurant for this group order:"));
        for (const common::Store& store : stores) {
            content.push_back(keys.add([&notice, storeId = store.id](ui::Io& actionIo) {
                                  bool created = false;
                                  {
                                      const auto locks = lockCartFiles(notice);
                                      if (!locks) {
                                          return;
                                      }
                                      const common::User* user = account::currentUser();
                                      const auto code = user == nullptr
                                                            ? std::optional<std::string>{}
                                                            : groupOrders().create(user->studentId, storeId);
                                      if (!code) {
                                          notice = ui::t("無法建立拼單；你可能已參加其他拼單或代碼已用完。",
                                                         "Could not create a group; you may already be in one or codes are exhausted.");
                                      } else if (saveGroupOrders()) {
                                          notice = ui::t("拼單已建立，代碼：", "Group created. Join code: ") + *code;
                                          created = true;
                                      } else {
                                          notice = groupOrderNotice();
                                      }
                                  }  // 鎖在這裡放掉，菜單會等使用者輸入
                                  if (created) {
                                      openGroupStoreMenu(actionIo);  // 建好就直接打開這家店的菜單選餐
                                  }
                              }) +
                              " " + store.name);
        }
        content.push_back("");
        content.push_back(ui::t("輸入 0 返回。", "Enter 0 to go back."));
        return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("建立拼單", "Create group order"));
    });
}

void runGroupItemsScreen(ui::Io& io, std::string& notice) {
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        notice = ui::t("請先登入顧客帳號。", "Log in to your customer account first.");
        return;
    }
    ui::runScreen(io, [&notice, studentId = user->studentId](ui::Hotkeys& keys) {
        refreshCartFiles();  // 每次重畫都重新讀檔：按鍵只記編號，不拿指標，重新讀檔是安全的
        ui::Block content;
        if (!notice.empty()) {
            content.push_back(ui::paint(notice, ui::color::GRAY));
            content.push_back("");
        }
        const GroupOrder* group = groupOrders().forStudent(studentId);
        if (group == nullptr) {
            content.push_back(ui::t("你目前不在拼單中。", "You are not in a group order."));
            return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("我的拼單餐點", "My group items"));
        }
        bool hasItems = false;
        for (const GroupOrderLine& groupLine : group->items) {
            if (groupLine.studentId != studentId) {
                continue;
            }
            hasItems = true;
            const common::MenuItem* item = menu::catalog().findItem(groupLine.itemId);
            const std::string label = item == nullptr
                                          ? ui::t("不可用餐點編號 ", "Unavailable item #") +
                                                std::to_string(groupLine.itemId)
                                          : item->name;
            content.push_back(keys.add([&notice, itemId = groupLine.itemId,
                                        studentId](ui::Io& actionIo) {
                                  const int stock = availableStock(itemId);
                                  const int maximum = stock < 0 ? MAX_ITEM_QUANTITY : std::min(stock, MAX_ITEM_QUANTITY);
                                  if (maximum == 0) {
                                      notice = groupOrderResultMessage(GroupOrderResult::SoldOut);
                                      return;
                                  }
                                  const auto quantity = ui::readInt(
                                      actionIo,
                                      ui::t("輸入拼單份數 > ", "Enter the group quantity > "),
                                      1, maximum);
                                  if (!quantity) {
                                      return;
                                  }
                                  const auto locks = lockCartFiles(notice);
                                  if (!locks) {
                                      return;
                                  }
                                  const GroupOrderResult result =
                                      groupOrders().setQuantity(studentId, itemId, *quantity, stock);
                                  if (result == GroupOrderResult::Ok && saveGroupOrders()) {
                                      notice = ui::t("拼單份數已更新。", "Group quantity updated.");
                                  } else {
                                      notice = result == GroupOrderResult::Ok
                                                   ? groupOrderNotice()
                                                   : groupOrderResultMessage(result);
                                  }
                              }) +
                              " " + label + " ×" + std::to_string(groupLine.quantity) + "  " +
                              keys.add([&notice, itemId = groupLine.itemId,
                                        studentId](ui::Io&) {
                                  const auto locks = lockCartFiles(notice);
                                  if (!locks) {
                                      return;
                                  }
                                  if (!groupOrders().removeItem(studentId, itemId)) {
                                      notice = groupOrderResultMessage(GroupOrderResult::ItemNotFound);
                                  } else if (saveGroupOrders()) {
                                      notice = ui::t("已移除拼單餐點。", "Group item removed.");
                                  } else {
                                      notice = groupOrderNotice();
                                  }
                              }) +
                              " " + ui::t("移除", "Remove"));
        }
        if (!hasItems) {
            content.push_back(ui::t("你尚未加入餐點。", "You have not added any items."));
        }
        content.push_back("");
        content.push_back(ui::t("從菜單選餐後會加入這筆拼單，不會更動個人購物車。",
                                "Items chosen from the menu go to this group, not your personal cart."));
        return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("我的拼單餐點", "My group items"));
    });
}

void runGroupOrderScreen(ui::Io& io, std::string notice = {}) {
    if (!groupOrders().ready()) {
        io.out << ui::paint(groupOrderNotice(), ui::color::RED) << '\n';
        ui::waitEnter(io);
        return;
    }
    if (!groupOrderNotice().empty()) {
        notice = groupOrderNotice();
        groupOrderNotice().clear();
    }
    ui::runScreen(io, [&notice](ui::Hotkeys& keys) {
        refreshCartFiles();  // 每次重畫都重新讀檔，其他成員剛加入或加的餐點按 Enter 就看得到
        const common::User* user = account::currentUser();
        const GroupOrder* group = user == nullptr ? nullptr : groupOrders().forStudent(user->studentId);
        if (group != nullptr) {
            return renderGroupOrder(*group, keys, notice);
        }
        ui::Block content;
        if (!notice.empty()) {
            content.push_back(ui::paint(notice, ui::color::GRAY));
            content.push_back("");
        }
        content.push_back(ui::t("建立拼單後分享代碼，或輸入他人的代碼加入。",
                                "Create a group and share its code, or join with someone else's code."));
        content.push_back(keys.add([&notice](ui::Io& actionIo) {
                              runCreateGroupFlow(actionIo, notice);
                          }) +
                          " " + ui::t("建立拼單", "Create group order"));
        content.push_back(keys.add([&notice](ui::Io& actionIo) {
                              const auto code = ui::readLine(
                                  actionIo, ui::t("輸入 6 位數拼單代碼 > ", "Enter the 6-digit group code > "));
                              if (!code) {
                                  return;
                              }
                              bool joined = false;
                              {
                                  const auto locks = lockCartFiles(notice);
                                  if (!locks) {
                                      return;
                                  }
                                  const common::User* currentUser = account::currentUser();
                                  const GroupOrderResult result =
                                      currentUser == nullptr
                                          ? GroupOrderResult::NotParticipant
                                          : groupOrders().join(*code, currentUser->studentId);
                                  if (result == GroupOrderResult::Ok && saveGroupOrders()) {
                                      notice = ui::t("已加入拼單。", "You joined the group order.");
                                      joined = true;
                                  } else {
                                      notice = result == GroupOrderResult::Ok
                                                   ? groupOrderNotice()
                                                   : groupOrderResultMessage(result);
                                  }
                              }  // 鎖在這裡放掉，菜單會等使用者輸入
                              if (joined) {
                                  openGroupStoreMenu(actionIo);  // 加入後直接打開這筆拼單那家店的菜單
                              }
                          }) +
                          " " + ui::t("輸入代碼加入", "Join with a code"));
        return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("👥 多人拼單", "👥 Group order"));
    });
}

void runCartScreen(ui::Io& io, CustomerCart& customerCart, std::string notice = {}) {
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        return renderCart(customerCart, keys, notice);
    });
}

void runCheckoutScreen(ui::Io& io, CustomerCart& customerCart, std::string notice) {
    if (customerCart.cart.empty()) {
        ui::runScreen(io, [](ui::Hotkeys&) {
            return ui::box({ui::t("購物車目前是空的，請先從菜單選餐。", "Your cart is empty. Choose items from a menu.")},
                           64, ui::color::LINE, ui::t("結帳明細", "Checkout"));
        });
        return;
    }

    int tipAmount = 0;
    bool tipSelected = false;
    std::map<int, std::string> notes;  // 店家編號 → 給那家店的備註，離開結帳畫面就不留
    // 用共用的畫面迴圈：直接按 Enter 重新整理、輸入 ~ 回首頁都跟其他畫面一樣；
    // 付款完成後（購物車清空）同一頁改顯示付款結果，按 0 離開
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        if (customerCart.cart.empty()) {
            ui::Block content;
            if (!notice.empty()) {
                content.push_back(ui::paint(notice, ui::color::GRAY));
                content.push_back("");
            }
            content.push_back(ui::t("本次結帳已完成。", "Checkout is complete."));
            return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("付款結果", "Payment result"));
        }
        ui::Block screen = renderCheckout(customerCart, keys, notice, tipAmount, tipSelected, notes);
        notice.clear();
        return screen;
    });
}

void publishAbandonedMeal(ui::Io& io, std::string& notice) {
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        notice = ui::t("請先登入顧客帳號。", "Log in to your customer account first.");
        return;
    }
    if (!abandonedMealsStorageReady()) {
        notice = abandonedMealsNotice();
        return;
    }
    // 每月最多刊登 MAX_ABANDONED_MEALS_PER_MONTH 份：先擋下來，不讓顧客選完餐點才發現不能刊登
    if (abandonedMeals().publishedInMonth(user->studentId, currentYearMonth()) >= MAX_ABANDONED_MEALS_PER_MONTH) {
        notice = monthlyLimitNotice();
        return;
    }

    // 只能刊登自己訂過、店家已接單的餐點（條件見 listableMeals），不能從菜單隨便挑一個
    refreshListingSources();
    const std::vector<ListableMeal> meals = listableMeals(user->studentId);
    if (meals.empty()) {
        notice = ui::t("目前沒有可以刊登的餐點：只能刊登自己今天的訂單裡、店家已接單的餐點；"
                       "每份只能刊登一次，有客訴或退款申請的訂單不能刊登。",
                       "Nothing to list: you can only list meals from your own orders placed today that the "
                       "restaurant has accepted. Each portion can be listed once; orders with a complaint or "
                       "refund request cannot be listed.");
        return;
    }
    io.out << ui::t("選擇要刊登的餐點（來自你今天的訂單，訂單 # 是店家訂單編號）：\n",
                    "Choose a meal from today's orders (order # = store order number):\n");
    for (std::size_t index = 0; index < meals.size(); ++index) {
        const ListableMeal& meal = meals[index];
        io.out << index + 1 << ". " << meal.storeName << "｜" << meal.itemName << "  " << money(meal.unitPrice)
               << ui::t("（訂單 #", " (order #") << meal.storeOrderId << ui::t("，還可以刊登 ", ", ")
               << meal.remaining << ui::t(" 份）", " left to list)") << '\n';
    }
    const auto choice = ui::readInt(io, ui::t("餐點編號（0 返回）> ", "Meal number (0 back) > "), 0,
                                    static_cast<int>(meals.size()));
    if (!choice || *choice == 0) {
        return;
    }
    // 按鍵只記編號：等使用者輸入的期間資料可能被另一個視窗改掉，鎖內再用編號重新找
    const int storeOrderId = meals[static_cast<std::size_t>(*choice - 1)].storeOrderId;
    const int itemId = meals[static_cast<std::size_t>(*choice - 1)].itemId;
    const auto confirmed =
        ui::readInt(io, ui::t("確認這份餐點不再需要？（1 刊登，0 取消）> ",
                         "Confirm you no longer need this meal? (1 list, 0 cancel) > "),
                0, 1);
    if (!confirmed || *confirmed != 1) {
        return;
    }

    refreshListingSources();  // 先重讀訂單和客訴（各自短暫上鎖就放掉），不會跟購物車的鎖疊在一起
    const auto locks = lockCartFiles(notice);
    if (!locks) {
        return;
    }
    // 鎖內重讀過棄單資料了，再算一次：另一個視窗可能剛用掉這個月的次數、剛刊登了同一份餐點
    const std::string now = schedule::formatTime(schedule::nowTaipei());
    if (abandonedMeals().publishedInMonth(user->studentId, now.substr(0, 7)) >= MAX_ABANDONED_MEALS_PER_MONTH) {
        notice = monthlyLimitNotice();
        return;
    }
    const std::vector<ListableMeal> latest = listableMeals(user->studentId);
    const auto meal = std::find_if(latest.begin(), latest.end(), [&](const ListableMeal& candidate) {
        return candidate.storeOrderId == storeOrderId && candidate.itemId == itemId;
    });
    if (meal == latest.end()) {
        notice = ui::t("這份餐點已經不能刊登（可能已經刊登過、訂單有客訴或已經不是今天的訂單）。",
                       "This meal can no longer be listed (already listed, complained about, or not from today).");
        return;
    }
    const auto offerId = abandonedMeals().publish(user->studentId, meal->storeId, meal->storeName, meal->itemId,
                                                   meal->itemName, meal->unitPrice, now, meal->storeOrderId,
                                                   meal->quantity);
    if (!offerId) {
        notice = ui::t("無法建立棄單餐點刊登。", "Could not create the abandoned-meal listing.");
        return;
    }
    if (!saveAbandonedMeals()) {
        abandonedMeals().remove(*offerId, user->studentId);
        notice = abandonedMealsNotice();
        return;
    }
    const int left =
        MAX_ABANDONED_MEALS_PER_MONTH - abandonedMeals().publishedInMonth(user->studentId, now.substr(0, 7));
    notice = ui::t("餐點已刊登：", "Meal listed: ") + meal->storeName + "｜" + meal->itemName +
              ui::t("，售價 ", ", price ") + money(abandonedMealPrice(meal->unitPrice)) +
              ui::t("（原價 8 折）。", " (80% of the original price).") +
              ui::t("本月還可以刊登 ", " Listings left this month: ") + std::to_string(left) + ui::t(" 次。", ".");
}

void purchaseAbandonedMeal(ui::Io& io, CustomerCart& customerCart, int offerId, std::string& notice) {
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        notice = ui::t("請先登入顧客帳號。", "Log in to your customer account first.");
        return;
    }
    const AbandonedMealOffer* offer = abandonedMeals().find(offerId);
    if (offer == nullptr) {
        notice = abandonedMealResultMessage(AbandonedMealResult::NotFound);
        return;
    }
    if (offer->sellerStudentId == user->studentId) {
        notice = abandonedMealResultMessage(AbandonedMealResult::OwnOffer);
        return;
    }
    if (!offer->available()) {
        notice = abandonedMealResultMessage(AbandonedMealResult::NotAvailable);
        return;
    }
    if (std::any_of(customerCart.cart.items().begin(), customerCart.cart.items().end(),
                    [offerId](const CartLine& line) { return line.abandonedMealId == offerId; })) {
        notice = ui::t("這份餐點已在你的購物車中。", "This meal is already in your cart.");
        return;
    }

    const auto confirmed =
        ui::readInt(io, ui::t("加入購物車並保留這份餐點？（1 確認，0 取消）> ",
                         "Add to cart and reserve this meal? (1 yes, 0 no) > "),
                0, 1);
    if (!confirmed || *confirmed != 1) {
        return;
    }

    const auto locks = lockCartFiles(notice);
    if (!locks) {
        return;
    }
    // 重新讀檔後之前的指標可能失效，而且另一個視窗可能剛買走：重新找一次
    offer = abandonedMeals().find(offerId);
    if (offer == nullptr) {
        notice = abandonedMealResultMessage(AbandonedMealResult::NotFound);
        return;
    }
    const CartLine line{offer->storeId, offer->storeName, offer->itemId, offer->itemName,
                        abandonedMealPrice(offer->originalPrice), 1, offer->id};
    const AbandonedMealResult result = abandonedMeals().purchase(offerId, user->studentId);
    if (result != AbandonedMealResult::Ok) {
        notice = abandonedMealResultMessage(result);
        return;
    }
    if (customerCart.cart.addItem(line) != CartChangeResult::Ok) {
        abandonedMeals().cancelPurchase(offerId, user->studentId);
        notice = ui::t("無法將棄單餐點加入購物車。", "Could not add the abandoned meal to the cart.");
        return;
    }
    if (!saveAbandonedMeals()) {
        customerCart.cart.removeItem(line.itemId, line.abandonedMealId);
        abandonedMeals().cancelPurchase(offerId, user->studentId);
        notice = abandonedMealsNotice();
        return;
    }
    if (!saveCustomerCarts()) {
        customerCart.cart.removeItem(line.itemId, line.abandonedMealId);
        abandonedMeals().cancelPurchase(offerId, user->studentId);
        if (!saveAbandonedMeals()) {
            notice = cartStorageNotice() + " " + abandonedMealsNotice();
            return;
        }
        notice = cartStorageNotice();
        return;
    }
    notice = ui::t("已加入購物車並保留此餐點，價格為 ", "Added to cart and reserved at ") +
             money(line.unitPrice) + ui::t("（原價 8 折）。", " (80% of the original price).");
}

ui::Block renderAbandonedMeals(CustomerCart& customerCart, ui::Hotkeys& keys,
                               std::string& notice) {
    ui::Block content;
    if (!notice.empty()) {
        content.push_back(ui::paint(notice, ui::color::GRAY));
        content.push_back("");
    }
    content.push_back(ui::t("顧客今天訂了、店家已接單但不再需要的餐點，依原價 8 折提供；加入購物車後會保留。",
                            "Meals customers ordered today but no longer need, at 80% of the original price."));
    content.push_back("");

    const common::User* user = account::currentUser();
    bool hasAvailableOffers = false;
    for (const AbandonedMealOffer& offer : abandonedMeals().offers()) {
        if (!offer.available()) {
            continue;
        }
        hasAvailableOffers = true;
        const std::string details =
            offer.storeName + "｜" + offer.itemName + "  " + money(offer.originalPrice) +
            " → " + ui::paint(money(abandonedMealPrice(offer.originalPrice)), ui::color::GREEN);
        if (user != nullptr && offer.sellerStudentId == user->studentId) {
            content.push_back(details + "  " + ui::t("（你的刊登）", "(your listing)"));
        } else {
            content.push_back(keys.add([&customerCart, &notice, offerId = offer.id](ui::Io& io) {
                                  purchaseAbandonedMeal(io, customerCart, offerId, notice);
                              }) +
                              " " + details);
        }
    }
    if (!hasAvailableOffers) {
        content.push_back(ui::t("目前沒有可購買的棄單餐點。", "No abandoned meals are currently available."));
    }

    content.push_back("");
    // 刊登按鈕後面顯示本月還剩幾次（每月最多 MAX_ABANDONED_MEALS_PER_MONTH 次，每月 1 日重新計算）
    const int used = user != nullptr ? abandonedMeals().publishedInMonth(user->studentId, currentYearMonth()) : 0;
    const int left = std::max(0, MAX_ABANDONED_MEALS_PER_MONTH - used);
    content.push_back(keys.add([&notice](ui::Io& io) {
                          publishAbandonedMeal(io, notice);
                      }) +
                      " " + ui::t("刊登我今天訂了但不需要的餐點", "List a meal I ordered today but no longer need") +
                      ui::paint(ui::t("（本月還可以刊登 ", " (") + std::to_string(left) + ui::t(" 次）", " left this month)"),
                                left > 0 ? ui::color::GRAY : ui::color::RED));
    return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("🍱 棄單餐點 8 折", "🍱 Prepared meals -20%"));
}

void runAbandonedMealsScreen(ui::Io& io, CustomerCart& customerCart) {
    std::string notice = abandonedMealsNotice();
    ui::runScreen(io, [&customerCart, &notice](ui::Hotkeys& keys) {
        refreshCartFiles();  // 每次重畫都重新讀檔，別人剛刊登或買走的餐點看得到；按鍵只記編號
        return renderAbandonedMeals(customerCart, keys, notice);
    });
}

void addSelectedMenuItem(ui::Io& io, CustomerCart& customerCart, const std::string& selection) {
    const std::string storageNotice = takeCartStorageNotice();
    const common::Store* store = nullptr;
    std::size_t storePrefixSize = 0;
    for (const common::Store& candidate : menu::catalog().stores()) {
        const std::string prefix = candidate.name + "｜";
        if (selection.rfind(prefix, 0) == 0 && prefix.size() > storePrefixSize) {
            store = &candidate;
            storePrefixSize = prefix.size();
        }
    }
    if (store == nullptr) {
        runCartScreen(io, customerCart, storageNotice);
        return;
    }
    const std::string itemName = selection.substr(storePrefixSize);
    for (const common::MenuItem& item : store->items) {
        if (item.name != itemName) {
            continue;
        }
        const common::User* user = account::currentUser();
        if (user != nullptr && !groupOrders().ready()) {
            runGroupOrderScreen(io, groupOrderNotice());
            return;
        }
        // 只在修改和存檔的這一段拿著鎖；打開下一個畫面（會等使用者輸入）之前先放掉
        std::string busyNotice;
        auto locks = lockCartFiles(busyNotice);
        if (!locks) {
            ui::runScreen(io, [&customerCart, &busyNotice](ui::Hotkeys& keys) {
                return renderCart(customerCart, keys, busyNotice);
            });
            return;
        }
        const GroupOrder* group = user == nullptr ? nullptr : groupOrders().forStudent(user->studentId);
        // 拼單已由發起人結帳：不再算在拼單中，餐點照一般購物車加；同一家店時說明為什麼沒進拼單
        const bool lockedGroupStore = group != nullptr && group->checkedOut && group->storeId == store->id;
        if (group != nullptr && !group->checkedOut) {
            std::string notice;
            const GroupOrderResult result =
                groupOrders().addItem(user->studentId, store->id, item.id, 1, item.stock);
            if (result == GroupOrderResult::Ok) {
                if (saveGroupOrders()) {
                    notice = ui::t("已加入拼單。", "Added to the group order.");
                } else {
                    notice = groupOrderNotice();
                }
            } else {
                notice = groupOrderResultMessage(result);
            }
            locks.reset();
            runGroupOrderScreen(io, notice);
            return;
        }
        const CartLine line{store->id, store->name, item.id, item.name, item.price, 1};
        const CartChangeResult result = customerCart.cart.addItem(line, item.stock);
        std::string notice = storageNotice;
        if (lockedGroupStore) {
            if (!notice.empty()) {
                notice += " ";
            }
            notice += ui::t("這筆拼單已由發起人結帳，不能再加餐點。", "This group was already checked out, ");
        }
        switch (result) {
            case CartChangeResult::Ok:
                if (!notice.empty()) {
                    notice += " ";
                }
                notice += lockedGroupStore ? ui::t("已改加入你自己的購物車。", "so the item was added to your own cart.")
                                           : ui::t("已加入購物車。", "Added to cart.");
                if (!saveCustomerCarts()) {
                    notice += " " + cartStorageNotice();
                }
                break;
            case CartChangeResult::SoldOut:
                if (!notice.empty()) {
                    notice += " ";
                }
                notice += ui::t("這道餐點已售完。", "This item is sold out.");
                break;
            case CartChangeResult::InsufficientStock:
                if (!notice.empty()) {
                    notice += " ";
                }
                notice += ui::t("份數已達目前庫存。", "The cart quantity has reached available stock.");
                break;
            case CartChangeResult::QuantityOverflow:
                if (!notice.empty()) {
                    notice += " ";
                }
                notice += ui::t("每道餐點最多 " + std::to_string(MAX_ITEM_QUANTITY) + " 份。", "Each item is limited to " + std::to_string(MAX_ITEM_QUANTITY) + ".");
                break;
            case CartChangeResult::InvalidItem:
            case CartChangeResult::ItemNotFound:
                if (!notice.empty()) {
                    notice += " ";
                }
                notice += ui::t("餐點資料無效，無法加入。", "Invalid item; unable to add it.");
                break;
        }
        locks.reset();
        ui::runScreen(io, [&customerCart, &notice](ui::Hotkeys& keys) {
            return renderCart(customerCart, keys, notice);
        });
        return;
    }
    runCartScreen(io, customerCart, storageNotice);
}

void openCartFeature(ui::Io& io) {
    CustomerCart* customerCart = currentCart();
    if (customerCart == nullptr) {
        io.out << ui::paint(ui::t("請先登入顧客帳號再使用購物車。", "Log in to use the cart."),
                            ui::color::RED)
               << '\n';
        ui::waitEnter(io);
        return;
    }
    refreshMenuPrices();
    addSelectedMenuItem(io, *customerCart, ui::selectedItem());
}

void openPersonalCheckoutFeature(ui::Io& io) {
    CustomerCart* customerCart = currentCart();
    if (customerCart == nullptr) {
        io.out << ui::paint(ui::t("請先登入顧客帳號再查看結帳明細。", "Log in to view checkout."),
                            ui::color::RED)
               << '\n';
        ui::waitEnter(io);
        return;
    }
    refreshMenuPrices();
    runCheckoutScreen(io, *customerCart, takeCartStorageNotice());
}

void openCheckoutFeature(ui::Io& io) {
    refreshCartFiles();  // 進入時重新讀檔：看得到剛被別人加進拼單的狀態
    const common::User* user = account::currentUser();
    const GroupOrder* group = user == nullptr ? nullptr : groupOrders().forStudent(user->studentId);
    // 拼單已由發起人結帳：發起人和成員都不再算在拼單中，結帳走自己的購物車；還沒結帳的拼單才看拼單狀態
    if (group != nullptr && !group->checkedOut) {
        runGroupOrderScreen(io);
        return;
    }
    openPersonalCheckoutFeature(io);
}

void openAbandonedDeals(ui::Io& io) {
    CustomerCart* customerCart = currentCart();
    if (customerCart == nullptr) {
        io.out << ui::paint(ui::t("請先登入顧客帳號再查看棄單餐點。",
                                  "Log in to browse abandoned meals."),
                            ui::color::RED)
               << '\n';
        ui::waitEnter(io);
        return;
    }
    if (!abandonedMealsStorageReady()) {
        io.out << ui::paint(abandonedMealsNotice(), ui::color::RED) << '\n';
        ui::waitEnter(io);
        return;
    }
    runAbandonedMealsScreen(io, *customerCart);
}

void openGroupOrderFeature(ui::Io& io) {
    if (account::currentUser() == nullptr) {
        io.out << ui::paint(ui::t("請先登入顧客帳號再使用多人拼單。",
                                  "Log in to use group orders."),
                            ui::color::RED)
               << '\n';
        ui::waitEnter(io);
        return;
    }
    if (!groupOrders().ready()) {
        io.out << ui::paint(groupOrderNotice(), ui::color::RED) << '\n';
        ui::waitEnter(io);
        return;
    }
    runGroupOrderScreen(io);
}

}  // namespace

std::vector<DeliveryCharge> checkoutDeliveryCharges(const std::vector<CartLine>& items) {
    return deliveryCharges(items);
}

std::vector<Promotion> checkoutPromotions(const std::vector<CartLine>& items) {
    return availablePromotions(items);
}

std::string checkoutPricingError(PricingError error) {
    return pricingErrorMessage(error);
}

void registerCartFeatures(const std::filesystem::path& path, const std::filesystem::path& groupOrderPath,
                          const std::filesystem::path& abandonedMealPath) {
    cartDataPath() = path;
    groupOrdersDataPath() = groupOrderPath;
    abandonedMealsDataPath() = abandonedMealPath;
    loadAbandonedMeals();
    loadCustomerCarts();
    std::string groupLoadError;
    if (!groupOrders().load(groupOrderPath, groupLoadError)) {
        groupOrderNotice() = std::move(groupLoadError);
    } else {
        groupOrderNotice().clear();
    }
    // 畫首頁前、直接按 Enter 重新整理時重新讀購物車、拼單、棄單餐點（自己的購物車保留記憶體裡的）
    ui::addDataRefresher(refreshCartFiles);
    // 前台首頁底列「🛒 N 件 $金額」：ui 畫首頁前已經呼叫上面的 refreshCartFiles（safe_file 上鎖重讀），這裡只讀記憶體。
    // 金額用購物車頁「餐點小計」同一個算法（findBestPrice 的 itemSubtotal）
    ui::setCartSummaryProvider([]() -> ui::CartSummary {
        const common::User* user = account::currentUser();
        if (user == nullptr) {
            return {};
        }
        const auto found = customerCarts().find(user->studentId);  // 用 find：不要替沒有購物車的人新增一筆
        if (found == customerCarts().end() || found->second.cart.empty()) {
            return {};
        }
        const std::vector<CartLine>& items = found->second.cart.items();
        long long count = 0;
        for (const CartLine& line : items) {
            count += line.quantity;
        }
        const PricingResult pricing = findBestPrice(items, deliveryCharges(items), availablePromotions(items));
        ui::CartSummary summary;
        summary.items = static_cast<int>(std::min<long long>(count, std::numeric_limits<int>::max()));
        summary.total = pricing.quote ? std::optional<int>(pricing.quote->itemSubtotal) : std::nullopt;
        return summary;
    });
    ui::registerFeature(ui::Feature::Cart, openCartFeature);
    ui::registerFeature(ui::Feature::Discount, openPersonalCheckoutFeature);
    ui::registerFeature(ui::Feature::PlaceOrder, openCheckoutFeature);
    ui::registerFeature(ui::Feature::AbandonedDeals, openAbandonedDeals);
    ui::registerFeature(ui::Feature::MergeOrder, openGroupOrderFeature);
}

CartImportResult addCurrentMenuItems(const std::vector<CartLine>& items) {
    CartImportResult result;
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        result.error = ui::t("請先登入顧客帳號。", "Log in to your customer account first.");
        return result;
    }
    if (!cartStorageReady()) {
        result.error = cartStorageNotice();
        return result;
    }

    struct RequestedItems {
        CartLine line;
        std::vector<CartLine> originals;
        bool invalid = false;
    };
    std::map<std::pair<int, int>, RequestedItems> requested;
    for (const CartLine& line : items) {
        const auto key = std::make_pair(line.storeId, line.itemId);
        RequestedItems& group = requested[key];
        group.originals.push_back(line);
        if (line.storeId <= 0 || line.itemId <= 0 || line.quantity <= 0 ||
            line.quantity > std::numeric_limits<int>::max() - group.line.quantity) {
            group.invalid = true;
            continue;
        }
        if (group.line.quantity == 0) {
            group.line.storeId = line.storeId;
            group.line.itemId = line.itemId;
        }
        group.line.quantity += line.quantity;
    }

    const auto locks = lockCartFiles(result.error);
    if (!locks) {
        return result;
    }
    CustomerCart& customerCart = customerCarts()[user->studentId];
    const Cart previousCart = customerCart.cart;
    for (const auto& [key, group] : requested) {
        const common::Store* store = menu::catalog().findStore(key.first);
        if (group.invalid || store == nullptr) {
            result.skipped.insert(result.skipped.end(), group.originals.begin(), group.originals.end());
            continue;
        }
        const auto foundItem = std::find_if(store->items.begin(), store->items.end(),
                                            [itemId = key.second](const common::MenuItem& item) {
                                                return item.id == itemId;
                                            });
        if (foundItem == store->items.end() || foundItem->stock == 0) {
            result.skipped.insert(result.skipped.end(), group.originals.begin(), group.originals.end());
            continue;
        }
        const CartLine currentLine{store->id, store->name, foundItem->id, foundItem->name, foundItem->price,
                                   group.line.quantity, 0};
        if (customerCart.cart.addItem(currentLine, foundItem->stock) != CartChangeResult::Ok) {
            result.skipped.insert(result.skipped.end(), group.originals.begin(), group.originals.end());
            continue;
        }
        result.added.push_back(currentLine);
    }

    if (!result.added.empty() && !saveCustomerCarts()) {
        customerCart.cart = previousCart;
        result.added.clear();
        result.error = cartStorageNotice();
    }
    return result;
}

}  // namespace cart
