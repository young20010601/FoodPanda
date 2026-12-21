# 訂餐軟體（期末專題）

終端機文字介面的訂餐軟體，只用 C++23 標準函式庫。

- 開發規則（AI 和人都要遵守）：[AGENTS.md](AGENTS.md)
- AI 工具怎麼用：[agent開發工具.md](agent開發工具.md)
- 評分規則：[期末專題評分規則：產品募資市場.md](期末專題評分規則：產品募資市場.md)

## 目前進度

目前已有專案骨架、共用輸入工具、前台首頁、後台儀表板、購物車與單一優惠最低價試算、信用卡綁定與離線模擬付款，以及店家後台廣告投放（單一全站版位）。購物車資料依顧客學號保存；棄單餐點只能從自己今天、店家已接單的訂單刊登（每人每月最多 3 次），其他顧客可用 8 折加入購物車。結帳可輸入新台幣整數小費（0 表示不給），並即時顯示含小費的最終應付金額，再選擇現金或已綁定信用卡；模擬付款成功後會保存顧客訂單與逐店明細、清空購物車並更新系所排行榜。顧客可查詢歷史訂單、一鍵以現價重訂、確認收餐後進入售後回報，並查看日／週／月支出及設定月餐費上限。店家可在後台待接訂單接顧客真實付款的訂單，接單後訂單改成外送中、顧客看到外送倒數與 🔔 通知；顧客結帳時每家店可分開寫備註、預約時也可寫備註，後台待接訂單和「📝 訂單備註」會顯示，顧客也能在訂單明細看到自己寫的備註，後台訂單紀錄也會標示並顯示備註；店家可在後台「📩 顧客訊息」跟下單顧客的訂單聊天室傳訊息、用範本或群發，顧客會收到 🔔 通知；顧客可從首頁「📩 店家訊息」看訊息並回覆。店家接單前顧客可取消、店家可拒單（全額退款為本機模擬）；外送中的單店家可標記已送達；結帳與預約付款前會扣庫存；店家帳號由程式替每家店預先建立。尚未完成備餐狀態、真實金流或退款實際入帳。

每次合併回 `main` 前，都要在下表最上方新增一筆進度，隨同本次 PR 提交。時間使用台灣時間（UTC+8），填寫本筆進度的更新時間；合併者填實際負責合併的 GitHub 帳號。以下既有紀錄依 Git 合併歷史補登。

