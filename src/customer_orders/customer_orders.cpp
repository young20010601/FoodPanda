#include "customer_orders/customer_orders.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <system_error>
#include <utility>

#include "account/account.h"
#include "common/input.h"
#include "common/safe_file.h"
#include "complaint/complaint.h"
#include "menu/menu.h"

namespace customer_orders {

namespace {

constexpr char SEPARATOR = '|';
constexpr const char* FILE_HEADER = "CUSTOMER_ORDERS";
// 另一個視窗拿著鎖太久（8 秒）時的訊息
constexpr const char* BUSY_MESSAGE = "訂單資料正在被另一個視窗使用，存檔失敗，請再試一次。";
constexpr std::size_t ORDER_FIELDS = 12;
constexpr std::size_t STORE_ORDER_FIELDS = 12;
constexpr std::size_t ITEM_FIELDS = 6;
constexpr std::size_t BUDGET_FIELDS = 3;
constexpr std::size_t RESALE_FIELDS = 8;

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream input(line);
    while (std::getline(input, field, SEPARATOR)) {
        fields.push_back(field);
    }
    if (!line.empty() && line.back() == SEPARATOR) {
        fields.emplace_back();
    }
    return fields;
}

bool parseInt(const std::string& text, int& value) {
    const std::optional<int> parsed = common::parseInt(text);
    if (!parsed) {
        return false;
    }
    value = *parsed;
    return true;
}

bool addAmount(int amount, int& total) {
    if (amount < 0 || total > std::numeric_limits<int>::max() - amount) {
        return false;
    }
    total += amount;
    return true;
}

bool lineSubtotal(const std::vector<OrderLine>& items, int& subtotal) {
    subtotal = 0;
    for (const OrderLine& item : items) {
        if (item.itemId <= 0 || !menu::isValidName(item.itemName) || item.unitPrice <= 0 || item.quantity <= 0 ||
            item.unitPrice > std::numeric_limits<int>::max() / item.quantity ||
            !addAmount(item.unitPrice * item.quantity, subtotal)) {
            return false;
        }
    }
    return !items.empty();
}

bool validStoreOrder(const StoreOrder& store, std::string& error) {
    int subtotal = 0;
    if (store.id <= 0 || store.storeId <= 0 || !menu::isValidName(store.storeName) ||
        !lineSubtotal(store.items, subtotal) || subtotal != store.itemSubtotal || store.deliveryFee < 0 ||
        store.deliveryPayable < 0 || store.deliveryPayable > store.deliveryFee || store.itemDiscount < 0 ||
        store.itemDiscount > store.itemSubtotal || store.tip < 0 || store.totalPaid < 0) {
        error = "店家訂單明細或金額不正確。";
        return false;
    }

    int total = store.itemSubtotal - store.itemDiscount;
    if (!addAmount(store.deliveryPayable, total) || !addAmount(store.tip, total) || total != store.totalPaid) {
        error = "店家訂單實付金額與明細不一致。";
        return false;
    }
    return true;
}

bool validOrder(const OrderRecord& order, std::string& error) {
    if (order.id <= 0 || !account::isValidStudentId(order.studentId) ||
        !schedule::parseTime(order.orderedAt).has_value() || order.stores.empty() || order.itemSubtotal < 0 ||
        order.deliveryFee < 0 || order.itemDiscount < 0 || order.deliveryDiscount < 0 || order.tip < 0 ||
        order.totalPaid < 0) {
        error = "訂單資料格式不正確。";
        return false;
    }
    if (order.paymentMethod != payment::PaymentMethod::Cash &&
        order.paymentMethod != payment::PaymentMethod::CreditCard) {
        error = "訂單付款方式不正確。";
        return false;
    }

    std::set<int> storeIds;
    int itemSubtotal = 0;
    int deliveryFee = 0;
    int itemDiscount = 0;
    int deliveryDiscount = 0;
    int tip = 0;
    int totalPaid = 0;
    for (const StoreOrder& store : order.stores) {
        std::string storeError;
        if (!validStoreOrder(store, storeError) || !storeIds.insert(store.storeId).second) {
            error = storeError.empty() ? "訂單中的店家重複。" : std::move(storeError);
            return false;
        }
        if (!addAmount(store.itemSubtotal, itemSubtotal) || !addAmount(store.deliveryFee, deliveryFee) ||
            !addAmount(store.itemDiscount, itemDiscount) ||
            !addAmount(store.deliveryFee - store.deliveryPayable, deliveryDiscount) || !addAmount(store.tip, tip) ||
            !addAmount(store.totalPaid, totalPaid)) {
            error = "訂單金額超出可計算範圍。";
            return false;
        }
    }
    if (itemSubtotal != order.itemSubtotal || deliveryFee != order.deliveryFee ||
        itemDiscount != order.itemDiscount || deliveryDiscount != order.deliveryDiscount || tip != order.tip ||
        totalPaid != order.totalPaid) {
        error = "整筆訂單金額與逐店明細不一致。";
        return false;
    }

    int originalTotal = order.itemSubtotal;
    if (!addAmount(order.deliveryFee, originalTotal)) {
        error = "訂單原價超出可計算範圍。";
        return false;
    }
    int discount = order.itemDiscount;
    if (!addAmount(order.deliveryDiscount, discount) || discount > originalTotal) {
        error = "訂單折扣金額不正確。";
        return false;
    }
    int expectedTotal = originalTotal - discount;
    if (!addAmount(order.tip, expectedTotal) || expectedTotal != order.totalPaid) {
        error = "訂單總額與付款金額不一致。";
        return false;
    }
    return true;
}

std::string paymentMethodText(payment::PaymentMethod method) {
    return method == payment::PaymentMethod::Cash ? "CASH" : "CARD";
}

bool parsePaymentMethod(const std::string& text, payment::PaymentMethod& method) {
    if (text == "CASH") {
        method = payment::PaymentMethod::Cash;
        return true;
    }
    if (text == "CARD") {
        method = payment::PaymentMethod::CreditCard;
        return true;
    }
    return false;
}

std::string orderStatusText(OrderStatus status) {
    switch (status) {
        case OrderStatus::Paid: return "PAID";
        case OrderStatus::Delivering: return "DELIVERING";
        case OrderStatus::Completed: return "COMPLETED";
        case OrderStatus::Cancelled: return "CANCELLED";
    }
    return "";
}

bool parseOrderStatus(const std::string& text, OrderStatus& status) {
    if (text == "PAID") {
        status = OrderStatus::Paid;
        return true;
    }
    if (text == "COMPLETED") {
        status = OrderStatus::Completed;
        return true;
    }
    if (text == "DELIVERING") {
        status = OrderStatus::Delivering;
        return true;
    }
    if (text == "CANCELLED") {
        status = OrderStatus::Cancelled;
        return true;
    }
    return false;
}

bool parseOrder(const std::vector<std::string>& fields, OrderRecord& order, int& storeCount) {
    if (fields.size() != ORDER_FIELDS || fields[0] != "O" || !parseInt(fields[1], order.id) ||
        !parseInt(fields[5], order.itemSubtotal) || !parseInt(fields[6], order.deliveryFee) ||
        !parseInt(fields[7], order.itemDiscount) || !parseInt(fields[8], order.deliveryDiscount) ||
        !parseInt(fields[9], order.tip) || !parseInt(fields[10], order.totalPaid) ||
        !parseInt(fields[11], storeCount) || !parsePaymentMethod(fields[4], order.paymentMethod)) {
        return false;
    }
    order.studentId = fields[2];
    order.orderedAt = fields[3];
    return order.id > 0 && storeCount > 0;
}

bool parseStoreOrder(const std::vector<std::string>& fields, int& orderId, StoreOrder& store) {
    // 第 13 欄「開始外送時間」是後來加的，舊資料只有 12 欄
    if ((fields.size() != STORE_ORDER_FIELDS && fields.size() != STORE_ORDER_FIELDS + 1) || fields[0] != "S" ||
        !parseInt(fields[1], orderId) ||
        !parseInt(fields[2], store.id) || !parseInt(fields[3], store.storeId) ||
        !parseInt(fields[5], store.itemSubtotal) || !parseInt(fields[6], store.deliveryFee) ||
        !parseInt(fields[7], store.deliveryPayable) || !parseInt(fields[8], store.itemDiscount) ||
        !parseInt(fields[9], store.tip) || !parseInt(fields[10], store.totalPaid) ||
        !parseOrderStatus(fields[11], store.status)) {
        return false;
    }
    store.storeName = fields[4];
    if (fields.size() > STORE_ORDER_FIELDS) {
        store.deliveringAt = fields[STORE_ORDER_FIELDS];
        if (!schedule::parseTime(store.deliveringAt)) {
            return false;
        }
    }
    return orderId > 0 && store.id > 0 && store.storeId > 0;
}

bool parseItem(const std::vector<std::string>& fields, int& storeOrderId, OrderLine& item) {
    if (fields.size() != ITEM_FIELDS || fields[0] != "L" || !parseInt(fields[1], storeOrderId) ||
        !parseInt(fields[2], item.itemId) || !parseInt(fields[4], item.unitPrice) ||
        !parseInt(fields[5], item.quantity)) {
        return false;
    }
    item.itemName = fields[3];
    return storeOrderId > 0;
}

bool validResale(const ResaleRecord& resale) {
    return resale.abandonedMealId > 0 && account::isValidStudentId(resale.buyerStudentId) &&
           account::isValidStudentId(resale.sellerStudentId) && resale.buyerStudentId != resale.sellerStudentId &&
           schedule::parseTime(resale.soldAt).has_value() && menu::isValidName(resale.storeName) &&
           menu::isValidName(resale.itemName) && resale.amount > 0;
}

bool parseResale(const std::vector<std::string>& fields, ResaleRecord& resale) {
    if (fields.size() != RESALE_FIELDS || fields[0] != "R" || !parseInt(fields[1], resale.abandonedMealId) ||
        !parseInt(fields[5], resale.amount)) {
        return false;
    }
    resale.buyerStudentId = fields[2];
    resale.sellerStudentId = fields[3];
    resale.soldAt = fields[4];
    resale.storeName = fields[6];
    resale.itemName = fields[7];
    return validResale(resale);
}

bool writeOrder(std::ostream& output, const OrderRecord& order) {
    output << "O|" << order.id << '|' << order.studentId << '|' << order.orderedAt << '|'
           << paymentMethodText(order.paymentMethod) << '|' << order.itemSubtotal << '|' << order.deliveryFee << '|'
           << order.itemDiscount << '|' << order.deliveryDiscount << '|' << order.tip << '|' << order.totalPaid << '|'
           << order.stores.size() << '\n';
    for (const StoreOrder& store : order.stores) {
        output << "S|" << order.id << '|' << store.id << '|' << store.storeId << '|' << store.storeName << '|'
               << store.itemSubtotal << '|' << store.deliveryFee << '|' << store.deliveryPayable << '|'
               << store.itemDiscount << '|' << store.tip << '|' << store.totalPaid << '|'
               << orderStatusText(store.status);
        if (!store.deliveringAt.empty()) {
            output << '|' << store.deliveringAt;
        }
        output << '\n';
        for (const OrderLine& item : store.items) {
            output << "L|" << store.id << '|' << item.itemId << '|' << item.itemName << '|' << item.unitPrice << '|'
                   << item.quantity << '\n';
        }
    }
    return static_cast<bool>(output);
}

}  // namespace

