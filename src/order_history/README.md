# 訂單歷史紀錄

## 這個模組做什麼

提供店家後台的訂單歷史紀錄。外送中的訂單在詳情多一個「標記已送達」，按下後用 `customer_orders::orders().markDeliveredByStore` 改成已完成，並用 `pickup::notify` 通知顧客。從後台儀表板選擇「今日訂單／訂單紀錄」即可開啟清單、翻頁及查看訂單詳情；清單依訂餐時間由新到舊顯示，每頁最多 5 筆。

目前從顧客真實付款資料 `data/customer_orders.txt` 讀取逐店訂單，只顯示目前登入店家的紀錄、不建立或修改訂單狀態；`PAID`、`DELIVERING`、`COMPLETED` 分別顯示為待處理、配送中、已完成。真實訂單只保存學號，模組會經帳號資料查詢暱稱並直接顯示，不做遮蔽；學號供黑名單配對，店家畫面不直接顯示學號。查不到帳號時顯示「顧客」。

店家在「💵 客訴退款」同意退款的訂單，清單的總金額後面會加「（已退款 $N）」，詳情的總金額旁邊顯示紅字「已退款 $N」；原本的狀態和總金額不變（可能只退一部分）。退款金額用 `customer_orders::approvedRefund`，最多到餐點淨額，跟財務報表一致。

## 編譯與執行

在 repo 根目錄編譯產品：

```bash
g++ -std=c++23 -Wall -Wextra -pedantic-errors -Isrc -o food_order src/main.cpp src/*/*.cpp
./food_order
```

主程式會註冊並掛上此模組。執行後從「我是店家」進入後台，再開啟「今日訂單／訂單紀錄」。選單輸入數字加 Enter；輸入 `0` 返回，輸入 `L` 切換介面語言。

若要單獨編譯並執行全部 gtest：

```bash
g++ -std=c++23 -Wall -Wextra -pedantic-errors -Isrc -o run_tests tests/*.cpp src/*/*.cpp -lgtest -lgtest_main -pthread
./run_tests
```

## 對外 API

包含於 `src/order_history/order_history.h`。

```cpp
bool loadOrders(
    const std::filesystem::path& path,
    std::vector<OrderRecord>& orders,
    std::string& error
);
bool loadOrders(
    const std::filesystem::path& path,
    int storeId,
    std::vector<OrderRecord>& orders,
    std::string& error
);
```

- **參數**
  - `path`：要讀取的顧客訂單資料檔路徑。
  - `storeId`：店家編號；傳入時只載入該店逐店訂單，省略時載入全部逐店訂單。
  - `orders`：載入成功時會被替換為由新到舊排序的訂單；失敗時會清空。
  - `error`：載入失敗或資料格式錯誤時的繁體中文說明。
- **回傳值**：成功為 `true`，失敗為 `false`。檔案不存在或為空時代表零筆訂單，不建立示例資料。

```cpp
void registerOrderHistoryFeature();
```

- **參數**：無。
- **回傳值**：無。將本模組畫面註冊到 `ui::Feature::StoreOrders`。

```cpp
enum class OrderStatus {
    Pending,
    Preparing,
    Delivering,
    Completed,
    Cancelled,
    Refunded,
};

struct OrderRecord {
    std::string id;
    std::string studentId;
    std::string nickname;
    std::string courier;
    std::string items;
    std::string orderedAt;
    OrderStatus status = OrderStatus::Pending;
    int totalPrice = 0;
    int refunded = 0;
    std::string note;
};
```

`OrderRecord` 包含逐店訂單編號、顧客學號、暱稱、外送員、餐點文字、訂餐時間、狀態與店家實付金額。`note` 是顧客下單時寫給這家店的備註（讀檔時用 `order_notes::loadAll` 依逐店訂單編號查，空字串是沒寫）；清單裡有備註的訂單編號後面加「📝」，詳情顯示備註內容。`refunded` 是店家已同意的客訴退款（0 代表沒有），讀檔時用 `complaint::complaints().ofOrder(逐店訂單編號)` 查。暱稱由帳號資料依學號即時查詢並直接顯示；查不到時顯示「顧客」。真實資料不保存外送員，因此顯示「未指派」。學號只供內部配對，不在店家畫面顯示。金額單位為新台幣元；時間格式為 `YYYY-MM-DD HH:MM`。

使用範例：

```cpp
std::vector<order_history::OrderRecord> orders;
std::string error;
if (!order_history::loadOrders("data/customer_orders.txt", 10, orders, error)) {
    // 顯示 error，不可假設 orders 有部分資料可用。
}
order_history::registerOrderHistoryFeature();
```

## 依賴哪些模組

- `common/input.h`：解析整數與讀取整行輸入。
- `ui/features.h`：註冊後台訂單歷史功能。
- `complaint/complaint.h`：查逐店訂單已同意的客訴退款。
- `order_notes`：查顧客寫給這家店的備註（`loadAll`），長備註用 `wrapNote` 切行。
- `ui` 畫面與樣式工具：繪製清單、詳情、分頁及中英文介面。
