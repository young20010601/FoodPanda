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

    std::optional<int> add(OrderRecord order, std::string& error);
    bool markDelivering(int storeOrderId, int storeId, std::string& error);
    bool markCompleted(int storeOrderId, const std::string& studentId, std::string& error);
    bool setMonthlyBudget(const std::string& studentId, int amount, std::string& error);

    std::vector<const OrderRecord*> of(const std::string& studentId) const;
    std::vector<const OrderRecord*> ofStore(int storeId) const;
    const OrderRecord* find(int orderId) const;
    const StoreOrder* findStoreOrder(int storeOrderId) const;
    std::optional<int> monthlyBudgetOf(const std::string& studentId) const;
    bool spendingSummary(const std::string& studentId, schedule::Minutes now, SpendingSummary& summary,
                         std::string& error) const;
    BudgetState budgetState(const std::string& studentId, int monthlySpending) const;
    bool ready() const { return ready_; }

private:
    std::filesystem::path path_;
    std::vector<OrderRecord> orders_;
    std::map<std::string, int> monthlyBudgets_;
    int nextId_ = 1;
    bool ready_ = false;
};

std::vector<DeliveryEstimate> deliveryEstimates(
    const std::vector<const OrderRecord*>& orders,
    const DeliveryTimeEstimator& estimateMinutes);

OrderStore& orders();

}  // namespace customer_orders

#endif
