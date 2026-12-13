#ifndef ORDER_HISTORY_ORDER_HISTORY_H
#define ORDER_HISTORY_ORDER_HISTORY_H

#include <filesystem>
#include <string>
#include <vector>

namespace order_history {

enum class OrderStatus {
    Pending,
    Preparing,
    Delivering,
    Completed,
    Cancelled,
    Refunded,
};

struct OrderRecord {
    std::string id;
    std::string studentId;
    std::string nickname;
    std::string courier;
    std::string items;
    std::string orderedAt;
    OrderStatus status = OrderStatus::Pending;
    int totalPrice = 0;
    int refunded = 0;  // 店家已同意的客訴退款（0 代表沒有）
};

// 載入單一店家的歷史訂單；檔案不存在時建立預設範例資料。
bool loadOrders(const std::filesystem::path& path, std::vector<OrderRecord>& orders, std::string& error);
bool loadOrders(const std::filesystem::path& path, int storeId, std::vector<OrderRecord>& orders,
                std::string& error);

void registerOrderHistoryFeature();

}  // namespace order_history

#endif
