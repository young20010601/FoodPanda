# ui 模組：前台與後台介面

負責整個程式的終端機介面：入口畫面、前台首頁（顧客）、後台儀表板（店家）、中英文切換，以及其他模組共用的畫面元件。

操作方式：畫面上的**橘色數字就是按鈕**，輸入號碼後按 Enter；`0` 返回、`L` 切換中英文。

## 其他模組怎麼把功能接上介面

架構表上每個功能在 `ui::Feature` 都有一個編號，首頁上的位置已經排好。沒接上的功能會顯示「這個功能還沒開放」。
做好功能後，在 `main` 一開始註冊一次：

```cpp
#include "ui/features.h"

ui::registerFeature(ui::Feature::Menu, [](ui::Io& io) {
    // selectedItem() 是使用者在首頁點的對象，這裡是店名
    const std::string store = ui::selectedItem();
    ui::clearScreen(io.out);
    for (const auto& line : ui::box({"雞腿便當  $100", "排骨便當  $90"}, 40, ui::color::MAGENTA, store)) {
        io.out << line << '\n';
    }
    ui::waitEnter(io);
});
```

首頁上的店家卡片、訂單、排行榜目前是**示範資料**。模組完成後用 `ui::setHomeData`、`ui::setDashboard` 換成真的資料（欄位見 `app.h`）。

## selectedItem() 會拿到什麼

| 從哪裡點進去 | 功能 | selectedItem() |
| --- | --- | --- |
| 推薦店家卡、再點一次、廣告 | `Menu` | 店名（廣告是廣告標題） |
| 分類圖示（便當、麵食…） | `Filter` | 分類名稱 |
| 地點 📍 | `Distance` | 目前地點 |
| 後台待接訂單 | `AcceptOrders` | 訂單編號，例如 `#1024` |
| 其他 | | 空字串 |

## 對外 API

| 檔案 | 函式 | 用途 |
| --- | --- | --- |
| `app.h` | `runApp(io)` | 程式入口畫面，`main` 呼叫這個就好 |
| `app.h` | `setHomeData(data)`、`setDashboard(data)` | 換掉首頁／後台的示範資料 |
| `app.h` | `setHomeAdvertisement(title, detail)` | 只更新首頁廣告版位；標題為店名，兩欄皆空表示沒有廣告 |
| `app.h` | `setRanking(ranking)` | 只更新首頁的系所排行榜，其他資料不變（ranking 模組使用） |
| `app.h` | `setRecommended(stores)` | 只更新首頁的「為你推薦」店家卡，其他資料不變（menu 模組使用）；`reviews` 為 0 時卡片顯示「尚無評論」 |
| `app.h` | `setReminderCounter(counter)` | 首頁 🔔 旁的數字改由 `counter()` 提供，每次畫首頁時呼叫；沒設定時顯示 `HomeData::reminders`（schedule 模組用來顯示已經到時間的預約數） |
| `features.h` | `registerFeature(feature, handler)` | 把功能接到介面上 |
| `features.h` | `openFeature(io, feature, item)`、`selectedItem()` | 從程式跳到某功能／讀使用者點的對象 |
| `features.h` | `setFrontendAccessHandlers(authenticate, logout)`、`runWithFrontendAccess(io, handler)` | 前台（顧客）登入：進前台前呼叫 authenticate，回傳 false 就不進；離開前台呼叫 logout。account 模組會設定；沒設定時不用登入 |
| `widgets.h` | `t(zh, en)` | 依目前語言回傳文字，顯示文字都用它包 |
| `widgets.h` | `box(lines, width, color, title)` | 圓角框 |
| `widgets.h` | `beside(blocks, gap)` | 多個區塊左右並排 |
| `widgets.h` | `runScreen(io, render)`、`Hotkeys::add(action)` | 自己做一個「橘色號碼按鈕」畫面 |
| `widgets.h` | `renderTable(headers, rows)` | 中文也能對齊的表格 |
| `widgets.h` | `readLine(io, prompt)`、`waitEnter(io)` | 顯示提示再讀一行（內部用 `common::readLine`）；按 Enter 繼續 |
| `widgets.h` | `displayWidth`、`padRight`、`center`、`fit` | 中文／emoji 寬度計算與對齊 |

依賴：`common/input.h` 的 `common::parseInt`、`common::readLine`。讀數字請用 `common::readInt` / `common::parseInt`。
