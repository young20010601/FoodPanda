# 訂單歷史紀錄

## 這個模組做什麼

提供店家後台的唯讀訂單歷史紀錄。從後台儀表板選擇「今日訂單／訂單紀錄」即可開啟清單、翻頁及查看訂單詳情；清單依訂餐時間由新到舊顯示，每頁最多 5 筆。

目前讀取本機 CSV 範例訂單，不建立新訂單、修改訂單狀態或串接實際下單流程。資料檔預設代表單一店家，範例店家為「椰林雞腿便當」。訂單內含顧客學號與暱稱快照供黑名單配對；店家畫面只顯示暱稱遮罩與奧客名，不顯示學號。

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
```

- **參數**
  - `path`：要讀取的 CSV 路徑。
  - `orders`：載入成功時會被替換為由新到舊排序的訂單；失敗時會清空。
  - `error`：載入失敗或資料格式錯誤時的繁體中文說明。
- **回傳值**：成功為 `true`，失敗為 `false`。檔案不存在時會建立目錄與預設範例檔案並載入成功；已存在的空檔案代表零筆訂單。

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
};
```

`OrderRecord` 包含訂單編號、顧客學號、暱稱快照、外送員、餐點文字、訂餐時間、狀態與總金額。學號只供內部配對，不在店家畫面顯示；暱稱會透過 blacklist 模組遮罩。金額單位為新台幣元；時間格式為 `YYYY-MM-DD HH:MM`。

使用範例：

```cpp
std::vector<order_history::OrderRecord> orders;
std::string error;
if (!order_history::loadOrders("data/order_history.csv", orders, error)) {
    // 顯示 error，不可假設 orders 有部分資料可用。
}
order_history::registerOrderHistoryFeature();
```

## 依賴哪些模組

- `common/input.h`：解析整數與讀取整行輸入。
- `ui/features.h`：註冊後台訂單歷史功能。
- `ui` 畫面與樣式工具：繪製清單、詳情、分頁及中英文介面。