OrderStore& orders() {
    static OrderStore store;
    return store;
}

bool OrderStore::load(const std::filesystem::path& path, std::string& error) {
    path_ = path;
    common::retire(orders_);  // 畫面可能還拿著舊訂單的指標：留到回首頁才釋放
    orders_.clear();
    monthlyBudgets_.clear();
    resales_.clear();
    nextId_ = 1;
    ready_ = false;
    error.clear();

    std::error_code fileError;
    const bool exists = std::filesystem::exists(path_, fileError);
    if (fileError) {
        error = "無法檢查顧客訂單資料檔：" + fileError.message();
        return false;
    }
    if (!exists) {
        ready_ = true;
        if (!save(error)) {
            ready_ = false;
            return false;
        }
        return true;
    }

    // 快照要在解析之前讀：檔案剛好被另一個視窗換掉時，快照只會比解析的資料舊（下次多重新讀一次），不會比較新而漏讀
    const std::string snapshot = common::readFile(path_).value_or("");
    std::ifstream input(path_, std::ios::binary);
    if (!input) {
        error = "無法讀取顧客訂單資料檔。";
        return false;
    }
    std::string line;
    if (!std::getline(input, line)) {
        if (input.eof()) {
            ready_ = true;
            return true;
        }
        error = "讀取顧客訂單資料檔失敗。";
        return false;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    const std::vector<std::string> header = split(line);
    int nextId = 0;
    if (header.size() != 3 || header[0] != FILE_HEADER || header[1] != "1" ||
        !parseInt(header[2], nextId) || nextId <= 0) {
        error = "顧客訂單資料檔標題格式錯誤。";
        return false;
    }

    std::vector<OrderRecord> parsedOrders;
    std::map<int, std::size_t> orderIndexes;
    std::map<int, std::pair<std::size_t, std::size_t>> storeIndexes;
    std::map<int, std::size_t> expectedStoreCounts;
    std::set<int> ids;
    std::map<std::string, int> parsedBudgets;
    std::vector<ResaleRecord> parsedResales;
    std::set<int> resaleMealIds;
    int maxId = 0;
    std::size_t lineNumber = 1;
    while (std::getline(input, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const std::vector<std::string> fields = split(line);
        bool valid = false;
        if (!fields.empty() && fields[0] == "O") {
            OrderRecord order;
            int storeCount = 0;
            valid = parseOrder(fields, order, storeCount) && account::isValidStudentId(order.studentId) &&
                    schedule::parseTime(order.orderedAt).has_value() && ids.insert(order.id).second;
            if (valid) {
                maxId = std::max(maxId, order.id);
                orderIndexes.emplace(order.id, parsedOrders.size());
                expectedStoreCounts.emplace(order.id, static_cast<std::size_t>(storeCount));
                parsedOrders.push_back(std::move(order));
            }
        } else if (!fields.empty() && fields[0] == "S") {
            StoreOrder store;
            int orderId = 0;
            valid = parseStoreOrder(fields, orderId, store) && orderIndexes.contains(orderId) &&
                    ids.insert(store.id).second;
            if (valid) {
                maxId = std::max(maxId, store.id);
                const std::size_t orderIndex = orderIndexes.at(orderId);
                std::vector<StoreOrder>& stores = parsedOrders[orderIndex].stores;
                stores.push_back(std::move(store));
                storeIndexes.emplace(stores.back().id, std::make_pair(orderIndex, stores.size() - 1));
            }
        } else if (!fields.empty() && fields[0] == "L") {
            OrderLine item;
            int storeOrderId = 0;
            valid = parseItem(fields, storeOrderId, item) && storeIndexes.contains(storeOrderId);
            if (valid) {
                const auto [orderIndex, storeIndex] = storeIndexes.at(storeOrderId);
                StoreOrder& store = parsedOrders[orderIndex].stores[storeIndex];
                valid = store.id == storeOrderId && menu::isValidName(item.itemName) && item.itemId > 0 &&
                        item.unitPrice > 0 && item.quantity > 0;
                if (valid) {
                    store.items.push_back(std::move(item));
                }
            }
        } else if (!fields.empty() && fields[0] == "R") {
            ResaleRecord resale;
            valid = parseResale(fields, resale) && resaleMealIds.insert(resale.abandonedMealId).second;
            if (valid) {
                parsedResales.push_back(std::move(resale));
            }
        } else if (!fields.empty() && fields[0] == "B") {
            int amount = 0;
            valid = fields.size() == BUDGET_FIELDS && account::isValidStudentId(fields[1]) &&
                    parseInt(fields[2], amount) && amount > 0 && !parsedBudgets.contains(fields[1]);
            if (valid) {
                parsedBudgets.emplace(fields[1], amount);
            }
        }

        if (!valid) {
            error = "顧客訂單資料檔第 " + std::to_string(lineNumber) + " 行格式錯誤。";
            return false;
        }
    }
    if (input.bad()) {
        error = "讀取顧客訂單資料檔失敗。";
        return false;
    }
    for (const OrderRecord& order : parsedOrders) {
        if (order.stores.size() != expectedStoreCounts.at(order.id) || !validOrder(order, error)) {
            if (error.empty()) {
                error = "顧客訂單的店家明細不完整。";
            }
            return false;
        }
    }
    if (nextId <= maxId) {
        error = "顧客訂單資料檔的下一個編號不正確。";
        return false;
    }

    orders_ = std::move(parsedOrders);
    monthlyBudgets_ = std::move(parsedBudgets);
    resales_ = std::move(parsedResales);
    nextId_ = nextId;
    ready_ = true;
    snapshot_ = snapshot;
    return true;
}

bool OrderStore::save(std::string& error) const {
    error.clear();
    if (!ready_) {
        error = "顧客訂單資料尚未成功載入。";
        return false;
    }
    std::error_code filesystemError;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), filesystemError);
        if (filesystemError) {
            error = "無法建立顧客訂單資料夾：" + filesystemError.message();
            return false;
        }
    }

    std::ostringstream output;
    output << FILE_HEADER << "|1|" << nextId_ << '\n';
    for (const OrderRecord& order : orders_) {
        if (!writeOrder(output, order)) {
            error = "寫入顧客訂單資料失敗。";
            return false;
        }
    }
    for (const auto& [studentId, amount] : monthlyBudgets_) {
        output << "B|" << studentId << '|' << amount << '\n';
    }
    for (const ResaleRecord& resale : resales_) {
        output << "R|" << resale.abandonedMealId << '|' << resale.buyerStudentId << '|' << resale.sellerStudentId
               << '|' << resale.soldAt << '|' << resale.amount << '|' << resale.storeName << '|' << resale.itemName
               << '\n';
    }
    // 先寫暫存檔再整個換掉，另一個視窗不會讀到寫一半的檔
    if (!common::writeFileAtomically(path_, output.str())) {
        error = "無法完成顧客訂單資料保存，存檔失敗，請再試一次。";
        return false;
    }
    snapshot_ = output.str();
    return true;
}

