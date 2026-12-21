# accept_orders 模組：後台接單

店家在後台儀表板「📥 待接訂單」看到顧客在前台**真正付款的訂單**，點進去按「1 接單並開始外送」接單。接單後：

- 訂單狀態從已付款（`PAID`）改成外送中（`DELIVERING`）並存檔（呼叫 `customer_orders::OrderStore::markDelivering`）
- 顧客前台開始顯示「🛵 外送中・約 N 分鐘送達」（prep_time 註冊的倒數只算外送中的訂單）
- 顧客 🔔 多一則「店家已接單，餐點外送中」（按下接單的當下就呼叫 `pickup::notify`，之後按 0 或 `~` 離開都收得到）
- 訂單從待接清單消失；訂單歷史顯示「配送中」

後台儀表板這兩項也由本模組換成目前登入店家的真資料：

- 「📥 待接訂單」：這家店已付款、還沒接的逐店訂單，先來的排前面；畫面最多畫 3 筆，標題括號是總筆數
- 「📦 今日訂單」：這家店今天（台灣時間）下單的逐店訂單數，已付款、外送中、已完成都算

namespace 是 `accept_orders`。

## 怎麼用

`main` 呼叫一次（要在 `customer_orders::registerCustomerOrdersFeature()` 之後）：

```cpp
#include "accept_orders/screen.h"

accept_orders::registerAcceptOrdersFeature();
```

## 對外 API

| 檔案 | 函式 | 用途 |
| --- | --- | --- |
| `screen.h` | `registerAcceptOrdersFeature()` | 註冊 `ui::Feature::AcceptOrders`，並用 `ui::setPendingOrdersProvider`、`ui::setOrderCountCounter` 接上後台待接訂單和今日訂單 |
| `screen.h` | `runAcceptOrder(io, orders, storeId, selected, nicknameOf)` | 接單畫面；`selected` 是 `"#12"` 這種編號，`nicknameOf` 依學號查暱稱。接單、拒單成功的當下就通知顧客；接單成功回傳那筆訂單，否則 `nullopt`。每次重畫都重新讀訂單檔，直接按 Enter 就重新整理，底部顯示「最後更新 HH:MM:SS」 |
| `accept_orders.h` | `pendingOrders(orders, storeId)` | 這家店的待接訂單（`PAID`），由舊到新 |
| `accept_orders.h` | `findPending(orders, storeId, storeOrderId)` | 在這家店的待接訂單裡找一筆；已接過、別家店、不存在都回傳 `nullopt` |
| `accept_orders.h` | `parseOrderId(text)` | `"#12"` → `12` |
| `accept_orders.h` | `itemSummary(storeOrder)` | 「雞腿便當 ×2、滷蛋」 |
| `accept_orders.h` | `todayOrderCount(orders, storeId, now)` | 這家店今天的逐店訂單數 |

依賴：`customer_orders`（訂單資料、`markDelivering`）、`store_account`（`currentStoreId`）、`account`（`findUser` 查暱稱）、`pickup`（`notify`）、`schedule`（台灣時間）、`ui`、`common/input.h`。

## 尚未完成

- 拒單（2026-12-20）：接單畫面按 2「拒單並全額退款」（現金訂單顯示「拒單（現金未收，不需退款）」，結果和 🔔 通知也不寫退款）呼叫 `customer_orders::OrderStore::rejectByStore`，訂單改成 `CANCELLED`、記帳和營收都不算，並用 `pickup::notify` 通知顧客；退款是本機模擬，取消的單不會把庫存加回去
- 接單和開始外送是同一步，沒有「備餐中」狀態
- 訂單沒有自取／外送之分，待接清單一律顯示「🛵 外送」；備註用 `order_notes::noteOf` 查，沒有備註顯示「（無備註）」
