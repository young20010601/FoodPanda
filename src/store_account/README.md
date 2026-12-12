# 店家後台帳號

## 這個模組做什麼

店家從主畫面選擇「我是店家」後，必須先登入才能進入後台。每個現有店家最多設定一組帳號，登入後只標示該帳號綁定的店家身分。

帳號資料存於 `data/store_accounts.txt`。第一次執行時會自動建立空檔；首次認領尚未設定帳號的店家時，輸入帳號與密碼後會自動登入。輸入 `0` 可取消或返回。離開後台會登出。

## 編譯與執行

在 repo 根目錄編譯產品：

```bash
g++ -std=c++23 -Wall -Wextra -pedantic-errors -Isrc -o food_order src/main.cpp src/*/*.cpp
./food_order
```

執行後選擇「我是店家」，再依選單選擇「登入」或「建立店家帳號」。選單、店家編號及帳號資訊都以整行輸入加 Enter 操作；輸入 `0` 可取消或返回。

若要編譯並執行全部 gtest：

```bash
g++ -std=c++23 -Wall -Wextra -pedantic-errors -Isrc -o run_tests tests/*.cpp src/*/*.cpp -lgtest -lgtest_main -pthread
./run_tests
```

## 對外 API

包含於 `src/store_account/store_account.h` 與 `src/store_account/screen.h`。

```cpp
void registerStoreAccountFeature(
    const std::filesystem::path& path = DEFAULT_PATH
);
```

- **參數**：`path` 是帳號資料檔；省略時使用 `data/store_accounts.txt`。
- **回傳值**：無。註冊後台登入攔截與離開後台登出的 callback；應在 `menu::registerMenuFeature()` 之後呼叫。

```cpp
bool runStoreAccountScreen(
    ui::Io& io,
    StoreAccountStore& store,
    const std::string& initialNotice = ""
);
```

- **參數**：`io` 是輸入輸出介面、`store` 是已載入的帳號資料、`initialNotice` 是進入畫面時顯示的提示。
- **回傳值**：登入或首次認領成功為 `true`；輸入 `0` 返回或畫面取消為 `false`。

```cpp
std::optional<int> currentStoreId();
const common::Store* currentStore();
void logout();
```

- **參數**：無。
- **回傳值**：`currentStoreId()` 未登入時回傳空 optional；`currentStore()` 未登入時回傳 `nullptr`；`logout()` 無回傳值並清除目前登入身分。

```cpp
bool StoreAccountStore::load(
    const std::filesystem::path& path,
    int& skippedRows,
    std::string& error
);
bool StoreAccountStore::save() const;
```

- **參數**：`load` 的 `path` 是資料檔、`skippedRows` 接收略過的錯誤資料列數、`error` 接收載入錯誤；`save` 無參數。
- **回傳值**：載入或儲存成功為 `true`，失敗為 `false`。

```cpp
Result StoreAccountStore::createAccount(
    int storeId,
    const std::string& username,
    const std::string& password
);

bool StoreAccountStore::hasUsername(const std::string& username) const;

std::optional<int> StoreAccountStore::login(
    const std::string& username,
    const std::string& password
) const;
```

- **參數**：`storeId` 是要認領的店家編號、`username` 是帳號、`password` 是密碼。
- **回傳值**：`createAccount` 回傳 `Result`；`hasUsername` 在帳號格式合法且已存在時回傳 `true`（不分大小寫）；成功登入時 `login` 回傳綁定店家編號，失敗回傳空 optional。

使用範例：

```cpp
store_account::StoreAccountStore store(menu::catalog());
int skippedRows = 0;
std::string error;
if (!store.load(store_account::DEFAULT_PATH, skippedRows, error)) {
    // 顯示 error。
}
store_account::registerStoreAccountFeature();
```

帳號限 1～32 個英數字、底線、連字號或句點，不分大小寫；單獨的 `0` 保留作為取消輸入。密碼沿用 account 模組的 6～32 個可見 ASCII 字元規則。密碼以 salt 和 account 模組現有雜湊函式儲存，不存明碼；該 FNV 雜湊並非密碼學等級的密碼保護。

忘記密碼時，目前沒有自助重設功能；需由管理者在本機移除該店帳號資料列，再重新認領。

## 依賴哪些模組

- `account/account.h`：密碼格式、salt 與雜湊。
- `common/store.h`：店家資料型別。
- `menu/menu.h`、`menu/screen.h`：店家清單、店家查詢及後台畫面註冊。
- `common/input.h`：整行輸入、整數解析及重新輸入處理。
- `ui/app.h`、`ui/features.h`、`ui/widgets.h`：後台存取攔截、登入畫面與介面元件。