bool OrderStore::refresh(std::string& error) {
    error.clear();
    if (path_.empty()) {
        return ready_;
    }
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) {
        error = BUSY_MESSAGE;
        return false;
    }
    return reloadLocked(error);
}

bool OrderStore::reloadLocked(std::string& error) {
    const std::optional<std::string> current = common::readFile(path_);
    if (current && *current == snapshot_) {
        return true;  // 沒有別的視窗改過
    }
    OrderStore fresh;
    if (!fresh.load(path_, error)) {
        return false;
    }
    common::retire(orders_);  // 畫面可能還拿著舊訂單的指標：留到回首頁才釋放
    *this = std::move(fresh);
    return true;
}

std::optional<int> OrderStore::add(OrderRecord order, std::string& error) {
    error.clear();
    if (!ready_) {
        error = "顧客訂單資料尚未成功載入。";
        return std::nullopt;
    }
    // 上鎖後重新讀檔，改的是另一個視窗存完的最新資料，編號也在這之後才決定
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) {
        error = BUSY_MESSAGE;
        return std::nullopt;
    }
    if (!reloadLocked(error)) {
        return std::nullopt;
    }
    const std::size_t idsNeeded = order.stores.size() + 1;
    const std::size_t idsAvailable =
        static_cast<std::size_t>(std::numeric_limits<int>::max() - nextId_);
    if (idsNeeded > idsAvailable) {
        error = "顧客訂單編號已用完。";
        return std::nullopt;
    }

    const int oldNextId = nextId_;
    order.id = nextId_++;
    for (StoreOrder& store : order.stores) {
        store.id = nextId_++;
        store.status = OrderStatus::Paid;
    }
    if (!validOrder(order, error)) {
        nextId_ = oldNextId;
        return std::nullopt;
    }

    const int orderId = order.id;
    orders_.push_back(std::move(order));
    if (!save(error)) {
        orders_.pop_back();
        nextId_ = oldNextId;
        return std::nullopt;
    }
    return orderId;
}

