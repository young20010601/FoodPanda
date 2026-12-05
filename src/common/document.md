# common 設計說明

## 為什麼要統一輸入函式

評分規則禁止呼叫作業系統 API，所以不能做即時按鍵偵測，輸入一律是「打字 + Enter」。
用 `std::cin >> number` 讀數字時，使用者輸入字母會讓 `std::cin` 進入錯誤狀態，程式很容易卡在無限迴圈。
因此統一用 `std::getline` 讀整行，再用 `parseInt` 轉換，格式不對就請使用者重新輸入。

## parseInt 的規則

- 前後的空白、Tab、`\r`（Windows 換行留下的）會忽略
- 用 `std::from_chars` 轉換，整段文字都要是整數才算成功，`12abc`、`1 2` 都算失敗
- 超出 `int` 範圍算失敗

## readLine 的規則

- 從傳入的 `std::istream` 讀，不寫死 `std::cin`，測試時可以傳 `std::istringstream`
- 只去掉結尾的一個 `\r`（Windows 換行留下的），前後空白保留，要不要去掉由呼叫端決定
- 空行回傳空字串；讀不到任何東西（EOF）才回傳 `std::nullopt`，呼叫端應該結束目前畫面
- 不顯示提示文字，提示由呼叫端自己印（例如 `ui::readLine`）

## 測試

`tests/common_test.cpp` 測 `parseInt` 的正常輸入和錯誤輸入，以及 `readLine` 的一般行、空行、`\r\n` 和 EOF。`readInt` 需要模擬鍵盤輸入，目前沒有單元測試，改它的時候要手動用輸入重導向測一次。
