# ads 模組：店家廣告投放

店員登入店家後台，輸入一行廣告文案並發布到前台首頁廣告板。全站只有一個版位，最新發布的店家會取代目前廣告；只有廣告所屬店家可以撤下。資料保存在 `data/advertisement.txt`。

店名由目前登入的店家自動帶入，不能自行指定。文案不可空白、不可含資料分隔符號或控制字元，顯示寬度最多 54 格；輸入 `0` 可取消。取代其他店家前會顯示對方店名並要求確認。

## 怎麼用

`main` 在讀入菜單後註冊一次：

```cpp
#include "ads/screen.h"

ads::registerAdsFeature();
```

進入「我是店家」並登入後，選擇後台「廣告投放」。發布成功後，前台首頁廣告標題顯示店名，文案顯示在標題下方；點擊廣告會開啟該店菜單。

## 對外 API

| 檔案 | 名稱 | 用途 |
| --- | --- | --- |
| `ads.h` | `AdsStore::load(path, catalog, error)`、`save()` | 讀寫廣告資料；資料檔不存在時建立空檔 |
| `ads.h` | `AdsStore::publish(storeId, message, catalog)` | 發布或更新有效店家的廣告；儲存失敗時保留舊資料 |
| `ads.h` | `AdsStore::unpublish(storeId)` | 僅允許目前廣告所屬店家撤下 |
| `ads.h` | `isValidMessage(message)` | 檢查文案內容與 54 格顯示寬度限制 |
| `screen.h` | `registerAdsFeature(path = DEFAULT_PATH)` | 載入廣告、更新前台廣告板並接上後台功能 |
| `screen.h` | `runAdsScreen(io, store, catalog, loadError)` | 開啟廣告投放畫面（測試用） |

`Result` 會明確指出無效店家、無效文案、沒有廣告、非廣告擁有者或儲存失敗。

## 編譯與測試

在 repo 根目錄執行產品及測試編譯指令，詳見根目錄 `AGENTS.md`。相關測試在 `tests/ads_test.cpp`。

## 依賴

- `menu/menu.h`：確認廣告店家存在並取得店名。
- `store_account/screen.h`：取得目前登入店家的身分。
- `ui/app.h`、`ui/features.h`、`ui/widgets.h`：更新前台版位、註冊後台功能及繪製介面。
- `common/input.h`：整行輸入與整數解析。
