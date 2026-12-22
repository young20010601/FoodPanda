# 快速上手

> 這份是期末專題的 AI 使用說明。第一次看先把下面幾件事做完，其他章節遇到問題再回來查。

1. 安裝一個 AI 擴充套件並登入（見「下載 AI 擴充套件」）
2. 接受 GitHub 的 Collaborators 邀請，clone 組內的 repo（https://github.com/young20010601/FoodPanda ，步驟見「用 Git 管理程式碼」），用 VS Code 開啟「整個專案資料夾」，AI 才看得到所有檔案
3. 先看 repo 根目錄的 `README.md`（專案入口和協作規則）和 `資料夾結構.md`（每個資料夾放什麼）；`AGENTS.md`、`CLAUDE.md` 也在根目錄，AI 會自動讀
4. 先裝 grill-me 和 ponytail 兩個 skills，其他用到再裝
5. 把 `期末專題評分規則：產品募資市場.md` 丟給 AI，請它用三句話告訴你哪些事會讓整組零分
6. 讀完「AI 常見踩雷」那一節，這節最重要

# 現代開發流程

參考網站：https://creatorhome.tw/articles/what-is-prompt-engineering-complete-guide

程式碼可以交給 AI 輔助撰寫，但你需要理解架構在做什麼，不能把大腦外包給 AI，至少要清楚自己做出什麼東西、有什麼功能、作法是什麼。用 AI 寫程式的重點是你要會用 Prompt Engineering：盡量把完整的資訊給 AI，讓它了解你的需求和使用情境。

## 給 AI 的資訊要有哪些

一個好的 prompt 至少包含這四塊，缺哪一塊 AI 就會自己猜，而且常常猜錯：

| 項目 | 要寫什麼 | 例子 |
| --- | --- | --- |
| 背景 | 這是什麼專案、你負責哪個部分、相關檔案在哪 | 訂餐軟體的購物車模組，程式在 `src/cart/` |
| 目標 | 要做出什麼，做完長什麼樣子 | 新增優惠券功能，結帳時輸入代碼可以折抵金額 |
| 限制 | 不能做的事 | 只能用 C++ 標準函式庫，不要動 `src/menu/` 的檔案 |
| 驗收 | 怎樣才算完成 | 編譯沒有 warning、gtest 全部通過、告訴我怎麼手動測一次結帳 |

通用範本，複製後把 `<>` 換掉：

```text
背景：我負責訂餐軟體的 <模組名稱>，相關程式在 <路徑>。
目標：<要新增或修改的功能，越具體越好>。
限制：遵守 AGENTS.md 和評分規則第八章，不要修改 <別人負責的資料夾>。
驗收：編譯通過、相關 gtest 通過，並告訴我要怎麼手動測試。
請先列出你的實作計畫，我確認後再開始改檔案。
```

## 建議的開發流程

1. **想清楚**：用 grill-me 跟 AI 來回討論需求，直到你能用一兩句話講出要做什麼
2. **先計畫再動手**：請 AI 先列出計畫（會改哪些檔案、新增哪些函式），你看過覺得合理再讓它寫。有些工具有 Plan 模式，沒有的話就在 prompt 最後加一句「先不要改檔案，列計畫給我確認」
3. **小步前進**：一次只做一個小功能，做完就編譯、跑測試、commit。一次叫 AI 做五件事，壞掉時很難知道是哪一件出問題
4. **要證據**：AI 說「完成了」不代表真的能跑。叫它實際編譯、跑測試，把輸出貼給你看
5. **看 diff**：commit 前在 VS Code 的「原始檔控制」面板看一下改了哪些檔案，改到不相關的地方就叫它還原
6. **一個任務一個聊天**：聊天越長，AI 越容易忘記前面講過的事。換任務就開新聊天，固定要遵守的規則寫進 `AGENTS.md`

## 程式碼細節可以不看，但你要講得出來

Demo Day 的提問是老師隨機指定組員回答，每個人都要能說明產品整體和自己負責的部分。AI 寫完之後，至少請它用白話跟你解釋一次架構和設計理由，聽不懂就繼續問，問到你能自己講出來為止。「Demo Day 準備」那節有現成的 prompt。

