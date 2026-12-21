| `screen.h` | `checkoutDeliveryCharges(items)`、`checkoutPromotions(items)`、`checkoutPricingError(error)` | 結帳用的各店運費、目前可用優惠（依登入者）與計價失敗說明，跟購物車結帳同一套規則；schedule 預約付款用它們搭配 `findBestPrice`，算出跟結帳一致的金額 |
# cart 模組：購物車與折價試算

顧客可從菜單加入餐點、調整數量、移除餐點，並查看每家店的小計及結帳摘要。結帳可選擇現金或已綁定信用卡；付款為本機模擬，成功後會清空購物車並更新系所排行榜。折價引擎支援指定店家折扣、指定餐點折扣、整筆百分比優惠、買 X 送 Y，以及每家店滿 179 元免運；同一筆結帳只套用一種一般優惠，由引擎挑出實付最低者。

首頁「8 折棄單」入口可刊登自己訂了但不再需要的一份餐點，其他顧客可按原價 8 折加入購物車；每份刊登只能由一位顧客保留，從購物車移除或清空時會釋出。只能刊登**自己今天（台灣時間）的訂單裡、店家已接單（外送中或已完成）、沒有客訴或退款申請**的餐點，訂幾份最多刊登幾次，原價用訂購時的單價；不能從菜單任意挑選。刊登與折扣價格快照存在 `data/abandoned_meals.txt`，缺檔時會自動建立。購買會加入購物車，跟一般餐點一起結帳。此入口尚未嵌入店家菜單頁。

購物車依顧客學號存在 `data/cart_data.txt`，程式重新啟動後會載入；第一次執行會自動建立資料夾與空資料檔。載入時依目前菜單還原一般餐點名稱、價格並檢查庫存，棄單餐點則依刊登資料還原名稱與 8 折價格。格式錯誤、已刪除或目前無法購買的一般餐點會略過並提示。棄單餐點每位顧客每個月最多刊登 3 次（台灣時間日曆月），不能購買自己刊登的餐點。結帳先顯示折價後應付金額，顧客輸入非負整數小費後即更新最終應付總額；每家店可以各寫一句備註給店家（可不寫），再選現金或有效綁定卡完成本機模擬付款；不會送出真實訂單或扣款。畫面中的基本運費是依店家商圈估算的示範值，正式運費由呼叫端提供給折價 API。

登入顧客的個人結帳會把合作店一般餐點小計合併計算 9 折，運費與小費不折；棄單餐點不再疊加學生折扣。學生優惠會與其他優惠比較、只採用實付最低的一種。若其他優惠勝出，結帳會提示本次採用的方案。多人拼單摘要不套用此優惠。`partners` 的合作名單目前明確標為 Demo 示範資料，不代表真實簽約。

## 多人拼單

前台首頁的「併單」入口可建立或加入一筆拼單。建立者選擇餐廳後會取得 6 位數代碼，其他登入顧客輸入代碼即可加入。每位顧客同時只能參加一筆拼單；拼單只接受指定餐廳的餐點。建立者選好餐廳、或其他人用代碼加入成功後，會直接打開那家店的菜單；拼單頁的「瀏覽「店名」菜單／加入拼單餐點」也直接打開這家店，不用再從所有店家裡找。從菜單選餐時，餐點會存到該顧客的拼單明細，不會更動個人購物車。

拼單頁會按學號列出每位參與者的餐點與小計，再顯示合併小計、一次外送費及試算應付金額。滿額免運以所有參與者的合併小計計算；棄單餐點不加入拼單。參與者可調整或移除自己的餐點並退出；建立者可解散整筆拼單。資料存於 `data/group_orders.txt`，缺檔時會自動建立。

拼單目前只提供本機保存與結帳摘要試算，不會送出訂單、付款或通知店家。

## 怎麼用

`main` 一開始在讀入菜單後註冊功能：