bool OrderStore::markCompleted(int storeOrderId, const std::string& studentId, std::string& error) {
    return !studentId.empty() && completeStoreOrder(storeOrderId, studentId, 0, error);
}

bool OrderStore::markDeliveredByStore(int storeOrderId, int storeId, std::string& error) {
    return storeId > 0 && completeStoreOrder(storeOrderId, "", storeId, error);
}

bool OrderStore::completeStoreOrder(int storeOrderId, const std::string& studentId, int storeId,
                                    std::string& error) {
    error.clear();
    if (!ready_) {
        error = "顧客訂單資料尚未成功載入。";
        return false;
    }
    // 上鎖後重新讀檔，改的是另一個視窗存完的最新資料，編號也在這之後才決定
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) {
        error = BUSY_MESSAGE;
        return false;
    }
    if (!reloadLocked(error)) {
        return false;
    }
    for (OrderRecord& order : orders_) {
        for (StoreOrder& store : order.stores) {
            if (store.id != storeOrderId) {
                continue;
            }
            if ((!studentId.empty() && order.studentId != studentId) || (storeId != 0 && store.storeId != storeId)) {
                error = "找不到這筆顧客訂單。";
                return false;
            }
            if (store.status == OrderStatus::Cancelled) {
                error = "這筆訂單已經取消。";
                return false;
            }
            if (store.status == OrderStatus::Completed) {
                error = "這筆店家訂單已確認完成。";
                return false;
            }
            // 店家接單（外送中）之後才能確認收餐：還沒接單就完成的話，店家的待接訂單看不到這筆，餐點根本沒做
            if (store.status == OrderStatus::Paid) {
                error = "店家還沒接單，不能確認收餐。";
                return false;
            }
            const OrderStatus previousStatus = store.status;
            store.status = OrderStatus::Completed;
            if (!save(error)) {
                store.status = previousStatus;
                return false;
            }
            return true;
        }
    }
    error = "找不到這筆顧客訂單。";
    return false;
}

