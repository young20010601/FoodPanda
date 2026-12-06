# menu 模組：店家與菜單

前台的「菜單」（`ui::Feature::Menu`）。內建台大周邊（公館商圈、溫州街、118巷）50 家餐廳，平均分在 8 個種類；顧客在首頁點店家卡片會看到那家店的菜單，按餐點號碼加入購物車。

namespace 是 `menu`。

## 怎麼用

`main` 一開始呼叫一次，會讀入店家資料並接上菜單畫面：

```cpp
#include "menu/screen.h"

menu::registerMenuFeature();  // 店家和菜單存在 data/stores.txt
```

其他模組查店家和餐點（例如購物車、搜尋、篩選）：

```cpp
#include "menu/screen.h"

if (const common::Store* store = menu::catalog().findStore("麥當勞")) {
    for (const common::MenuItem& item : store->items) {
        // item.id、item.name、item.price、item.stock
    }
}
const auto hotpot = menu::catalog().storesIn("火鍋");  // 某個種類的店家
```

**負責購物車的組員**：菜單上按餐點會呼叫 `ui::openFeature(io, ui::Feature::Cart, "店名｜餐點名稱")`，購物車功能裡用 `ui::selectedItem()` 讀到這個字串，再用 `findStore` 找到餐點。

## 對外 API

| 檔案 | 函式 | 用途 |
| --- | --- | --- |
| `screen.h` | `registerMenuFeature(path = DEFAULT_PATH)` | 讀入店家資料、接上菜單畫面 |
| `screen.h` | `catalog()` | 全域的店家資料 |
| `screen.h` | `runMenu(io, data, storeName)` | 開啟菜單；找不到店名就先列出所有店家 |
| `screen.h` | `homeCards(data)` | 首頁「為你推薦」的店家卡（便當、麵食、飲料各一家），`registerMenuFeature` 會用 `ui::setRecommended` 放上首頁 |
| `screen.h` | `renderStoreList(data, keys, notFound)`、`renderMenu(store, keys)` | 店家列表、單一店家菜單的畫面內容 |
| `menu.h` | `StoreCatalog::load(path)`、`save()` | 讀寫資料檔 |
| `menu.h` | `StoreCatalog::stores()`、`findStore(name / id)`、`storesIn(category)` | 查詢店家 |
| `menu.h` | `categories()`、`isValidCategory` | 8 個店家種類，跟首頁分類一樣 |
| `menu.h` | `isValidName` | 店名、餐點名稱、商圈的格式檢查 |
| `menu.h` | `defaultStores()` | 內建的 50 家預設店家（資料在 `default_stores.cpp`） |
| `menu.h` | `defaultsFingerprint()` | 預設店家表的指紋；資料檔記錄的指紋不同時，`load` 會自動同步預設店家 |

## 新增或修改預設店家

預設店家寫在 `default_stores.cpp`。程式第一次執行時會把它們抄進 `data/stores.txt`，之後都讀這個檔案。

直接改 `default_stores.cpp` 就好，**組員 pull 之後什麼都不用做，也不用刪 `data/stores.txt`**：

| 改法 | 程式怎麼處理 |
| --- | --- |
| 新增一家店 | 自動補進檔案 |
| 改已經存在的店（餐點、價格、店名、種類、商圈、新增餐點） | 發現預設資料的指紋變了，自動把那家店更新成最新版 |

新增店家、餐點的規則：

- **新店一律加在表的最後面**（標著「之後新增的店一律加在這裡」的地方）。店家編號照表的順序自動產生，插在中間會讓後面每家店的編號都移位，跟大家舊的資料檔對不起來，新店也會因為編號被占用而補不進去
- **新餐點加在那家店餐點清單的最後面**，理由一樣：餐點編號（店家編號 × 100 + 序號）照順序產生，插在中間會讓後面餐點的編號移位
- 店名不能跟現有的重複，重複會被略過
- 種類只能用 `categories()` 的 8 種；店家列表會依種類分組，加在最後面的店一樣出現在自己的種類裡
- 測試檢查每個種類 6～7 家，某一類加到第 8 家時要一起改 `tests/menu_test.cpp`

**做後台菜單編輯的組員**：自動同步會把預設店家整家換成 `default_stores.cpp` 的內容。店家在後台改過的店要加標記，讓 `syncDefaults` 跳過，不然改過的價格會被蓋回去。細節見 `document.md`。

資料結構 `common::Store`、`common::MenuItem` 在 `src/common/store.h`。

依賴：`common/store.h`、`common/input.h`、`ui/app.h`（`setRecommended`）、`ui/widgets.h`、`ui/features.h`。
