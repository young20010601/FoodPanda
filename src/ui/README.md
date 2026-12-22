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
| `app.h` | `runApp(io)` | 程式入口：先顯示「按 Enter 開始」並偵測視窗大小，再用偵測到的大小播開場動畫，最後進入口畫面，`main` 呼叫這個就好 |
| `app.h` | `playSplash(out)` | 開場動畫（`runApp` 會自己呼叫，其他模組不用呼叫）；動畫關閉時什麼都不輸出 |
| `app.h` | `setHomeData(data)`、`setDashboard(data)` | 換掉首頁／後台的示範資料 |
| `app.h` | `setHomeAdvertisement(title, detail)` | 只更新首頁廣告版位；標題為店名，兩欄皆空表示沒有廣告 |
| `app.h` | `setRanking(ranking)` | 只更新首頁的系所排行榜，其他資料不變（ranking 模組使用） |
| `app.h` | `setRecommended(stores)` | 只更新首頁的「為你推薦」店家卡，其他資料不變（menu 模組使用）；`reviews` 為 0 時卡片顯示「尚無評論」 |
| `app.h` | `setReminderCounter(counter)` | 首頁 🔔 旁的數字改由 `counter()` 提供，每次畫首頁時呼叫；沒設定時顯示 `HomeData::reminders`（schedule 模組用來顯示已經到時間的預約數） |
| `app.h` | `setRevenueCounter(counter)` | 後台「今日營收」卡片的數字改由 `counter()` 即時提供；沒設定時沿用 `StoreDashboard::todayRevenue`（finance_report 模組使用） |
| `app.h` | `setRatingCounter(counter)`、`setPendingReviewCounter(counter)` | 後台「⭐ 店家評分」卡片的評分（×10，0 顯示「尚無評論」）和「N 則評論待回覆」改由 `counter()` 即時提供；沒設定時沿用 `StoreDashboard::rating10`、`newReviews`（review_reply 模組使用） |
| `app.h` | `setPendingRefundCounter(counter)` | 後台「💵 客訴退款」卡片的「N 件待審核」改由 `counter()` 即時提供；沒設定時沿用 `StoreDashboard::pendingRefunds`（complaint_review 模組使用） |
| `app.h` | `setUnreadMessageCounter(counter)` | 後台「📩 顧客訊息」卡片的「N 則未讀」改由 `counter()` 即時提供；沒設定時沿用 `StoreDashboard::unreadMessages`（customer_chat 模組使用） |
| `app.h` | `setCustomerUnreadMessageCounter(counter)` | 前台快速功能列「📩 店家訊息」圖示後面的紅色未讀數改由 `counter()` 即時提供（0 不顯示）；沒設定時不顯示數字（customer_chat 模組使用） |
| `app.h` | `setPendingOrdersProvider(provider)` | 後台「📥 待接訂單」改由 `provider()` 即時提供，每次畫後台時呼叫；最多畫前 3 筆，標題括號顯示總筆數；沒設定時沿用 `StoreDashboard::pending`（accept_orders 模組使用） |
| `app.h` | `setOrderCountCounter(counter)` | 後台「📦 今日訂單」的單數改由 `counter()` 即時提供；沒設定時沿用 `StoreDashboard::todayOrders`（accept_orders 模組使用） |
| `app.h` | `storeRatingLine(card)`、`storeFeeLine(card)` | 店家卡片的「⭐ 評分 (評論數)  🛵 N 分」和「外送 $費用 · 距離」文字；首頁推薦卡和 search 的收藏店家共用，格式一致 |
| `app.h` | `setRecommendedProvider(provider)` | 「為你推薦」店家卡改由 `provider()` 提供，每次畫首頁（含直接按 Enter）都重新呼叫；之後再呼叫 `setRecommended` 會取消 provider（最後設定的為準）。卡片的距離 `distanceM` 是 0 時顯示「就在附近」（英文 Nearby），其他顯示「N m」。menu 模組使用 |
| `app.h` | `setOrderAgainProvider(provider)` | 「再點一次」改由 `provider()` 提供（最多 4 筆 `PastOrder`）。固定 4 格、各佔一個號碼，後面的號碼不會因訂單筆數改變；回傳空的時第 1 格顯示「還沒有訂單」，沒用到的格子顯示「（空）逛逛店家 →」（打開店家列表）。customer_orders 模組使用 |
| `app.h` | `setLocationProvider(provider)` | 左上「📍 位置」名稱改由 `provider()` 提供，超過 12 格會截斷；回傳空字串或沒設定時用 `HomeData::location`（台大總圖）。distance 模組使用 |
| `app.h` | `setCartSummaryProvider(provider)` | 前台首頁底列「🛒 N 件 $金額」改由 `provider()` 提供 `CartSummary{件數, 餐點小計}`，每次畫首頁（含直接按 Enter）都重新呼叫；件數 0 顯示「購物車是空的」，金額是 `nullopt` 時只顯示件數；沒設定時沿用 `HomeData::cartCount`、`cartTotal`（預設 0，不再寫死「2 件 $230」）。cart 模組使用 |
| `app.h` | `setLowStockProvider(provider)` | 後台「庫存不足」那一行的項目改由 `provider()` 即時提供（例如 `"滷蛋 剩 3"`），回傳空的就不顯示那一行；沒設定時沿用 `StoreDashboard::lowStock`（menu 模組使用） |
| `features.h` | `registerFeature(feature, handler)` | 把功能接到介面上 |
| `features.h` | `openFeature(io, feature, item)`、`selectedItem()` | 從程式跳到某功能／讀使用者點的對象 |
| `features.h` | `setFrontendAccessHandlers(authenticate, logout)`、`runWithFrontendAccess(io, handler)` | 前台（顧客）登入：進前台前呼叫 authenticate，回傳 false 就不進；離開前台呼叫 logout。account 模組會設定；沒設定時不用登入 |
| `widgets.h` | `t(zh, en)` | 依目前語言回傳文字，顯示文字都用它包 |
| `widgets.h` | `box(lines, width, color, title)` | 圓角框 |
| `widgets.h` | `beside(blocks, gap)` | 多個區塊左右並排 |
| `widgets.h` | `runScreen(io, render, title)`、`Hotkeys::add(action)` | 自己做一個「橘色號碼按鈕」畫面；`title`（選填，`{"中文", "English"}`）會顯示在最上方的導覽列 |
| `widgets.h` | `runScreen(io, render, title, onText)` | 畫面也能輸入文字（例如搜尋）：畫面上有的號碼照舊是按鈕、0 返回，不在範圍內的數字當文字（搜尋「85」找得到 85度C），剛好一個 `L` 切換語言，其他輸入（含空白輸入）去掉前後空白後交給 `onText(io, 文字)`，提示改成「輸入關鍵字或號碼後按 Enter >」；不傳就跟以前完全一樣 |
| `widgets.h` | `PageTitle`、`pagePath()`、`breadcrumbText(path, width)` | 麵包屑導覽列：頁面標題、目前所在的頁面路徑、排成導覽列文字（見下方「麵包屑導覽列」） |
| `widgets.h` | `addDataRefresher(refresher)`、`refreshData()` | 登記重新讀自己資料檔的函式（檔案沒變就不動記憶體）。每次畫首頁前、任何選單畫面直接按 Enter 時，ui 會全部呼叫一次。畫面 render 要每次用編號重新找資料，不要拿進畫面前的指標 |
| `widgets.h` | 直接按 Enter（`runScreen` 內建） | 任何選單畫面空白輸入：`refreshData()` 後重畫同一頁（頁碼不變），說明列有「Enter 重新整理」和「最後更新 HH:MM:SS」；有 `onText` 的畫面重新讀資料後把空字串交給 `onText` |
| `widgets.h` | `runHome(io, render, title)`、`GoHome` | 前台、後台首頁的畫面迴圈。期間任何 `readLine`／`readInt`／選單輸入整行剛好是 `~` 就丟 `GoHome`，回到首頁；各模組不要接 `GoHome`，也不要在拿著鎖時讀輸入 |
| `widgets.h` | `readInt(io, prompt, min, max)` | 讀一個範圍內的整數（`readLine` + `common::parseInt`），不在範圍內提示重新輸入；EOF 回傳 nullopt |
| `widgets.h` | `lastUpdatedText()` | 「最後更新 HH:MM:SS」（本機時間，跟著 `setClock`），`runScreen` 的說明列用它 |
| `widgets.h` | `pushPageTitle(title)`、`popPageTitle()` | 手動加入／移除路徑（`runScreen`、`openFeature` 會自己做，一般不用呼叫） |
| `widgets.h` | `card(keys, action, content, width, borderColor, title)` | 一張卡片一個號碼：登記動作並畫框，按下時整張變淡橘底（見下方「按鈕按下回饋」） |
| `widgets.h` | `pressedStyle(text)` | 把一段文字改成按下時的淡橘底（一個框裡有好幾個按鈕、只想反白其中一段時用） |
| `widgets.h` | `Hotkeys::nextNumber()`、`isPressed(n)`、`setPressed(n)` | 判斷下一個號碼是不是正被按下（自己畫按下樣子時用；`setPressed` 由 `runScreen` 呼叫） |
| `widgets.h` | `setPressDelay(ms)`、`pressDelay()` | 按下回饋停留的時間，預設 150 毫秒；測試設成 0 |
| `widgets.h` | `setAnimationsEnabled(on)`、`animationsEnabled()` | 所有動畫（頁面轉場、按下回饋）的總開關，預設開；`tests/ui_test.cpp` 一啟動就關掉，所有模組的測試都不會變慢 |
| `widgets.h` | `sleepFor(duration)` | 動畫要等待時呼叫它（會走 `setSleeper` 設定的函式），不要直接呼叫 `std::this_thread::sleep_for`，測試才不用真的等 |
| `widgets.h` | `setSleeper(fn)` | 動畫要等待時呼叫的函式，預設 `std::this_thread::sleep_for`；測試換成只記錄等待時間的假函式，不用真的等。傳 `nullptr` 恢復預設 |
| `widgets.h` | `renderTable(headers, rows)` | 中文也能對齊的表格 |
| `widgets.h` | `readLine(io, prompt)`、`waitEnter(io)` | 顯示提示再讀一行（內部用 `common::readLine`）；按 Enter 繼續。所有輸入都要走這裡（不要直接 `common::readLine(io.in)`），「~ 回首頁」才有效；首頁裡提示前面會加灰色「~ 回首頁」 |
| `widgets.h` | `displayWidth`、`padRight`、`center`、`fit` | 中文／emoji 寬度計算與對齊 |
| `widgets.h` | `fitColored(text, width)` | 跟 `fit` 一樣截斷加「…」，但文字裡可以有顏色碼 |
| `widgets.h` | `screenWidth()`、`screenHeight()` | 畫面寬度、高度（見下方「全螢幕」）；想讓自己的框線拉滿就用 `screenWidth()` 當寬度 |
| `widgets.h` | `setFullScreenEnabled(on)`、`fullScreenEnabled()` | 全螢幕總開關，預設開；`tests/ui_test.cpp` 一啟動就關掉 |
| `widgets.h` | `screenSize()`、`setScreenSize(size)`、`detectScreenSize(io, prompt)` | 目前的視窗大小、偵測視窗大小（`runApp` 和首頁的「重新偵測畫面大小」會呼叫，一般不用呼叫） |
| `widgets.h` | `parseCursorReport(line)`、`stripCursorReports(line)`、`chooseScreenSize(reported)` | 解析終端機回報、去掉回報、依規則決定大小（偵測用，拆出來方便測試） |
| `widgets.h` | `showPage(io, content, prompt)` | 不是選單的一頁（例如「功能還沒開放」）：印出內容再讀一行，全螢幕時填滿視窗、提示在最後一列 |