## 卡住的時候

* **同一個 bug 改了三次還沒好**：開新聊天，把完整的錯誤訊息和重現步驟貼上，請它「先找出根本原因並解釋，確認後再修」，不要讓它一直試
* **AI 改了不該改的檔案**：用 git 還原那些檔案，下次在 prompt 裡寫清楚可以動哪些資料夾
* **AI 的回答跟規定衝突**：以評分規則為準。規則沒寫清楚的（例如能不能用 CMake）問助教，不要讓 AI 猜
* **額度用完**：簡單的工作（改文字、寫註解、git 操作）換便宜的模型，困難的設計和除錯再用高階模型

# 下載 AI 擴充套件

以下這兩個是目前 AI agent 主流的 VS Code extension，選你有購買付費會員的再安裝就好。

* OpenAI（Codex）：https://marketplace.visualstudio.com/items?itemName=openai.chatgpt
* Anthropic（Claude Code）：https://marketplace.visualstudio.com/items?itemName=anthropic.claude-code

如果都沒有的話請去申請 GitHub 學生大禮包（GitHub Education），通過後在 VS Code 中登入你的 GitHub 帳號，就可以使用 GitHub Copilot 的免費額度。Copilot 就是 VS Code 內建的聊天功能，不用另外裝上面兩個 extension（如果 VS Code 提示要安裝 GitHub Copilot 相關套件就照著裝）。

安裝好 VS Code extension 後需要重啟整個 VS Code 才會生效。重開後按 Ctrl+Alt+I 可開啟 VS Code 內建的聊天側邊欄（Copilot）；Claude Code 和 Codex 有自己的面板，點側邊欄或編輯器右上角的圖示開啟，找不到就按 Ctrl+Shift+P 搜尋套件名稱。

Windows 與 WSL 兩邊不會共用 VS Code extension，因此你需要在開發環境中安裝並登入帳號。用 WSL 開發的話，先在 VS Code 裝微軟的 WSL extension，再從 WSL 終端機進到專案資料夾輸入 `code .` 開啟。

使用時需要選擇模型與推理強度，建議使用 `GPT-6.1 Sol 高` 或 `Opus5.5 High` 以上的模型，雖然會花比較久的時間，但品質比較有保證。學生方案的高階模型有使用次數上限，可能選不到，也可能很快用完，省額度的做法見「卡住的時候」。

## 使用時的安全習慣

* AI agent 可以自己執行指令、刪改檔案。跳出來要你允許的指令先看一下在做什麼，不要一路按允許，也不要隨便開「全部自動允許」的模式
* 做大改動之前先 commit，改壞了才能還原
* 不要把密碼、token、其他人的個資貼給 AI

# 專案說明檔：AGENTS.md

每開一個新聊天，AI 就會忘記之前講過的事。與其每次提醒它「只能用標準函式庫」，不如把規則寫進 repo 根目錄的 `AGENTS.md`，AI agent 開始工作前會自動讀這個檔案。

* Codex、Copilot 會直接讀 `AGENTS.md`
* Claude Code 讀的是 `CLAUDE.md`，所以在根目錄再建一個 `CLAUDE.md`，內容只寫一行 `@AGENTS.md`，它就會一起讀進來
* 如果你的工具沒有自動讀，就在每次新聊天的第一句說「先讀 AGENTS.md」

`AGENTS.md` 和 `CLAUDE.md` 已經建好，跟這份文件放在一起。AGENTS.md 裡有第八章的硬性限制、專案結構（`src/` 底下一個模組一個資料夾）、編譯和測試指令、協作規則和程式風格，開工前大家都要看過一次。

這個檔案全組共用，跟程式碼一起放在 repo 裡。要改規則先在群組講一聲，不要各改各的。助教公告編譯器版本和編譯指令之後，記得更新 AGENTS.md 的「編譯與測試」那一節。

# 實用 skills

以下 skills 都可以直接請 AI agent 安裝：把網址給它，請它裝好並教你怎麼用。OpenAI、Anthropic、Copilot 三家不共用 skills，放 skills 的資料夾也不同，用哪個工具就要在哪個工具裝一次，安裝時記得告訴 AI 你用的是哪一個。