bool OrderStore::cancelByCustomer(int storeOrderId, const std::string& studentId, std::string& error) {
    return !studentId.empty() && cancelStoreOrder(storeOrderId, studentId, 0, error);
}

bool OrderStore::rejectByStore(int storeOrderId, int storeId, std::string& error) {
    return storeId > 0 && cancelStoreOrder(storeOrderId, "", storeId, error);
}

bool OrderStore::cancelStoreOrder(int storeOrderId, const std::string& studentId, int storeId, std::string& error) {
    error.clear();
    if (!ready_) {
        error = "顧客訂單資料尚未成功載入。";
        return false;
    }
    // 上鎖後重新讀檔：另一個視窗可能剛好接了這筆單，接過的單就不能取消
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) {
        error = BUSY_MESSAGE;
        return false;
    }
    if (!reloadLocked(error)) {
        return false;
    }
    for (OrderRecord& order : orders_) {
        for (StoreOrder& store : order.stores) {
            if (store.id != storeOrderId) {
                continue;
            }
            if ((!studentId.empty() && order.studentId != studentId) || (storeId != 0 && store.storeId != storeId)) {
                error = "找不到這筆訂單。";
                return false;
            }
            if (store.status != OrderStatus::Paid) {
                error = store.status == OrderStatus::Cancelled ? "這筆訂單已經取消。"
                                                               : "店家已接單，不能取消。";
                return false;
            }
            store.status = OrderStatus::Cancelled;
            if (!save(error)) {
                store.status = OrderStatus::Paid;
                return false;
            }
            return true;
        }
    }
    error = "找不到這筆訂單。";
    return false;
}

