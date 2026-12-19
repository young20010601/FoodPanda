| `screen.h` | `submitDueReservations()` | 把所有人到時間、已付款的預約送出成訂單；程式啟動、畫前台首頁（pickup）、打開預約畫面時呼叫 |
| `screen.h` | `submitDue(store, now, submit)`、`Submitter`、`submitAsOrder(r, error)` | 送出的步驟（測試可換送出函式）；正式送出存進 customer_orders、有備註就用逐店訂單編號存進 order_notes、排行榜 +1、🔔 通知 |
| `screen.h` | `toOrder(r)` | 已付款的預約轉成 `customer_orders::OrderRecord` |
| `schedule.h` | `ScheduleStore::duePaid(now)` | 所有人已到時間、已付款的預約 |
# schedule 模組：預約訂餐

前台首頁的「⏰ 預約訂餐」（`ui::Feature::ScheduledOrder`）。登入的顧客可以先選好店家、餐點和取餐時間（今天起 7 天內、至少 30 分鐘後），確認後可以寫一句給店家的備註、給小費，再用綁定的信用卡付款（金額跟購物車結帳一樣含運費、套用優惠，再加小費），付款成功預約才會存起來，可以查看和取消；時間到了會自動送出成一般訂單（「訂單與記帳」看得到，可以確認收餐、評論、客訴、記帳，系所排行榜 +1），🔔 會收到通知。

namespace 是 `schedule`。

## 怎麼用

`main` 一開始呼叫一次，要放在 `menu::registerMenuFeature()` 之後（預約要查店家和餐點）：

```cpp
#include "schedule/screen.h"

schedule::registerScheduleFeature();  // 預約存在 data/schedules.txt
```

其他模組查某人的預約（例如之後下單功能要把到時間的預約送出）：

```cpp
#include "schedule/screen.h"

for (const schedule::Reservation* r : schedule::reservations().of(user.studentId)) {
    // r->time（台灣時間）、r->storeId、r->lines（每種餐點的 itemId 和 quantity）、r->paid（實付，0 是沒付款的舊預約）、r->itemSubtotal、r->deliveryFee、r->deliveryPayable、r->itemDiscount、r->tip、r->storeName；r->lines[i].unitPrice、name（付款時的單價和名稱）
    // 店名、餐點名稱、價格用 menu::catalog().findStore(r->storeId) 查
}
```

## 操作

1. 沒登入時，畫面會請你先登入，按 1 開啟帳號畫面
2. 按 1「新增預約」：依序選種類 → 店家 → 餐點和份數（可以選好幾種，選好了直接按 Enter）→ 日期 → 輸入時間（例如 `12:30`，全形冒號也可以）→ 輸入 1 確認 → 輸入給店家的備註（直接按 Enter 表示不寫）→ 輸入小費（0 表示不給）→ 選信用卡付款（沒綁卡的話先到首頁「💳 付款」新增）；時間到了自動送出，到「🧾 訂單與記帳」看
3. 任何一步直接按 Enter 就取消（備註那一步除外：按 Enter 是不寫備註），不會存任何東西；輸入錯誤會提示重新輸入
4. 「我的預約」依時間排列，按號碼看內容，可以取消（已付款的會顯示退款金額）

## 對外 API

| 檔案 | 函式 | 用途 |
| --- | --- | --- |
| `screen.h` | `registerScheduleFeature(path = DEFAULT_PATH)` | 讀入預約、接上首頁按鈕（🔔 提醒數改由 pickup 模組設定） |
| `screen.h` | `reservations()` | 全域的預約資料 |
| `screen.h` | `runSchedule(io, store, catalog, clock, payer = payByCard)` | 預約畫面；`clock` 回傳「現在」，`payer` 是確認後的付款，測試都可以換成假函式 |
| `screen.h` | `payByCard(io, studentId, amount, notice)`、`Payer` | 用 payment 模組選卡並完成信用卡模擬付款；失敗時原因寫進 `notice` |
| `schedule.h` | `ScheduleStore::load(path)`、`save()`、`add(r)`、`remove(id)` | 讀寫預約；`add`、`remove` 會自動存檔 |
| `schedule.h` | `ScheduleStore::of(studentId)`、`find(id)`、`dueCount(studentId, now)` | 查詢某人的預約（依時間排序）、到時間的筆數 |
| `schedule.h` | `nowTaipei()`、`formatTime`、`parseTime`、`parseClock`、`checkTime` | 台灣時間與預約時間的檢查 |
| `schedule.h` | `totalPrice(r, store)` | 依目前菜單算總價，已下架的餐點不算錢 |

依賴：`account/account.h`（`currentUser`、`findUser`）、`payment/screen.h`、`payment/payment.h`（`chooseCard`、`completePayment`）、`cart/cart.h`、`cart/screen.h`（`findBestPrice`、`checkoutDeliveryCharges`、`checkoutPromotions`）、`customer_orders/customer_orders.h`（`orders().add`）、`ranking/ranking.h`（`recordOrder`）、`pickup/pickup.h`（`notify`）、`menu/menu.h`、`menu/screen.h`（`catalog`）、`common/store.h`、`common/user.h`、`common/input.h`、`ui/widgets.h`、`ui/features.h`。
