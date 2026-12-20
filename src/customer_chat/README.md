# customer_chat 模組：顧客溝通系統（店家 ↔ 顧客聊天室）

店家和下單的顧客可以在這裡互傳訊息，例如詢問備註細節、通知今日休息、通知今天不做某份餐點。

- **一筆逐店訂單一個聊天室**：聊天室編號就是逐店訂單編號（跟 `order_notes` 同一把鑰匙），店家點進去就知道是哪張單
- **待接單、外送中**的訂單兩端都能傳；**已完成**的只能看紀錄
- 店家每傳一則（含群發），顧客首頁 🔔 會收到「您的訂單 #N 有店家新訊息」（用 `pickup::notify`）
- 自己的訊息靠右、對方的靠左；對方傳來還沒讀的前面有紅色「●」，點進聊天室就標成已讀
- 兩個視窗同時開時，對方傳的訊息在聊天室**按 Enter** 就看得到（規則只能用 `std::getline`，不會自己跳出來）

訊息存在本模組自己的檔案 `data/customer_chat.txt`，不改 `customer_orders` 的訂單資料。namespace 是 `customer_chat`。

## 後台（已完成）

儀表板「📩 顧客訊息」卡片顯示這家店的未讀總數，點進去：

- 第 1 號「📣 群發給所有進行中訂單」：選範本或自己打字，確認「將傳給 N 筆訂單」後，每筆待接單、外送中的訂單各收到一則
- 後面每號一筆訂單：有未讀的排最前面，其他新到舊。進行中的訂單全部列出（還沒訊息也列，店家可以先開口）；已完成的只列有訊息的
- 聊天室上方顯示狀態、顧客暱稱、下單時間、餐點和備註，下面是最新 15 則訊息，再下面是「✏️ 輸入訊息」和 3 個一鍵範本

## 前台（已完成，2026-12-20）

首頁快速功能列最後的「📩 店家訊息」（有店家傳來沒讀的訊息時圖示後面接紅色數字），點進去：

- 列出自己進行中的訂單（還沒訊息也列，可以先問店家）和有訊息的已完成訂單，有未讀的排最前面；每行顯示店名、訂單編號、狀態和「未讀 N」或最後一則
- 聊天室上方顯示店名、狀態、下單時間、餐點和自己寫的備註，下面是最新 15 則訊息（自己的靠右、店家的靠左），待接單、外送中有「✏️ 輸入訊息」；已完成只能看

## 怎麼用

`main` 呼叫一次（要在 `customer_orders::registerCustomerOrdersFeature()`、`pickup::registerPickupFeature()` 之後）：

```cpp
#include "customer_chat/screen.h"

customer_chat::registerCustomerChatFeature();
```

## 對外 API

訂單參數都傳 `customer_orders::orders()`（測試時傳自己的 `OrderStore`）；呼叫前先 `customer_orders::orders().refresh(error)`，才看得到另一個視窗剛下的單。

