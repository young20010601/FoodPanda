#ifndef ACCEPT_ORDERS_ACCEPT_ORDERS_H
#define ACCEPT_ORDERS_ACCEPT_ORDERS_H

#include <optional>
#include <string>
#include <vector>

#include "customer_orders/customer_orders.h"
#include "schedule/schedule.h"

namespace accept_orders {

// 一筆待接訂單：顧客那筆交易（下單時間、學號）和其中屬於這家店的逐店訂單
struct PendingEntry {
    const customer_orders::OrderRecord* order = nullptr;
    const customer_orders::StoreOrder* store = nullptr;
};

// 這家店還沒接的單（狀態 Paid），由舊到新排；指標指向 orders 裡的資料，orders 新增訂單後就不能再用
std::vector<PendingEntry> pendingOrders(const customer_orders::OrderStore& orders, int storeId);
// 在這家店的待接訂單裡找逐店訂單編號；已經接過、別家店的、不存在的都回傳 nullopt
std::optional<PendingEntry> findPending(const customer_orders::OrderStore& orders, int storeId, int storeOrderId);
// 畫面上的訂單編號 "#12" → 12；格式不對回傳 nullopt
std::optional<int> parseOrderId(const std::string& text);
// 餐點摘要，例如「雞腿便當 ×2、滷蛋」（數量 1 不寫 ×1）
std::string itemSummary(const customer_orders::StoreOrder& store);
// 這家店今天（跟 now 同一天）下單的逐店訂單數，不分狀態
int todayOrderCount(const customer_orders::OrderStore& orders, int storeId, schedule::Minutes now);

}  // namespace accept_orders

#endif
