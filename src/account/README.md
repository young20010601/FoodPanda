# account 模組：帳號註冊、登入、登出

前台右上角的 👤（`ui::Feature::Register`）。顧客用台大學號註冊，之後登入；其他模組用 `account::currentUser()` 知道現在是誰在點餐。

namespace 是 `account`。

## 怎麼用

`main` 一開始呼叫一次，就會把帳號畫面接到前台，並且讓前台一定要先登入（選「我是顧客」後先登入，離開前台自動登出）：

```cpp
#include "account/screen.h"

account::registerAccountFeature();  // 帳號資料存在 data/accounts.txt
```

其他模組要知道目前登入的人：

```cpp
#include "account/account.h"

if (const common::User* user = account::currentUser()) {
    // user->studentId、user->nickname、user->department
} else {
    // 還沒登入，可以提示使用者先到 👤 登入
}
```

示範帳號：學號 `B12902001`、密碼 `demo1234`。`data/accounts.txt` 不存在時會自動建立。

## 對外 API

| 檔案 | 函式 | 用途 |
| --- | --- | --- |
| `screen.h` | `registerAccountFeature(path = DEFAULT_PATH)` | 把帳號畫面接到介面上，並設定前台登入 |
| `screen.h` | `runAccountScreen(io, store)` | 直接開啟帳號畫面（測試用） |
| `screen.h` | `runLoginGate(io, store)` | 前台登入畫面；`registerAccountFeature` 會用 `ui::setFrontendAccessHandlers` 接到「我是顧客」 |
| `account.h` | `currentUser()` | 目前登入的使用者，沒登入回傳 `nullptr` |
| `account.h` | `setCurrentUser(user)`、`logout()` | 設定／清除登入狀態 |
| `account.h` | `AccountStore::load(path)`、`save()` | 讀寫帳號資料檔 |
| `account.h` | `AccountStore::registerUser(user, password)` | 註冊，回傳 `RegisterResult` |
| `account.h` | `AccountStore::login(studentId, password)` | 學號密碼都對才回傳 `common::User` |
| `account.h` | `AccountStore::findUser(studentId)` | 用學號查使用者資料（暱稱、系所），不用密碼；學號會先 `normalizeStudentId`，找不到回傳 `nullopt` |
| `account.h` | `findUser(path, studentId)` | 自己讀一次帳號檔再用學號查（檔案不存在時跟 `load` 一樣會建立含示範帳號的預設檔）；例如後台訂單紀錄用它顯示顧客暱稱：`account::findUser(account::DEFAULT_PATH, 學號)` |
| `account.h` | `normalizeStudentId`、`isValidStudentId`、`isValidNickname`、`isValidPassword` | 格式檢查 |
| `account.h` | `colleges()` | 台大各學院與大學部學系（`Department` 有學號代碼 `code` 和簡稱 `name`） |
| `account.h` | `departments()`、`isValidDepartment` | 所有學系名稱攤平成一份清單（共 55 個，系所排行榜請用同一份名稱） |
| `account.h` | `departmentOf(studentId)` | 從學號第 4～6 碼查出學系名稱，例如 `"B10611018"` → `"生機系"`；查不到回傳 `nullopt`。註冊時系所就是用這個自動帶入 |
| `account.h` | `hashPassword(password, salt)`、`makeSalt()` | 密碼雜湊 |

使用者資料結構 `common::User` 在 `src/common/user.h`。

依賴：`common/input.h`、`common/user.h`、`ui/widgets.h`、`ui/features.h`。