| 檔案 | 函式 | 用途 |
| --- | --- | --- |
| `customer_chat.h` | `validate(text, error)` | 檢查一則訊息：去掉前後空白後回傳；空白、超過 100 字、含 `\|`、換行或控制字元回傳 `nullopt`，原因在 `error`（可直接印給使用者看） |
| `customer_chat.h` | `sendFromStore(orders, storeOrderId, storeId, text, error)` | 店家傳訊息（檢查是這家店的、還沒完成），成功後發 🔔 給顧客 |
| `customer_chat.h` | `sendFromCustomer(orders, storeOrderId, studentId, text, error)` | **顧客傳訊息**（檢查是這位顧客的、還沒完成） |
| `customer_chat.h` | `broadcast(orders, storeId, text, error)` | 群發給這家店所有進行中訂單，回傳傳了幾筆；沒有進行中訂單回傳 `nullopt` |
| `customer_chat.h` | `activeOrderCount(orders, storeId)` | 群發會傳給幾筆 |
| `customer_chat.h` | `loadAll(error)` | 全部訊息（舊到新）；資料檔格式錯誤回傳 `nullopt` |
| `customer_chat.h` | `messagesOf(messages, storeOrderId)` | 從 `loadAll` 的結果挑出一個聊天室的訊息 |
| `customer_chat.h` | `canSend(storeOrder)` | 這筆逐店訂單還能不能傳（待接單、外送中） |
| `customer_chat.h` | `markReadByStore(orders, storeOrderId, storeId, error)` | 店家看過：把顧客傳來的標成已讀 |
| `customer_chat.h` | `markReadByCustomer(orders, storeOrderId, studentId, error)` | **顧客看過**：把店家傳來的標成已讀 |
| `customer_chat.h` | `unreadForStore(orders, storeId)` | 這家店的未讀總數（後台卡片用） |
| `customer_chat.h` | `unreadForCustomer(orders, studentId)` | **這位顧客的未讀總數**（前台入口數字用） |
| `customer_chat.h` | `threadsOfStore(orders, storeId, messages)` | 後台聊天室清單 |
| `customer_chat.h` | `threadsOfCustomer(orders, studentId, messages)` | **前台聊天室清單**：這位顧客進行中的訂單全部列，已完成的只列有訊息的；有未讀的在前 |
| `customer_chat.h` | `threadLines(messages, storeOrderId, viewer, width)` | 排好的聊天內容（最新 15 則）：`viewer` 自己的靠右、對方的靠左、未讀加「●」，太長自動換行 |
| `customer_chat.h` | `templates()` | 店家用的 3 句範本 |
| `customer_chat.h` | `ensureDataFile(error)`、`setDataPath(path)` | 建立空資料檔；換資料檔位置（測試用） |
| `screen.h` | `runCustomerChatScreen(io, storeId)` | 後台「📩 顧客訊息」畫面 |
| `screen.h` | `runStoreMessagesScreen(io, studentId)` | 前台「📩 店家訊息」畫面（聊天室清單和聊天室） |
| `screen.h` | `registerCustomerChatFeature()` | 建立資料檔；註冊後台 `ui::Feature::CustomerChat`、接上卡片未讀數（`ui::setUnreadMessageCounter`）；註冊前台 `ui::Feature::StoreChat`、接上首頁按鈕未讀數（`ui::setCustomerUnreadMessageCounter`） |

`Thread` 的欄位：`order`（顧客交易，有 `studentId`、`orderedAt`）、`store`（逐店訂單，有 `id`、`storeName`、`status`）、`unread`（看的人的未讀數）、`last`（最後一則，沒有訊息時是空的）。指標指向 `orders` 裡的資料，**每次重畫都重新呼叫**，不要留到下一次畫面。

依賴：`customer_orders`（訂單）、`pickup`（🔔 通知）、`accept_orders`（`itemSummary`）、`order_notes`（`noteOf`）、`account`（顧客暱稱）、`store_account`（`currentStoreId`）、`schedule`（台灣時間）、`ui`、`common/safe_file.h`、`common/input.h`。

## 交接給前台組員（2026-12-20 已串接完成）

前台已經接好：入口 `ui::Feature::StoreChat` 和畫面 `runStoreMessagesScreen` 都在本模組的 `screen.cpp`，由 `registerCustomerChatFeature` 一起註冊（`main` 不用改）。細節見 `document.md` 的「前台（顧客）畫面」。下面保留原本的交接說明。

後台和資料層都做好了，前台只要做「入口」和「畫面」，呼叫下面的函式，兩邊就串起來了。

**可以直接用、不用自己寫的：**

- 傳訊息：`customer_chat::sendFromCustomer(...)`。訂單是不是他的、能不能傳、字數和禁止字元都在裡面檢查，失敗時 `error` 可以直接印給顧客
- 聊天室清單：`customer_chat::threadsOfCustomer(...)`，排序和要列哪些訂單都決定好了
- 聊天內容：`customer_chat::threadLines(messages, storeOrderId, customer_chat::Sender::Customer, 寬度)`，**顧客自己的訊息會自動靠右、店家的靠左**，未讀有「●」；放進 `ui::box` 時寬度用 `ui::screenWidth() - 4`
- 未讀數：`customer_chat::unreadForCustomer(...)`，想在入口顯示「📩 2」就用它
- 標成已讀：`customer_chat::markReadByCustomer(...)`
- 存檔安全：上鎖、重讀、原子寫入都處理好了，兩個視窗同時開也安全
- 店家傳訊息時顧客的 🔔 已經會跳通知，不用自己發

