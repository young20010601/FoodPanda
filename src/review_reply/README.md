# review_reply 模組：後台回覆評論

後台儀表板「⭐ 店家評分」卡片（`ui::Feature::ReplyReviews`）點進去的畫面：

- 上方顯示登入店家的平均星等、評論數、待回覆數。
- 列出這家店的評論（最新在前，一頁 10 則，可換頁）：星等、顧客暱稱（完整顯示，不遮罩）、時間、內文，以及「未回覆」或店家回覆。不顯示學號。
- 輸入評論號碼就能回覆；已經回覆的可以修改。回覆時輸入 `0` 取消。回覆不能空白、不能含 `|` 或換行，最多 300 位元組（約 100 個中文字），格式不對會提示重新輸入。
- 回覆存進 `data/reviews.txt`（review 模組的資料檔），顧客在前台「💬 評論 › 我的評論」和「看店家評論」馬上看得到，🔔 也會多一則「店家回覆了您的評論，請到「評論」查看」（修改回覆是「店家修改了評論回覆，請到「評論」查看」，內容沒變就不通知）。

儀表板卡片上的評分和「N 則評論待回覆」也由這個模組提供（`ui::setRatingCounter`、`ui::setPendingReviewCounter`），沒有評論時顯示「尚無評論」。

namespace 是 `review_reply`。

## 怎麼用

`main` 一開始呼叫一次，要在 `review::registerReviewFeature()` 之後（評論要先讀檔）：

```cpp
#include "review_reply/screen.h"

review_reply::registerReviewReplyFeature();
```

## 對外 API（`screen.h`）

| 名稱 | 用途 |
| --- | --- |
| `PAGE_SIZE` | 一頁最多列幾則評論（10） |
| `pendingCount(store, storeId)` | 某家店還沒回覆的評論數 |
| `runReviewReply(io, store, storeId)` | 直接開啟回覆畫面（測試用）；`storeId` 是空的時只顯示「請先登入店家帳號」 |
| `registerReviewReplyFeature()` | 接上後台「回覆評論」並設定儀表板評分卡片 |

依賴：`review`（評論資料、`reply`、`isValidText`、`starsText`）、`store_account/screen.h`（`currentStoreId`）、`complaint/screen.h`（`wrapText` 長文字換行）、`menu/screen.h`（`catalog` 查店名）、`pickup`（`notify` 通知顧客）、`schedule`（`formatTime`）、`ui`。