## 麵包屑導覽列

畫面最上方先空一行（讓每一頁的開頭跟上一頁分開），再一行灰色的導覽列，顯示目前所在的路徑，例如「首頁 › 菜單 › 悟饕池上飯包」，按 0 返回後導覽列會跟著變短；按 L 切成英文時也會換成英文（「Home › Menu › 悟饕池上飯包」）。太長時從左邊省略，開頭加「…」，最裡面的頁面一定看得到。

**什麼時候會出現**：
- `runScreen` 有傳標題的畫面：前台首頁（首頁）、後台首頁（後台首頁）已經傳了，所以路徑從這兩個首頁開始。入口畫面（選顧客／店家）沒有標題，沒有導覽列。
- 從 `openFeature`（首頁的按鈕、`ui::opener`）進入功能時，ui 會自動用「功能名稱」和「選中的項目」當標題，**功能裡的第一個 `runScreen` 畫面**會顯示導覽列。所以首頁點進去的組員畫面（菜單、購物車、排行榜……）不用改程式就會有導覽列。
- 沒傳標題的其他畫面（功能裡更深一層的畫面、自己寫迴圈的畫面）**不顯示**，維持原樣。

**組員想讓更深一層的畫面也有導覽列**：`runScreen` 多傳一個標題就好，路徑會接在後面：

