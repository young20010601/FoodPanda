#ifndef ACCEPT_ORDERS_SCREEN_H
#define ACCEPT_ORDERS_SCREEN_H

#include <functional>
#include <optional>
#include <string>

#include "accept_orders/accept_orders.h"
#include "customer_orders/customer_orders.h"
#include "ui/widgets.h"

namespace accept_orders {

// 依學號查顧客暱稱；由呼叫端提供，測試不用讀帳號檔
using NicknameLookup = std::function<std::string(const std::string& studentId)>;

// 接單畫面：selected 是後台待接訂單點進來的編號（例如 "#12"）。
// 按 1 接單：呼叫 markDelivering 把這筆改成外送中並存檔；按 2 拒單：呼叫 rejectByStore 改成已取消；按 0 返回。
// 接單、拒單成功的當下就用 pickup::notify 通知顧客，之後按 0 或「~」離開都不影響。
// 接單成功回傳那筆訂單，沒接單回傳 nullopt
std::optional<PendingEntry> runAcceptOrder(ui::Io& io, customer_orders::OrderStore& orders, int storeId,
                                           const std::string& selected, const NicknameLookup& nicknameOf);

// 註冊後台「接單」功能，並把後台「📥 待接訂單」、「📦 今日訂單」換成目前登入店家的真資料。
// 要在 customer_orders::registerCustomerOrdersFeature() 之後呼叫
void registerAcceptOrdersFeature();

}  // namespace accept_orders

#endif
