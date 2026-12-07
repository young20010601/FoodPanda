# cart 模組：購物車與折價試算

顧客可從菜單加入餐點、調整數量、移除餐點，並查看每家店的小計及結帳摘要。折價引擎支援指定店家折扣、指定餐點折扣、整筆百分比優惠（例如棄單 8 折券）、買 X 送 Y，以及每家店滿 179 元免運；同一筆結帳只套用一種優惠，由引擎挑出實付最低者。

購物車依顧客學號存在 `data/cart_data.txt`，程式重新啟動後會載入；第一次執行會自動建立資料夾與空資料檔。載入時依目前菜單還原餐點名稱、價格並檢查庫存，格式錯誤、已刪除或目前無法購買的資料會略過並提示。棄單券仍只存在程式執行期間。結帳畫面僅試算，不會建立訂單或付款。畫面中的基本運費是依店家商圈估算的示範值，正式運費由呼叫端提供給折價 API。

## 怎麼用

`main` 一開始在讀入菜單後註冊功能：

```cpp
#include "cart/screen.h"

cart::registerCartFeatures();  // 購物車資料存在 data/cart_data.txt
```

菜單選餐會以 `ui::Feature::Cart` 開啟購物車；首頁「去結帳」、折價券及棄單入口會開啟同一份結帳試算。購物車以目前登入顧客的學號區分。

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
| `screen.h` | `registerCartFeatures(path = DEFAULT_PATH)` | 載入購物車資料並接上購物車、折價、棄單優惠及結帳摘要畫面；預設檔案為 `data/cart_data.txt` |

`PricingResult::error` 為 `PricingError::None` 且 `quote` 有值時代表成功。購物車或費用輸入不完整、優惠規則無效、重複餐點及整數金額溢位都會回傳錯誤，不會以錯誤資料產生成功結果。

## 測試

測試位於 `tests/cart_test.cpp`，涵蓋購物車數量與庫存、優惠單選最低價、逐店免運門檻、四捨五入、買 X 送 Y、無效輸入及金額溢位。
