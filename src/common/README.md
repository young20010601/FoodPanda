# common

多個模組共用的程式。namespace 是 `common`，include 時寫 `#include "common/檔名.h"`。

改這個資料夾會影響所有人，動手前先在群組講。

## input.h

讀取使用者輸入的工具。所有模組讀數字都用這裡的函式，不要自己寫 `std::cin >> number`。

| 函式 | 用途 |
| --- | --- |
| `std::optional<std::string> readLine(std::istream& in)` | 用 `std::getline` 讀一整行並去掉結尾的 `\r`；輸入結束時回傳 `std::nullopt` |
| `std::optional<int> parseInt(const std::string& text)` | 把一行文字轉成整數，格式不對回傳 `std::nullopt` |
| `std::optional<int> readInt(const std::string& prompt, int min, int max)` | 顯示提示並重複讀取，直到輸入 `min` 到 `max` 之間的整數；輸入結束時回傳 `std::nullopt` |

使用範例：

```cpp
const auto choice = common::readInt("請選擇：", 0, 3);
if (!choice) {
    return;  // 輸入結束，離開
}
```

## safe_file.h

兩個程式同時開（例如顧客一個視窗、店家一個視窗）時，安全讀寫同一個資料檔的工具。會被兩個程式共用的資料檔都要用它。

| 函式／類別 | 用途 |
| --- | --- |
| `std::optional<FileLock> FileLock::acquire(file, options = {})` | 搶 `file` 的鎖（建立 `file.lock` 目錄）；搶不到時每 20 毫秒重試，8 秒還搶不到回傳 `std::nullopt`。鎖目錄 5 秒沒更新就當成程式被關掉留下的，自動清掉。拿到鎖時在鎖目錄裡寫一個只屬於這次的識別碼（`owner` 檔，亂數＋時間）；離開範圍時先確認識別碼還是自己的才刪，拿太久被別的視窗當成過期接手時，不會刪到別人的鎖 |
| `bool writeFileAtomically(file, content)` | 先寫 `file.tmp`、關檔確認沒出錯，再用 `rename` 蓋過原檔；失敗時刪掉 `.tmp`、回傳 `false`，原檔不動 |
| `std::optional<std::string> readFile(file)` | 整個檔讀成字串；不存在、讀失敗或長度跟檔案大小不同（讀的同時被改）回傳 `std::nullopt` |
| `std::filesystem::path lockPathOf(file)` | `file` 的鎖目錄路徑（`file.lock`） |

修改資料一律照這個順序（鎖只包住讀寫檔那一下，不要在等使用者輸入時拿著鎖）：

```cpp
const auto lock = common::FileLock::acquire(path_);
if (!lock) {
    return false;  // 當成存檔失敗，畫面顯示「存檔失敗，請再試一次」，資料不動
}
load(path_);                 // 鎖內重新讀檔，拿到另一個程式剛存的資料（編號也在這之後才決定）
/* 修改 */
std::ostringstream out;
/* 照原本的格式寫進 out */
return common::writeFileAtomically(path_, out.str());
```

顯示前也在鎖內重新讀檔，另一個視窗的修改進入該頁就看得到。

**重新讀檔時，內容跟上次讀到／寫出的一樣就不要動記憶體裡的資料**（store 記住上次的內容，用 `readFile` 比對）。這樣只開一個視窗時，呼叫端手上的指標不會因為重新讀檔而失效；只有另一個視窗真的改過檔才會換新資料。

另外三條規則（各模組實作時踩過的）：

- **「上次的內容」要在解析檔案之前讀**：如果先解析、再讀一次當快照，兩次之間另一個視窗剛好存檔，快照就會比手上的資料新，之後比對「沒變」而漏讀，再存檔就把對方的資料蓋掉。先讀快照的話最多只是下次多重新讀一次。
- **`load` 中途發現格式錯誤會停下的 store，重新讀檔時先讀進另一個物件，成功才換掉**，免得手上的資料被清空、接著存檔把整個檔洗掉。
- **重新讀檔會換掉資料，畫面手上的指標會失效**：換資料前呼叫 `common::retire(容器)`，把舊資料（vector、map 等）搬去暫存，指標還指得到；ui 每次畫首頁前（這時沒有其他畫面開著）呼叫 `common::releaseRetired()` 放掉。畫面 render 也要每次用編號重新找資料。用 `ui::addDataRefresher` 登記重新讀檔函式，畫首頁前和選單畫面直接按 Enter 時會呼叫。

| 函式 | 說明 |
| --- | --- |
| `template <class T> void retire(T& data)` | 把 `data` 的內容搬走暫存（搬移後元素位址不變），`data` 變成空的，接著可以讀新資料 |
| `void releaseRetired()` | 放掉所有暫存的舊資料（由 ui 的 `runHome` 在畫首頁前呼叫） |

## user.h

使用者（台大學生）的資料結構，購物車、訂單、系所排行榜等模組都用它認人。由 account 模組建立與登入，用 `account::currentUser()` 取得目前登入的人。

| 欄位 | 說明 |
| --- | --- |
| `std::string studentId` | 學號，一律大寫，例如 `B12902001`，每個人不重複 |
| `std::string nickname` | 暱稱，畫面上顯示用 |
| `std::string department` | 系所，台大大學部學系簡稱，例如 `資工系`、`生機系`，名稱來自 `account::departments()` |

密碼雜湊不放在這裡，只存在 account 模組裡。

## store.h

店家和餐點的資料結構，由 menu 模組建立與讀寫，用 `menu::catalog()` 查詢。

| 結構 | 欄位 | 說明 |
| --- | --- | --- |
| `MenuItem` | `int id` | 餐點編號，所有店家都不重複 |
| | `std::string name` | 餐點名稱 |
| | `int price` | 價格（新台幣元） |
| | `int stock` | 庫存，`-1` 不限量、`0` 售完 |
| `Store` | `int id` | 店家編號，不重複 |
| | `std::string name` | 店名 |
| | `std::string category` | 種類：便當、麵食、速食、飲料、輕食、甜點、早餐、火鍋 |
| | `std::string area` | 商圈，例如 `公館`、`溫州街`、`118巷` |
| | `std::vector<MenuItem> items` | 菜單 |