**前台要做的：**

1. **入口**：目前 `ui::Feature` 沒有給顧客用的聊天功能，要在 `src/ui/features.h` 加一個（例如 `StoreChat`），在 `featureName` 加名稱，在前台首頁放按鈕（例如 `src/ui/app.cpp` 的 `quickActions` 最後加 `{"📩", "店家訊息", "Messages", opener(Feature::StoreChat)}`）。這是 ui 組員的檔案，先跟他講；加按鈕後首頁後面的號碼會往後移，記得跑全部測試
2. **聊天室清單畫面**：用 `ui::runScreen`，每次 render 都重新讀資料：

   ```cpp
   #include "account/account.h"
   #include "customer_chat/customer_chat.h"
   #include "customer_orders/customer_orders.h"

   ui::runScreen(io, [](ui::Hotkeys& keys) {
       ui::Block content;
       const common::User* user = account::currentUser();
       if (user == nullptr) {
           return ui::box({"請先登入"}, ui::screenWidth(), ui::color::LINE, "📩 店家訊息");
       }
       std::string error;
       customer_orders::orders().refresh(error);          // 看得到剛下的單、店家剛接單
       const auto messages = customer_chat::loadAll(error);
       if (!messages) {                                    // 資料檔壞了：顯示原因，不要當掉
           return ui::box({error}, ui::screenWidth(), ui::color::LINE, "📩 店家訊息");
       }
       for (const customer_chat::Thread& thread :
            customer_chat::threadsOfCustomer(customer_orders::orders(), user->studentId, *messages)) {
           const int storeOrderId = thread.store->id;      // 存編號，不要存指標
           content.push_back(keys.add([storeOrderId](ui::Io& in) { /* 打開這筆的聊天室 */ }) + " " +
                             thread.store->storeName + (thread.unread > 0 ? "  ● 未讀 " + std::to_string(thread.unread) : ""));
       }
       return ui::box(content, ui::screenWidth(), ui::color::LINE, "📩 店家訊息");
   });
   ```

3. **聊天室畫面**：render 裡 `loadAll` → `threadLines(..., Sender::Customer, ui::screenWidth() - 4)` 放進框 → 有未讀就 `markReadByCustomer`（畫完才標，這次畫面還看得到「●」）。`canSend(*thread.store)` 為真時放一個「✏️ 輸入訊息」按鈕：用 `ui::readLine` 讀一行（直接 Enter 代表取消），呼叫 `sendFromCustomer`，失敗就印 `error` 請他重打
4. **註冊**：自己的模組提供 `registerXxx()`，在 `main` 裡排在 `customer_chat::registerCustomerChatFeature()` 之後

**不用做的：**

- 不用自己開資料檔、不用解析 `data/customer_chat.txt`
- 不用做後台畫面、不用發 🔔
- 不用檢查訂單歸屬、字數、`|`、換行（`sendFromCustomer` 做了）
- 不用算左右對齊和換行（`threadLines` 做了）

**要注意：** `Thread` 和 `threadLines` 都是「這次畫面」用的，`orders` 重新讀檔後指標就不能用，所以按鈕的動作裡只存 `storeOrderId`，進聊天室再重找。

## 尚未完成

- 顧客傳訊息不會發 🔔 給店家（店家看後台卡片的未讀數）；顧客沒有範本
- 訊息送出後不能修改或收回；聊天紀錄不會自動刪除
- 範本是固定的 3 句，店家不能自訂；「今日不供應」範本不會自動帶入餐點名稱
- 不會自動刷新，要按 Enter
