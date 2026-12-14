#include "accept_orders/accept_orders.h"

#include <algorithm>
#include <chrono>

#include "common/input.h"

namespace accept_orders {

std::vector<PendingEntry> pendingOrders(const customer_orders::OrderStore& orders, int storeId) {
    std::vector<PendingEntry> result;
    for (const customer_orders::OrderRecord* order : orders.ofStore(storeId)) {
        for (const customer_orders::StoreOrder& store : order->stores) {
            if (store.storeId == storeId && store.status == customer_orders::OrderStatus::Paid) {
                result.push_back({order, &store});
            }
        }
    }
    // 先來的先接：下單時間早的排前面，同一分鐘再比編號
    std::sort(result.begin(), result.end(), [](const PendingEntry& left, const PendingEntry& right) {
        if (left.order->orderedAt != right.order->orderedAt) {
            return left.order->orderedAt < right.order->orderedAt;
        }
        return left.store->id < right.store->id;
    });
    return result;
}

std::optional<PendingEntry> findPending(const customer_orders::OrderStore& orders, int storeId, int storeOrderId) {
    for (const PendingEntry& entry : pendingOrders(orders, storeId)) {
        if (entry.store->id == storeOrderId) {
            return entry;
        }
    }
    return std::nullopt;
}

std::optional<int> parseOrderId(const std::string& text) {
    if (text.size() < 2 || text.front() != '#') {
        return std::nullopt;
    }
    const std::optional<int> id = common::parseInt(text.substr(1));
    if (!id || *id <= 0) {
        return std::nullopt;
    }
    return id;
}

std::string itemSummary(const customer_orders::StoreOrder& store) {
    std::string summary;
    for (const customer_orders::OrderLine& line : store.items) {
        if (!summary.empty()) {
            summary += "、";
        }
        summary += line.itemName;
        if (line.quantity > 1) {
            summary += " ×" + std::to_string(line.quantity);
        }
    }
    return summary;
}

int todayOrderCount(const customer_orders::OrderStore& orders, int storeId, schedule::Minutes now) {
    const auto today = std::chrono::floor<std::chrono::days>(now);
    int count = 0;
    for (const customer_orders::OrderRecord* order : orders.ofStore(storeId)) {
        const std::optional<schedule::Minutes> time = schedule::parseTime(order->orderedAt);
        if (!time || std::chrono::floor<std::chrono::days>(*time) != today) {
            continue;
        }
        for (const customer_orders::StoreOrder& store : order->stores) {
            if (store.storeId == storeId) {
                ++count;
            }
        }
    }
    return count;
}

}  // namespace accept_orders
