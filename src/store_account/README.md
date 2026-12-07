# 店家後台帳號

店家從主畫面選擇「我是店家」後，必須先登入才能進入後台。每個現有店家最多設定一組帳號，登入後只標示該帳號綁定的店家身分。

帳號資料存於 `data/store_accounts.txt`。第一次執行時會自動建立空檔；首次認領尚未設定帳號的店家時，輸入帳號與密碼後會自動登入。輸入 `0` 可取消或返回。離開後台會登出。

## 對外 API

| API | 用途 |
| --- | --- |
| `registerStoreAccountFeature(path = DEFAULT_PATH)` | 註冊後台驗證與登出流程；需在 `menu::registerMenuFeature()` 之後呼叫。 |
| `runStoreAccountScreen(io, store)` | 執行登入／首次認領畫面，成功時建立目前登入店家。 |
| `currentStoreId()`、`currentStore()` | 查詢目前登入店家；未登入時分別回傳空 optional 與 `nullptr`。 |
| `logout()` | 清除目前登入身分。 |
| `StoreAccountStore::load(path, skippedRows, error)`、`save()` | 讀寫本機店家帳號資料。 |
| `StoreAccountStore::createAccount(storeId, username, password)` | 為尚未認領的現有店家建立帳號。 |
| `StoreAccountStore::login(username, password)` | 驗證登入，成功回傳綁定的店家編號。 |

帳號限 1～32 個英數字、底線、連字號或句點，不分大小寫；單獨的 `0` 保留作為取消輸入。密碼沿用 account 模組的 6～32 個可見 ASCII 字元規則。密碼以 salt 和 account 模組現有雜湊函式儲存，不存明碼；該 FNV 雜湊並非密碼學等級的密碼保護。

忘記密碼時，目前沒有自助重設功能；需由管理者在本機移除該店帳號資料列，再重新認領。

依賴：`account/account.h`（密碼格式、salt 與雜湊）、`menu/menu.h`（店家清單）、`ui/app.h`、`ui/features.h`、`ui/widgets.h`、`common/input.h`。
