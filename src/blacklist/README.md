# blacklist 模組：匿名奧客紀錄

店家可在訂單詳情查看顧客暱稱、各店奧客名及奧客行為紀錄，只能新增、修改或刪除自己店家建立的紀錄。

## 資料規則

- 店家畫面顯示顧客的完整暱稱（跟接單、訂單紀錄、顧客訊息、客訴退款、評論回覆一致），方便店家認人；學號只供內部配對，不出現在畫面。`maskedNickname`（例如「張無忌」→「張O忌」）用在顧客看得到的評論列表，保護評論者。
- 店家取的奧客名不遮罩；每位顧客全平台最多 5 個奧客名。
- 奧客名去首尾空白、大小寫不分後全域唯一；沿用暱稱的格式與顯示寬度限制。
- 行為描述最多 120 位元，不可空白或包含 `|`、換行、控制字元。
- 發生時間使用 `YYYY-MM-DD HH:MM`；地點固定為來源店家。

資料存在 `data/blacklist.txt`，首次執行會建立空檔。

## 使用方式

```cpp
#include "blacklist/screen.h"

blacklist::registerBlacklistFeature();
```

主畫面後台已有「奧客紀錄」入口；入口只列出目前登入店家建立的紀錄，依發生時間由新到舊排列，可點選進入詳情後修改或刪除本店紀錄。實際新增紀錄請先從「今日訂單／訂單紀錄」開啟訂單詳情，再選「查看／新增奧客紀錄」。

## 對外 API

| 檔案 | 名稱 | 用途 |
| --- | --- | --- |
| `blacklist.h` | `BlacklistStore::load/save` | 讀寫奧客紀錄資料 |
| `blacklist.h` | `aliasesOf/recordsOf/recordCount` | 查詢顧客的奧客名與行為 |
| `blacklist.h` | `recordsOfStore` | 查詢指定店家建立的奧客行為紀錄 |
| `blacklist.h` | `addAlias/addRecord/updateRecord/removeRecord` | 新增及維護奧客資料 |
| `blacklist.h` | `maskedNickname` | 回傳遮罩後的暱稱（例如「張O忌」），review 模組在顧客看得到的評論列表使用 |
| `screen.h` | `registerBlacklistFeature` | 接上後台奧客紀錄入口 |
| `screen.h` | `runCustomerRecordScreen` | 顯示及維護指定顧客的紀錄 |

依賴：`account/account.h` 的學號與暱稱驗證、`store_account/screen.h` 的目前登入店家、`ui` 共用畫面元件、`common/input.h` 的整行輸入。
