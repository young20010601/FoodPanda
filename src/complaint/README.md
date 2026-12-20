# complaint 模組：客訴

前台「📢 客訴」（`ui::Feature::Complaint`，首頁 27 號）：顧客選店家送出客訴，可以申請退款；之後在「我的客訴」看處理狀態和店家回覆。

後台「💵 客訴退款」（`ui::Feature::RefundReview`）由 `complaint_review` 模組負責，用下面「給後台用」的函式；資料前後台共用，顧客送出後店家馬上查得到，店家處理後顧客馬上看得到。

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

`OrderChoice` 的欄位：`orderId`（大於 0、不重複）、`storeId`（`menu::catalog()` 的店家編號）、`storeName`、`time`（例如 `"2026-12-09 12:05"`）、`items`（餐點摘要）、`total`（訂單金額，新台幣元）、`refundLimit`（申請退款上限，沒給時以 `total` 為準；customer_orders 填餐點淨額，不含運費、小費）。`orderId` 或 `storeId` 不大於 0、`total` 或 `refundLimit` 是負數的訂單會被略過。

### 後台「💵 客訴退款」

畫面在 `src/complaint_review/`（見那裡的 README），用 `ofStore`、`pendingCount`、`resolve`；處理過的客訴不能再改，回覆要符合 `isValidText`，店家畫面不顯示學號。

### 前台、後台同時開著

`add`、`resolve` 修改前會先 `reload()` 重新讀檔，存檔不會蓋掉另一個程式剛寫的客訴。`reload()` 也可以單獨呼叫（後台進畫面時用），檔案讀不到時保留記憶體裡的資料。**重新讀檔後，之前拿到的 `const Complaint*` 會失效**，要用編號重新 `find` 或重新 `ofStore`。

## 對外 API

| 檔案 | 名稱 | 用途 |
| --- | --- | --- |
| `complaint.h` | `Complaint`、`Category`、`Status` | 一筆客訴、客訴類別（餐點有問題、少送、太慢、態度、其他）、處理狀態（待處理、已處理／同意退款、駁回） |
| `complaint.h` | `complaints()` | 全域客訴資料 |
| `complaint.h` | `ComplaintStore::load(path)`、`save()`、`reload()` | 讀寫資料檔；`reload` 重讀 load 時的檔案（讀不到就不動） |
| `complaint.h` | `ComplaintStore::add(draft)` | 送出客訴，回傳新編號；格式不對或存不進去回傳 0 |
| `complaint.h` | `find(id)`、`of(studentId)`、`ofOrder(orderId)` | 查一筆、查某位顧客的客訴（由新到舊）、查某筆訂單的客訴（預留） |
| `complaint.h` | `ofStore(storeId)`、`pendingCount(storeId)`、`resolve(id, status, reply)` | 給後台用：某家店收到的客訴、待處理件數、處理一筆待處理的客訴並回覆 |
| `complaint.h` | `categoryName`、`statusName`、`isValidText`、`MAX_REFUND` | 畫面名稱、文字格式檢查、退款上限 |
| `screen.h` | `setOrderSource(source)`、`OrderChoice`、`OrderSource` | 給訂單模組：接上後客訴改成選訂單；傳 `nullptr` 恢復選店家 |
| `screen.h` | `registerComplaintFeature(path = DEFAULT_PATH)` | 讀檔並接上前台入口 |
| `screen.h` | `runComplaint(io, store, catalog, clock)` | 直接開啟前台畫面（測試用） |
| `screen.h` | `wrapText(text, width)` | 依顯示寬度把長文字切成多行 |

依賴：`menu`（店家清單）、`account/account.h`（目前登入的顧客、學號格式）、`schedule`（台灣時間）、`common/input.h`、`ui`。