| 時間（台灣） | 模組／項目 | 簡短摘要 | 合併者（GitHub） | PR／commit |
| --- | --- | --- | --- | --- |
| 2026-12-21 18:24 | accept_orders、complaint_review、review_reply、ui／通知漏送與首頁外送狀態 | 店家按下接單的當下就送 🔔「店家已接單，餐點外送中」，之後輸入 `~` 回首頁不會再漏送。店家處理客訴（同意退款／已處理／駁回）、回覆或修改評論回覆時，顧客也會收到 🔔 通知；取消、存檔失敗、回覆內容沒變都不通知。前台首頁改成先重新讀檔再算外送倒數，店家接單後顧客輸入 `~` 回首頁馬上看到「外送中」，不用再按一次 Enter。資料格式沒有改變，新增 4 個測試。尚未完成：取消／拒單不會把庫存加回去；預約到時間仍要顧客首頁重畫才送到店家；超過預估時間但店家還沒標記送達時，首頁會先顯示「已送達」。 | joy234jy | [PR #80](https://github.com/young20010601/FoodPanda/pull/80) |
| 2026-12-21 18:03 | cart、customer_orders、accept_orders／特價同步與現金用語 | 店家改價或設特價後，已在購物車裡的一般餐點跟著變成菜單目前的價格（進入購物車或結帳、按 Enter 時更新）；結帳畫面開著時才改價，按付款會先擋下、把庫存加回去並顯示新金額，再按一次才成交；棄單餐點維持刊登時的 8 折價。現金訂單送達前不再寫「已付款」「實付」，改成「等待店家接單（現金，送達時付款）」「應付」；取消或拒單寫「不需付款」，店家拒單按鈕、結果和 🔔 通知也不寫退款；信用卡文字不變。只改顯示，訂單資料格式、營收和記帳算法不變。新增 4 個測試。尚未完成：現金訂單仍在下單當天就算進支出和營收；取消／拒單不會把庫存加回去。 | joy234jy | [PR #79](https://github.com/young20010601/FoodPanda/pull/79) |
| 2026-12-21 14:16 | 多模組／收藏店家與 demo 前修正 | search 新增前台「💖 收藏店家」：資料存 `data/favorites.txt`（學號<TAB>店家編號，每位顧客各自的收藏），可用關鍵字搜尋新增、選號碼移除、按號碼進菜單，不能重複收藏；壞掉的行和別人的收藏存檔時原樣保留，用 safe_file 流程，兩個視窗同時存檔不互蓋，按 Enter 看得到另一個視窗新增的收藏。評分、外送費、距離用 menu 新公開的 `storeCard`，跟首頁推薦卡同一套算法。common 的 safe_file 拿鎖時寫入識別碼，放鎖前確認是自己的鎖才刪（超過 5 秒視為過期的規則保留）。ui：「為你推薦 → 看全部」改開店家清單；「去結帳」標題由「送出訂單」改成「結帳」；「最後更新」改用台灣時間。cart：現金付款結果改成「已選擇現金付款，請在外送員抵達時進行現金付款」。尚未完成：現金訂單在顧客訂單紀錄仍顯示「已付款」；拼單仍只能試算、不能付款。 | wangsteven-B15611010 | [PR #78](https://github.com/young20010601/FoodPanda/pull/78) |
| 2026-12-20 23:24 | ui／移除使用者紀錄 | 依組內決定移除後台「📈 使用者紀錄」：刪掉儀表板第 4 張數字卡（只顯示「敬請期待」）、`Feature::UserLog` 列舉與功能名稱，剩下營收、訂單、評分三張卡平分寬度。只刪功能入口，沒有資料檔要處理。 | seanwuuuu | [PR #77](https://github.com/young20010601/FoodPanda/pull/77) |
| 2026-12-20 23:20 | 多模組／繳交前問題修正 | 奧客紀錄建立時間改用 `schedule::nowTaipei`，沒有時區資料庫的電腦不會當掉；測試改在暫存資料夾執行（`tests/test_environment.cpp`），不再寫入 repo 的 `data/`；店家可在後台訂單詳情把外送中的單「標記已送達」改成已完成並通知顧客，已取消的單不能再完成；客訴退款上限統一為餐點淨額（不含運費、小費），財務報表、店家訂單紀錄、顧客記帳共用 `customer_orders::approvedRefund`，顧客記帳會扣掉已同意的退款；距離頁運費改用結帳的商圈規則，首頁推薦卡送達時間改用 distance 的估算；blacklist 文件改成跟實際一致：店家畫面顯示完整暱稱，遮罩只用在顧客看得到的評論。排行榜依組內共識保留示範單數（曾改成從 0 開始，已在本 PR 撤回）。已用 g++ 13.4 確認產品與測試程式碼可編譯、無 warning（系統 gtest 是 g++ 15 編的，g++ 13 無法連結，測試改用 g++ 15 執行）。尚未完成：預算只在付款後提醒、預約付款不檢查；折價券、使用者紀錄仍是「敬請期待」；FileLock 不確認鎖的擁有者（common，待負責人評估）。 | seanwuuuu | [PR #76](https://github.com/young20010601/FoodPanda/pull/76) |
| 2026-12-20 18:20 | 多模組／Demo 前問題修正 | 全專案稽核後修正：ui 全形字寬度表補註出處（第八章引用規定）；購物車和拼單每道餐點最多 99 份、小費上限 $1000；結帳付款前在鎖內扣庫存（menu 新增 `takeStock`），庫存不足不付款、付款失敗退回；預約份數受庫存限制、付款扣庫存、取消退回，預約已送出時不再顯示退款；店家帳號改為每家店內建預設帳號（帳密表在 store_account README），取消自行認領；送達倒數改從店家接單時間起算（S 列加第 13 欄，舊資料照讀）；奧客紀錄檔有壞行時拒絕存檔，不再蓋掉別店紀錄；訂單檔讀不到時結帳不付款；新增 CANCELLED 狀態，店家接單前顧客可取消、店家可拒單並通知顧客，記帳與營收不算。尚未完成：取消／拒單不會把庫存加回去；後台首頁在訂單檔壞掉時仍只顯示 $0、沒有紅字提示；預約到時間只在顧客首頁重畫時送出。 | seanwuuuu | [PR #75](https://github.com/young20010601/FoodPanda/pull/75) |
| 2026-12-20 17:12 | cart、customer_orders／棄單與確認收餐邏輯修正 | 確認收餐改成店家接單（外送中）後才能按：還沒接單的訂單顯示「已付款，等待店家接單」、沒有確認按鈕，`markCompleted` 對已付款的單回傳錯誤（原本顧客可以先按完成，店家待接訂單就永遠看不到這筆）。棄單刊登改成只能從自己今天的訂單裡挑店家已接單、沒有客訴或退款的餐點，訂幾份最多刊登幾次，原價用訂購單價；不能再從菜單任意挑。`data/abandoned_meals.txt` 升為版本 3（多「來源店家訂單編號」欄），版本 1、2 照樣可讀。調整 customer_orders、finance_report、review 測試為先接單再確認收餐，新增 3 個測試。尚未完成：刊登或賣出後仍可對該訂單提出客訴（客訴模組另議）。 | joy234jy | [PR #74](https://github.com/young20010601/FoodPanda/pull/74) |
| 2026-12-20 14:01 | cart／拼單直接打開店家菜單 | 建立拼單選好餐廳、或用代碼加入拼單成功後，直接打開那家店的菜單選餐，不用再從所有店家裡找（拼單只接受那家店的餐點）；拼單頁按鈕改為「瀏覽「店名」菜單／加入拼單餐點」並直接指向該店；從菜單返回後「建立拼單」頁改顯示拼單代碼與明細，選完餐廳不再停在店家列表、看不到建立結果。補強 cart 拼單畫面測試。尚未完成：拼單仍只有本機保存與結帳摘要試算，不會送出訂單或付款。 | joy234jy | [PR #73](https://github.com/young20010601/FoodPanda/pull/73) |
| 2026-12-20 13:19 | cart／棄單每月刊登上限 | 棄單餐點每位顧客每個月最多刊登 3 次（台灣時間日曆月，每月 1 日重新計算，被買走的也算）：刊登按鈕後顯示「本月還可以刊登 N 次」，用完再按顯示「本月已刊登 3 次…下個月 1 日才能再刊登」；限制在 `AbandonedMealStore::publish` 資料層檢查，畫面一開始先擋、鎖內重讀後再算一次。刊登記下時間，`data/abandoned_meals.txt` 升為版本 2（每列多「刊登時間」欄），舊的版本 1 照樣可讀、舊刊登不算次數。「不能買自己剛棄的單」原本已擋（自己的刊登沒有購買按鈕、資料層回傳 OwnOffer），補上測試。棄單自本次起由 joy234jy 接手。新增 3 個 cart 測試。尚未完成：刊登後不能自己撤回；無法驗證餐點確實已完成。 | joy234jy | [PR #72](https://github.com/young20010601/FoodPanda/pull/72) |
| 2026-12-20 12:27 | customer_chat、ui／前台顧客溝通系統 | 前台串接 customer_chat：ui 新增前台功能 `StoreChat`，首頁快速功能列最後加「📩 店家訊息」，有店家傳來沒讀的訊息時圖示後接紅色未讀數（ui 新增 `setCustomerUnreadMessageCounter`）。點進去列出自己進行中和有訊息的已完成訂單（未讀在前），聊天室顯示店名、狀態、餐點、自己的備註和最新 15 則訊息（自己靠右、店家靠左），畫完才標成已讀；待接單、外送中可打字傳給店家（打錯重打），已完成只能看。入口與未讀數由 `registerCustomerChatFeature` 一起註冊。首頁快速功能多一個按鈕，後面的號碼往後一號（menu 測試同步調整）。新增 customer_chat 3 個、ui 1 個測試。尚未完成：顧客傳訊息不會發 🔔 給店家（店家看後台卡片未讀數）；訊息不能修改或收回；要按 Enter 才看得到新訊息。 | joy234jy | [#70](https://github.com/young20010601/FoodPanda/pull/70) |
| 2026-12-20 10:30 | ui、cart、customer_orders、distance、menu／顧客首頁改顯示真資料 | 前台首頁 4 項改成真資料：底列「🛒 N 件 $金額」是目前登入顧客購物車的件數和餐點小計（跟購物車頁一致，空的顯示「購物車是空的」）；「再點一次」是最近點過的 4 家店（同店不重複，店名、餐點、店家實付跟訂單明細頁一致，沒有訂單顯示「還沒有訂單」，固定 4 格所以首頁號碼不變）；左上「📍」是顧客在距離設定頁存的位置（沒設定或資料不對顯示台大總圖）；「為你推薦」的評分和評論數來自 review（跟店家評論頁一致），外送費用結帳頁同一個函式（依商圈固定收，跟結帳頁一致），距離改用 distance 從顧客位置算的距離（跟距離設定頁一致，算不出來時用原本的商圈估算；0 m 時推薦卡顯示「就在附近」，距離設定頁照舊顯示 0 m）。ui 新增 `setCartSummaryProvider`、`setOrderAgainProvider`、`setLocationProvider`、`setRecommendedProvider`，每次畫首頁（含直接按 Enter）都重新取得；各模組只加提供資料的程式。尚未完成：推薦卡的送達分鐘仍是 menu 原本依商圈的估算；PR 已開，等組員確認後合併。 | wangsteven-B15611010 | [#71](https://github.com/young20010601/FoodPanda/pull/71) |
| 2026-12-20 02:40 | customer_orders、order_history／顧客與後台查看訂單備註 | 顧客「訂單與記帳」的訂單明細在每家店餐點下面顯示自己寫的備註（📝 備註：…，長備註切行），沒寫的店家不顯示。後台「訂單紀錄」（order_history）清單在有備註的訂單編號後加 📝，詳情顯示「備註：…」或「（無備註）」。兩邊都由 order_notes 依逐店訂單編號讀取（每次重畫讀一次 `loadAll`），只讀不寫，訂單和備註資料格式不變，備註檔壞掉時當作沒有備註。新增 customer_orders、order_history 各 1 個測試。尚未完成：備註下單後不能修改；店家不能回覆備註。 | joy234jy | [#69](https://github.com/young20010601/FoodPanda/pull/69) |
| 2026-12-20 01:59 | order_notes、cart、schedule／前台訂單備註 | 前台串接 order_notes：購物車結帳畫面每家店各有「寫備註給「店名」」選項（每家店分開寫，可不寫），寫好的備註顯示在那家店下面；訂單存檔成功後依逐店訂單編號 `order_notes::save`，備註存失敗訂單仍成立、只提示。預約訂餐確認後新增第 7 步「備註」（Enter 表示不寫），備註存在預約資料檔 `R` 行最後一欄（舊的 12／11 欄格式照樣可讀），時間到了送出成訂單時才存進 order_notes；「我的預約」內容顯示備註。order_notes 新增 `askNote`（讀一行＋`validate`，錯了重打）並開放 `wrapNote` 切行。補 cart、schedule、order_notes 測試。尚未完成：顧客在「訂單與記帳」看不到自己寫的備註；備註下單後不能修改；後台訂單歷史不顯示備註。 | joy234jy | [#68](https://github.com/young20010601/FoodPanda/pull/68) |
| 2026-12-19 18:47 | customer_chat／後台顧客溝通系統 | 新增 customer_chat 模組：一筆逐店訂單一個聊天室，訊息存在 `data/customer_chat.txt`（safe_file 上鎖重讀、原子寫入，格式錯誤不覆蓋原檔）。後台「📩 顧客訊息」卡片顯示真的未讀數（ui 新增 `setUnreadMessageCounter`），點進去列出這家店進行中與有訊息的訂單（未讀在前）；聊天室顯示餐點、備註與最新 15 則，店家訊息靠右、顧客靠左，可打字或用 3 句範本送出，並可群發給所有進行中訂單（送出前確認）。店家每傳一則用 `pickup::notify` 發 🔔 給顧客；待接單、外送中可傳，已完成只能看。顧客端的傳訊息、清單、未讀、已讀函式已完成並測試，模組 README 附交接給前台組員的串接說明。尚未完成：前台還沒有入口和聊天畫面，顧客訊息目前只能手動在資料檔加一行測試；訊息不能修改或收回，範本不能自訂；要按 Enter 才看得到新訊息。 | seanwuuuu | [#67](https://github.com/young20010601/FoodPanda/pull/67) |
| 2026-12-19 16:47 | order_notes／後台訂單備註 | 新增 order_notes 模組：備註依逐店訂單編號存在 `data/order_notes.txt`（safe_file 上鎖重讀、原子寫入，格式錯誤不覆蓋原檔），提供 `validate`（50 字、不可含 `\|`／換行）、`save`、`noteOf` 給前台用。後台儀表板「📥 待接訂單」顯示備註（accept_orders 改一行），「📝 訂單備註」列出這家店待接、外送中且有備註的訂單，新的在前。模組 README 附交接給前台組員的串接說明。尚未完成：前台還沒有輸入備註的地方，目前只能手動在資料檔加備註測試；備註不能修改，後台訂單歷史不顯示備註。 | seanwuuuu | [#66](https://github.com/young20010601/FoodPanda/pull/66) |
| 2026-12-18 10:30 | ui 與 19 個模組／直接按 Enter 重新整理、~ 回首頁 | 顧客端和店家端所有選單畫面直接按 Enter 就重新讀資料、重畫同一頁（頁碼不變），說明列顯示「Enter 重新整理」「~ 回首頁」「最後更新 HH:MM:SS」；首頁裡任何畫面（含填寫步驟）輸入整行 `~` 就回到顧客／店家首頁，寫一半的資料不存、鎖會解開、購物車保留。全部做在 ui 共用的 `runScreen`／`readLine`／`runHome`，各模組改成用 `ui::addDataRefresher` 登記重新讀檔、`common::retire` 保護舊指標、畫面每次用編號重找資料；結帳畫面改用共用迴圈；搜尋頁空白 Enter 改成重搜目前關鍵字；美食轉盤每次重畫用最新菜單重算店家、抽中的店用編號記住。填寫畫面的空白輸入維持原本用途。尚未完成：不會自動刷新（只用 `std::getline`，要按 Enter）。 | wangsteven-B15611010 | [#65](https://github.com/young20010601/FoodPanda/pull/65) |
| 2026-12-18 01:58 | roulette／美食轉盤 | 更新前台轉盤視覺：依合格店家數顯示彩色圓形扇區，固定右側指針，轉動時扇區在指針下方減速停止；扇區顯示縮短店名，中選扇區改為金色，保留約 7 秒動畫、提示音嘗試、重抽、改選類別及前往菜單。新增畫面輸出檢查。尚未完成：以 ANSI 色塊模擬終端機轉盤，不產生一般圖檔或播放錄製歡呼音；BEL 是否出聲取決於終端機，不保存抽選歷史。 | ryderchung07-lab | [#64](https://github.com/young20010601/FoodPanda/pull/64) |
| 2026-12-15 22:04 | docs／data/ 安全讀寫規則 | AGENTS.md「專案結構」新增規則：讀寫 `data/` 的檔案一律用 `src/common/safe_file.h`（上鎖 → 重讀 → 修改 → 原子寫入 → 解鎖，新編號在鎖內決定），畫面顯示前要重讀，同時鎖兩個檔時固定先鎖預約、再鎖訂單，附 C++ 範例；agent開發工具.md「AI 常見踩雷」表格改成寫入 `data/` 時照 AGENTS.md 用 safe_file。只改文件，沒有改程式。 | wangsteven-B15611010 | [#63](https://github.com/young20010601/FoodPanda/pull/63) |
| 2026-12-15 21:51 | common 與 21 個模組／兩個視窗同時使用的安全讀寫 | 前後台兩個視窗同時開也不會互蓋或讀到寫一半的資料：common 新增 `safe_file`（用 `std::filesystem` 建目錄當鎖、殘留鎖 5 秒自動清、等鎖最多 8 秒；先寫 .tmp 再改名的原子寫入；一次讀完整個檔），所有會寫的資料檔都改成「上鎖 → 重讀 → 修改 → 原子寫入 → 解鎖」，編號在鎖內決定，各畫面顯示前重讀（首頁用 ui 新增的 `addHomeRefresher`）；鎖的順序固定為預約 → 訂單、購物車三個檔依固定順序上鎖。資料格式和功能邏輯不變；搶不到鎖時沿用各模組原本的「存檔失敗，請再試一次」，資料不變。新增多執行緒測試（不遺失、編號不重複、逾時、殘留鎖）。尚未完成：只保護同一台電腦上的多個視窗，不處理網路磁碟；畫面開著時不即時刷新，要回到首頁或重新進入功能才看到另一個視窗的改動。 | wangsteven-B15611010 | [#62](https://github.com/young20010601/FoodPanda/pull/62) |
| 2026-12-15 10:29 | distance／外送地圖與送餐路線 | 升級既有地圖頁：顧客有外送中逐店訂單時，可選店家查看「起點 → 商圈 → 店家」文字路線、北朝上座標方格圖、距離、摩托車預估，以及沿用既有訂單時間的預計送達與剩餘分鐘；地圖依座標配置 S／D 起終點、方向線、指南針與圖例，並標明直線示意非實際道路。起點優先使用學號偏好，沒有偏好退回台大總圖；店家沒有精確座標時使用商圈座標。沒有外送中訂單時保留離線估算與示範地圖，菜單目錄尚未載入時也會用內建示範店家畫圖。尚未串接精確街道導覽、即時定位或即時路況。新增座標方向與重合點測試。 | ryderchung07-lab | [#61](https://github.com/young20010601/FoodPanda/pull/61) |
| 2026-12-14 22:31 | ui、search 與全部組員模組／全螢幕 | 全螢幕：開場按 Enter 時用 ANSI 游標位置回報（`\x1b[6n`＋`\x1b[?6n`，只用 `std::getline`）偵測視窗大小，每一頁填滿整個視窗（畫面比視窗少 1 欄避免跑版）、底部兩列固定、內容超過一頁就分頁、過長的行截斷加「…」；偵測不到或輸入重導向時用 100×40，最大 250×80，視窗太小會提示放大；首頁加「重新偵測畫面大小」。開場流程改成先按 Enter 偵測，再依視窗大小置中播放開場動畫，等待時隱藏終端機回顯的回報。全組同意後，由 wangsteven-B15611010 把 search 和 21 個組員模組寫死的框寬、欄寬改成跟著畫面寬度（`ui::screenWidth()`），只改寬度與對齊，沒有動功能邏輯、資料格式、輸入流程；同步更新 menu、ranking、pickup、schedule、search 測試的寬度預期值。另修 `ui::box` 內容有換行時拆成多行（財務報表熱門餐點表格）。Windows 版需把 Windows Terminal 啟動模式設為最大化。尚未完成：偵測要終端機支援游標位置回報；Windows Terminal 剛開時視窗放大超過 0.5 秒的慢電腦，開機那次可能量到較小的視窗，要到首頁重新偵測。 | wangsteven-B15611010 | [#60](https://github.com/young20010601/FoodPanda/pull/60) |
| 2026-12-14 18:37 | accept_orders、ui、menu／後台接單 | 新增 accept_orders 模組：後台「📥 待接訂單」改顯示目前登入店家已付款、還沒接的真實訂單（先來的排前面，最多畫 3 筆、標題顯示總筆數），點進去看下單時間、顧客暱稱、餐點、金額，按 1 接單：呼叫 `markDelivering` 改成外送中並存檔、`pickup::notify` 送 🔔 通知，顧客前台開始外送倒數。「📦 今日訂單」改算這家店今天的逐店訂單數；menu 新增 `lowStockLabels`，「庫存不足」改列登入店家庫存 0～5 份的餐點（最多 3 項）。ui 新增 `setPendingOrdersProvider`、`setOrderCountCounter`、`setLowStockProvider`，沒設定時照舊顯示示範資料。新增 8 個 accept_orders 測試、1 個 menu 測試、1 個 ui 測試。尚未完成：不能拒單、沒有備餐中狀態（接單即開始外送）；訂單沒有自取／備註；前後台要在同一個程式裡操作，兩個終端機同時開看不到對方的新訂單；「📩 顧客訊息」仍是示範資料。 | seanwuuuu | [#59](https://github.com/young20010601/FoodPanda/pull/59) |
| 2026-12-14 12:48 | customer_orders、prep_time、finance_report、order_history／外送 ETA | 新增 `Delivering` 狀態與保存 API，依顧客逐店訂單估算 ETA 並接上既有倒數 provider；財務報表持續計入外送中訂單，店家訂單歷史可讀取並顯示配送中。尚未完成：店家接單／配送流程尚未呼叫 `markDelivering()`，因此尚無實際外送倒數。 | ryderchung07-lab | [b2b087a](https://github.com/young20010601/FoodPanda/commit/b2b087acd695a2a69a8f243d8fd417a92d041fd0) |
| 2026-12-14 02:14 | schedule／預約可選小費 | 預約確認內容後、刷卡前可以給小費：沿用 payment 模組的 `chooseTip`（跟購物車結帳同一個輸入，整數、0 表示不給、打錯會重問），刷卡金額 = 預約金額 + 小費；小費存進預約，預約內容列出小費，時間到送出的訂單帶著小費，記帳會算進去。資料檔已付款預約多一欄小費，#56 存的舊格式照樣可讀（小費當 0）。新增 2 個測試、更新 3 個。尚未完成：小費沒有上限（跟購物車結帳相同）；只收信用卡。 | joy234jy | [#57](https://github.com/young20010601/FoodPanda/pull/57) |
| 2026-12-14 01:55 | schedule、cart、pickup／預約先刷卡、到時自動送出訂單 | 預約訂餐確認後要先用信用卡付款，付款成功才算預約完成；金額跟購物車結帳同一套規則（餐點小計＋運費，套用最划算的一種優惠：滿 $179 免運、合作店 9 折），cart 在 `screen.h` 開放 `checkoutDeliveryCharges`、`checkoutPromotions`、`checkoutPricingError` 供預約使用（只是呼叫原本的函式，結帳行為不變）。沒綁卡、取消或付款失敗都不存預約。預約記下付款明細（舊的沒付款預約仍可讀）。時間到了自動送出成一般訂單：存進 customer_orders（「訂單與記帳」可確認收餐、評論、客訴、算進記帳，訂單時間是預約時間）、系所排行榜 +1、🔔 通知，並從「我的預約」移除；程式啟動、畫前台首頁、打開預約畫面時檢查。取消已付款預約顯示退款（本機模擬）。新增 8 個測試、更新 1 個。尚未完成：只收信用卡、不收小費；程式沒開著時不會送出（下次打開補送）；送出時不扣庫存；店家要等送出後才看得到預約。 | joy234jy | [#56](https://github.com/young20010601/FoodPanda/pull/56) |
| 2026-12-14 01:10 | menu／餐點特價 | 後台「菜單與庫存」選取餐點後可「5 設定特價」（1～原價減 1，0 取消）、特價中可「6 取消特價」，原本 1～4 號操作不變，餐點列表標「（特價）」。特價直接寫進餐點的 price、原價另存在 data/stores.txt 的新 D 行，所以購物車、拼單、訂單、報表不用改就收特價，也能疊加免運或合作店 9 折；前台菜單顯示金色特價和灰色「原價$N」，前後台共用 `menu::catalog()`，設定後顧客點進菜單馬上看到。特價中改價格會取消特價；刪除餐點會清掉特價紀錄。新增 `setSalePrice`、`clearSale`、`originalPrice` 和 7 個 menu 測試。尚未完成：只能單品特價，沒有全店打折、沒有開始／結束時間；店家列表、首頁推薦卡沒有特價標記；同一次執行中已加入購物車的餐點保留加入時的價格（重開程式才換成目前價格）。 | seanwuuuu | [#55](https://github.com/young20010601/FoodPanda/pull/55) |
| 2026-12-14 00:41 | ui、filter、blacklist、docs／Windows 版 | 可用 MinGW 編成 Windows 單一 exe（`-static -Wl,--allow-multiple-definition`，後者是 MinGW GCC 13 的已知連結問題），README 新增「在 Windows 上執行」：編譯指令、Windows Terminal／UTF-8 Beta／100×40 三個設定、檔案放法、中文輸入（Windows Terminal 已實測可輸入中文）與疑難排解。修正：filter 明確呼叫 `filter::apply`（MinGW 編譯錯誤，joy234jy 同意）；blacklist 建立時間改用台北時間（原本是 UTC，seanwuuuu 同意）；ui 的 ➕ 與 U+FE0F 顯示寬度。新增 2 個測試。尚未完成：exe 沒有數位簽章（第一次執行會有 SmartScreen 警告）；傳統主控台不支援，必須用 Windows Terminal。 | wangsteven-B15611010 | [#54](https://github.com/young20010601/FoodPanda/pull/54) |
| 2026-12-13 23:10 | prep_time、distance、menu、ui／預計備餐時間 | 新增 prep_time 模組：後台儀表板「⏰ 備餐時間」讓登入店家設定自己店的平均備餐時間（1～120 分鐘，字母或超出範圍要求重輸、0 取消），存在 data/prep_times.txt，每次查詢重新讀檔，前台、後台同時開著也馬上看得到；沒設定的店用 15 分鐘。前台送達時間改成「店家備餐時間 + 外送時間」：distance 的 📍 頁三種交通時間、menu 首頁推薦卡的 🛵 分鐘，以及 prep_time 註冊 `ui::setDeliveryProvider`，前台導覽列與首頁底列開始顯示「🛵 外送中・約 N 分鐘送達」（取顧客最新一筆未確認收餐的訂單，送達 = 下單時間 + 各店「備餐＋摩托車外送」最大值）。新增 12 個 prep_time 測試；ui README 外送倒數說明改成由 prep_time 註冊。尚未完成：送達時間每次用店家目前的備餐時間重算，下單後店家改時間倒數會跟著變；首頁推薦卡要重開程式才更新；只能整家店一個平均值，不能每道餐點分開設定；還沒有店家接單、備餐完成狀態。 | seanwuuuu | [#53](https://github.com/young20010601/FoodPanda/pull/53) |
| 2026-12-13 15:05 | complaint_review、complaint、ui、finance_report、order_history／後台客訴退款審核 | 新增 complaint_review 模組：後台儀表板「💵 客訴退款」列出登入店家收到的客訴（最新在前、一頁 10 筆可換頁，顯示暱稱、不顯示學號），按號碼看內容，待處理的可同意退款（沒申請退款時為已處理）或駁回，輸入回覆並再確認一次才送出，處理後不能修改，顧客在前台「我的客訴」馬上看得到；輸入錯誤會要求重輸，每一步可輸入 0 取消。ui 新增 `setPendingRefundCounter`，卡片改顯示真實待審核件數。complaint 新增 `reload()`，`add`、`resolve` 修改前先重新讀檔，前台、後台兩個程式同時開著不會互相蓋掉客訴。finance_report 的淨額與今日營收扣除已同意的退款（扣在原訂單那一期，最多扣到該筆淨額），報表顯示本區間退款；order_history 在被退款的訂單顯示「已退款 $N」。新增 10 個 complaint_review 測試，complaint、ui、finance_report、order_history 各新增 1 個測試。尚未完成：退款只記錄狀態，沒有真的金流；處理後不能重開；不能篩選或排序；沒指定訂單（舊資料訂單編號 0）的客訴不計入報表與歷史訂單；熱門餐點不扣退款。 | seanwuuuu | [#52](https://github.com/young20010601/FoodPanda/pull/52) |
| 2026-12-13 03:44 | docs／README 進度表欄位錯位 | PR #50 那筆進度的摘要裡有沒跳脫的直線符號，表格多切出一欄，合併者與 PR 欄錯位；改成反斜線跳脫的寫法。只改文件，沒有改程式。尚未完成：無。 | seanwuuuu | [#51](https://github.com/young20010601/FoodPanda/pull/51) |
| 2026-12-13 00:04 | review_reply、review、ui／後台回覆評論 | 新增 review_reply 模組：後台儀表板「⭐ 店家評分」點進去列出登入店家的評論（最新在前、一頁 10 則可換頁，顯示完整暱稱、不顯示學號），按號碼回覆或修改回覆，回覆存進 review 的 data/reviews.txt，顧客前台馬上看得到；回覆空白、含 `\|`、過長會要求重輸。ui 新增 `setRatingCounter`、`setPendingReviewCounter`，儀表板評分卡片改顯示真實平均星等與「N 則評論待回覆」，沒有評論顯示「尚無評論」。新增 11 個 review_reply 測試、1 個 ui 測試。另修 review 的 `add`、`reply` 修改前先重新讀檔（讀不到就保留記憶體資料），前台、後台兩個程式同時開著時不會互相蓋掉評論或回覆，新增 1 個 review 測試。尚未完成：不能刪除回覆、沒有排序切換或只看未回覆；review 模組 README 裡「後台還沒有畫面」的說明要由 review 負責人更新。 | seanwuuuu | [#50](https://github.com/young20010601/FoodPanda/pull/50) |
| 2026-12-12 15:32 | store_account／登入帳密錯誤重試 | 店家登入改為分開即時驗證帳號與密碼：帳號格式錯誤或查無此帳號時留在帳號輸入重輸；密碼錯誤時留在密碼輸入只重輸密碼，密碼階段輸入 `0` 退回重輸帳號、帳號階段輸入 `0` 返回登入選單。新增 `StoreAccountStore::hasUsername` 並更新 gtest 與模組文件。尚未完成：認領／建立帳號流程（`doCreateAccount`）仍維持原退回選單設計，忘記密碼與隱藏密碼輸入仍未實作。 | seanwuuuu | [#49](https://github.com/young20010601/FoodPanda/pull/49) |
| 2026-12-12 01:56 | account／README 補 findUser | account README 的對外 API 表補上 PR #45 新增的 `AccountStore::findUser` 與 `account::findUser(path, studentId)`（用學號查暱稱等使用者資料），讓其他模組找得到現成函式。只改文件，沒有改程式。 | joy234jy | [#46](https://github.com/young20010601/FoodPanda/pull/46) |
| 2026-12-12 01:25 | filter／篩選店家 | 新增 filter 模組：首頁 🎯（按 4）和分類圖示（便當、麵食…，進來時先選好該種類）開啟篩選頁；按條件號碼在下方展開該條件的所有選項直接選（選完自動收起）：種類、價格（看店內最便宜且未售完的餐點：$50 以下、$51～100、$101～200、$201～300）、評分（3／4／4.5 星以上，使用 review 模組的平均星等，沒有評論的店不符合）、商圈、只看合作店；排序可切換預設、評分高→低、價格低→高；一頁 10 家可換頁，按號碼進入店家菜單，可一鍵清除條件；新增 12 個測試。尚未完成：條件只能逐一切換、不能多選（例如同時選兩個種類）；評分要等顧客寫了評論才有資料，目前店家多半顯示「尚無評論」；沒有依距離篩選。 | joy234jy | [#48](https://github.com/young20010601/FoodPanda/pull/48) |
| 2026-12-12 00:59 | ui／外送倒數 | 前台每一頁導覽列那一行右邊可顯示「🛵 外送中・約 N 分鐘送達」，每次換頁或按 Enter 重算，送達後顯示「已送達」一次；只在前台、整行不超過 92 格（路徑太長先截斷）、沒有導覽列的畫面也會加一行。ui 用 `setDeliveryProvider` 註冊回呼取得訂單資料，不依賴訂單模組；首頁底列在註冊後改用同一份資料。首頁底列用字統一成「約 N 分鐘送達」／「~N min」。新增 9 個測試（假時間，不靠真實時間）。尚未完成：還沒有模組註冊 provider（等負責 customer_orders 的組員），所以目前畫面上不會出現倒數，首頁底列仍是示範的 12 分鐘。 | wangsteven-B15611010 | [#47](https://github.com/young20010601/FoodPanda/pull/47) |
| 2026-12-12 00:43 | order_history、account、blacklist／真實訂單與奧客紀錄 | 後台歷史訂單改從顧客真實逐店付款資料讀取，依登入店家篩選；顯示訂單暱稱、逐店金額與餐點，並可進入奧客紀錄。新增帳號依學號查暱稱、奧客紀錄入口依店家列出最新紀錄及點選維護。尚未串接接單／備餐狀態、真實金流、退款入帳；舊示例 CSV 不轉移。 | seanwuuuu | [45c2afe](https://github.com/young20010601/FoodPanda/commit/45c2afe) |
| 2026-12-11 23:20 | search、ui／首頁搜尋 | 新增 search 模組：首頁按 3 進入搜尋頁（導覽列「首頁 › 搜尋」），輸入關鍵字按 Enter 列出店名、種類或商圈符合的店家、名稱符合的餐點（附所屬店家、售完標示），中文子字串比對、英文不分大小寫；一頁 10 筆可換頁，輸入號碼進入店家菜單，直接輸入新文字重新搜尋。ui 的 `runScreen` 新增選填的 `onText` 讓畫面可以輸入文字，其他畫面不受影響。新增 16 個測試。尚未完成：純數字的關鍵字會被當成按鈕號碼、只輸入 `L` 會切換語言，無法搜尋。 | wangsteven-B15611010 | [#44](https://github.com/young20010601/FoodPanda/pull/44) |
| 2026-12-11 19:42 | partners、cart／合作店家學生優惠 | 新增合作店家示範清單與前台入口；符合系統資格的登入帳號，於個人結帳可享合作店餐點 9 折，折扣只分攤至合作店，不折運費與小費，也不和其他優惠疊加。新增相關測試。尚未完成：店家名單仍為示範資料，未確認實際合作或串接校方在學資格驗證。 | ryderchung07-lab | [1fe1539](https://github.com/young20010601/FoodPanda/commit/1fe153987e5688f868545eb68e1ebeeb896ca8ec) |
| 2026-12-11 07:44 | ui、docs／清畫面含捲動紀錄 | `ui::clearScreen` 的清畫面序列從 `\x1b[2J\x1b[H` 改成 `\x1b[2J\x1b[3J\x1b[H`，多清除捲動紀錄，避免 Windows 的 VS Code 終端機把上一頁捲進捲動紀錄、往上捲還看得到；離開程式的 `restoreTerminal` 也一致；AGENTS.md 清畫面規定同步更新（組員已在群組同意）。組員模組都透過 `ui::clearScreen` 清畫面，自動套用，沒有自己輸出 `\x1b[2J` 的地方；新增 2 個測試。尚未完成：無。 | wangsteven-B15611010 | [#42](https://github.com/young20010601/FoodPanda/pull/42) |
| 2026-12-11 06:46 | ui／麵包屑導覽列 | 畫面最上方新增空行加灰色導覽列，顯示目前路徑（例如「首頁 › 菜單 › 悟饕池上飯包」），按 0 返回後跟著變短，中英文都有，太長時從左邊省略加「…」、不超過 92 格。runScreen 新增選填的頁面標題參數；前台首頁、後台首頁已傳標題（路徑從首頁開始，入口畫面沒有導覽列）；openFeature 進入功能時自動用功能名稱加選中的項目當標題，功能裡第一個 runScreen 畫面自動顯示。沒傳標題的其他畫面、自己寫迴圈的畫面維持原樣。導覽列佔 2 行（空行 + 導覽列）：前台首頁 33→35 行、後台首頁 21→23 行。開場、轉場、按下回饋照常，轉場和按下回饋的每一格都有導覽列；新增 12 個測試，測試不靠真實時間。尚未完成：功能裡更深一層的畫面要組員自己傳標題才會顯示；account、store_account 等自己寫迴圈的畫面沒有導覽列（清單見 src/ui/README.md）。 | wangsteven-B15611010 | [#41](https://github.com/young20010601/FoodPanda/pull/41) |
| 2026-12-11 00:54 | review／前台評論 | 新增前台「💬 評論」：從已確認收餐的訂單選一筆給 1～5 星並可加文字（每筆店家訂單評一次），看店家評論顯示平均星等（小數一位、四捨五入）與評論數，可依最新、星等高到低、低到高排序；暱稱遮罩顯示，資料存於 data/reviews.txt；提供後台用的 ofStore、summary、reply；新增 10 個測試。尚未完成：後台「回覆評論」畫面由後台組員接；首頁推薦店家卡與後台儀表板評分仍是示範資料；不能修改或刪除自己的評論。 | joy234jy | [#40](https://github.com/young20010601/FoodPanda/pull/40) |
| 2026-12-10 23:59 | finance_report／店家財務報表 | 新增店家後台自然月／季／年淨銷售報表、起訖區間、分頁橫向文字圖表與前 5 名熱門餐點；今日營收卡片改由目前登入店家的已付款訂單即時計算。淨額只含餐點小計減折扣，不含運費、小費；客訴退款尚未回寫逐店訂單，尚未扣除退款。 | seanwuuuu | [#39](https://github.com/young20010601/FoodPanda/pull/39) |
| 2026-12-10 18:22 | customer_orders、cart／顧客訂單與自動記帳 | 模擬付款成功後保存逐店訂單明細；支援歷史查詢、確認收餐、售後入口、以現價重訂、日／週／月支出及月上限提醒。尚未串接店家接單、備餐狀態、真實金流或退款實際入帳。 | ryderchung07-lab | [#38](https://github.com/young20010601/FoodPanda/pull/38) |
| 2026-12-09 20:15 | payment、cart／結帳小費 | 結帳新增非負整數小費選擇，0 可略過；輸入後更新最終應付總額，並將小費納入現金或信用卡離線模擬付款。已新增測試。尚未串接正式訂單或真實金流。 | mattmope | [1cc6f53](https://github.com/young20010601/FoodPanda/commit/1cc6f53c6b7b994214f2206e350bd0aaf87a8ffd) |
| 2026-12-09 15:45 | complaint／前台客訴 | 新增前台「📢 客訴」：選店家、問題類別、說明與申請退款金額（最多 $2000）後送出，「我的客訴」可看處理狀態與店家回覆，資料存於 data/complaints.txt；提供後台用的 ofStore、pendingCount、resolve，以及給訂單模組的 setOrderSource（接上後客訴改成選訂單、退款上限為訂單金額、一筆訂單只能客訴一次）；新增 14 個測試。尚未完成：後台「💵 客訴退款」畫面由後台組員接，目前店家看不到客訴、卡片件數仍是示範數字；訂單模組尚未接上，目前只能選店家；退款只記錄狀態。 | joy234jy | [#36](https://github.com/young20010601/FoodPanda/pull/36) |
| 2026-12-09 12:41 | blacklist、order_history／匿名奧客紀錄 | 新增跨店可查的奧客名與行為紀錄；顧客暱稱在店家畫面遮罩顯示，每位顧客最多 5 個奧客名；訂單 CSV 改存學號與暱稱快照並整合訂單詳情；尚未串接真實下單與自動封鎖。 | seanwuuuu | [#34](https://github.com/young20010601/FoodPanda/pull/34) |
| 2026-12-09 02:30 | distance／離線距離估算 | 新增獨立距離模組、步行／自行車／摩托車離線時間、三級外送費、商圈座標回退、已知地點配對及依學號保存起點偏好；資料缺檔會建立預設座標與規則。尚未串接店家精確座標、即時路況或真實地圖，距離與路線仍是示範估算。 | ryderchung07-lab | 待建立 PR |
| 2026-12-08 21:17 | payment、cart／信用卡綁定與結帳 | 新增信用卡驗證、遮罩保存、查詢／刪除／預設卡管理，以及現金或信用卡離線模擬付款；成功後清空購物車並更新系所排行榜。尚未串接真實金流與正式訂單。 | mattmope | [#30](https://github.com/young20010601/FoodPanda/pull/30) |
| 2026-12-08 20:00 | cart／棄單餐點 8 折 | 顧客確認餐點已完成後可刊登；其他顧客可 8 折加入購物車並保留，移除購物車可釋出。舊的離開結帳領券流程已移除；尚未整合店家菜單頁、實際訂單與付款。 | mattmope | 待建立 PR |
| 2026-12-08 19:53 | ui／開場動畫 | 程式啟動時先顯示置中的「台大訂餐系統」六個方塊大字（程式裡自己畫的點陣，半格方塊 ▀ ▄ █，斜筆畫連成線）與副標「NTU Food Order」，用 256 色灰階從淡灰（254）每格深一階到深色（235），20 格、每格 150 毫秒共 3 秒；整個開場畫面固定 16 行，每格回左上角原地覆蓋、最後一行不換行，不會捲動；每行先設白底、行尾 `\x1b[K` 塗滿；結束時清畫面再進入口；動畫總開關關閉時直接進入口。等待走 `sleepFor`／`setSleeper`，測試不靠真實時間；入口畫面輸出逐位元不變；新增 8 個開場動畫測試與 1 個轉場清畫面測試。尚未完成：麵包屑導覽列（下一個 PR）。 | wangsteven-B15611010 | [#28](https://github.com/young20010601/FoodPanda/pull/28) |
| 2026-12-08 13:18 | cart／多人拼單 | 新增六位數拼單代碼、加入／退出／解散及同店餐點管理；按參與者列出餐點與小計，整筆試算只計一次外送費，資料存於 data/group_orders.txt。尚未串接實際送單與付款。 | 待確認 | [185413f](https://github.com/young20010601/FoodPanda/commit/185413f) |
| 2026-12-08 01:28 | ui／頁面轉場 | runScreen 換到新畫面時（剛進入、或從別的畫面回來），畫面一行一行由上往下輸出，每行約 8 毫秒、整頁最多 200 毫秒；輸入錯誤、切換語言、按下回饋、動作沒換畫面時的重畫不播。新增動畫總開關 `setAnimationsEnabled`（預設開），按下回饋也納入，測試程式啟動時關掉；等待改由可替換的 `setSleeper` 執行，測試用只記錄等待時間的假函式，不靠真實時間；動畫前後前台／後台／入口中英文畫面輸出逐位元相同；新增 10 個測試。尚未完成：開場動畫、麵包屑導覽列（下兩個 PR）；沒用 runScreen 的組員畫面（清單見 src/ui/README.md）沒有轉場。 | wangsteven-B15611010 | [#24](https://github.com/young20010601/FoodPanda/pull/24) |
| 2026-12-08 01:24 | cart／購物車資料持久化 | 購物車依顧客學號保存於 data/cart_data.txt，存餐點編號與份數，載入時依目前菜單及庫存還原；錯誤或無法購買的資料會提示並略過。棄單券仍只在執行期間保留；實際送單、付款及優惠管理尚未完成。 | mattmope | [8a1dd52](https://github.com/young20010601/FoodPanda/commit/8a1dd52c821a5188e9b55668ef038abf5196ee4f) |
| 2026-12-08 01:18 | account／學號判斷系所 | 註冊不用再選系所，改由學號第 4～6 碼（台大學系代碼前 3 碼，例如 B10611018 的 611 是生機系）自動判斷並顯示；學系清單每系附代碼並補上醫工系（共 55 系）；修正法律系學號（代碼 A01 有字母）無法註冊；新增 departmentOf 與測試。尚未完成：院學士、校學士、學位學程與研究所學號查不到學系，目前無法註冊；之前已註冊的帳號系所維持原本手動選的。 | joy234jy | [#25](https://github.com/young20010601/FoodPanda/pull/25) |
| 2026-12-08 01:08 | ads／店家廣告投放 | 新增店家後台廣告發布、更新與擁有者撤下；單一全站版位，取代他店廣告前要求確認，資料存於 data/advertisement.txt，首頁顯示店名與文案並連到該店菜單；新增 5 項測試。尚未完成：沒有輪播、排程、費用、曝光統計或廣告歷史。 | seanwuuuu | [56abe88](https://github.com/young20010601/FoodPanda/commit/56abe88d072e595a6ec4e9e46ce31a32643ca4b9) |
| 2026-12-08 00:32 | ui／按鈕按下回饋 | 在 runScreen 畫面輸入有效號碼後，先重畫一次讓被按的號碼變橘底白字、整張卡片變淡橘底，停約 150 毫秒再執行動作；無效號碼、0、L 不播。新增 `card()` 元件與 `pressedStyle()`，前台／後台／入口的卡片都改用它，沒按下時畫面與原本逐字相同；新增 8 個測試。尚未完成：account、store_account 登入入口、cart 結帳明細、schedule 預約步驟是各模組自己寫的迴圈，還沒有按下效果（清單見 src/ui/README.md）。 | wangsteven-B15611010 | [#22](https://github.com/young20010601/FoodPanda/pull/22) |
| 2026-12-07 22:08 | cart／購物車與優惠試算 | 新增顧客購物車、庫存數量檢查及單一優惠最低實付試算（百分比折扣、買 X 送 Y、逐店滿額免運）；結帳目前僅試算，購物車與棄單券未持久化，實際送單、付款及優惠管理尚未串接。 | mattmope | [29cd0fb](https://github.com/young20010601/FoodPanda/commit/29cd0fb378ce412f1e68b140930b1f7ac157bf49) |
| 2026-12-07 21:51 | docs／AGENTS.md 規則 | AGENTS.md「Git 與 GitHub」新增規則：每次 git pull 或 merge origin/main 後，如果 AGENTS.md 有變動，AI 要先重新讀一次再繼續工作，避免照舊規則做事。只改文件，沒有改程式。 | joy234jy | [#20](https://github.com/young20010601/FoodPanda/pull/20) |
| 2026-12-07 21:12 | docs／AGENTS.md 規則 | AGENTS.md「協作」新增規則：AI 開始任何工作前，一定要先讀根目錄 README.md「目前進度」和各模組資料夾的 README.md，了解已經有的功能，有現成函式就直接用，不要重複實作（附 account、menu、pickup 的常用入口）。只改文件，沒有改程式。 | joy234jy | [#19](https://github.com/young20010601/FoodPanda/pull/19) |
| 2026-12-07 20:55 | pickup、schedule／取餐提醒 | 新增前台 🔔「取餐提醒」：列出到時間的預約和最近的取餐通知，看過就標成已讀；🔔 數字改由 pickup 計算（未讀通知 + 到時間的預約），從 schedule 搬過來；提供 pickup::notify 給之後的下單、接單功能送取餐通知，存在 data/pickups.txt；新增 11 個測試。尚未完成：下單、接單還沒做，目前沒有功能會實際送出取餐通知。 | joy234jy | [#18](https://github.com/young20010601/FoodPanda/pull/18) |
| 2026-12-07 20:49 | order_history、store_account／模組文件 | 補齊兩個模組的 README.md 與 document.md 固定格式；README 已列用途、編譯執行、對外 API、參數、回傳值、範例與依賴，document 已列設計理由、資料結構、資料格式、錯誤處理、測試範圍及已知限制；程式功能與串接範圍未改變。 | seanwuuuu | [#17](https://github.com/young20010601/FoodPanda/pull/17) |
| 2026-12-07 20:30 | account／前台登入 | 選「我是顧客」後要先登入學生帳號（登入、註冊或 0 返回），登入成功才進前台；離開前台自動登出，跟後台店家登入一致。ui 新增 `setFrontendAccessHandlers` 前台登入入口，由 account 接上；帳號畫面改成不放登出按鈕。尚未完成：忘記密碼、修改個人資料、隱藏密碼輸入。 | joy234jy | [#16](https://github.com/young20010601/FoodPanda/pull/16) |
| 2026-12-07 20:23 | menu／後台菜單編輯 | 新增受後台登入保護的「菜單與庫存」畫面，限定登入店家可新增餐點、改名稱／價格／庫存及確認永久刪除；修改即時存檔，前台重新開啟可見。尚未完成：新增／刪除店家及修改店家資料；預設餐點與價格仍為示範資料。 | seanwuuuu | [967b78a](https://github.com/young20010601/FoodPanda/commit/967b78a6e22a4d9286063ae07960dbe7f7892eac) |
| 2026-12-07 14:40 | store_account／店家後台帳號 | 新增店家帳號建立、登入、登出，後台入口及所有後台功能都須登入；帳號存於 data/store_accounts.txt，密碼以 account 模組既有 salt 與雜湊保存。尚未完成：忘記密碼與隱藏密碼輸入；後台報表、訂單等仍是示範資料，尚未依登入店家隔離。 | seanwuuuu | [5f47bb2](https://github.com/young20010601/FoodPanda/commit/5f47bb2432d232149f920d187418e08ac86cd493) |
| 2026-12-07 04:07 | menu／後台修改菜單函式 | menu 新增 addItem、renameItem、setPrice、setStock、removeItem、findItem、editMessage，改完立刻存檔，前台共用 menu::catalog()，下次畫菜單就看得到；改過的店在資料檔記 E 行，預設店家自動同步時不會被蓋回預設值；新增 6 個測試。尚未完成：後台「菜單與庫存」畫面（由後台組員串接）、新增／刪除店家與改店名的函式。 | joy234jy | [#13](https://github.com/young20010601/FoodPanda/pull/13) |
| 2026-12-07 03:46 | schedule、ui／預約訂餐 | 新增前台「⏰ 預約訂餐」：登入後選種類、店家、餐點與份數、日期（7 天內）、時間（至少 30 分鐘後），存在 data/schedules.txt，可查看、取消；預約只存店家與餐點編號，顯示時查最新菜單；ui 新增 setReminderCounter，首頁 🔔 改顯示目前登入者已到時間的預約數（取代示範數字）；新增 20 個測試。尚未完成：時間到只提醒、不會自動下單（購物車與下單尚未完成），也不會通知店家後台。 | joy234jy | [#12](https://github.com/young20010601/FoodPanda/pull/12) |
| 2026-12-07 03:22 | menu／預設店家自動同步 | 資料檔第一行記錄預設店家表的指紋，改了 default_stores.cpp（價格、餐點、店名、新增餐點）後啟動會自動同步已匯入的預設店家，組員 pull 後不用再刪 data/stores.txt；舊檔案（沒有指紋）會同步一次；刪掉的店不補回、自己新增的店不動；新增 6 個測試。尚未完成：後台菜單編輯還沒做，做好時要替店家改過的店加標記，避免被同步蓋掉。 | joy234jy | [#11](https://github.com/young20010601/FoodPanda/pull/11) |
| 2026-12-07 02:48 | ui、menu／首頁廣告 | 首頁廣告改放笑嘻嘻，點廣告直接開笑嘻嘻的菜單；笑嘻嘻菜單換成店內實際的撈麵、燴飯、炒麵 8 道（價格依店內菜單），廣告文字改為牛肉撈麵 $130；新增 1 個測試；menu README 補上新增／修改預設店家的規則。廣告仍寫死在 ui 示範資料，後台廣告投放尚未實作。 | joy234jy | [#10](https://github.com/young20010601/FoodPanda/pull/10) |
| 2026-12-07 02:23 | menu、ui／首頁推薦卡與在地店家 | 首頁「為你推薦」改成真實店家（便當、麵食、飲料各一家），點下去直接開菜單；預設店家換入在地的三米三、59麵館、阿孟河粉、笑嘻嘻（取代同種類連鎖店）；ui 新增 setRecommended，沒有評論的卡片顯示「尚無評論」；送達時間、外送費、距離為依商圈估算；新增 3 個測試並修正測試執行順序依賴。「再點一次」與廣告仍是示範店名，正式推薦規則尚未實作。 | joy234jy | [#9](https://github.com/young20010601/FoodPanda/pull/9) |
| 2026-12-07 01:57 | menu、common／店家與菜單 | 新增台大周邊 50 家餐廳（8 種類各 6～7 家）與菜單畫面，首頁點店家可看菜單、按餐點開啟購物車；之後在預設表新增的店家會自動補進資料檔；新增共用 common::Store、MenuItem 與 20 個測試。餐點、價格與分店位置為示範整理待組員核對；購物車、首頁推薦卡片換成真實店家、後台菜單編輯尚未完成。 | joy234jy | [#8](https://github.com/young20010601/FoodPanda/pull/8) |
| 2026-12-07 01:43 | order_history／模組命名 | 將訂單歷史資料夾與 namespace 從 admin 改為 order_history，並更新主程式接線、文件及測試；實際下單與訂單寫入仍未串接。 | seanwuuuu | [cdbccd5](https://github.com/young20010601/FoodPanda/commit/cdbccd5) |
| 2026-12-07 01:16 | ranking、ui／系所排行榜 | 新增系所排行榜畫面與首頁前三名，依顧客系所累計訂單數排名、同單數同名次，提供 recordOrder 讓送出訂單時即時更新；ui 新增 setRanking；新增 12 個測試。送出訂單尚未串接，目前單數為示範資料。 | joy234jy | [#6](https://github.com/young20010601/FoodPanda/pull/6) |
| 2026-12-07 01:07 | account、common／帳號 | 新增前台學號註冊、登入、登出；系所從台大 54 個大學部學系選擇，密碼加 salt 雜湊存於 data/accounts.txt；新增共用 common::User 與 18 個測試。修改資料、忘記密碼、首頁顯示登入者及與訂單串接尚未完成。 | joy234jy | [#5](https://github.com/young20010601/FoodPanda/pull/5) |
| 2026-12-06 16:36 | admin／訂單歷史 | 新增唯讀訂單清單、詳情、分頁與本機範例資料，並驗證時間欄位；實際下單、登入及訂單寫入尚未串接。 | seanwuuuu | [23fb238](https://github.com/young20010601/FoodPanda/commit/23fb23802f2899e45b638634ef20d4136614ae95) |
| 2026-12-05 14:14 | ui／檔案權限 | 移除 UI 原始檔不必要的執行權限。 | wangsteven-B15611010 | [#2](https://github.com/young20010601/FoodPanda/pull/2) |
| 2026-12-05 14:10 | ui、common／首頁介面 | 新增前台首頁、後台儀表板、中英文切換、共用畫面元件與功能註冊介面；加入共用整行輸入工具與測試，業務功能待串接。 | wangsteven-B15611010 | [#1](https://github.com/young20010601/FoodPanda/pull/1) |
| 2026-12-03 10:26 | build／本機建置 | 新增 CMake 輔助建置；有安裝 gtest 時可建置測試，正式檢查仍使用 AGENTS.md 的 g++ 指令。 | young20010601 | [a4320e2](https://github.com/young20010601/FoodPanda/commit/a4320e2) |

## 資料夾結構

```text
.
├── AGENTS.md            所有 AI agent 必讀的專案規則
├── CLAUDE.md            讓 Claude Code 載入 AGENTS.md
├── CMakeLists.txt       本機開發用的 CMake 設定（輔助，正式編譯指令看 AGENTS.md）
├── README.md            這份說明
├── agent開發工具.md      給組員的 AI 使用說明
├── 期末專題評分規則：產品募資市場.md
├── src/
│   ├── main.cpp         程式進入點，只放 main 和主選單
│   ├── accept_orders/   後台接單（待接訂單、今日訂單；接單後訂單改成外送中並通知顧客）
│   ├── account/         帳號註冊、登入、登出（前台 👤）
│   ├── ads/             店家後台廣告投放與首頁廣告板
│   ├── blacklist/       匿名奧客名與奧客行為紀錄
│   ├── cart/            購物車、優惠最低價試算與結帳摘要
│   ├── complaint/       客訴（前台 📢 選店家客訴、申請退款；後台審核函式）
│   ├── complaint_review/ 後台客訴退款審核（店家看自己店的客訴、同意退款或駁回並回覆；儀表板待審核件數）
│   ├── common/          多個模組共用的程式（輸入工具 input.h、使用者 user.h、店家與餐點 store.h）
│   ├── customer_chat/   顧客溝通系統（後台 📩 顧客訊息：店家和下單顧客的聊天室、群發、範本；前台用的函式）
│   ├── customer_orders/ 顧客訂單歷史、一鍵重訂、售後與日週月記帳
│   ├── distance/        離線距離、交通工具時間與示範外送費估算
│   ├── filter/          篩選店家（首頁 🎯、分類圖示；種類、價格、評分、商圈、合作店，可排序）
│   ├── finance_report/  店家後台淨銷售月／季／年報表與熱門餐點
│   ├── menu/            店家與菜單（台大周邊 50 家餐廳）
│   ├── payment/         顧客信用卡綁定與離線模擬付款
│   ├── partners/        合作店家清單與前台入口
│   ├── pickup/          取餐提醒（首頁 🔔：到時間的預約、取餐通知）
│   ├── prep_time/       店家平均備餐時間（後台 ⏰ 設定；前台送達時間、🛵 外送倒數加上備餐時間）
│   ├── ranking/         系所排行榜（依各系累計訂單數即時排名）
│   ├── review/          評論（前台 💬 對已收餐訂單給星等與文字、看店家評論與排序；後台回覆用函式）
│   ├── review_reply/     後台回覆評論（店家看自己店的評論、回覆或修改回覆；儀表板評分卡片）
│   ├── roulette/        美食轉盤（選店家類別後，以等機率抽出可點餐店家）
│   ├── schedule/        預約訂餐（選好餐點和取餐時間，時間到首頁 🔔 提醒）
│   ├── search/          搜尋（首頁按 3，用關鍵字找店名、種類、商圈、餐點）
│   ├── store_account/   店家後台帳號與登入
│   ├── ui/              開場動畫、前台首頁、後台儀表板與共用畫面元件
│   ├── order_history/   店家後台訂單歷史紀錄
│   ├── order_notes/     訂單備註（後台待接訂單、📝 訂單備註顯示顧客備註；前台存備註用的函式）
│   └── （模組資料夾）    一個模組一個資料夾，例如 cart/、menu/
├── tests/               gtest 測試，一個模組一個檔案，例如 common_test.cpp、order_history_test.cpp；test_environment.cpp 讓整個測試在暫存資料夾執行，不會改到 data/
└── data/                程式執行時讀寫的資料，不進版控，程式會自動建立
```

## 第一次設定：加入並 clone 這個 repo

這個 repo 設成 private。組長會把每個人加進 Collaborators，加入後你的 AI 就能自己 commit、push、開 Pull Request、合併，大家透過這個 repo 同步進度。

每一步都可以直接請 AI 幫你做：

1. 到 GitHub 通知或 email 接受 Collaborators 邀請，邀請 7 天後會失效，過期要請組長重寄
2. 安裝 git 和 GitHub CLI（`gh`）

   ```bash
   # WSL
   sudo apt install git gh
   ```

   ```powershell
   # Windows
   winget install --id Git.Git
   winget install --id GitHub.cli
   ```

3. 登入 GitHub：執行 `gh auth login`，選 GitHub.com、HTTPS、用瀏覽器登入，再執行 `gh auth setup-git`，讓 git push 也用這個帳號
4. 設定 commit 署名，用你自己的 GitHub 名稱和 email

   ```bash
   git config --global user.name "你的名稱"
   git config --global user.email "你的 email"
   ```

5. clone repo，再用 VS Code 開啟這個資料夾

   ```bash
   git clone https://github.com/young20010601/FoodPanda.git
   ```

## Git 協作規則

AGENTS.md 的「Git 與 GitHub」那節有完整流程，AI 會照著做：

- repo 不能改成 public。規則禁止各組分享程式碼，public repo 等於公開給其他組看
- 每個功能開一個 branch 開發，做完開 Pull Request 合併回 main，不要直接 push 到 main
- 每次合併（包含功能、修正與文件）都要先在上方「目前進度」新增時間、簡短摘要、合併者及 PR／commit 連結，讓 repo 首頁同步顯示進度
- 開工前先更新 main，合併前先把最新的 main 合進來、重新編譯和測試，避免把壞掉的程式合進 main
- commit 小而頻繁，訊息格式是「模組: 中文簡述」，例如 `cart: 新增優惠券折抵`
- `.gitignore` 已經設定好，編譯產物（`food_order`、`run_tests`、`.o`、`.exe`）和 `data/` 不會被 commit，不要用 `git add -f` 硬加進去
- 老師和助教投資前會看是不是多人實質合作，commit 紀錄可以當作分工證明，所以每個人都要用自己的帳號 commit
- Pull Request 自己開、自己合併，不用等其他組員 review，大家可以各自找時間寫、各自合併
- 沒有人幫你把關，所以合併前一定要做完 AGENTS.md 列的 9 步檢查：合併最新的 main、編譯零 warning、全部測試通過、實際跑一次程式、合規檢查、確認只改到自己的檔案等等。AI 會把每一步的結果整理給你看，你確認後才合併
- 改到 `src/common/` 或別人的模組時，合併前先在群組通知相關組員（只是通知，不用等對方同意）
- 合併後 main 壞掉，要馬上修或用 `git revert` 撤回，不要放著等別人處理

功能做完後可以直接這樣跟 AI 說：

```text
這個功能做完了。請照 AGENTS.md「Git 與 GitHub」的合併流程逐步檢查、push、開 Pull Request，
把改了什麼和每一步的檢查結果給我看，我確認後再合併。
```

## 新增一個模組

以購物車為例：

1. 在 `src/` 底下開 `cart/` 資料夾，模組資料夾裡不要再開子資料夾
2. 程式寫在 `src/cart/cart.h`、`src/cart/cart.cpp` 這類檔案，namespace 用 `cart`
3. 放一份 `README.md`（對外 API）和 `document.md`（設計、資料格式）
4. 測試寫在 `tests/cart_test.cpp`
5. 在 `src/main.cpp` 的主選單接上新功能

寫法可以參考 `src/common/`。

## 編譯、測試、執行

指令寫在 AGENTS.md 的「編譯與測試」那一節，助教公告編譯指令後只會更新那裡。

## 在 Windows 上執行（不需要 WSL）

程式可以編成 Windows 的 `food_order.exe`，在 Windows 上點兩下執行。程式只用 C++ 標準函式庫，**不會**自己呼叫 Windows API（`SetConsoleMode`、`SetConsoleOutputCP`）或 `chcp`（作業規定禁止），所以顏色和中文要靠下面三個 Windows 設定。

### 編出 exe（在 WSL 裡，repo 根目錄）

先安裝 MinGW：`sudo apt install g++-mingw-w64-x86-64-posix`，然後：

```
x86_64-w64-mingw32-g++-posix -std=c++23 -Wall -Wextra -pedantic-errors -static -Isrc $(find src -name '*.cpp') -Wl,--allow-multiple-definition -o food_order.exe
```

- `-static`：把 C++ 函式庫包進 exe，只要一個檔案，不用另外附 DLL。
- `-Wl,--allow-multiple-definition`：**MinGW GCC 13 的已知問題**。`-std=c++23` 加 `-static` 時，`std::type_info::operator==` 在我們的程式和 MinGW 的函式庫裡各有一份，連結時會出現 `multiple definition` 錯誤。兩份內容相同，這個連結器選項讓它用其中一份，不影響程式；新版 GCC 已修正。
- `*.exe` 已列在 `.gitignore`，**不要 commit exe**。

### Windows 要先做的三個設定

1. **用 Windows Terminal**（顏色、清畫面、方框都靠它）
   - Windows 11 內建；Windows 10 從 Microsoft Store 安裝「Windows Terminal」。
   - 設成預設：開啟 Windows Terminal →「設定 → 啟動 → 預設終端機應用程式」選「Windows 終端機」→ 儲存。這樣點兩下 exe 才會在 Windows Terminal 裡開啟。
   - 如果沒有這個選項（部分 Windows 10）：不要點兩下，改成開啟 Windows Terminal，`cd` 到 exe 所在的資料夾，輸入 `.\food_order.exe` 執行。
2. **開啟 UTF-8**（中文才不會變亂碼）
   - 「設定 → 時間與語言 → 語言與地區 → 系統管理語言設定」（或「控制台 → 地區 → 系統管理」）→「變更系統地區設定」→ 勾選「**Beta: 使用 Unicode UTF-8 提供全球語言支援**」→ 確定 → **重新開機**。
   - 副作用：少數只支援 Big5 的舊程式可能變亂碼，不需要時可以取消勾選。
3. **視窗開大一點**：視窗至少要 **100 欄 × 40 列**（Windows Terminal「設定 → 啟動 → 起始大小」，或直接最大化）。程式會在「按 Enter 開始」時自動偵測視窗大小，每一頁填滿整個視窗；視窗比 100×40 小時會提示放大，放大後在首頁選「重新偵測畫面大小」。
   - Windows Terminal 設定 → 啟動 → 啟動參數 → 啟動模式設為**最大化**，否則開機偵測會量到較小的視窗；之後可到首頁用「重新偵測畫面大小」修正。

### 怎麼放檔案

```
C:\FoodPanda\
├── food_order.exe
└── data\          ← 第一次執行時自動建立；要沿用舊資料就把 data 資料夾複製到這裡
```

- 點兩下 exe 時，程式在 **exe 所在的資料夾**讀寫 `data\`。從命令列執行時是在「目前所在的資料夾」，所以要先 `cd` 過去。
- 放在自己有寫入權限的地方，例如 `C:\FoodPanda`。不要放在 `C:\Program Files`（沒有寫入權限）、OneDrive 同步的資料夾（同步時可能鎖住檔案，資料也會上傳到雲端），也不要在壓縮檔裡直接執行。

### 點兩下後會看到什麼

1. 第一次執行可能出現「Windows 已保護您的電腦」（exe 沒有數位簽章）：按「其他資訊 → 仍要執行」。
2. Windows Terminal 開啟，白底畫面中間顯示「按 Enter 開始」；按 Enter 時程式偵測視窗大小，接著在視窗正中間播放約 3 秒的「台大訂餐系統」開場動畫。
3. 入口畫面「1 我是顧客／2 我是店家」：輸入號碼後按 Enter 操作，`L` 切換中英文，`0` 返回。示範帳號：學號 `B12902001`、密碼 `demo1234`。
4. 在入口按 `0` 會顯示「再見！」，視窗隨即關閉。

### 中文輸入

- **Windows Terminal 可以用鍵盤輸入中文，已實測**（2026-12-14，開啟上面的 UTF-8 設定，點兩下 exe 執行：顯示正常，搜尋、註冊等輸入中文都讀得到）。
- **傳統主控台**（不是 Windows Terminal 的黑色「命令提示字元」視窗）**可能無法正常顯示或輸入中文**：會看到 `←[0;38;5;235m` 這類亂碼、方框歪掉，打中文時程式可能讀不到字。**請使用 Windows Terminal**。
- 萬一在別台電腦上還是打不了中文：選單操作只需要輸入數字；搜尋可以改用有英文的店名（例如 `subway`、`coco`、`cama`、`burger`，不分大小寫），或按首頁的分類圖示（7～14）找店家；其他需要中文的地方可以改在 WSL 版執行，`data\` 資料夾可以互相複製使用。

### 疑難排解

| 看到的狀況 | 原因 | 解決 |
| --- | --- | --- |
| `←[0;38;5;235m` 這類亂碼 | 在傳統主控台執行，ANSI 顏色沒有作用 | 設定 1：用 Windows Terminal |
| 中文變成亂碼 | 沒有開啟 UTF-8 | 設定 2，記得重新開機 |
| 方框歪掉、右邊框不對齊 | 傳統主控台或中文字型把方框字元畫成 2 格 | 用 Windows Terminal 的預設字型（Cascadia Mono） |
| 畫面上半部看不到 | 視窗太小 | 設定 3：100 欄 × 40 列 |
| 資料不見或 `data` 建在別的地方 | 從別的資料夾執行 | 點兩下 exe，或先 `cd` 到 exe 所在資料夾 |