```cpp
// 以前：ui::runScreen(io, render);
ui::runScreen(io, render, {"訂單明細", "Order details"});
// 導覽列：首頁 › 訂單與記帳 › 訂單明細
```

離開畫面（按 0、EOF、任何 return）時，標題會自動從路徑移除，不用自己處理。英文留空（`{"明細", ""}`）時英文介面也顯示中文。

導覽列多佔畫面最上面 2 行（空行 + 導覽列）：前台首頁從 33 行變 35 行、後台首頁從 21 行變 23 行（含底部說明列與輸入提示），寬度仍在 92 格內。

## 外送倒數

前台每一頁導覽列那一行的右邊會顯示「🛵 外送中・約 12 分鐘送達」。**ui 不知道訂單**，要由其他模組註冊 provider。目前由 `prep_time::registerPrepTimeFeature()` 註冊：從顧客最新一筆交易取出外送中的逐店訂單，送達時間 = 下單時間 + 各店「備餐＋外送」最大值（見 `src/prep_time/document.md`）。外送狀態由 `customer_orders` 管理；目前尚未接上店家實際出餐流程。註冊方式：

```cpp
#include "ui/widgets.h"

ui::setDeliveryProvider([]() -> std::optional<ui::DeliveryStatus> {
    // 目前登入顧客進行中的外送：訂單編號、預計送達時間（std::chrono::system_clock::time_point）
    // 沒有就回傳 std::nullopt
    return ui::DeliveryStatus{orderId, arrival};
});
```

