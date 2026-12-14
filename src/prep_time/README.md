# prep_time 模組：預計備餐時間

店家在後台「⏰ 備餐時間」輸入自己店的平均備餐時間（1～120 分鐘），前台的送達時間會用這個值加上外送時間：

- 📍 距離頁的步行／自行車／摩托車時間（distance 模組）
- 首頁「為你推薦」店家卡的 🛵 分鐘（menu 模組，程式啟動時算一次）
- 前台導覽列與首頁底列的 🛵 外送倒數（本模組註冊 `ui::setDeliveryProvider`）

namespace 是 `prep_time`。

## 使用方式

```cpp
#include "prep_time/screen.h"

prep_time::registerPrepTimeFeature();  // 要在 menu、customer_orders 之後
```

其他模組只要查備餐時間：

```cpp
#include "prep_time/prep_time.h"

const int minutes = prep_time::minutesOf(storeId).value_or(prep_time::DEFAULT_MINUTES);
```

## 對外 API

| 檔案 | API | 用途 |
| --- | --- | --- |
| `prep_time.h` | `minutesOf(storeId)` | 查店家的平均備餐時間；沒設定回傳 `nullopt`。每次重新讀檔，後台改了前台馬上看得到 |
| `prep_time.h` | `setMinutes(storeId, minutes, error)` | 設定店家的平均備餐時間，範圍 `MIN_MINUTES`～`MAX_MINUTES` |
| `prep_time.h` | `DEFAULT_MINUTES`、`MIN_MINUTES`、`MAX_MINUTES` | 預設 15 分鐘，可設定 1～120 分鐘 |
| `prep_time.h` | `setDataPath(path)`、`dataPath()` | 換資料檔位置（測試用） |
| `screen.h` | `runPrepTimeScreen(io, storeId)` | 後台設定畫面 |
| `screen.h` | `arrivalOf(orders, estimateMinutes)` | 從 `customer_orders::deliveryEstimates()` 取得外送中訂單 ETA，提供給 UI 倒數 |
| `screen.h` | `registerPrepTimeFeature()` | 接上後台 ⏰ 並註冊外送倒數的資料來源 |

## 資料檔

`data/prep_times.txt`，格式見 `document.md`。檔案不存在時所有店家都當作沒設定（用預設 15 分鐘），第一次設定時自動建立。

依賴：`store_account::currentStoreId()` 取得登入店家、`account::currentUser()` 取得顧客學號、`customer_orders::orders()` 取得訂單、`distance::DistanceStore` 算外送時間、`menu::catalog()` 查店家商圈、`ui` 畫面元件。
