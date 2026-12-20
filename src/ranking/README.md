# ranking 模組：系所排行榜

前台的「🏆 系所排行榜」（`ui::Feature::DeptRanking`，首頁右下角卡片）。依每位顧客所屬系所，累計各系的訂單數即時排名；首頁小卡片顯示前三名。

namespace 是 `ranking`。

## 怎麼用

`main` 一開始呼叫一次，會讀入資料、把前三名放到首頁，並接上排行榜畫面：

```cpp
#include "ranking/ranking.h"

ranking::registerRankingFeature();  // 資料存在 data/dept_orders.txt
```

**負責送出訂單的組員**：每成立一筆訂單，呼叫一次 `ranking::recordOrder`，排行和首頁會立刻更新：

```cpp
#include "account/account.h"
#include "ranking/ranking.h"

if (const common::User* user = account::currentUser()) {
    ranking::recordOrder(*user);  // 該系 +1 並存檔
}
```

結帳成功會呼叫 `recordOrder` 把單數加 1；`data/dept_orders.txt` 不存在時自動建立空檔，從 0 開始（2026-12-20 起不再放示範單數；舊的檔案要刪掉才會歸零）。

## 對外 API

| 函式 | 用途 |
| --- | --- |
| `registerRankingFeature(path = DEFAULT_PATH)` | 讀入資料、更新首頁前三名、接上排行榜畫面 |
| `recordOrder(user)` | 成立一筆訂單時呼叫：`user.department` +1、存檔、更新首頁；系所不合法或存檔失敗回傳 `false` |
| `store()` | 全域的排行資料，可以用 `store().ordersOf(系所)`、`store().ranking()` 查詢 |
| `RankingStore::load(path)`、`save()` | 讀寫資料檔 |
| `RankingStore::ranking()` | 有單的系所，單數由多到少；同單數同名次 |
| `renderRanking(store, me)` | 排行榜畫面內容（測試用） |

依賴：`account/account.h`（系所清單 `departments()`、`currentUser()`）、`common/user.h`、`common/input.h`、`ui/app.h`（`setRanking`）、`ui/features.h`、`ui/widgets.h`。