- 前台的 `runScreen` 每次重畫（換頁、按 Enter）呼叫一次 provider，用 `arrival - 現在` 算剩餘分鐘（無條件進位）。規定只能 `std::getline`，所以不會每秒自己更新。
- 時間到了顯示「🛵 已送達」**一次**：送達後第一次畫出的那一頁顯示（同一頁的按下回饋重畫也顯示），換頁或按 Enter 後消失；同一筆訂單編號不會再顯示，新的訂單編號送達時會再顯示一次。
- 只在前台（`runFrontend` 期間）顯示，後台、入口畫面不顯示。
- 路徑太長時先從左邊截斷路徑，倒數一定完整；倒數貼齊畫面右邊界，整行不超過畫面寬度（全螢幕時是視窗寬度，關閉時 92 格）。
- 沒有導覽列的 `runScreen` 畫面，有進行中的外送時最上面也會多一個空行和只有倒數的一行；沒有外送時畫面不變。自己寫迴圈、沒用 `runScreen` 的畫面看不到倒數。
- 首頁底列的「🛵 外送中・約 N 分鐘送達」（用字跟導覽列一樣）：有註冊 provider 時跟導覽列用同一份資料（`ui::currentDelivery()`）；沒註冊時沿用 `HomeData::deliveryMinutes` 示範資料。
- 測試用 `ui::setClock(假時間)` 換掉現在時間，不靠真實時間。

| 函式 | 用途 |
| --- | --- |
| `setDeliveryProvider(provider)`、`hasDeliveryProvider()` | 註冊／取消（傳空的 function）進行中外送的來源 |
| `setClock(clock)` | 換掉「現在時間」，測試用；傳空的 function 恢復 `system_clock::now` |
| `setDeliveryCountdownVisible(on)` | 前台才顯示；`runFrontend` 會自己開關，一般不用呼叫 |
| `currentDelivery()` | 這次重畫算出的外送狀態（`DeliveryPhase::None`／`OnTheWay`／`Delivered`、剩餘分鐘） |