bool OrderStore::markDelivering(int storeOrderId, int storeId, std::string& error) {
    error.clear();
    if (!ready_) {
        error = "顧客訂單資料尚未成功載入。";
        return false;
    }
    // 上鎖後重新讀檔，改的是另一個視窗存完的最新資料，編號也在這之後才決定
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) {
        error = BUSY_MESSAGE;
        return false;
    }
    if (!reloadLocked(error)) {
        return false;
    }
    for (OrderRecord& order : orders_) {
        for (StoreOrder& store : order.stores) {
            if (store.id != storeOrderId) {
                continue;
            }
            if (store.storeId != storeId) {
                error = "這筆訂單不屬於目前店家。";
                return false;
            }
            if (store.status != OrderStatus::Paid) {
                error = store.status == OrderStatus::Delivering
                            ? "這筆訂單已在外送中。"
                            : "已完成的訂單不能開始外送。";
                return false;
            }
            store.status = OrderStatus::Delivering;
            store.deliveringAt = schedule::formatTime(schedule::nowTaipei());
            if (!save(error)) {
                store.status = OrderStatus::Paid;
                store.deliveringAt.clear();
                return false;
            }
            return true;
        }
    }
    error = "找不到這筆店家訂單。";
    return false;
}

bool OrderStore::recordResale(const ResaleRecord& resale, std::string& error) {
    error.clear();
    if (!ready_) {
        error = "顧客訂單資料尚未成功載入。";
        return false;
    }
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) {
        error = BUSY_MESSAGE;
        return false;
    }
    if (!reloadLocked(error)) {
        return false;
    }
    if (!validResale(resale)) {
        error = "棄單轉賣資料不正確。";
        return false;
    }
    // 鎖內重讀後才檢查：兩個視窗同時記同一份棄單，只有一筆會成功
    if (std::any_of(resales_.begin(), resales_.end(), [&resale](const ResaleRecord& existing) {
            return existing.abandonedMealId == resale.abandonedMealId;
        })) {
        error = "這份棄單已經轉賣過了。";
        return false;
    }
    resales_.push_back(resale);
    if (!save(error)) {
        resales_.pop_back();
        return false;
    }
    return true;
}

std::vector<const ResaleRecord*> OrderStore::resalesOf(const std::string& studentId) const {
    std::vector<const ResaleRecord*> result;
    for (auto it = resales_.rbegin(); it != resales_.rend(); ++it) {
        if (it->buyerStudentId == studentId || it->sellerStudentId == studentId) {
            result.push_back(&*it);
        }
    }
    return result;
}

