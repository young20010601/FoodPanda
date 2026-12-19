# order_notes 模組：訂單備註

顧客在前台結帳、預約時可以寫備註，店家在後台看得到：

- 儀表板「📥 待接訂單」每筆訂單下面那行顯示備註（沒有就顯示「（無備註）」），由 accept_orders 呼叫 `noteOf` 拿到
- 儀表板底部「📝 訂單備註」：列出這家店**還沒完成**（待接單、外送中）而且有備註的訂單，新的排前面；每筆顯示逐店訂單編號、狀態、下單時間、餐點和備註。直接按 Enter 重新讀檔

備註存在本模組自己的檔案 `data/order_notes.txt`，用「逐店訂單編號」對應，一家店只看到給自己的備註。不改 `customer_orders` 的訂單資料。

namespace 是 `order_notes`。

## 怎麼用

`main` 呼叫一次（要在 `customer_orders::registerCustomerOrdersFeature()` 之後）：

```cpp
#include "order_notes/screen.h"

order_notes::registerOrderNotesFeature();
```

## 對外 API

| 檔案 | 函式 | 用途 |
| --- | --- | --- |
| `order_notes.h` | `validate(text, error)` | 檢查並整理顧客輸入：去掉前後空白後回傳（空字串＝不寫備註）；超過 50 字、含 `|`、換行或控制字元回傳 `nullopt`，原因在 `error` |
| `order_notes.h` | `save(storeOrderId, text, error)` | 存一筆逐店訂單的備註（裡面會先 `validate`）。同編號再存會覆蓋；整理後是空字串就刪掉 |
| `order_notes.h` | `noteOf(storeOrderId)` | 查備註；沒有或讀檔失敗回傳空字串 |
| `order_notes.h` | `loadAll(error)` | 全部備註（編號 → 備註）；資料檔格式錯誤回傳 `nullopt` |
| `order_notes.h` | `activeNotes(orders, storeId, notes)` | 這家店還沒完成、有備註的逐店訂單，新的在前 |
| `order_notes.h` | `ensureDataFile(error)` | 資料檔不存在時建立只有標題的空檔 |
| `order_notes.h` | `setDataPath(path)` | 換資料檔位置（測試用） |
| `screen.h` | `runOrderNotesScreen(io, storeId)` | 「📝 訂單備註」畫面 |
| `screen.h` | `registerOrderNotesFeature()` | 建立資料檔、註冊 `ui::Feature::OrderNotes` |
| `screen.h` | `askNote(io, prompt)` | 前台讓顧客輸入一句備註：讀一行再 `validate`，不合規定印紅字請重打；直接按 Enter 回傳空字串（不寫），輸入結束回傳 `nullopt`。購物車結帳、預約訂餐都用它 |
| `screen.h` | `wrapNote(text, width)` | 把備註切成每行不超過 width 個顯示寬度（中文寬 2），放進框裡不會撐破框線 |

依賴：`customer_orders`（訂單資料）、`accept_orders`（`itemSummary` 餐點摘要）、`store_account`（`currentStoreId`）、`ui`、`common/safe_file.h`、`common/input.h`。

## 交接給前台備註組員（2026-12-20 已串接完成）

前台已經接好：購物車結帳畫面每家店各有「寫備註給「店名」」選項，訂單存好後依逐店訂單編號 `save`；預約訂餐在確認後多一步「備註」，先存在預約裡，時間到了送出成訂單時才 `save`（細節見 `src/cart/document.md`、`src/schedule/document.md`）。下面保留原本的交接說明。

後台這半邊已經做好，前台只要「讓顧客輸入備註」再「呼叫 `save`」，兩邊就串起來了。

**可以直接用、不用自己寫的：**

- 備註檢查：`order_notes::validate(text, error)`，字數上限、禁止字元都在裡面，錯誤訊息可以直接印給顧客看
- 存檔：`order_notes::save(storeOrderId, text, error)`，上鎖、重讀、原子寫入都處理好了，兩個視窗同時開也安全
- 後台顯示：待接訂單和「📝 訂單備註」都已經會讀這個檔，存進去店家按 Enter 就看得到

**前台要做的：**

1. 在下單流程裡讓顧客輸入備註（用 `ui::readLine` 讀一整行；直接按 Enter 代表不寫）。輸入後先 `validate`，不通過就印 `error` 請顧客重輸
2. 訂單**存檔成功之後**才呼叫 `save`。存訂單的地方有兩個，都要接：
   - 結帳：`src/cart/screen.cpp` 裡 `customer_orders::orders().add(...)` 那裡
   - 預約訂餐：`src/schedule/screen.cpp` 裡 `customer_orders::orders().add(...)` 那裡
3. 拿逐店訂單編號：`add()` 回傳的是**交易編號**，備註要用**逐店訂單編號**：

   ```cpp
   std::string error;
   const std::optional<int> orderId = customer_orders::orders().add(std::move(order), error);
   const customer_orders::OrderRecord* saved = orderId ? customer_orders::orders().find(*orderId) : nullptr;
   if (saved != nullptr) {
       for (const customer_orders::StoreOrder& store : saved->stores) {
           std::string noteError;
           if (!order_notes::save(store.id, noteText, noteError)) {
               // 訂單已經成立，只是備註沒存到：提示顧客即可，不要讓顧客重新結帳
           }
       }
   }
   ```

   一次結帳有好幾家店時，要「問一次、每家店都存同一句」還是「每家店分開問」由前台決定，上面的寫法是前者。

**不用做的：**

- 不用自己開資料檔、不用改 `customer_orders` 的資料格式
- 不用做後台顯示
- 不用處理 `|`、換行、字數這些檢查（`validate` 做了）

**要注意：** 訂單和備註是分開存的兩個檔，備註存失敗時訂單還是成立，這時候提示顧客「備註沒有存到」就好。

## 尚未完成

- 前台顧客下單後看不到自己寫的備註（「訂單與記帳」不顯示）
- 備註下單後不能修改；店家也不能回覆備註
- 後台訂單歷史（order_history）不顯示備註
