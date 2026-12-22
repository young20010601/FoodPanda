# 專案規則（所有 AI agent 必讀）

這是課程期末專題。題目延續作業的「訂餐軟體」，但程式架構和寫法獨立設計，不受作業程式碼限制；使用終端機文字介面。
完整評分規則在 `期末專題評分規則：產品募資市場.md`，違反第八章任何一條整組零分，且不能套用保底分數。規則有疑義時以那份檔案為準，不要自行推測，先停下來問我。

## 硬性限制（評分規則第八章）
- 只能用 C++，標準最高到 C++23，而且只能用 C++ 標準函式庫；不得使用任何第三方函式庫，包含只需複製標頭檔的 header-only 函式庫（gtest 例外，見下一條）
- gtest 只能用在測試程式碼；產品執行檔不得 include 或連結 gtest，沒裝 gtest 也要能編譯產品
- 不得使用編譯器擴充功能，包含行內組譯 `asm`、`<bits/stdc++.h>`、可變長度陣列（VLA）、`__attribute__`、`__builtin_*`；header 用 include guard，不用非標準的 `#pragma once`
- 不得使用 C++ 以外的程式語言，也不得透過 ABI 或其他方式呼叫其他語言寫的程式碼；repo 裡不要放 Python、shell script 等其他語言的檔案
- 不得直接呼叫作業系統 API（例如 Windows API、POSIX 函式），不 include `<windows.h>`、`<conio.h>`、`<unistd.h>`、`<termios.h>` 這類標頭
- 不得執行外部程式，包含 `std::system`、`popen`
- 不得透過網路或 API 使用任何外部服務，包含本地資料庫（例如 SQLite、MySQL）；程式必須能在斷網環境下完整執行，資料存成程式自己讀寫的檔案
- 程式碼由組員撰寫（可用 AI 輔助）：不得直接複製網路上或其他組的程式碼，也不得把程式碼分享給其他組；引用外部程式碼片段時，要在註解註明出處

## 介面
- 只用終端機文字介面；顏色、清畫面、游標定位用 ANSI 跳脫序列，清畫面用 `\x1b[2J\x1b[3J\x1b[H`（`\x1b[3J` 清除捲動紀錄）
- 輸入一律用 `std::getline` 讀整行再解析，選單用「輸入數字 + Enter」；不做方向鍵或即時按鍵偵測
- 讀數字一律用 `src/common/input.h` 的 `common::readInt`（或 `common::parseInt`），不要自己寫 `std::cin >> number`；需要新的輸入函式時加在 `src/common/input.h`
- 使用者輸入錯誤（字母、空白、超出範圍）要提示重新輸入，不能當掉或進入無限迴圈
- 原始碼和資料檔統一用 UTF-8

## 專案結構
- 根目錄的 `資料夾結構.md` 有資料夾結構圖，新增或搬移資料夾時要一起更新它
- `src/main.cpp`：程式進入點，只放 `main` 和主選單流程
- 每個模組在 `src/` 底下開一個資料夾，名稱用小寫，例如購物車放 `src/cart/`、菜單放 `src/menu/`；模組資料夾裡不要再開子資料夾
- 多個模組共用的資料結構（訂單、餐點、使用者等）放 `src/common/`，只定義一次
- 專案內的 `#include` 一律從 `src/` 開始寫路徑，例如 `#include "cart/cart.h"`
- `tests/`：gtest 測試，一個模組一個檔案，例如 `tests/cart_test.cpp`
- `data/`：程式讀寫的資料檔，用相對路徑存取；檔案或資料夾不存在時，程式要自動建立預設資料（可用 `std::filesystem`），不能直接當掉。`data/` 已列在 `.gitignore`，不進版控，預設資料要寫在程式裡
- 讀寫 `data/` 的檔案一律用 `src/common/safe_file.h`（前台、後台兩個視窗會同時開）：修改時「`common::FileLock::acquire` 上鎖 → `common::readFile` 重讀 → 修改 → `common::writeFileAtomically` 寫入 → 鎖離開範圍自動解鎖」，新編號在鎖內決定；畫面顯示前要重讀；不要在等使用者輸入時拿著鎖；要同時鎖兩個檔時固定先鎖預約、再鎖訂單。細節見 `src/common/README.md`。範例（`reloadLocked`、`serialize` 是各模組自己的函式）：
  ```cpp
  bool ReviewStore::add(const Review& review, std::string& error) {
      const auto lock = common::FileLock::acquire(path_);  // 上鎖；搶不到回傳 std::nullopt
      if (!lock) { error = "存檔失敗，請再試一次。"; return false; }
      if (!reloadLocked(error)) { return false; }          // 用 common::readFile 重讀另一個視窗剛存的資料
      reviews_.push_back(review);                          // 修改；編號用重讀後的資料決定
      reviews_.back().id = nextId_++;
      return common::writeFileAtomically(path_, serialize());  // 先寫 .tmp 再改名，不會被讀到寫一半
  }
  ```

