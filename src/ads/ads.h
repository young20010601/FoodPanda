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
    bool save() const;

    const std::optional<Advertisement>& advertisement() const { return advertisement_; }
    Result publish(int storeId, const std::string& message, const menu::StoreCatalog& catalog);
    Result unpublish(int storeId);

private:
    std::filesystem::path path_;
    std::optional<Advertisement> advertisement_;
};

}  // namespace ads

#endif
