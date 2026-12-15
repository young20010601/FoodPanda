#ifndef ADS_ADS_H
#define ADS_ADS_H

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>

#include "menu/menu.h"

namespace ads {

inline const std::filesystem::path DEFAULT_PATH = "data/advertisement.txt";

constexpr std::size_t MAX_MESSAGE_WIDTH = 54;

struct Advertisement {
    int storeId = 0;
    std::string message;
};

enum class Result {
    Ok,
    InvalidStore,
    InvalidMessage,
    NoAdvertisement,
    NotOwner,
    SaveFailed,
};

bool isValidMessage(const std::string& message);

class AdsStore {
public:
    bool load(const std::filesystem::path& path, const menu::StoreCatalog& catalog, std::string& error);
    // 原子寫入（先寫 .tmp 再換掉）
    bool save() const;
    // 在鎖內重新讀檔（另一個後台視窗剛發布或撤下的廣告）；搶不到鎖、讀不到或格式錯誤時沿用手上的資料。
    // 有重新讀回傳 true
    bool refresh();

    const std::optional<Advertisement>& advertisement() const { return advertisement_; }
    // publish、unpublish 都先上鎖、重新讀檔再改；搶不到鎖回傳 SaveFailed，什麼都沒改
    Result publish(int storeId, const std::string& message, const menu::StoreCatalog& catalog);
    Result unpublish(int storeId);

private:
    // 呼叫前要先拿到鎖：檔案內容跟上次讀到／寫出的不一樣才重新讀
    bool reloadLocked();

    std::filesystem::path path_;
    const menu::StoreCatalog* catalog_ = nullptr;  // load 時給的菜單，重新讀檔時用來檢查店家編號
    mutable std::string snapshot_;
    std::optional<Advertisement> advertisement_;
};

}  // namespace ads

#endif
