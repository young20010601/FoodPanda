# customer_orders 顧客訂單與記帳

## 用途

- 顯示目前登入顧客的訂單與逐店明細；明細裡顯示顧客下單時寫給各店的備註（由 order_notes 讀取）。
- 記錄逐店訂單的「已付款／外送中／已完成」狀態，並提供外送 ETA 查詢。
- 成功付款後保存訂單、實付金額、折扣、運費與小費。
- 計算今日、本週、本月支出並保存每位顧客的月餐費上限。
- 顯示月上限 80% 提醒及達到或超過上限提醒。
- 店家接單（外送中）後，顧客才能確認收餐；還沒接單的訂單，信用卡顯示「已付款，等待店家接單」、現金顯示「等待店家接單（現金，送達時付款）」，都不顯示確認收餐按鈕。確認收餐後開放售後與客訴／退款申請。
- 選取歷史訂單可把仍可購買、仍有庫存的品項加入購物車重訂。

## 編譯與執行

產品編譯與測試指令依根目錄 `AGENTS.md`；資料檔會在執行時建立於 `data/customer_orders.txt`。

## 對外 API

- `customer_orders::orders()`：取得顧客訂單與月上限的全域資料儲存。
- `customer_orders::registerCustomerOrdersFeature()`：載入資料並註冊首頁「訂單與記帳」畫面及客訴訂單來源，也用 `ui::setOrderAgainProvider` 提供首頁「再點一次」。
- `customer_orders::OrderStore::add()`：保存一筆成功付款訂單。
- `customer_orders::OrderStore::markDelivering()`：店家開始外送時，將自己的已付款訂單改成外送中並保存。
- `customer_orders::OrderStore::markCompleted()`：確認某筆店家訂單已收餐；只接受外送中（店家已接單）的訂單，還沒接單回傳錯誤「店家還沒接單，不能確認收餐。」；已取消的單也不能完成。
- `customer_orders::OrderStore::markDeliveredByStore(storeOrderId, storeId, error)`：店家在後台訂單詳情標記送達；只接受這家店外送中的單，改成 `COMPLETED`。顧客一直沒按確認收餐，訂單也能結束。
- `customer_orders::deliveryEstimates()`：依傳入的使用者訂單和各店備餐／外送分鐘，回傳每筆外送中店家訂單的 ETA；無法估算時回傳明確原因。
- `customer_orders::OrderStore::spendingSummary()`：取得日、週、月支出；已取消的店家金額和店家同意的客訴退款都會扣掉。棄單轉賣的金額算進買家的支出、從原顧客的支出扣掉（扣到 0 為止）。
- `customer_orders::approvedRefund(storeOrder)`：這筆逐店訂單已同意的客訴退款，最多退到餐點淨額（不含運費、小費）。財務報表、店家訂單紀錄、顧客記帳共用，三邊金額一致；客訴申請時的上限也是餐點淨額。
- `customer_orders::OrderStore::setMonthlyBudget()`／`monthlyBudgetOf()`：設定或查詢顧客月上限。
- `customer_orders::OrderStore::recordResale(resale, error)`：記一筆棄單轉賣（`ResaleRecord`：棄單刊登編號、買家、原顧客、時間、店名、餐點名、金額）；上鎖重讀後寫入，同一份棄單只能記一次。轉賣不建立店家訂單。
- `customer_orders::OrderStore::resalesOf(studentId)`：這位顧客買到或賣出的棄單，新的在前；訂單與記帳頁顯示「購買棄單」「棄單已轉賣」。
- `customer_orders::budgetAlert()`：取得結帳後是否需要顯示月上限提醒。
- `cart::addCurrentMenuItems()`：重訂時查目前菜單與庫存並加入購物車。

## 已知限制

- 記帳只處理程式內模擬付款成功後保存的訂單，不處理未付款或失敗付款。
- 重訂使用目前菜單價格與庫存，不沿用歷史價格或庫存。
- 退款申請仍由 `complaint` 模組保存與審核；本模組不直接改變退款金額。
- 店家在後台接單時，由 `accept_orders` 呼叫 `markDelivering()`，訂單才會進入外送倒數；還沒接的訂單維持 `PAID`、不顯示倒數。