## 編譯與測試
- 編譯器版本和編譯指令由助教另行公告；公告後以公告為準，並更新這一節
- 公告前統一用 g++ 13 以上（WSL 的 Ubuntu 24.04 內建 g++ 13.3），不使用 g++ 13 還不支援的 C++23 功能，例如 `<print>`、`std::print`
- 產品編譯（在 repo 根目錄執行）：`g++ -std=c++23 -Wall -Wextra -pedantic-errors -Isrc -o food_order src/main.cpp src/*/*.cpp`
- 測試編譯：`g++ -std=c++23 -Wall -Wextra -pedantic-errors -Isrc -o run_tests tests/*.cpp src/*/*.cpp -lgtest -lgtest_main -pthread`（WSL 先執行 `sudo apt install libgtest-dev` 安裝 gtest）
- Windows 版 exe（選用，在 WSL 的 repo 根目錄執行；先用 `sudo apt install g++-mingw-w64-x86-64-posix` 安裝 MinGW）：`x86_64-w64-mingw32-g++-posix -std=c++23 -Wall -Wextra -pedantic-errors -static -Isrc $(find src -name '*.cpp') -Wl,--allow-multiple-definition -o food_order.exe`
  - `-static`：把 C++ 函式庫包進 exe，只要一個檔案，不用另外附 DLL
  - `-Wl,--allow-multiple-definition`：MinGW GCC 13 的已知問題，`-std=c++23` 加 `-static` 時 `std::type_info::operator==` 會重複定義而連結失敗；兩份內容相同，用其中一份不影響程式
  - exe 不要 commit；在 Windows 上怎麼設定和執行看根目錄 `README.md` 的「在 Windows 上執行」
- 用 `-std=c++23`，不要用會開啟 GNU 擴充的 `-std=gnu++23`
- 根目錄的 `CMakeLists.txt` 只是本機開發輔助，選項跟上面的 g++ 指令一致；正式編譯和合併前的檢查（合併流程第 2、3 步）一律用上面的 g++ 指令。用法：在 repo 根目錄執行 `cmake -S . -B build`、`cmake --build build`，執行時也留在根目錄跑 `./build/food_order`，`data/` 才會建在對的位置；有裝 gtest 才會建 `run_tests`，用 `ctest --test-dir build` 執行
- CMake 能不能當正式建置方式，等助教公告或確認後再決定；在那之前不要再新增其他建置設定檔（例如 Makefile）
- 編譯不能有任何 warning，出現 warning 就要修掉
- 每次修改後都要實際編譯並跑測試，貼出結果才算完成

## 協作
- 只修改自己負責的模組資料夾；要動別人的模組或 `src/common/`，先停下來問我
- 每個模組資料夾要有 README.md（對外 API 與用法）和 document.md（設計、規格、資料格式）
- AI 開始任何工作（新增功能、修改、修 bug）之前，一定要先了解專案已經有的功能：讀根目錄的 `目前進度.md` 和 `資料夾結構.md`，再讀 `src/` 底下各模組資料夾的 README.md（對外 API 與用法）；有現成的函式就直接用，不要重複實作別人已經做好的功能；例如目前登入的顧客用 `account::currentUser()`、店家和餐點用 `menu::catalog()`、通知顧客取餐用 `pickup::notify`
- 完成修改後，用白話說明改了什麼、為什麼這樣設計，讓負責的組員在 Demo Day 被隨機點到時答得出來
- 程式碼在 2026/12/23 23:59 前繳交到 NTU Cool；Demo Day 只能展示這個繳交版本，不能展示之後修改的版本或預錄畫面

