# partners 模組：合作店家

提供台大學生合作店家清單，並接上前台「合作店家」入口。顧客可從清單開啟店家菜單；個人結帳的學生 9 折由 `cart` 模組計算。

目前清單是 **Demo 示範資料，不代表真實簽約**：三米三（店家編號 6）、59 麵館（9）、阿孟河粉（11）。新增或移除合作店時，請更新 `partnerStoreIds()`；店家編號來自 `menu::catalog()`。

合作店家資格由專案維護者設定，沒有店家後台申請流程。學生資格沿用目前登入帳號；本模組不讀取或保存學號。

## 怎麼用

`main` 在 `menu::registerMenuFeature()` 之後註冊一次：

```cpp
#include "partners/screen.h"

partners::registerPartnersFeature();
```

購物車可透過 `partners::isPartnerStore(storeId)` 查詢店家是否在名單中；結帳仍由 `cart` 判斷登入狀態並套用優惠。

## 對外 API

| 檔案 | 函式 | 用途 |
| --- | --- | --- |
| `partners.h` | `partnerStoreIds()` | 取得程式內核准的合作店家編號 |
| `partners.h` | `isPartnerStore(storeId)` | 查詢店家是否在合作名單 |
| `screen.h` | `registerPartnersFeature()` | 接上前台「合作店家」入口 |
| `screen.h` | `runPartnersScreen(io)` | 顯示合作店家清單（測試用） |

測試位於 `tests/partners_test.cpp`。合作店名單是示範資料，實際合作店家尚待確認。
