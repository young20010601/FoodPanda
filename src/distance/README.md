# distance 模組：離線距離與交通時間估算

提供使用者起點與餐廳商圈的離線距離、步行／自行車／摩托車時間及建議外送費。
座標與規則皆為本機示範資料，不呼叫地圖 API，也不宣稱即時路況或精確道路路線。

namespace 是 `distance`。

## 使用方式

```cpp
#include "distance/screen.h"

distance::registerDistanceFeature();
```

主程式會把 `ui::Feature::Distance` 和 `ui::Feature::DeliveryMap` 接到同一個文字畫面。
顧客有外送中逐店訂單時，地圖會列出店家並允許選一筆查看文字路線、距離、摩托車預估，
以及沿用既有訂單時間與備餐／外送估算的預計送達時間與剩餘分鐘。
沒有外送中訂單時，畫面保留離線估算與示範路線，不表示真實配送位置或即時路況。
外送地圖以北方朝上的方格示意，按起點與店家／商圈座標放置 S、D 標記，並用方向線連接；
圖上標示指南針、圖例與「座標示意直線，非實際道路」，仍保留既有距離與送達 ETA。

## 外部 API

| 檔案 | API | 用途 |
| --- | --- | --- |
| `distance.h` | `haversineMeters(...)` | 計算兩組座標的直線距離（公尺） |
| `distance.h` | `DistanceStore::load()` | 建立或讀取座標資料與規則檔 |
| `distance.h` | `DistanceStore::estimate(...)` | 回傳距離、三種交通時間與依公尺數的運費（`deliveryFee` 只剩測試用；畫面顯示的運費用 `cart::checkoutDeliveryCharges`，跟結帳一樣） |
| `distance.h` | `DistanceStore::findStoreLocation(...)` | 依精確店家座標、商圈座標順序取得地圖目的地 |
| `distance.h` | `formatMapDiagram(origin, destination)` | 依座標產生北朝上的文字方格圖 |
| `distance.h` | `savePreference/loadPreference` | 依學號保存已知起點名稱 |
| `screen.h` | `registerDistanceFeature()` | 接上距離與外送地圖功能，並用 `ui::setLocationProvider` 提供首頁左上「📍 位置」、用 `menu::setHomeDistanceProvider` 提供首頁推薦卡的距離和送達時間 |
| `screen.h` | `runDistanceScreen(io)` | 顯示文字距離與區域路線畫面 |

## 資料檔

- `data/distance_locations.txt`
- `data/distance_rules.txt`
- `data/distance_preferences.txt`

缺少座標或規則檔時會在程式內建立預設資料。店家座標可日後以 `S|店家編號|緯度|經度` 加入；沒有精確座標時回退商圈座標。

依賴：`menu::catalog()` 取得店家商圈、`account::currentUser()` 取得學號、`prep_time::minutesOf()` 取得店家備餐時間、`ui` 畫面元件。
