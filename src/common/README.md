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
