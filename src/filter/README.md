# filter 模組：篩選店家

前台首頁的 🎯（首頁按 4）和分類圖示（便當、麵食…）都會開啟篩選頁（`ui::Feature::Filter`）。從分類圖示進來時，會先選好那個種類。

namespace 是 `filter`。設計和規格見 `document.md`。

## 怎麼用

`main` 在 `menu`、`review` 之後註冊一次：

```cpp
#include "filter/screen.h"

filter::registerFilterFeature();
```

其他模組只想用篩選邏輯：

```cpp
#include "filter/filter.h"

const auto infos = filter::describe(menu::catalog().stores(),
                                    [](int id) { return review::reviews().summary(id); },
                                    [](int id) { return partners::isPartnerStore(id); });
filter::Options options;
options.category = "便當";
options.rating = filter::MinRating::Four;
options.sort = filter::SortOrder::PriceLow;
for (const filter::StoreInfo& s : filter::apply(infos, options)) {
    // s.id、s.name、s.category、s.area、s.minPrice、s.rating10、s.reviewCount、s.partner
}
```

## 對外 API

| 檔案 | 函式／型別 | 用途 |
| --- | --- | --- |
| `screen.h` | `registerFilterFeature()` | 接上首頁 🎯 和分類圖示；選店家時用 `ui::openFeature(io, ui::Feature::Menu, 店名)` 開菜單 |
| `screen.h` | `runFilter(io, stores, ratingOf, isPartner, initialCategory, openStore)` | 篩選頁；評分、合作店、開店家的動作都可以換成假函式（測試用） |
| `screen.h` | `renderFilter(keys, state, stores, areas, openStore)` | 畫出篩選頁內容 |
| `filter.h` | `Options`、`PriceRange`、`MinRating`、`SortOrder` | 篩選條件與排序 |
| `filter.h` | `StoreInfo`、`describe(stores, ratingOf, isPartner)` | 把店家整理成篩選用資料（最低價、評分、是否合作店） |
| `filter.h` | `apply(stores, options)`、`passes(store, options)` | 篩選並排序、單一店家是否符合 |
| `filter.h` | `cheapestPrice(store)` | 最便宜（未售完）的餐點價格 |
| `filter.h` | `areasOf(stores)`、`categoryFromItem(item)`、`categoryEnglish(category)` | 商圈清單、分類圖示名稱換成中文種類、種類英文名 |

依賴：`menu`（`catalog()`、`categories()`）、`review`（`reviews().summary`）、`partners`（`isPartnerStore`）、`search`（`PAGE_SIZE`、`pageCount` 分頁）、`ui`。

測試位於 `tests/filter_test.cpp`。
