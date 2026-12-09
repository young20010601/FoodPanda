# complaint 模組：客訴

前台「📢 客訴」（`ui::Feature::Complaint`，首頁 27 號）：顧客選店家送出客訴，可以申請退款；之後在「我的客訴」看處理狀態和店家回覆。

後台「💵 客訴退款」（`ui::Feature::RefundReview`）還沒有畫面，由負責後台的組員用下面「給後台用」的函式接上；資料前後台共用，顧客送出後店家馬上查得到，店家處理後顧客馬上看得到。

namespace 是 `complaint`。資料存在 `data/complaints.txt`，不存在時自動建立空檔。

## 怎麼用

`main` 一開始呼叫（要在 `menu::registerMenuFeature()` 之後）：

```cpp
#include "complaint/screen.h"

complaint::registerComplaintFeature();  // 接上前台「📢 客訴」
```

### 給負責訂單的組員：接上「從我的訂單選」

做好訂單後，在你的模組的 register 函式裡呼叫一次 `complaint::setOrderSource`，客訴就會自動改成「選我的訂單」，**不用改 complaint 的程式**：

- 客訴第 1 步變成列出這位顧客最近 10 筆訂單，不用再選種類和店家
- 店家編號跟著訂單，後台一樣用 `ofStore` 查得到
- 申請退款上限改成那筆訂單的金額（不再是 `MAX_REFUND`）
- 同一筆訂單只能客訴一次，已客訴的訂單會標「已客訴」

```cpp
#include "complaint/screen.h"

// 例如在 order::registerOrderFeature() 裡（main 裡呼叫順序不影響，客訴畫面打開時才會問）
complaint::setOrderSource([](const std::string& studentId) {
    std::vector<complaint::OrderChoice> list;
    for (const auto& o : 你的訂單資料.ordersOf(studentId)) {  // 由新到舊
        list.push_back({o.id, o.storeId, o.storeName, o.time, o.items, o.total});
    }
    return list;
});
```

`OrderChoice` 的欄位：`orderId`（大於 0、不重複）、`storeId`（`menu::catalog()` 的店家編號）、`storeName`、`time`（例如 `"2026-12-09 12:05"`）、`items`（餐點摘要）、`total`（訂單金額，新台幣元）。`orderId` 或 `storeId` 不大於 0、`total` 是負數的訂單會被略過。

### 給負責後台的組員：做「💵 客訴退款」畫面

顧客送出的客訴已經存好、也記了是哪一家店，但後台還沒有畫面，店家目前看不到。要做的事：

1. 寫一個畫面，用 `ui::registerFeature(ui::Feature::RefundReview, ...)` 接到後台「💵 客訴退款」卡片（目前沒有任何模組註冊這個入口）。
2. 畫面裡用 `store_account::currentStore()` 取得登入的店家，再用 `ofStore(店家編號)` 列出這家店收到的客訴；類別、狀態的名稱用 `categoryName`、`statusName`（會跟著介面語言切換）。
3. 待處理的客訴讓店家選「同意」（有申請退款時是同意退款，沒有時是已處理）或「駁回」，再輸入回覆，呼叫 `resolve`。回覆要符合 `isValidText`；處理過的 `resolve` 會回傳 `false`，不能再改。
4. 不要在店家畫面顯示顧客學號（跟 blacklist 的規則一樣）。
5. 卡片上的「N 件待審核」目前是 ui 的示範數字；要顯示真實件數 `pendingCount(店家編號)`，需要請負責 ui 的組員加一個設定這個數字的函式（類似前台 🔔 的 `setReminderCounter`）。

不需要改 complaint 的程式；資料存在 `data/complaints.txt`，前台和後台共用 `complaints()` 這一份，店家處理後顧客在前台「我的客訴」馬上看得到。

### 後台接「💵 客訴退款」的範例

```cpp
#include "complaint/complaint.h"
#include "store_account/screen.h"

complaint::ComplaintStore& store = complaint::complaints();
const int storeId = store_account::currentStore()->id;
int pending = store.pendingCount(storeId);                 // 待處理幾件
for (const complaint::Complaint* c : store.ofStore(storeId)) {  // 這家店收到的客訴，由新到舊
    // c->category、c->description、c->refund、c->status、c->reply
}
store.resolve(id, complaint::Status::Accepted, "已退款，抱歉");  // 同意（或 Rejected 駁回），一定要回覆
```

## 對外 API

| 檔案 | 名稱 | 用途 |
| --- | --- | --- |
| `complaint.h` | `Complaint`、`Category`、`Status` | 一筆客訴、客訴類別（餐點有問題、少送、太慢、態度、其他）、處理狀態（待處理、已處理／同意退款、駁回） |
| `complaint.h` | `complaints()` | 全域客訴資料 |
| `complaint.h` | `ComplaintStore::load(path)`、`save()` | 讀寫資料檔 |
| `complaint.h` | `ComplaintStore::add(draft)` | 送出客訴，回傳新編號；格式不對或存不進去回傳 0 |
| `complaint.h` | `find(id)`、`of(studentId)`、`ofOrder(orderId)` | 查一筆、查某位顧客的客訴（由新到舊）、查某筆訂單的客訴（預留） |
| `complaint.h` | `ofStore(storeId)`、`pendingCount(storeId)`、`resolve(id, status, reply)` | 給後台用：某家店收到的客訴、待處理件數、處理一筆待處理的客訴並回覆 |
| `complaint.h` | `categoryName`、`statusName`、`isValidText`、`MAX_REFUND` | 畫面名稱、文字格式檢查、退款上限 |
| `screen.h` | `setOrderSource(source)`、`OrderChoice`、`OrderSource` | 給訂單模組：接上後客訴改成選訂單；傳 `nullptr` 恢復選店家 |
| `screen.h` | `registerComplaintFeature(path = DEFAULT_PATH)` | 讀檔並接上前台入口 |
| `screen.h` | `runComplaint(io, store, catalog, clock)` | 直接開啟前台畫面（測試用） |
| `screen.h` | `wrapText(text, width)` | 依顯示寬度把長文字切成多行 |

依賴：`menu`（店家清單）、`account/account.h`（目前登入的顧客、學號格式）、`schedule`（台灣時間）、`common/input.h`、`ui`。