安裝 skills 的通用 prompt：`GitHub 網址` 請幫我安裝這個 skill，設定成全域自動生效，並簡單教我怎麼用、適合用在哪些情境。

通常安裝好後會要求你重啟 session，直接開啟一個新的聊天即可。

各階段建議用哪個：

| 階段 | skills |
| --- | --- |
| 想點子、定需求 | grill-me |
| 寫程式、抓 bug | ponytail、superpowers |
| 跟 AI 討論問題 | i-have-adhd |
| 做終端機介面 | tui-design-skill |
| 寫文件、做簡報 | humanizer、speak-human-tw、Anthropic skills（pptx） |

## grill-me

GitHub 網址：https://github.com/mattpocock/skills
參考網站：https://www.aiposthub.com/grill-me-practical-prompt-workflow-guide/

grill-me 是把模糊想法問清楚的訪談式工作法：AI 一次問你一題，幫你分清楚哪些是事實、哪些是選擇，最後整理出需求、反例和停止條件。參考網站有可以直接改的繁中提示詞，也說明了新版改成分輪提問、需要依賴其他技能，以及哪些問題該改做原型驗證。

> 建議在構想初期就開始用，跟它多來回討論幾次，把設計細節想得更周全

> 評分有一項是「差異性」：別人用 AI 一個下午能不能做出一樣的東西。可以請它專門拷問這題，例如「用 grill-me 問我：為什麼別組花一個下午做不出我們的訂餐軟體？」

## ponytail

GitHub 網址：https://github.com/dietrichgebert/ponytail
參考網站：https://www.inside.com.tw/article/41622-ai-ponytail

Ponytail 專門處理 AI 寫太多廢 code 的問題。AI 習慣用最多的程式碼解決問題，有經驗的工程師剛好相反，只寫必要的部分。Ponytail 用「決策階梯」逼 AI 照資深工程師的方式寫，減少行數、成本和複雜度。

> 建議在 AI 寫程式的階段全程開著，讓它寫出好維護的程式碼

## superpowers

GitHub 網址：https://github.com/obra/superpowers

一整套開發流程的 skills，裡面比較常用的有 brainstorming（動手前先討論需求）、writing-plans（把工作拆成步驟）、test-driven-development（先寫測試再寫程式）、systematic-debugging（先找出 bug 的根本原因再修）。

> 建議在開發新功能和抓 bug 時使用。它會讓 AI 每一步都照流程走，比較花時間和額度，改個文字這種小事不用開

## i-have-adhd

GitHub 網址：https://github.com/ayghri/i-have-adhd
參考網站：https://www.inside.com.tw/article/41881-claude-adhd-custom-instructions

AI 的回覆常常看起來很豐富完整，但真正要動手時，你得從背景、客套話和延伸建議裡自己挖出第一步。i-have-adhd 要求 AI 先講行動、拆清楚步驟、顯示目前進度。

> 建議在提問討論階段使用，少看一堆鋪陳，比較快知道下一步要做什麼

## humanizer

GitHub 網址：https://github.com/blader/humanizer
參考網站：https://www.coolkidlab.com/ai-news/github-humanizer-ai-writing-skill.html

Humanizer 是用來重寫聽起來像 AI 寫的文字，讓它讀起來更像真人寫的，同時盡量不改變原本要表達的意思。

> 建議寫英文說明時使用，中文改用下面的 speak-human-tw

## speak-human-tw

GitHub 網址：https://github.com/Raymondhou0917/speak-human-tw

繁體中文版的去 AI 味 skill。humanizer 主要針對英文，中文的 README、簡報文字用這個比較準，它也會順便把中國用語和半形標點改成台灣的寫法。它會先列出建議修改的地方，等你確認後才動手改。

> 建議在寫中文文件和簡報文字時使用

## Anthropic skills（pptx）

GitHub 網址：https://github.com/anthropics/skills

Anthropic 官方的 skills 集合，裡面的 pptx skill 可以直接產生 PowerPoint 簡報，docx、pdf 也有對應的 skill。

> 建議在準備 Demo Day 報告簡報時使用，只需要裝 pptx 就好

