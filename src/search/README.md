# search 模組：搜尋店家和餐點

前台首頁的「🔍 搜尋店家、餐點…」（首頁按 3，`ui::Feature::Search`）。輸入關鍵字按 Enter，列出店名、種類或商圈符合的店家、名稱符合的餐點；按號碼進入那家店的菜單。

namespace 是 `search`。設計和規格見 `document.md`。

## 怎麼用

`main` 一開始呼叫一次：

```cpp
#include "search/screen.h"

search::registerSearchFeature();  // 搜尋 menu::catalog() 的店家和餐點
```

其他模組只想用比對邏輯（例如篩選）：

```cpp
#include "search/search.h"

const auto results = search::searchStores(menu::catalog().stores(), "雞腿");
for (const search::SearchResult& r : results) {
    // r.kind：StoreName（店名符合）、StoreCategory（種類符合）、StoreArea（商圈符合）、Item（餐點符合）
    // r.storeName、r.category、r.area、r.itemName、r.price、r.soldOut
}
```

## 對外 API

| 檔案 | 函式 | 用途 |
| --- | --- | --- |
| `screen.h` | `registerSearchFeature()` | 接上首頁的搜尋功能；選結果時用 `ui::openFeature(io, ui::Feature::Menu, 店名)` 開菜單 |
| `screen.h` | `runSearch(io, stores, openStore)` | 搜尋頁；`openStore` 是選了結果要做的事（測試可換成假函式） |
| `screen.h` | `applyKeyword(state, stores, text)`、`renderSearch(keys, state, openStore)` | 搜尋並更新狀態、畫出搜尋頁內容 |
| `search.h` | `matches(text, keyword)` | 子字串比對，英文不分大小寫 |
| `search.h` | `searchStores(stores, keyword)` | 搜尋結果：先店家（店名、種類或商圈符合）、再餐點 |
| `search.h` | `pageCount(total)`、`PAGE_SIZE` | 分頁（一頁 10 筆） |

依賴：`common/store.h`、`menu/screen.h`（`catalog()`）、`ui/widgets.h`（`runScreen` 的 `onText`）、`ui/features.h`。