## 開場動畫

程式一開始（`runApp`）先只顯示「按 Enter 開始」（同時偵測視窗大小，見「全螢幕」）；按下後依偵測到的視窗大小，在正中間顯示方塊大字「台大訂餐系統」和副標「NTU Food Order」，顏色從淡灰漸層到深色，共約 3 秒，結束後清掉整個畫面，再進入口畫面。動畫關閉（`setAnimationsEnabled(false)`）時按 Enter 後直接進入口畫面。組員不用做任何事。

## 全螢幕

每一頁自動填滿整個終端機視窗，使用者不用輸入任何數字。

- **偵測**：程式一開始顯示「按 Enter 開始」，同時送出 `\x1b[999;999H\x1b[6n\x1b[?6n`（游標移到右下角、要求終端機回報游標位置），使用者按 Enter 時終端機回報的 `\x1b[列;欄R`（或 `\x1b[?列;欄;1R`）會一起被 `std::getline` 讀到，解析出視窗大小。等 Enter 的期間文字設成隱藏，回顯的回報看不到。只用 ANSI 和 `std::getline`，沒有呼叫作業系統。
- **大小規則**：偵測不到（終端機不支援、解析失敗）或比 100×40 小 → 用 100×40；比 250×80 大 → 縮到 250×80（只縮超過的那一邊）。比 100×40 小時會提示「視窗太小，請放大到至少 100×40，再到首頁選「重新偵測畫面大小」」。
- **重新偵測**：前台首頁、後台首頁最下面右邊有「📐 重新偵測畫面大小」（號碼是最後一個，原本的號碼都不變），視窗大小改過後按它、再按 Enter 就重新量。
- **輸入重導向照常**：例如 `printf '1\n0\n' | ./food_order`，第一行「1」不是回報，會用 100×40，「1」照樣交給入口畫面，不會被吃掉。
- **回顯不殘留**：終端機把回報顯示在畫面上時（例如 `^[[40;120R`），偵測完馬上清畫面（含捲動紀錄）清掉；回報太晚到、混進下一行輸入時，`ui::readLine` 會先把它去掉，不會變成「輸入錯誤」。

用 `runScreen` 的畫面（包含組員的）**自動**變成這樣，每一頁剛好 H 列，每列畫 W−1 欄（W 是視窗寬度）：

| 列 | 內容 |
| --- | --- |
| 1 ～ H−3 | 導覽列＋畫面內容；不夠就補空白列 |
| H−2 | 訊息列：分頁資訊和「上一頁／下一頁」、錯誤訊息（例如「畫面上沒有這個號碼」） |
| H−1 | 「0 返回／離開　L English…」 |
| H | 輸入提示，游標停在提示後面 |

- **每一列剛好 W−1 格**：太長就截斷加「…」（顏色保留），太短就補白底空白；視窗最後一欄不寫字，只用 `\x1b[K` 塗成白底，整個畫面都是白底。
- **為什麼少 1 欄**：一列剛好寫滿到最後一欄時，終端機會進入「下一個字自動換行」的狀態；在 Windows Terminal 實測，首頁的購物車那一行、AD 框和排行榜框會跑到別列（推測是 Windows 的主控台轉換層 ConPTY 把這種列當成換行的列處理）。最後一欄不寫字，就不會進入待換行狀態。`ui::screenWidth()` 回傳的就是 W−1。
- **分頁**：內容超過 H−3 列時，在你的按鈕後面多兩個號碼「上一頁」「下一頁」。看不到的那一頁的號碼照樣按得到。
- **ui 自己的畫面**（入口、前台首頁、後台首頁、「功能還沒開放」）框線、標題列、分隔線都拉滿到 W。

### 組員畫面要注意的

- **框線不會自動拉滿**：自己寫死寬度的框（例如 `box(..., 72, ...)`）維持原寬，右邊補白底空白，不會留黑邊。想拉滿就改用 `ui::screenWidth()` 當寬度（關閉全螢幕時它是 92，跟以前一樣）。
- **自己印提示、自己讀輸入的地方**（登入「學號 >」、新增餐點、評論、付款等表單）會接在最下面的提示列後面往下印，畫面會往上捲；功能正常，回到下一個 `runScreen` 畫面就恢復成滿版。要完全滿版得改用 `runScreen`。
- **測試不受影響**：`tests/ui_test.cpp` 一啟動就 `setFullScreenEnabled(false)`，關閉時所有輸出跟加全螢幕之前逐位元組相同。