> 這個 skill 會寫 Python 或 Node.js 腳本來產生簡報檔，簡報請在專案 repo 以外的資料夾製作，免得 AI 把輔助腳本放進 repo

## tui-design-skill

GitHub 網址：https://github.com/gfargo/tui-design-skill

用來建立通用的 TUI 設計規範。

> 後期整合 TUI 介面時可以考慮用它

> 注意：它的建議如果用到方向鍵選單、即時按鍵偵測或其他函式庫，都要改成「輸入數字 + Enter」，原因見下一節

# AI 常見踩雷

AI 寫 C++ 終端機程式時有一些固定習慣，剛好都踩在評分規則第八章上。違規是整組零分而且不能保底，下面這些看到就要改掉：

| AI 常寫的東西 | 為什麼不行 | 改成 |
| --- | --- | --- |
| `system("cls")`、`system("clear")`、`system("pause")` | 執行外部程式 | 清畫面用 ANSI `\x1b[2J\x1b[H`；暫停改成「按 Enter 繼續」再 `std::getline` |
| `#include <conio.h>`、`_getch()`、`kbhit()` | 非標準標頭，Windows 專用 | 用 `std::getline` 讀整行 |
| `<termios.h>`、`<unistd.h>`（做方向鍵選單、raw mode） | POSIX 作業系統 API | 選單改成輸入數字 + Enter |
| `<windows.h>` 的 `Sleep()`、`SetConsoleMode()`、`SetConsoleOutputCP()` | Windows API | 延遲用 `std::this_thread::sleep_for`；ANSI 和中文顯示交給終端機設定 |
| `#include <bits/stdc++.h>` | GCC 專用，不是標準標頭 | 用到什麼就 include 什麼 |
| 可變長度陣列 `int a[n];`、`__int128`、`__builtin_popcount` | 編譯器擴充 | `std::vector`，或標準函式庫的對應功能（例如 `std::popcount`） |
| nlohmann/json、SQLite、fmt 這類函式庫 | 第三方函式庫，header-only 也不行 | 自己定義文字檔格式；寫入 `data/` 的檔案請照 AGENTS.md 用 `src/common/safe_file.h` |
| 呼叫網路 API、連資料庫（包含本機的 MySQL、SQLite） | 不能使用外部服務，程式必須能在斷網環境下完整執行 | 資料存成文字檔，放在 `data/` |
| 產品的編譯設定把 gtest 連進去 | gtest 只能用在測試 | 產品和測試分成兩個編譯目標 |
| 用 Python 產生測試資料、用 shell script 跑流程 | 只能用 C++ | 改用 C++ 寫，有疑慮先問助教 |

其他要注意的：

* **編譯參數**：用 `-std=c++23 -Wall -Wextra -pedantic-errors` 編譯。g++ 預設是 GNU 方言，會默默接受擴充語法，加上 `-pedantic-errors` 才會把 VLA 這類擴充當成錯誤擋下來
* **太新的 C++23 功能**：要看編譯器版本有沒有支援，例如 `std::print` 在 g++ 13 還不能用。助教公告編譯器版本之前，以 g++ 13 能編譯為準
* **`#pragma once`** 不是標準語法，雖然幾乎所有編譯器都支援，但可能被認定為編譯器擴充，所以 AGENTS.md 規定一律用 include guard
* **輸入防呆**：用 `std::cin >> number` 讀數字時，使用者輸入字母會讓程式進入無限迴圈。AI 很常寫出這種 bug，統一用 `src/common/input.h` 的 `common::readInt`，它會用 `std::getline` 讀整行再轉換
* **中文顯示**：ANSI 顏色在 Windows 舊版主控台可能變成亂碼，Demo 用 Windows Terminal 或 WSL。中文變亂碼是終端機編碼問題，執行程式前自己在終端機輸入 `chcp 65001`，不要寫進程式裡（那就變成執行外部程式了）
* **中文對齊**：中文字在終端機佔兩格寬，用中文畫表格時邊框會歪，要請 AI 處理顯示寬度
* **資料檔路徑**：資料檔放在 `data/`，用相對路徑存取。助教可能在不同資料夾執行程式，檔案不存在時要能自動建立預設資料，不能直接當掉

