#include "ads/ads.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>
#include <utility>

#include "common/input.h"
#include "ui/widgets.h"

namespace ads {

namespace {

constexpr char SEPARATOR = '|';

}  // namespace

bool isValidMessage(const std::string& message) {
    if (message.empty() || ui::displayWidth(message) > MAX_MESSAGE_WIDTH ||
        std::all_of(message.begin(), message.end(), [](unsigned char ch) { return std::isspace(ch) != 0; })) {
        return false;
    }
    return std::none_of(message.begin(), message.end(), [](unsigned char ch) {
        return ch == SEPARATOR || ch < 0x20 || ch == 0x7f;
    });
}

bool AdsStore::load(const std::filesystem::path& path, const menu::StoreCatalog& catalog, std::string& error) {
    error.clear();
    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    if (ec) {
        error = "無法檢查廣告資料檔：" + path.string();
        return false;
    }
    if (!exists) {
        if (path.has_parent_path()) {
            std::filesystem::create_directories(path.parent_path(), ec);
            if (ec) {
                error = "無法建立廣告資料目錄：" + path.parent_path().string();
                return false;
            }
        }
        std::ofstream created(path);
        if (!created) {
            error = "無法建立廣告資料檔：" + path.string();
            return false;
        }
        path_ = path;
        advertisement_.reset();
        return true;
    }

    std::ifstream file(path);
    if (!file) {
        error = "無法讀取廣告資料檔：" + path.string();
        return false;
    }

    std::optional<Advertisement> loaded;
    while (const auto line = common::readLine(file)) {
        if (line->empty()) {
            continue;
        }
        const std::size_t separator = line->find(SEPARATOR);
        if (separator == std::string::npos || line->find(SEPARATOR, separator + 1) != std::string::npos) {
            error = "廣告資料格式錯誤：" + path.string();
            return false;
        }
        const auto storeId = common::parseInt(line->substr(0, separator));
        const std::string message = line->substr(separator + 1);
        if (!storeId || *storeId <= 0 || catalog.findStore(*storeId) == nullptr || !isValidMessage(message) ||
            loaded.has_value()) {
            error = "廣告資料格式錯誤：" + path.string();
            return false;
        }
        loaded = Advertisement{*storeId, message};
    }
    if (file.bad()) {
        error = "讀取廣告資料檔時發生錯誤：" + path.string();
        return false;
    }
    path_ = path;
    advertisement_ = std::move(loaded);
    return true;
}

bool AdsStore::save() const {
    if (path_.empty()) {
        return false;
    }
    std::error_code ec;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), ec);
        if (ec) {
            return false;
        }
    }

    std::filesystem::path temporaryPath = path_;
    temporaryPath += ".tmp";
    std::ofstream file(temporaryPath);
    if (!file) {
        return false;
    }
    if (advertisement_) {
        file << advertisement_->storeId << SEPARATOR << advertisement_->message << '\n';
    }
    file.flush();
    if (!file) {
        file.close();
        std::filesystem::remove(temporaryPath, ec);
        return false;
    }
    file.close();
    if (!file) {
        std::filesystem::remove(temporaryPath, ec);
        return false;
    }
    std::filesystem::rename(temporaryPath, path_, ec);
    if (ec) {
        std::filesystem::remove(temporaryPath, ec);
        return false;
    }
    return true;
}

Result AdsStore::publish(int storeId, const std::string& message, const menu::StoreCatalog& catalog) {
    if (storeId <= 0 || catalog.findStore(storeId) == nullptr) {
        return Result::InvalidStore;
    }
    if (!isValidMessage(message)) {
        return Result::InvalidMessage;
    }
    const std::optional<Advertisement> previous = advertisement_;
    advertisement_ = Advertisement{storeId, message};
    if (!save()) {
        advertisement_ = previous;
        return Result::SaveFailed;
    }
    return Result::Ok;
}

Result AdsStore::unpublish(int storeId) {
    if (!advertisement_) {
        return Result::NoAdvertisement;
    }
    if (advertisement_->storeId != storeId) {
        return Result::NotOwner;
    }
    const Advertisement previous = *advertisement_;
    advertisement_.reset();
    if (!save()) {
        advertisement_ = previous;
        return Result::SaveFailed;
    }
    return Result::Ok;
}

}  // namespace ads
