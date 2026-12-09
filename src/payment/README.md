# payment 模組：綁定信用卡與結帳付款

顧客可綁定信用卡、查詢卡片、刪除卡片或設定預設卡，並在購物車結帳時選擇小費與現金或已綁定信用卡。小費以新台幣整數輸入，0 表示不給；負數、非數字及會造成總額溢位的金額會要求重新輸入。信用卡付款是符合課程規範的**離線本機模擬**：選擇有效卡片即視為付款成功，不會連接金流、網路或其他外部服務，也不會真的扣款。請勿輸入真實卡片資料；終端機會顯示輸入中的卡號與 CVV。

完整卡號只在新增卡片的當次輸入中用來驗證與取得末四碼。`data/payment_cards.txt` 僅保存遮罩卡號、到期年月與顧客學號；不保存完整卡號或 CVV。卡片依登入顧客學號區隔。

## 怎麼用

`main` 註冊付款功能：

```cpp
#include "payment/screen.h"

payment::registerPaymentFeature();  // 卡片資料存在 data/payment_cards.txt
```

顧客登入後可從前台「付款」管理信用卡。結帳時可另選「現金付款」或「信用卡付款」；有綁卡不代表自動使用信用卡，選擇信用卡後還需選定一張卡。付款完成後購物車清空，並呼叫 `ranking::recordOrder` 更新顧客系所的訂單數。

卡號須為 16 位數字，有效期限須為尚未到期的 `MM/YY`，CVV 須為 3 位數字。卡片畫面顯示 `****-****-****-末四碼`。刪除預設卡時，若仍有其他卡片，會自動將第一張剩餘卡片設為預設。

## 對外 API

| 檔案 | 名稱 | 用途 |
| --- | --- | --- |
| `payment.h` | `isValidCardNumber`、`isValidCvv`、`parseExpiryDate`、`isValidExpiryDate` | 驗證卡號、CVV 與有效期限 |
| `payment.h` | `PaymentCardStore::load(path, error)`、`save()` | 載入或保存遮罩卡片資料；缺檔時建立空資料檔 |
| `payment.h` | `PaymentCardStore::addCard`、`cardsOf`、`findCard`、`defaultCard` | 新增並查詢顧客的已綁定卡片 |
| `payment.h` | `PaymentCardStore::removeCard`、`setDefault` | 刪除卡片或設定預設卡 |
| `payment.h` | `totalWithTip(amountDue, tipAmount)` | 將非負整數小費加到折後應付金額；負數或總額溢位回傳空值 |
| `payment.h` | `completePayment(cards, studentId, method, cardId, amount)` | 驗證現金或信用卡付款條件；`amount` 為含小費的最終應付金額 |
| `screen.h` | `registerPaymentFeature(path = DEFAULT_PATH)` | 載入卡片資料並接上前台「付款」功能 |
| `screen.h` | `runPaymentScreen(io, cards)`、`chooseTip(io, amountDue)`、`chooseCard(io, studentId, notice)` | 顯示卡片管理畫面、在結帳時輸入小費及選擇卡片 |

卡片資料格式：

```text
PAYMENT_CARDS|1|下一個卡片編號
CARD|卡片編號|顧客學號|****-****-****-末四碼|到期月份|到期西元年|是否預設（0/1）
```

缺少檔案時會建立資料夾與空資料檔；無效資料檔不會被當成有效卡片使用。測試位於 `tests/payment_test.cpp`。

## 依賴

- `account/account.h`：檢查顧客學號並取得目前登入者。
- `common/input.h`：以整行輸入解析選項。
- `ui/features.h`、`ui/widgets.h`：註冊前台功能與顯示終端機介面。