## 合規自我檢查

每次合併到 main 之前，請 AI 跑一次這個檢查：

```text
請依照 `期末專題評分規則：產品募資市場.md` 第八章和 AGENTS.md，檢查整個專案有沒有違規：
1. 列出所有 #include，標出不屬於 C++ 標準函式庫的標頭
2. 搜尋 system(、popen、asm、__attribute__、__builtin、bits/stdc++、#pragma once
3. 確認產品執行檔沒有連結 gtest，沒裝 gtest 也能編譯產品
4. 用 AGENTS.md 裡的編譯指令編譯，列出所有 warning 和 error
5. 確認沒有任何網路連線或資料庫功能，斷網也能完整執行
6. 檢查有沒有 C++ 以外的程式碼檔案
只列出問題和所在位置，先不要修改。
```

# 常用 prompt

讀懂一個模組（剛接手別人的程式、或整合前）：

```text
請先讀 AGENTS.md 和 <資料夾>，用條列告訴我這個模組的架構、主要的 class 和資料怎麼流動。先不要改任何檔案。
```

修 bug：

```text
執行 <操作步驟> 時出現 <完整錯誤訊息或錯誤畫面>，預期應該要 <正確行為>。
請先找出根本原因並解釋給我聽，確認後再修。不要只把錯誤藏起來，修完要編譯並跑測試。
```

寫測試：

```text
請用 gtest 幫 <class 或函式> 寫單元測試，涵蓋正常情況、邊界值（空字串、0、負數、超大數量）和錯誤輸入。
測試放在 tests/，產品執行檔不能連結 gtest。寫完實際跑一次，把結果貼給我。
```

寫交接文件：

```text
請幫 <資料夾> 寫 README.md 和 document.md。
README.md：這個模組做什麼、怎麼編譯執行、對外 API（函式簽名、參數、回傳值、使用範例）、依賴哪些模組。
document.md：設計理由、資料結構、資料檔格式、錯誤處理方式、測試涵蓋範圍、已知限制。
```

# 協作開發

你負責的部分完成後，記得請 AI 寫一份 README.md 和一份 document.md 放在資料夾裡。README.md 是快速上手和總覽，主要寫 API，讓其他人知道怎麼用你做的功能；document.md 放深入的規格、架構和維運細節。

release 出來的 zip 裡要包含這兩個檔案，後續負責整合的人和他的 AI 才能很快搞懂你在做什麼。

## 先定介面，再分頭開發

七、八個人各自叫 AI 寫，最常出事的是整合。例如 A 的 AI 用 `int` 存價格，B 的 AI 用 `double`，接起來才發現對不上。開工前先一起把這些定下來：

* 每個模組對外提供哪些 class、function，先寫成 header 檔，不用實作
* 共用的資料結構（訂單、餐點、使用者）只定義一次，放在 `src/common/`
* 資料檔格式（有哪些欄位、用什麼分隔）寫進 document.md

介面定好後各自實作。要改共用的 header 先在群組講。

## 用 Git 管理程式碼

組內的 repo 是 https://github.com/young20010601/FoodPanda ，設成 private。組長會把每個人加進 Collaborators，加入後你的 AI 就能自己 commit、push、開 Pull Request、合併，大家透過這個 repo 同步進度。

第一次設定（每一步都可以直接請 AI 幫你做）：

1. 到 GitHub 通知或 email 接受 Collaborators 邀請，邀請 7 天後會失效，過期要請組長重寄
2. 安裝 git 和 GitHub CLI（`gh`）。WSL：`sudo apt install git gh`；Windows：`winget install --id Git.Git` 和 `winget install --id GitHub.cli`
3. 登入 GitHub：執行 `gh auth login`，選 GitHub.com、HTTPS、用瀏覽器登入，再執行 `gh auth setup-git`，讓 git push 也用這個帳號
4. 設定 commit 署名，用你自己的 GitHub 名稱和 email：`git config --global user.name "你的名稱"`、`git config --global user.email "你的 email"`
5. clone repo：`git clone https://github.com/young20010601/FoodPanda.git`，再用 VS Code 開啟這個資料夾