```cpp
#include "cart/screen.h"

cart::registerCartFeatures();  // 購物車資料存在 data/cart_data.txt
```

菜單選餐會以 `ui::Feature::Cart` 開啟購物車；未參加拼單時，首頁「去結帳」及折價入口會開啟個人結帳，顧客可選現金或已綁定信用卡；首頁「8 折棄單」入口則開啟已完成餐點的刊登與購買頁。信用卡需先從前台「付款」管理；綁卡不會強制使用信用卡。付款是離線本機模擬，不會真的扣款。參加拼單時，首頁「去結帳」改顯示合併摘要；個人購物車仍可從購物車內查看個人結帳。購物車以目前登入顧客的學號區分。店家改價或設特價後，已在購物車裡的一般餐點會跟著變成菜單目前的價格（進入購物車或結帳、按 Enter 時更新）；結帳畫面開著時才改價的話，按付款會先提示、不付款，看過新金額再按一次。棄單餐點維持刊登時的 8 折價。

其他模組可直接呼叫最低價試算：

```cpp
#include "cart/cart.h"

const std::vector<cart::CartLine> items = {
    {1, "測試店", 101, "招牌餐", 100, 2},
};
const std::vector<cart::DeliveryCharge> delivery = {{1, 15}};
const std::vector<cart::Promotion> promotions = {
    cart::OrderPercentPromotion{"整筆 8 折優惠", 20},
    cart::FreeShippingPromotion{"滿 $179 免運"},
};

const cart::PricingResult result = cart::findBestPrice(items, delivery, promotions);
if (result.quote) {
    // result.quote->promotionName、totalDiscount、amountDue
}
```

百分比折抵採整數四捨五入（正數 0.5 元進位）；商品折扣不折運費。免運門檻按每家店的餐點小計分別判斷。

## 對外 API

| 檔案 | 名稱 | 用途 |
| --- | --- | --- |
| `cart.h` | `Cart` | 新增餐點、調整份數、移除餐點與清空購物車；新增時可檢查庫存 |
| `cart.h` | `CartLine`、`DeliveryCharge` | 傳入餐點明細與各店運費 |
| `cart.h` | `Promotion` | 指定店家／多家店／餐點折扣、整筆折扣、買 X 送 Y、滿額免運等規則 |
| `cart.h` | `findBestPrice(items, deliveryCharges, promotions)` | 試算不使用優惠及每一種可用優惠，回傳最低實付金額或明確錯誤 |
| `cart.h` | `AbandonedMealStore` | 刊登一份自己訂過的餐點（`publish` 要帶來源店家訂單編號與份數，`listedFromOrder` 查已刊登幾份）、由其他顧客保留購買及讀寫棄單餐點資料 |
| `cart.h` | `abandonedMealPrice(originalPrice)` | 計算棄單餐點原價 8 折價格（折抵金額以整數四捨五入） |
| `cart.h` | `GroupOrderStore` | 建立／加入／退出／解散拼單，管理各參與者的餐點並讀寫本機拼單資料 |
| `screen.h` | `registerCartFeatures(path = DEFAULT_PATH, groupOrderPath = GROUP_ORDER_DEFAULT_PATH, abandonedMealPath = ABANDONED_MEAL_DEFAULT_PATH)` | 載入購物車、拼單與棄單餐點資料並接上相關功能；預設檔案為 `data/cart_data.txt`、`data/group_orders.txt`、`data/abandoned_meals.txt` |

`PricingResult::error` 為 `PricingError::None` 且 `quote` 有值時代表成功。購物車或費用輸入不完整、優惠規則無效、重複餐點及整數金額溢位都會回傳錯誤，不會以錯誤資料產生成功結果。

## 測試

測試位於 `tests/cart_test.cpp`，涵蓋個人購物車與優惠計價（含合作店學生折扣）、棄單餐點刊登與保留、折扣價格及資料保存、拼單代碼與成員管理、單店限制、成員餐點摘要及單次外送費。
