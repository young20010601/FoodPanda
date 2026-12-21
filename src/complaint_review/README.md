# complaint_review 模組：後台客訴退款審核

後台儀表板「💵 客訴退款」卡片（`ui::Feature::RefundReview`）點進去的畫面：

- 上方顯示登入店家「N 件待處理 · 共 M 件」。
- 列出這家店收到的客訴（最新在前，一頁 10 筆，可換頁）：類別、狀態（待處理紅字）、顧客暱稱、時間、申請退款金額。不顯示學號。
- 輸入客訴號碼看內容（含訂單編號、說明、回覆）。待處理的可以選「1 同意退款 $N」（沒申請退款時是「1 已處理」）或「2 駁回」，接著輸入回覆，再輸入 1 確認才送出；處理後不能修改。任何一步輸入 `0` 取消，客訴維持待處理。
- 結果存進 `data/complaints.txt`（complaint 模組的資料檔），顧客在前台「📢 客訴 › 我的客訴」馬上看得到，🔔 也會多一則通知（例如「客訴已同意退款 $50，請到「客訴」看店家回覆」；沒申請退款是「客訴已處理」、駁回是「客訴已駁回」）。
- 同意的退款會從財務報表淨額扣除、在後台歷史訂單顯示「已退款 $N」（由 finance_report、order_history 讀 complaint 資料，見各自 README）。

儀表板卡片上的「N 件待審核」也由這個模組提供（`ui::setPendingRefundCounter`）。

namespace 是 `complaint_review`。

## 怎麼用

`main` 一開始呼叫一次，要在 `complaint::registerComplaintFeature()` 之後（客訴要先讀檔）：

```cpp
#include "complaint_review/screen.h"

complaint_review::registerComplaintReviewFeature();
```

## 對外 API（`screen.h`）

| 名稱 | 用途 |
| --- | --- |
| `PAGE_SIZE` | 一頁最多列幾筆客訴（10） |
| `runComplaintReview(io, store, storeId)` | 直接開啟審核畫面（測試用）；`storeId` 是空的時只顯示「請先登入店家帳號」 |
| `registerComplaintReviewFeature()` | 接上後台「💵 客訴退款」並設定儀表板待審核件數 |

依賴：`complaint`（客訴資料、`ofStore`、`pendingCount`、`resolve`、`reload`、`wrapText`）、`account`（`findUser` 查暱稱）、`menu/screen.h`（`catalog` 查店名）、`pickup`（`notify` 通知顧客）、`store_account/screen.h`（`currentStoreId`）、`common/input.h`、`schedule`（`formatTime`）、`ui`。
