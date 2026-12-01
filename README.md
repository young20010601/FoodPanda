# 訂餐軟體（期末專題）

終端機文字介面的訂餐軟體，只用 C++23 標準函式庫。

- 開發規則（AI 和人都要遵守）：[AGENTS.md](AGENTS.md)
- AI 工具怎麼用：[agent開發工具.md](agent開發工具.md)
- 評分規則：[期末專題評分規則：產品募資市場.md](期末專題評分規則：產品募資市場.md)

## 資料夾結構

```text
.
├── AGENTS.md            所有 AI agent 必讀的專案規則
├── CLAUDE.md            讓 Claude Code 載入 AGENTS.md
├── README.md            這份說明
├── agent開發工具.md      給組員的 AI 使用說明
├── 期末專題評分規則：產品募資市場.md
├── src/
│   ├── main.cpp         程式進入點，只放 main 和主選單
│   ├── common/          多個模組共用的程式（目前有讀取輸入的 input.h）
│   └── （模組資料夾）    一個模組一個資料夾，例如 cart/、menu/
├── tests/               gtest 測試，一個模組一個檔案，例如 common_test.cpp
└── data/                程式執行時讀寫的資料，不進版控，程式會自動建立
```

## 新增一個模組

以購物車為例：

1. 在 `src/` 底下開 `cart/` 資料夾，模組資料夾裡不要再開子資料夾
2. 程式寫在 `src/cart/cart.h`、`src/cart/cart.cpp` 這類檔案，namespace 用 `cart`
3. 放一份 `README.md`（對外 API）和 `document.md`（設計、資料格式）
4. 測試寫在 `tests/cart_test.cpp`
5. 在 `src/main.cpp` 的主選單接上新功能

寫法可以參考 `src/common/`。

## 編譯、測試、執行

指令寫在 AGENTS.md 的「編譯與測試」那一節，助教公告編譯指令後只會更新那裡。
