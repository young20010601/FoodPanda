# cart 模組：購物車與折價試算

顧客可從菜單加入餐點、調整數量、移除餐點，並查看每家店的小計及結帳摘要。折價引擎支援指定店家折扣、指定餐點折扣、整筆百分比優惠（例如棄單 8 折券）、買 X 送 Y，以及每家店滿 179 元免運；同一筆結帳只套用一種優惠，由引擎挑出實付最低者。

購物車依顧客學號存在 `data/cart_data.txt`，程式重新啟動後會載入；第一次執行會自動建立資料夾與空資料檔。載入時依目前菜單還原餐點名稱、價格並檢查庫存，格式錯誤、已刪除或目前無法購買的資料會略過並提示。棄單券仍只存在程式執行期間。結帳畫面僅試算，不會建立訂單或付款。畫面中的基本運費是依店家商圈估算的示範值，正式運費由呼叫端提供給折價 API。

## 多人拼單

前台首頁的「併單」入口可建立或加入一筆拼單。建立者選擇餐廳後會取得 6 位數代碼，其他登入顧客輸入代碼即可加入。每位顧客同時只能參加一筆拼單；拼單只接受指定餐廳的餐點。從菜單選餐時，餐點會存到該顧客的拼單明細，不會更動個人購物車。

拼單頁會按學號列出每位參與者的餐點與小計，再顯示合併小計、一次外送費及試算應付金額。滿額免運以所有參與者的合併小計計算；不會套用成員個人的棄單券。參與者可調整或移除自己的餐點並退出；建立者可解散整筆拼單。資料存於 `data/group_orders.txt`，缺檔時會自動建立。

拼單目前只提供本機保存與結帳摘要試算，不會送出訂單、付款或通知店家。

## 怎麼用

`main` 一開始在讀入菜單後註冊功能：

```cpp
#include "cart/screen.h"

cart::registerCartFeatures();  // 購物車資料存在 data/cart_data.txt
```

菜單選餐會以 `ui::Feature::Cart` 開啟購物車；未參加拼單時，首頁「去結帳」、折價券及棄單入口會開啟個人結帳試算。參加拼單時，首頁「去結帳」改顯示合併摘要；個人購物車仍可從購物車內查看個人結帳。購物車以目前登入顧客的學號區分。

其他模組可直接呼叫最低價試算：

```cpp
#include "cart/cart.h"

const std::vector<cart::CartLine> items = {
    {1, "測試店", 101, "招牌餐", 100, 2},
};
const std::vector<cart::DeliveryCharge> delivery = {{1, 15}};
const std::vector<cart::Promotion> promotions = {
    cart::OrderPercentPromotion{"棄單 8 折券", 20},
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
| `cart.h` | `Promotion` | 指定店家／餐點折扣、整筆折扣、買 X 送 Y、滿額免運等規則 |
| `cart.h` | `findBestPrice(items, deliveryCharges, promotions)` | 試算不使用優惠及每一種可用優惠，回傳最低實付金額或明確錯誤 |
| `cart.h` | `GroupOrderStore` | 建立／加入／退出／解散拼單，管理各參與者的餐點並讀寫本機拼單資料 |
| `screen.h` | `registerCartFeatures(path = DEFAULT_PATH, groupOrderPath = GROUP_ORDER_DEFAULT_PATH)` | 載入個人購物車與拼單資料並接上購物車、折價、併單及結帳摘要；預設檔案為 `data/cart_data.txt`、`data/group_orders.txt` |

`PricingResult::error` 為 `PricingError::None` 且 `quote` 有值時代表成功。購物車或費用輸入不完整、優惠規則無效、重複餐點及整數金額溢位都會回傳錯誤，不會以錯誤資料產生成功結果。

## 測試

測試位於 `tests/cart_test.cpp`，涵蓋個人購物車與優惠計價、拼單代碼與成員管理、資料保存、單店限制、成員餐點摘要及單次外送費。
