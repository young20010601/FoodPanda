#ifndef CUSTOMER_ORDERS_CUSTOMER_ORDERS_H
#define CUSTOMER_ORDERS_CUSTOMER_ORDERS_H

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "payment/payment.h"
#include "schedule/schedule.h"

namespace customer_orders {

inline const std::filesystem::path DEFAULT_PATH{"data/customer_orders.txt"};

enum class OrderStatus {
    Paid,
    Delivering,
    Completed,
    Cancelled,  // 店家接單前被顧客取消或被店家拒單；這家店的金額全額退回（本機模擬）
};

enum class BudgetState {
    NotSet,
    WithinLimit,
    NearLimit,
    LimitReached,
};

struct OrderLine {
    int itemId = 0;
    std::string itemName;
    int unitPrice = 0;
    int quantity = 0;
};

struct StoreOrder {
    int id = 0;
    int storeId = 0;
    std::string storeName;
    std::vector<OrderLine> items;
    int itemSubtotal = 0;
    int deliveryFee = 0;
    int deliveryPayable = 0;
    int itemDiscount = 0;
    int tip = 0;
    int totalPaid = 0;
    OrderStatus status = OrderStatus::Paid;
    // 店家接單、開始外送的時間（"YYYY-MM-DD HH:MM"）；舊資料和還沒接單的是空字串，估算送達時改用下單時間
    std::string deliveringAt;
};

struct OrderRecord {
    int id = 0;
    std::string studentId;
    std::string orderedAt;
    payment::PaymentMethod paymentMethod = payment::PaymentMethod::Cash;
    std::vector<StoreOrder> stores;
    int itemSubtotal = 0;
    int deliveryFee = 0;
    int itemDiscount = 0;
    int deliveryDiscount = 0;
    int tip = 0;
    int totalPaid = 0;
};

// 棄單轉賣：買家付棄單價（原價 8 折）買走原顧客吃不下的餐點，面交，不經過店家。
// 這筆錢算進買家的消費、當成原顧客的退款（原顧客的消費減少）；店家的訂單、接單、財報都不變
struct ResaleRecord {
    int abandonedMealId = 0;  // cart 的棄單刊登編號；同一份只能記一次
    std::string buyerStudentId;
    std::string sellerStudentId;
    std::string soldAt;  // 台灣時間「YYYY-MM-DD HH:MM」
    std::string storeName;
    std::string itemName;
    int amount = 0;
};

struct DeliveryEstimate {
    int orderId = 0;
    int storeOrderId = 0;
    int storeId = 0;
    std::string storeName;
    std::optional<schedule::Minutes> eta;
    std::string error;
};

using DeliveryTimeEstimator = std::function<std::optional<int>(int storeId)>;

struct SpendingSummary {
    int today = 0;
    int thisWeek = 0;
    int thisMonth = 0;
};

class OrderStore {
public:
    bool load(const std::filesystem::path& path, std::string& error);
    bool save(std::string& error) const;
    // 在鎖內重新讀檔（另一個視窗剛存的資料）；讀失敗時保留原本的資料。顯示前呼叫
    bool refresh(std::string& error);

    std::optional<int> add(OrderRecord order, std::string& error);
    bool markDelivering(int storeOrderId, int storeId, std::string& error);
    bool markCompleted(int storeOrderId, const std::string& studentId, std::string& error);
    // 店家送達後在後台標記：外送中（DELIVERING）的單改成 COMPLETED，顧客沒按確認收餐訂單也會結束
    bool markDeliveredByStore(int storeOrderId, int storeId, std::string& error);
    // 店家接單前（PAID）才能取消：顧客取消自己的訂單，或店家拒單；成功後改成 CANCELLED，支出統計不再算這家店的金額
    bool cancelByCustomer(int storeOrderId, const std::string& studentId, std::string& error);
    bool rejectByStore(int storeOrderId, int storeId, std::string& error);
    bool setMonthlyBudget(const std::string& studentId, int amount, std::string& error);
    // 記一筆棄單轉賣（上鎖、重讀、寫入）。同一份棄單已經記過、資料不合理或存檔失敗回傳 false
    bool recordResale(const ResaleRecord& resale, std::string& error);

    std::vector<const OrderRecord*> of(const std::string& studentId) const;
    std::vector<const OrderRecord*> ofStore(int storeId) const;
    const OrderRecord* find(int orderId) const;
    const StoreOrder* findStoreOrder(int storeOrderId) const;
    // 這位顧客買到或賣出的棄單，新的在前
    std::vector<const ResaleRecord*> resalesOf(const std::string& studentId) const;
    std::optional<int> monthlyBudgetOf(const std::string& studentId) const;
    bool spendingSummary(const std::string& studentId, schedule::Minutes now, SpendingSummary& summary,
                         std::string& error) const;
    BudgetState budgetState(const std::string& studentId, int monthlySpending) const;
    bool ready() const { return ready_; }

private:
    // 呼叫前要先拿到鎖：重新讀檔，成功才換掉目前的資料
    bool reloadLocked(std::string& error);
    // studentId 不是空字串時檢查是這位顧客的訂單，storeId 不是 0 時檢查是這家店的訂單
    bool cancelStoreOrder(int storeOrderId, const std::string& studentId, int storeId, std::string& error);
    // 同上的檢查方式，把外送中的單改成 COMPLETED（顧客確認收餐或店家標記送達）
    bool completeStoreOrder(int storeOrderId, const std::string& studentId, int storeId, std::string& error);

    std::filesystem::path path_;
    // 上次讀到或寫出的檔案內容：重新讀檔時內容一樣就不動資料，呼叫端手上的指標不會失效
    mutable std::string snapshot_;
    std::vector<OrderRecord> orders_;
    std::map<std::string, int> monthlyBudgets_;
    std::vector<ResaleRecord> resales_;
    int nextId_ = 1;
    bool ready_ = false;
};

std::vector<DeliveryEstimate> deliveryEstimates(
    const std::vector<const OrderRecord*>& orders,
    const DeliveryTimeEstimator& estimateMinutes);

OrderStore& orders();

// 這筆逐店訂單店家已同意的客訴退款；最多退到餐點淨額（不含運費、小費）。
// 財務報表、店家訂單紀錄、顧客記帳都用它，三邊的退款金額才會一樣
int approvedRefund(const StoreOrder& store);

}  // namespace customer_orders

#endif
