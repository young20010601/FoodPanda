# review 模組：評論

前台「💬 評論」（`ui::Feature::Reviews`，首頁 25 號）：

- **寫評論**：從自己「已確認收餐」的訂單（customer_orders）選一筆，給 1～5 星，可以加一段文字（也可以只給星等）。每家店的每筆訂單只能評一次。
- **看店家評論**：選種類 → 選店家，顯示平均星等與評論數；可以切換「最新」「星等高到低」「星等低到高」排序，最多列 20 則。
- **我的評論**：列出自己寫過的評論和店家回覆。

評論者的暱稱用 `blacklist::maskedNickname` 遮罩顯示（例如「張O忌」），不顯示學號。

namespace 是 `review`。資料存在 `data/reviews.txt`，不存在時自動建立空檔。

## 怎麼用

`main` 一開始呼叫（要在 `menu::registerMenuFeature()` 之後）：

```cpp
#include "review/screen.h"

review::registerReviewFeature();  // 接上前台「💬 評論」
```

其他模組要顯示某家店的評分（例如首頁推薦店家卡的 `ui::StoreCard::rating10`、`reviews`）：

```cpp
#include "review/review.h"

const review::Summary s = review::reviews().summary(storeId);
card.rating10 = s.average10;  // 例如 43 代表 4.3，沒有評論是 0
card.reviews = s.count;
```

### 給負責後台的組員：做「回覆評論」畫面

後台「回覆評論」（`ui::Feature::ReplyReviews`）還沒有畫面，店家目前看不到評論。要做的事：

1. 寫一個畫面，用 `ui::registerFeature(ui::Feature::ReplyReviews, ...)` 接上。
2. 用 `store_account::currentStore()` 取得登入的店家，`reviews().ofStore(店家編號, 排序)` 列出評論，`summary(店家編號)` 顯示平均星等；星等可用 `starsText` 畫成「★★★★☆」，暱稱用 `blacklist::maskedNickname` 遮罩。
3. 店家回覆用 `reviews().reply(評論編號, 回覆)`；回覆不可空白、要符合 `isValidText(回覆, false)`，可以修改已有的回覆。顧客在前台馬上看得到。
4. 不要在店家畫面顯示顧客學號。

不需要改 review 的程式。

## 對外 API

| 檔案 | 名稱 | 用途 |
| --- | --- | --- |
| `review.h` | `Review`、`SortOrder`、`Summary` | 一則評論、排序方式（最新、星等高到低、星等低到高）、評分摘要（評論數、平均星等 ×10） |
| `review.h` | `reviews()` | 全域評論資料 |
| `review.h` | `ReviewStore::load(path)`、`save()` | 讀寫資料檔 |
| `review.h` | `ReviewStore::add(draft)` | 送出評論，回傳新編號；格式不對、這筆訂單已評過或存不進去回傳 0 |
| `review.h` | `find(id)`、`ofOrder(storeOrderId)`、`of(studentId)` | 查一則、查某筆店家訂單的評論、查某位顧客的評論（由新到舊） |
| `review.h` | `ofStore(storeId, order)`、`summary(storeId)` | 某家店的評論（依排序）、平均星等與評論數 |
| `review.h` | `reply(id, text)` | 給後台用：店家回覆（可修改） |
| `review.h` | `isValidText(text, allowEmpty)`、`starsText(stars)` | 文字格式檢查、畫星等 |
| `screen.h` | `registerReviewFeature(path = DEFAULT_PATH)` | 讀檔並接上前台入口 |
| `screen.h` | `runReviews(io, store, orders, catalog, clock)` | 直接開啟前台畫面（測試用） |

依賴：`customer_orders`（已完成的訂單）、`menu`（店家清單）、`account`（目前登入的顧客、學號與暱稱格式）、`blacklist/blacklist.h`（暱稱遮罩）、`complaint/screen.h`（`wrapText` 長文字換行）、`schedule`（台灣時間）、`common/input.h`、`ui`。
