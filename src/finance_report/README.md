# 財務報表

## 用途

店家登入後可從後台「財務報表」查看目前店家的淨銷售額：

- 自然月份、季度、年份聚合。
- 可自訂起訖期間；超過 12 個期間時分頁。
- 顯示期間淨銷售額、訂單數、平均訂單額與文字橫條圖。
- 顯示銷售數量前 5 名餐點。
- 後台「今日營收」卡片使用目前登入店家的今日淨銷售額。

淨銷售額為逐店餐點小計減餐點折扣，不含運費與小費。Paid／Delivering／Completed 訂單都計入；店家在「💵 客訴退款」同意的退款，會從原訂單那一期（和今日營收）的淨額扣掉，每筆最多扣到該筆淨額 0，報表下方顯示「本區間退款 $N」。熱門餐點不扣退款。

## 編譯與執行

依根目錄正式指令編譯並執行：

```bash
g++ -std=c++23 -Wall -Wextra -pedantic-errors -Isrc -o food_order src/main.cpp src/*/*.cpp
./food_order
```

進入店家後台並選擇「財務報表」。月、季、年可切換；選擇「自訂起訖」後依提示輸入年份、月份或季度。

## 對外 API

- `finance_report::registerFinanceReportFeature()`：註冊後台功能並更新今日營收 counter。
- `finance_report::runFinanceReport(io, store)`：開啟文字報表畫面。
- `finance_report::aggregate(store, storeId, type, range)`：取得期間列（`netSales` 已扣退款，`refunds` 是扣掉的退款）。
- `finance_report::hotItems(store, storeId, type, range)`：取得銷售數量前 5 名餐點。
- `finance_report::todayRevenue(store, storeId, now)`：取得店家今日淨銷售額。

## 依賴

- `customer_orders::OrderStore::ofStore()`：唯讀取得含指定店家的訂單。
- `store_account::currentStore()`：取得目前登入店家。
- `schedule::nowTaipei()`／`parseTime()`：取得與解析台灣時間。
- `ui::setRevenueCounter()`：讓後台今日營收卡片即時取值。
- `customer_orders::approvedRefund(storeOrder)`：查這筆訂單已同意的客訴退款（最多到餐點淨額），跟訂單紀錄、顧客記帳同一個算法。