bool OrderStore::setMonthlyBudget(const std::string& studentId, int amount, std::string& error) {
    error.clear();
    if (!ready_) {
        error = "顧客訂單資料尚未成功載入。";
        return false;
    }
    // 上鎖後重新讀檔，改的是另一個視窗存完的最新資料，編號也在這之後才決定
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) {
        error = BUSY_MESSAGE;
        return false;
    }
    if (!reloadLocked(error)) {
        return false;
    }
    if (!account::isValidStudentId(studentId) || amount <= 0) {
        error = "月餐費上限必須是正整數。";
        return false;
    }

    const auto existing = monthlyBudgets_.find(studentId);
    const std::optional<int> previous =
        existing == monthlyBudgets_.end() ? std::nullopt : std::optional<int>{existing->second};
    monthlyBudgets_[studentId] = amount;
    if (!save(error)) {
        if (previous) {
            monthlyBudgets_[studentId] = *previous;
        } else {
            monthlyBudgets_.erase(studentId);
        }
        return false;
    }
    return true;
}

std::vector<const OrderRecord*> OrderStore::of(const std::string& studentId) const {
    std::vector<const OrderRecord*> result;
    for (const OrderRecord& order : orders_) {
        if (order.studentId == studentId) {
            result.push_back(&order);
        }
    }
    std::sort(result.begin(), result.end(), [](const OrderRecord* left, const OrderRecord* right) {
        if (left->orderedAt != right->orderedAt) {
            return left->orderedAt > right->orderedAt;
        }
        return left->id > right->id;
    });
    return result;
}

std::vector<const OrderRecord*> OrderStore::ofStore(int storeId) const {
    std::vector<const OrderRecord*> result;
    for (const OrderRecord& order : orders_) {
        if (std::any_of(order.stores.begin(), order.stores.end(),
                        [storeId](const StoreOrder& store) { return store.storeId == storeId; })) {
            result.push_back(&order);
        }
    }
    std::sort(result.begin(), result.end(), [](const OrderRecord* left, const OrderRecord* right) {
        if (left->orderedAt != right->orderedAt) {
            return left->orderedAt > right->orderedAt;
        }
        return left->id > right->id;
    });
    return result;
}

const OrderRecord* OrderStore::find(int orderId) const {
    const auto found = std::find_if(orders_.begin(), orders_.end(),
                                    [orderId](const OrderRecord& order) { return order.id == orderId; });
    return found == orders_.end() ? nullptr : &*found;
}

const StoreOrder* OrderStore::findStoreOrder(int storeOrderId) const {
    for (const OrderRecord& order : orders_) {
        const auto found = std::find_if(order.stores.begin(), order.stores.end(),
                                        [storeOrderId](const StoreOrder& store) { return store.id == storeOrderId; });
        if (found != order.stores.end()) {
            return &*found;
        }
    }
    return nullptr;
}

std::optional<int> OrderStore::monthlyBudgetOf(const std::string& studentId) const {
    const auto found = monthlyBudgets_.find(studentId);
    return found == monthlyBudgets_.end() ? std::nullopt : std::optional<int>{found->second};
}

