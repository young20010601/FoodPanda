#ifndef MENU_MENU_H
#define MENU_MENU_H

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "common/store.h"

namespace menu {

// 店家與菜單資料檔的預設位置（相對於執行程式時所在的資料夾）
inline const std::filesystem::path DEFAULT_PATH = "data/stores.txt";

constexpr std::size_t MAX_NAME_WIDTH = 20;  // 店名、餐點名稱的顯示寬度上限（中文一個字算 2）
constexpr int MAX_PRICE = 100000;

// 店家種類，順序跟首頁的分類圖示一樣
const std::vector<std::string>& categories();
bool isValidCategory(const std::string& category);
// 店名、餐點名稱、商圈：不可空白、不可含 '|'（資料檔分隔符號）或控制字元、顯示寬度不超過 MAX_NAME_WIDTH
bool isValidName(const std::string& name);

// 程式內建的預設店家（台大周邊 50 家餐廳，價格為示範用）
const std::vector<common::Store>& defaultStores();
// 預設店家表的指紋（16 位十六進位）。表裡任何店名、餐點、價格改了，指紋就會變；
// 資料檔第一行會記下建立或同步時的指紋，讀檔時發現不一樣就自動同步預設店家
std::string defaultsFingerprint();

class StoreCatalog {
public:
    // 從檔案讀入所有店家和餐點。檔案不存在時用 defaultStores() 建立預設檔案。
    // defaultStores() 之後新增的店家（排在表的後面）會自動補進檔案。
    // 檔案記錄的指紋跟 defaultsFingerprint() 不同時（有人改了預設店家），已匯入的預設店家會更新成最新的預設資料；
    // 被刪掉的店不會補回來，不是預設的店（例如後台新增的）不會動。
    // 格式錯誤的行會略過；回傳略過的行數。
    int load(const std::filesystem::path& path);
    // 寫回 load 時的檔案；寫不進去回傳 false
    bool save() const;

    const std::vector<common::Store>& stores() const { return stores_; }
    // 找不到回傳 nullptr
    const common::Store* findStore(const std::string& name) const;
    const common::Store* findStore(int id) const;
    // 某個種類的店家，依編號順序
    std::vector<const common::Store*> storesIn(const std::string& category) const;

private:
    // 把 defaultStores() 裡第 importedDefaults_ 家以後的店家補進來；回傳補了幾家
    int addNewDefaults();
    // 把檔案裡已匯入的預設店家（前 importedDefaults_ 家）換成最新的預設資料；回傳換了幾家
    int syncDefaults();

    std::filesystem::path path_;
    std::vector<common::Store> stores_;
    std::size_t importedDefaults_ = 0;  // 已經匯入過 defaultStores() 的前幾家，存在資料檔第一行
};

}  // namespace menu

#endif
