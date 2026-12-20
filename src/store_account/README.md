# 店家後台帳號

## 這個模組做什麼

店家從主畫面選擇「我是店家」後，必須先登入才能進入後台。每個現有店家最多設定一組帳號，登入後只標示該帳號綁定的店家身分。

帳號資料存於 `data/store_accounts.txt`。第一次進後台時，程式會替每家還沒有帳號的店家建立預設帳號（帳號 `store＋店家編號`，密碼見下方「預設帳號」表）；不開放自行認領店家，避免顧客冒充店家同意自己的退款。已經有帳號的店家不受影響。輸入 `0` 可取消或返回。離開後台會登出。

## 編譯與執行

在 repo 根目錄編譯產品：

```bash
g++ -std=c++23 -Wall -Wextra -pedantic-errors -Isrc -o food_order src/main.cpp src/*/*.cpp
./food_order
```

執行後選擇「我是店家」，再選擇「登入」，輸入下方表格裡的帳號密碼。選單及帳號資訊都以整行輸入加 Enter 操作；輸入 `0` 可取消或返回。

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
- **回傳值**：登入成功為 `true`；輸入 `0` 返回或畫面取消為 `false`。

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

忘記密碼時，目前沒有自助重設功能；需由管理者在本機移除該店帳號資料列，下次進後台時會重新建立預設帳號。

## 依賴哪些模組

- `account/account.h`：密碼格式、salt 與雜湊。
- `common/store.h`：店家資料型別。
- `menu/menu.h`、`menu/screen.h`：店家清單、店家查詢及後台畫面註冊。
- `common/input.h`：整行輸入、整數解析及重新輸入處理。
- `ui/app.h`、`ui/features.h`、`ui/widgets.h`：後台存取攔截、登入畫面與介面元件。

## 預設帳號

`defaultUsername(storeId)` 是 `store` 加店家編號，`defaultPassword(storeId)` 是用固定鹽對帳號做雜湊取前 8 碼（每次執行都一樣）。`StoreAccountStore::addDefaultAccounts()` 在鎖內重讀後，替所有還沒有帳號的店家建立預設帳號並存檔，回傳建立幾個，失敗回傳 -1；後台登入畫面第一次載入帳號檔後會呼叫它。

| 店家編號 | 店家 | 帳號 | 密碼 |
| --- | --- | --- | --- |
| 1 | 悟饕池上飯包 | `store1` | `06cca284` |
| 2 | 梁社漢排骨 | `store2` | `d7dfe2e1` |
| 3 | 鬍鬚張魯肉飯 | `store3` | `067187d8` |
| 4 | 品田牧場 | `store4` | `617eea6a` |
| 5 | 吉野家 | `store5` | `4415c818` |
| 6 | 三米三 | `store6` | `e6ac72c3` |
| 7 | 鷹流東京醬油拉麵 | `store7` | `2dfb43e5` |
| 8 | 樂麵屋 | `store8` | `cfb1875b` |
| 9 | 59麵館 | `store9` | `bc5165a2` |
| 10 | 八方雲集 | `store10` | `e1ce2d84` |
| 11 | 阿孟河粉 | `store11` | `768a6380` |
| 12 | 溫州大餛飩 | `store12` | `e3a8335d` |
| 13 | 笑嘻嘻 | `store13` | `a96bef28` |
| 14 | 麥當勞 | `store14` | `cac5aeb9` |
| 15 | 肯德基 | `store15` | `81de6ab4` |
| 16 | 摩斯漢堡 | `store16` | `5d4aaf30` |
| 17 | Subway | `store17` | `570b6794` |
| 18 | 頂呱呱 | `store18` | `f02b4571` |
| 19 | 達美樂 | `store19` | `df33629b` |
| 20 | 陳三鼎黑糖青蛙鮮奶 | `store20` | `88fab30f` |
| 21 | 50嵐 | `store21` | `db522301` |
| 22 | 迷客夏 | `store22` | `a48dc8d8` |
| 23 | CoCo都可 | `store23` | `21ce03dd` |
| 24 | 清心福全 | `store24` | `8169158d` |
| 25 | 可不可熟成紅茶 | `store25` | `e0e8cfaa` |
| 26 | 茶湯會 | `store26` | `be12e327` |
| 27 | 藍家割包 | `store27` | `91fe1ba6` |
| 28 | 路易莎咖啡 | `store28` | `aa28e5a8` |
| 29 | 星巴克 | `store29` | `1539ff83` |
| 30 | cama café | `store30` | `c7978de5` |
| 31 | 福州世祖胡椒餅 | `store31` | `3b49f4a9` |
| 32 | 寬心園 | `store32` | `c4f5829f` |
| 33 | 台一牛奶大王 | `store33` | `088abea1` |
| 34 | 85度C | `store34` | `489c950a` |
| 35 | Mister Donut | `store35` | `4c6d4d9b` |
| 36 | 鮮芋仙 | `store36` | `da6ec236` |
| 37 | 酷聖石冰淇淋 | `store37` | `c6dfadd4` |
| 38 | 阿諾可麗餅 | `store38` | `85d6e662` |
| 39 | 拉亞漢堡 | `store39` | `4a606ede` |
| 40 | 麥味登 | `store40` | `87c655f3` |
| 41 | 弘爺漢堡 | `store41` | `29b3dad6` |
| 42 | 呷尚寶 | `store42` | `94a48c2d` |
| 43 | Q Burger | `store43` | `944c2b94` |
| 44 | 永和豆漿 | `store44` | `bc780f8e` |
| 45 | 石二鍋 | `store45` | `bd90bc2c` |
| 46 | 錢都涮涮鍋 | `store46` | `63955483` |
| 47 | 肉多多火鍋 | `store47` | `4b3a86fc` |
| 48 | 12MINI | `store48` | `3219d95f` |
| 49 | 三媽臭臭鍋 | `store49` | `366356bf` |
| 50 | 老四川巴蜀麻辣燙 | `store50` | `6c3c9ddc` |
