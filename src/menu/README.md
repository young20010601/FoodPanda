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
| `screen.h` | `setHomeDistanceProvider(provider)` | 首頁推薦卡的距離和送達時間改由 `provider(店家)` 回傳的 `HomeDistance{meters, minutes}` 提供（distance 模組使用），回傳 nullopt 時用商圈估算；外送費固定用結帳頁的 `cart::checkoutDeliveryCharges` |
| `screen.h` | `storeCard(store)` | 任一家店的卡片，評分、外送費、距離、送達時間跟首頁推薦卡同一套算法（有 `setHomeDistanceProvider` 時套用）；search 的「收藏店家」使用 |
| `screen.h` | `homeCards(data)` | 首頁「為你推薦」的店家卡（便當、麵食、飲料各一家），評分、評論數來自 `review::reviews().summary`；`registerMenuFeature` 用 `ui::setRecommendedProvider` 讓首頁每次重畫都重算 |
| `screen.h` | `renderStoreList(data, keys, notFound)`、`renderMenu(store, keys)` | 店家列表、單一店家菜單的畫面內容 |
| `menu.h` | `StoreCatalog::load(path)`、`save()` | 讀寫資料檔 |
| `menu.h` | `StoreCatalog::stores()`、`findStore(name / id)`、`storesIn(category)` | 查詢店家 |
| `menu.h` | `categories()`、`isValidCategory` | 8 個店家種類，跟首頁分類一樣 |
| `menu.h` | `isValidName` | 店名、餐點名稱、商圈的格式檢查 |
| `menu.h` | `defaultStores()` | 內建的 50 家預設店家（資料在 `default_stores.cpp`） |
| `menu.h` | `defaultsFingerprint()` | 預設店家表的指紋；資料檔記錄的指紋不同時，`load` 會自動同步預設店家 |
| `menu.h` | `addItem`、`renameItem`、`setPrice`、`setStock`、`takeStock`、`removeItem`、`findItem`、`isEdited`、`editMessage` | 後台修改菜單（見下方「後台修改菜單」） |
| `menu.h` | `setSalePrice`、`clearSale`、`originalPrice` | 餐點特價（見下方「特價」） |
| `menu.h` | `lowStockLabels(store)` | 後台「庫存不足」那一行的項目：庫存 0～5 份（`LOW_STOCK_LIMIT`）的餐點依菜單順序最多列 3 項，例如「滷蛋 剩 3」「排骨 售完」，多的寫「…等 N 項」；不限量不算。`registerMenuFeature` 會用 `ui::setLowStockProvider` 接上，只看目前登入的店家 |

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

**做後台菜單編輯的組員**：請用下一節的修改函式改菜單，不要直接改 `stores()` 裡的資料。用這些函式改過的店會自動記成「店家改過」，之後有人改 `default_stores.cpp` 時，這些店不會被自動同步蓋回預設值。

## 後台修改菜單

後台和前台共用同一份 `menu::catalog()`。用下面的函式改完會立刻存檔，前台下次畫菜單（例如顧客點進那家店）就看得到，不用重開程式。

```cpp
#include "menu/screen.h"

menu::StoreCatalog& data = menu::catalog();
const menu::EditResult r = data.addItem(storeId, "叉燒炒麵", 110);  // 庫存不填就是不限量
if (r != menu::EditResult::Ok) {
    io.out << menu::editMessage(r) << '\n';  // 例如「價格要是 1～100000 元。」
}
data.setPrice(itemId, 120);
data.setStock(itemId, 0);  // -1 不限量、0 售完、正數是剩幾份
data.renameItem(itemId, "招牌飯包");
data.removeItem(itemId);
```

| 函式 | 用途 | 可能的失敗原因 |
| --- | --- | --- |
| `addItem(storeId, name, price, stock = -1)` | 新增餐點，排在那家店最後面，編號自動給 | `NoSuchStore`、`BadName`、`BadPrice`、`BadStock`、`DuplicateName`（同店同名）、`Full`（超過 99 道） |
| `renameItem(itemId, name)` | 改餐點名稱 | `NoSuchItem`、`BadName`、`DuplicateName` |
| `setPrice(itemId, price)` | 改價格（1～100000）；特價中的餐點會一起取消特價 | `NoSuchItem`、`BadPrice` |
| `setSalePrice(itemId, salePrice)` | 設定特價（1～原價減 1） | `NoSuchItem`、`BadSalePrice` |
| `clearSale(itemId)` | 取消特價、恢復原價；沒在特價就什麼都不做 | `NoSuchItem` |
| `originalPrice(itemId)` | 特價中回傳原價，沒在特價回傳空值（`std::optional<int>`） | |
| `setStock(itemId, stock)` | 改庫存；`0` 售完時前台變灰色、按不到 | `NoSuchItem`、`BadStock` |
| `takeStock({{itemId, 份數}, ...})` | 結帳用：一次扣多道餐點的庫存，不限量的不扣；有一道下架或不夠就整批不扣。份數傳負數是退回庫存（付款失敗時） | `OutOfStock`、`Busy` |
| `removeItem(itemId)` | 刪除餐點 | `NoSuchItem` |
| `findItem(itemId)` | 用餐點編號找餐點 | 找不到回傳 `nullptr` |
| `isEdited(storeId)` | 這家店是不是在後台改過 | |
| `editMessage(result)` | 失敗原因的說明文字（中英文跟著介面語言） | |

失敗時什麼都不會改。目前還沒有新增、刪除店家或改店名的函式，需要的話跟負責 menu 的組員說。

## 特價

店家可以把單一餐點設成特價。**特價時 `MenuItem::price` 就是特價**，原價另外記在 menu 裡，所以購物車、拼單、訂單、報表照舊讀 `price` 就會收特價，不用改程式。要顯示原價的話：

```cpp
if (const auto original = menu::catalog().originalPrice(item.id)) {
    // 特價中：item.price 是特價，*original 是原價
}
```

前台菜單的特價餐點會顯示金色的特價，後面接灰色的「原價$N」。

## 後台操作

登入店家後，在後台選擇「菜單與庫存」即可管理目前登入店家的菜單；不會列出或允許修改其他店家。可新增餐點，或選取既有餐點修改名稱、價格、庫存。價格限 1～100000 元；庫存 `-1` 是不限量、`0` 是售完、正數是剩餘份數。永久刪除會先要求確認，售完則保留餐點資料，只把庫存設為 0。選取餐點後按「5 設定特價」輸入特價（輸入 0 取消），特價中會多一個「6 取消特價」；餐點列表上特價中的餐點標「（特價）」。

每次成功修改都會立即寫入 `data/stores.txt`。前後台共用 `menu::catalog()`，因此顧客重新開啟該店菜單時會看到最新內容；重新啟動後修改也會保留。

資料結構 `common::Store`、`common::MenuItem` 在 `src/common/store.h`。

依賴：`common/store.h`、`common/input.h`、`store_account/screen.h`（取得登入店家）、`ui/app.h`（`setRecommended`）、`ui/widgets.h`、`ui/features.h`。