## Git 與 GitHub
- repo：https://github.com/young20010601/FoodPanda ，是 private repo，只有組員是 Collaborators。不要改成 public，也不要把程式碼放到其他地方（規則禁止各組分享程式碼）
- 主要分支是 `main`，任何時候都要能編譯、測試全部通過；不直接 commit 或 push 到 `main`
- 開始工作前先 `git switch main` 再 `git pull`，然後從 `main` 開新分支，名稱用「模組/功能」，例如 `cart/coupon`
- 每次 `git pull` 或 `git merge origin/main` 之後，如果輸出列出 `AGENTS.md` 有變動，要先重新讀一次 AGENTS.md 再繼續工作；對話開始時讀到的是舊版規則，不重讀就會照舊規則做事
- 一次 commit 只做一件事，訊息格式是「模組: 中文簡述」，例如 `cart: 新增優惠券折抵`；commit 前先看 `git diff`，只 commit 跟這次工作有關的檔案
- 不要 commit 編譯產物（`food_order`、`run_tests`、`*.o`、`*.exe`）
- commit 要用組員自己的 GitHub 帳號，commit 紀錄是分工證明
- 每次合併回 `main`（包含功能、修正與文件）前，都必須更新根目錄 `目前進度.md` 的進度表（不要寫回 `README.md`），隨同本次 PR 提交；新紀錄放在最上方，填寫更新時間（台灣時間 UTC+8）、模組／項目、簡短摘要、實際負責合併的 GitHub 帳號及 PR／commit 連結。摘要要說明完成的內容與尚未完成的部分，不得把示範資料或尚未串接的功能寫成已完成
- Pull Request 自己開、自己合併，不需要等其他組員 review 或 approve。沒有人幫忙把關，所以合併前的檢查由你（AI）和使用你的這位組員負責，每一步都要確實做完
- 功能完成後照這個順序合併回 `main`，任何一步失敗就停下來修好再從頭檢查，不准跳過：
  1. `git fetch origin` 後 `git merge origin/main`，把最新的 `main` 合進目前分支；確認 `目前進度.md` 保留其他人的紀錄，並已在最上方新增本次進度。衝突牽涉到別人負責的檔案時，先停下來問我
  2. 用「編譯與測試」那節的指令重新編譯產品，不能有任何 error 或 warning
  3. 編譯並執行全部測試（不只自己模組的），全部通過
  4. 實際執行一次 `food_order`，用輸入重導向（例如 `printf '1\n0\n' | ./food_order`）跑過這次改到的功能和主選單，確認不會當掉或卡在無限迴圈
  5. 對 `git diff origin/main...HEAD` 做合規檢查：沒有非標準標頭、`system(`、`popen`、`asm`、`#pragma once`、第三方函式庫、網路或資料庫功能、C++ 以外的程式檔
  6. 確認 diff 只包含這次工作相關的檔案，且 `目前進度.md` 已有本次紀錄；有改到 `src/common/` 或別人的模組，提醒我先在群組通知相關組員
  7. `git push -u origin` 加上分支名稱，再用 `gh pr create` 開 Pull Request，內容寫改了什麼、怎麼測試，以及上面每一步的結果
  8. 把改了什麼和每一步的檢查結果整理給我看，我確認後才用 `gh pr merge --merge --delete-branch` 合併
  9. 合併後 `git switch main`、`git pull`，在 `main` 上再編譯並跑一次全部測試；如果 `main` 壞掉，馬上修好，或用 `git revert -m 1` 加上那個合併 commit 的編號撤回這次合併
- 禁止 `git push --force`、禁止改寫已經 push 的歷史（例如對共用分支 `git reset --hard`、`git rebase`）

## 程式風格
- 縮排 4 個空格，不用 tab；左大括號放在同一行
- 檔名用小寫加底線，例如 `order_item.h`、`order_item.cpp`；header 副檔名用 `.h`
- include guard 格式是「模組_檔名_H」，例如 `src/cart/order_item.h` 用 `CART_ORDER_ITEM_H`
- class、struct、enum 用 PascalCase，例如 `OrderItem`；列舉一律用 `enum class`
- 函式、變數用 camelCase，例如 `addItem`、`totalPrice`
- class 的私有成員變數結尾加底線，例如 `price_`
- 常數用 `constexpr`，名稱全大寫加底線，例如 `MAX_ITEMS`
- 每個模組一個 namespace，名稱跟模組資料夾相同，例如 `src/cart/` 用 `namespace cart`、`src/common/` 用 `namespace common`
- 不寫 `using namespace std;`，一律寫 `std::`
- 金額一律用 `int`，單位是新台幣元，不用 `float` 或 `double`
- 註解用繁體中文
