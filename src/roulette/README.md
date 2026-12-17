# roulette 模組：美食轉盤

前台首頁「🎰 美食轉盤」入口。顧客選擇店家類別後，轉盤會從該類別中至少有一道未售完餐點的店家等機率抽出一家；顧客可前往菜單、重新抽選或改選類別。

店家類別與菜單直接使用 `menu::categories()` 和 `menu::catalog()`，不另存轉盤資料。轉盤以 ANSI 色塊呈現動態扇形，每家店一個扇區，固定指針指向轉盤右側；扇區內顯示店名（較長名稱縮短），停止後以金色標示中選扇區。轉動時約 7 秒逐漸減速，並嘗試發出終端機提示音；提示音是否可聽取決於終端機設定。

namespace 是 `roulette`。

## 怎麼用

`main` 在 `menu::registerMenuFeature()` 之後註冊一次：

```cpp
#include "roulette/screen.h"

roulette::registerRouletteFeature();
```

## 對外 API

| 檔案 | 名稱 | 用途 |
| --- | --- | --- |
| `roulette.h` | `eligibleStores(stores, category)` | 取得類別相符且至少有一道未售完餐點的店家 |
| `screen.h` | `runRoulette(io, stores, openStore)` | 開啟轉盤畫面；`openStore` 是前往店家菜單的動作，測試可替換 |
| `screen.h` | `registerRouletteFeature()` | 接上首頁既有的美食轉盤入口 |

測試位於 `tests/roulette_test.cpp`。

## 依賴

- `menu`：店家種類與菜單目錄。
- `ui`：前台功能入口、終端機畫面、動畫等待與 ANSI 色彩。
- `common/store.h`：共用店家和餐點資料結構。