## 頁面轉場

`runScreen` **換到新畫面**時，畫面會一行一行由上往下出現（每行約 8 毫秒，整頁最多 200 毫秒）。「新畫面」是指：

- 剛進入這個 `runScreen`（例如從首頁點進你的功能）
- 按了某個號碼、動作裡**清過畫面**（打開別的畫面、`clearScreen`），回來時重畫

下面這些是同一個畫面重畫，**不播**轉場：輸入錯誤、按 `L` 切換語言、按下回饋那次重畫、動作沒有清畫面（例如購物車移除一項後重畫）。

**你的畫面只要用 `runScreen` 就自動有轉場**，不用改程式。轉場只是在每行之間停一下，輸出的文字跟沒動畫時一個位元都不差。
動畫用 `ui::setAnimationsEnabled(false)` 一次全部關掉（開場動畫、按下回饋也會一起關掉）。測試程式已經在 `tests/ui_test.cpp` 關掉了；要測動畫的測試自己暫時打開再關回去，並用 `setSleeper` 換成假的等待函式，測試不會真的等。

## 按鈕按下回饋

在 `runScreen` 畫面輸入**有效號碼**後，會先把畫面重畫一次：被按的號碼變成橘底白字（`color::KEY_PRESSED`），如果它是一整張卡片，整張卡片的框線變橘、底色變淡橘（`color::PRESSED_BASE`），停約 150 毫秒後才執行動作。輸入無效號碼、`0`、`L` 不會有動畫。

**你的畫面只要用 `runScreen` + `keys.add` 就自動有效果**，不用改任何程式。想讓整張卡片一起變色，用 `card` 取代「`box` + 自己寫 `keys.add`」：

```cpp
// 以前：box({keys.add(action) + " 🍱 雞腿便當", "$100"}, 30, ui::color::LINE)
ui::card(keys, action, {"🍱 雞腿便當", "$100"}, 30, ui::color::LINE);
// 號碼放在 title 前面：以前 box(..., keys.add(action) + " 📩 顧客訊息")
ui::card(keys, action, {"2 則未讀"}, 33, ui::color::LINE, "📩 顧客訊息");
```

號碼位置規則：有 `title` 時放在 title 前面，沒有時放在第一個非空白行前面，跟原本手寫的位置一樣，沒按下時畫面完全不變。

注意：按下時 `render` 會被**多呼叫一次**（只拿來顯示，動作還是用第一次畫的）。`render` 裡不要做有副作用的事；如果在 `render` 裡清除一次性的提示訊息（目前 account 的 `renderAccount`、schedule 的 `renderSchedule` 會這樣做），按下那一瞬間提示會先消失、下面的內容往上移幾行，不影響功能。

### 目前沒有用 runScreen、不會有按下效果、頁面轉場和導覽列的組員畫面

這些畫面自己寫迴圈讀號碼，要有效果得改成 `runScreen`（由各模組負責人決定，ui 沒有動它們）：

| 模組 | 位置 | 畫面 |
| --- | --- | --- |
| account | `src/account/screen.cpp` `runLoginGate` | 前台登入入口（1 登入、2 註冊、0 返回） |
| account | `src/account/screen.cpp` 註冊流程 | 選系所的號碼清單 |
| store_account | `src/store_account/screen.cpp` `runStoreAccountScreen`、`readChoice` | 後台登入入口（1 登入、2 建立帳號、0 返回）、選要認領的店家 |
| cart | `src/cart/screen.cpp` `runCheckoutScreen` | 結帳明細（自己寫的 `Hotkeys` 迴圈，0 時會先問棄單券） |
| schedule | `src/schedule/screen.cpp` 預約步驟 | 選種類、店家、餐點、日期、確認／取消預約（`askNumber`） |

依賴：`common/input.h` 的 `common::parseInt`、`common::readLine`。讀數字請用 `common::readInt` / `common::parseInt`。
