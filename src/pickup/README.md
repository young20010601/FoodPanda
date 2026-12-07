# pickup 模組：取餐提醒

前台首頁左上角的 🔔（`ui::Feature::PickupReminder`）。按下去會看到：

- **⏰ 預約時間到了**：自己的預約訂單中已經到時間的（資料來自 schedule 模組）
- **🥡 取餐通知**：其他模組送來的通知，例如「笑嘻嘻：餐點好了，請到櫃台取餐」；沒看過的標「[新]」

🔔 旁邊的紅色數字 = 沒看過的取餐通知 + 到時間的預約。打開 🔔 看過以後，通知就不再算進數字；到時間的預約要到「⏰ 預約訂餐」取消才會消失。

namespace 是 `pickup`。

## 怎麼用

`main` 一開始呼叫一次（要在 `schedule::registerScheduleFeature()` 之後）：

```cpp
#include "pickup/screen.h"

pickup::registerPickupFeature();  // 取餐通知存在 data/pickups.txt
```

**負責下單、接單的組員**：餐點做好時呼叫 `pickup::notify`，顧客首頁的 🔔 就會跳數字：

```cpp
#include "pickup/pickup.h"

// 學號用訂單上的顧客學號（account::currentUser()->studentId）
if (!pickup::notify(studentId, "椰林雞腿便當", "餐點好了，請到櫃台取餐")) {
    // 學號、店名或訊息格式不對（空白、含 '|' 或換行、超過 120 個位元組），沒有送出
}
```

## 對外 API

| 檔案 | 函式 | 用途 |
| --- | --- | --- |
| `pickup.h` | `notify(studentId, storeName, message)` | 給某位顧客一則取餐通知（時間是現在的台灣時間），立刻存檔 |
| `pickup.h` | `notices()` | 全域的通知資料 |
| `pickup.h` | `NoticeStore::load(path)`、`save()` | 讀寫資料檔 |
| `pickup.h` | `NoticeStore::notify(studentId, storeName, message, time)` | 新增通知，回傳編號；格式不對回傳 0 |
| `pickup.h` | `NoticeStore::of(studentId)`、`unreadCount(studentId)`、`markAllRead(studentId)` | 查詢某人的通知（由新到舊）、未讀數、標成看過 |
| `pickup.h` | `isValidText(text)` | 店名、訊息的格式檢查 |
| `screen.h` | `registerPickupFeature(path = DEFAULT_PATH)` | 讀入通知、把畫面接到 🔔、設定 🔔 的數字 |
| `screen.h` | `runPickup(io, store, reservations, catalog, clock)` | 直接開啟取餐提醒畫面（測試用） |
| `screen.h` | `bellCount(studentId, store, reservations, now)` | 🔔 要顯示的數字 |

依賴：`account/account.h`（`currentUser`）、`schedule/schedule.h`、`schedule/screen.h`（`reservations`、時間函式）、`menu/menu.h`、`menu/screen.h`（`catalog`）、`ui/app.h`（`setReminderCounter`）、`ui/widgets.h`、`ui/features.h`、`common/input.h`。