bool OrderStore::spendingSummary(const std::string& studentId, schedule::Minutes now,
                                 SpendingSummary& summary, std::string& error) const {
    summary = {};
    error.clear();
    const std::chrono::local_days today = std::chrono::floor<std::chrono::days>(now);
    const std::chrono::weekday weekday{today};
    const std::chrono::local_days weekStart =
        today - std::chrono::days{static_cast<int>(weekday.iso_encoding()) - 1};
    const std::chrono::local_days weekEnd = weekStart + std::chrono::days{7};
    const std::chrono::year_month_day date{today};
    const std::chrono::local_days monthStart{
        std::chrono::year_month_day{date.year(), date.month(), std::chrono::day{1}}};
    const std::chrono::local_days nextMonthStart{
        std::chrono::year_month_day{date.year(), date.month(), std::chrono::day{1}} + std::chrono::months{1}};

    for (const OrderRecord& order : orders_) {
        if (order.studentId != studentId) {
            continue;
        }
        const std::optional<schedule::Minutes> orderedAt = schedule::parseTime(order.orderedAt);
        if (!orderedAt) {
            error = "訂單日期格式錯誤，無法計算支出。";
            return false;
        }
        const std::chrono::local_days orderDay = std::chrono::floor<std::chrono::days>(*orderedAt);
        // 取消或拒單的店家金額已退回，不算支出；店家同意的客訴退款也扣掉（跟財務報表同一筆退款）
        int paid = order.totalPaid;
        for (const StoreOrder& store : order.stores) {
            if (store.status == OrderStatus::Cancelled) {
                paid -= store.totalPaid;
            } else {
                paid -= approvedRefund(store);
            }
        }
        if (orderDay == today && !addAmount(paid, summary.today)) {
            error = "今日支出超出可計算範圍。";
            return false;
        }
        if (orderDay >= weekStart && orderDay < weekEnd && !addAmount(paid, summary.thisWeek)) {
            error = "本週支出超出可計算範圍。";
            return false;
        }
        if (*orderedAt >= monthStart && *orderedAt < nextMonthStart &&
            !addAmount(paid, summary.thisMonth)) {
            error = "本月支出超出可計算範圍。";
            return false;
        }
    }
    // 棄單轉賣：買家多一筆支出；原顧客那筆當成退款扣掉（只扣到 0）
    SpendingSummary refunds;
    for (const ResaleRecord& resale : resales_) {
        const bool buyer = resale.buyerStudentId == studentId;
        if (!buyer && resale.sellerStudentId != studentId) {
            continue;
        }
        const std::optional<schedule::Minutes> soldAt = schedule::parseTime(resale.soldAt);
        if (!soldAt) {
            error = "棄單轉賣日期格式錯誤，無法計算支出。";
            return false;
        }
        SpendingSummary& target = buyer ? summary : refunds;
        const std::chrono::local_days day = std::chrono::floor<std::chrono::days>(*soldAt);
        if ((day == today && !addAmount(resale.amount, target.today)) ||
            (day >= weekStart && day < weekEnd && !addAmount(resale.amount, target.thisWeek)) ||
            (*soldAt >= monthStart && *soldAt < nextMonthStart && !addAmount(resale.amount, target.thisMonth))) {
            error = "棄單轉賣金額超出可計算範圍。";
            return false;
        }
    }
    summary.today = std::max(summary.today - refunds.today, 0);
    summary.thisWeek = std::max(summary.thisWeek - refunds.thisWeek, 0);
    summary.thisMonth = std::max(summary.thisMonth - refunds.thisMonth, 0);
    return true;
}

BudgetState OrderStore::budgetState(const std::string& studentId, int monthlySpending) const {
    const std::optional<int> budget = monthlyBudgetOf(studentId);
    if (!budget || monthlySpending < 0) {
        return BudgetState::NotSet;
    }
    if (monthlySpending >= *budget) {
        return BudgetState::LimitReached;
    }
    const std::int64_t warningThreshold =
        (static_cast<std::int64_t>(*budget) * 4 + 4) / 5;
    if (monthlySpending >= warningThreshold) {
        return BudgetState::NearLimit;
    }
    return BudgetState::WithinLimit;
}

std::vector<DeliveryEstimate> deliveryEstimates(
    const std::vector<const OrderRecord*>& orders,
    const DeliveryTimeEstimator& estimateMinutes) {
    std::vector<DeliveryEstimate> result;
    for (const OrderRecord* order : orders) {
        if (order == nullptr) {
            continue;
        }
        const std::optional<schedule::Minutes> orderedAt = schedule::parseTime(order->orderedAt);
        for (const StoreOrder& store : order->stores) {
            if (store.status != OrderStatus::Delivering) {
                continue;
            }
            DeliveryEstimate estimate{order->id, store.id, store.storeId, store.storeName, std::nullopt, {}};
            // 從店家接單（開始外送）時算起；舊資料沒有接單時間才用下單時間
            const std::optional<schedule::Minutes> startedAt =
                store.deliveringAt.empty() ? orderedAt : schedule::parseTime(store.deliveringAt);
            if (!startedAt) {
                estimate.error = "訂單時間格式錯誤，無法估算送達時間。";
            } else if (!estimateMinutes) {
                estimate.error = "沒有提供備餐與外送時間估算函式。";
            } else if (const std::optional<int> minutes = estimateMinutes(store.storeId);
                       !minutes || *minutes <= 0) {
                estimate.error = "缺少有效的店家備餐與外送時間估算。";
            } else {
                estimate.eta = *startedAt + std::chrono::minutes{*minutes};
            }
            result.push_back(std::move(estimate));
        }
    }
    std::sort(result.begin(), result.end(), [](const DeliveryEstimate& left, const DeliveryEstimate& right) {
        if (left.orderId != right.orderId) {
            return left.orderId > right.orderId;
        }
        return left.storeOrderId < right.storeOrderId;
    });
    return result;
}

int approvedRefund(const StoreOrder& store) {
    const complaint::Complaint* c = complaint::complaints().ofOrder(store.id);
    const int refund = c != nullptr && c->status == complaint::Status::Accepted ? c->refund : 0;
    return std::clamp(refund, 0, std::max(store.itemSubtotal - store.itemDiscount, 0));
}

}  // namespace customer_orders