平常的規則（AGENTS.md 的「Git 與 GitHub」那節有完整流程，AI 會照著做）：

* repo 不能改成 public。規則禁止各組分享程式碼，public repo 等於公開給其他組看
* 每個功能開一個 branch 開發，做完開 Pull Request 合併回 main，不要直接 push 到 main
* 開工前先更新 main，合併前先把最新的 main 合進來、重新編譯和測試，避免把壞掉的程式合進 main
* commit 小而頻繁，訊息格式是「模組: 中文簡述」，例如 `cart: 新增優惠券折抵`
* `.gitignore` 已經設定好，編譯產物（`food_order`、`run_tests`、`.o`、`.exe`）和 `data/` 不會被 commit，不要用 `git add -f` 硬加進去
* 老師和助教投資前會看是不是多人實質合作，commit 紀錄可以當作分工證明，所以每個人都要用自己的帳號 commit
* Pull Request 自己開、自己合併，不用等其他組員 review，大家可以各自找時間寫、各自合併
* 沒有人幫你把關，所以合併前一定要做完 AGENTS.md 列的 9 步檢查：合併最新的 main、編譯零 warning、全部測試通過、實際跑一次程式、合規檢查、確認只改到自己的檔案等等。AI 會把每一步的結果整理給你看，你確認後才合併
* 改到 `src/common/` 或別人的模組時，合併前先在群組通知相關組員（只是通知，不用等對方同意）
* 合併後 main 壞掉，要馬上修或用 `git revert` 撤回，不要放著等別人處理

功能做完後可以直接這樣說：

```text
這個功能做完了。請照 AGENTS.md「Git 與 GitHub」的合併流程逐步檢查、push、開 Pull Request，
把改了什麼和每一步的檢查結果給我看，我確認後再合併。
```

## 測試

老師和助教的技術 DD 會看「是否有設計測試來保證穩定性」，所以測試也算分數的一部分。每個人負責替自己的模組寫 gtest 測試（prompt 見「常用 prompt」），放在 `tests/`。產品本身不能用到 gtest，助教的環境就算沒裝 gtest，產品也要能編譯。

# Demo Day 準備

報告 12 分鐘，加上老師和助教提問 3 分鐘。報告要包含：新增的功能、想解決的問題、主要功能的實際演示、組員分工表。

* **練習被問問題**：每個人都可能被點到，用這個 prompt 練習：

  ```text
  我負責訂餐軟體的 <模組>。請先讀相關程式碼，用白話解釋整體架構和我負責的部分，
  然後扮演老師，一次問我一個問題（包含設計理由、為什麼不用別的做法、怎麼測試、
  跟其他模組怎麼互動），等我回答後告訴我哪裡講錯或講得不清楚。
  ```

* **簡報**：可以用 Anthropic skills 的 pptx 產生，再用 speak-human-tw 修文字
* **版本**：Demo 只能展示 12/23 繳交的版本。繳交時在 git 打 tag（例如 `v1.0-submit`），Demo 前切到那個 tag 重新編譯，避免跑到之後改過的版本。也不能用預錄的畫面代替現場操作
* **乾淨環境測試**：助教會在乾淨的環境編譯，繳交前找另一台電腦或重新 clone 一份，照公告的指令從頭編譯、執行一次

# 注意事項

請 AI 做事時，記得要求它遵守評分規範，不能超出規定。我已經把期末專題評分規則的 PDF 轉成 markdown，檔案是 `期末專題評分規則：產品募資市場.md`，可以直接給 AI 讀。

* 時程：程式碼和報告簡報在 2026/12/23 23:59 前繳交到 NTU Cool（一組交一份），12/24 Demo Day
* 不要分享程式碼給其他組，也不能直接複製網路上或其他組的程式碼；引用網路上的程式碼片段要在註解註明出處
* 不能跟其他組約定互投，組內也不能約定互相分配股權資金，查證屬實整份作業零分，而且不能套用保底
* 規則沒寫清楚的地方（編譯環境、能不能用 CMake 或 Makefile 等）問助教，不要讓 AI 自己猜
