#include "ads/screen.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "common/input.h"
#include "common/safe_file.h"
#include "menu/screen.h"
#include "store_account/screen.h"
#include "ui/app.h"
#include "ui/features.h"

namespace ads {

namespace {

// 框跟畫面一樣寬（全螢幕時跟著視窗寬度）
std::size_t boxWidth() { return ui::screenWidth(); }

struct Runtime {
    AdsStore store;
    std::string loadError;
};

std::optional<int> readChoice(ui::Io& io, const std::string& prompt, int min, int max) {
    while (true) {
        const auto line = ui::readLine(io, prompt);
        if (!line) {
            return std::nullopt;
        }
        const auto choice = common::parseInt(*line);
        if (choice && *choice >= min && *choice <= max) {
            return choice;
        }
        io.out << ui::paint(ui::t("請輸入有效的數字。", "Enter a valid number."), ui::color::RED) << '\n';
    }
}

std::optional<std::string> readMessage(ui::Io& io) {
    while (true) {
        const auto message = ui::readLine(io, ui::t("廣告文案（輸入 0 取消）：", "Ad copy (0 to cancel): "));
        if (!message || *message == "0") {
            return std::nullopt;
        }
        if (isValidMessage(*message)) {
            return message;
        }
        // 訊息要短：輸入重導向時（沒有回顯）會接在提示後面，100 欄也要放得下
        io.out << ui::paint(ui::t("文案要 1～54 格，不可含控制字元。",
                                  "Copy: 1-54 columns, no control characters."),
                            ui::color::RED)
               << '\n';
    }
}

std::string resultMessage(Result result) {
    switch (result) {
        case Result::Ok: return ui::t("廣告已更新。", "Advertisement published.");
        case Result::InvalidStore: return ui::t("店家資料無效。", "Invalid store.");
        case Result::InvalidMessage: return ui::t("廣告文案格式錯誤。", "Invalid ad copy.");
        case Result::NoAdvertisement: return ui::t("目前沒有可撤下的廣告。", "There is no ad to unpublish.");
        case Result::NotOwner: return ui::t("只有廣告所屬店家可以撤下。", "Only the ad owner can unpublish it.");
        case Result::SaveFailed: return ui::t("廣告儲存失敗，原資料未變更。", "Could not save; the existing ad is unchanged.");
    }
    return ui::t("未知錯誤。", "Unknown error.");
}

void updateHomeAdvertisement(const AdsStore& store, const menu::StoreCatalog& catalog) {
    if (!store.advertisement()) {
        ui::setHomeAdvertisement("", "");
        return;
    }
    const common::Store* owner = catalog.findStore(store.advertisement()->storeId);
    if (owner == nullptr) {
        ui::setHomeAdvertisement("", "");
        return;
    }
    ui::setHomeAdvertisement(owner->name, store.advertisement()->message);
}

ui::Block renderAds(ui::Hotkeys& keys, AdsStore& store, const menu::StoreCatalog& catalog, std::string& notice) {
    ui::Block content;
    const common::Store* current = store_account::currentStore();
    if (current == nullptr) {
        content.push_back(ui::paint(ui::t("請先登入店家帳號。", "Log in to a store account first."),
                                    ui::color::RED));
        return ui::box(content, boxWidth(), ui::color::LINE, ui::t("廣告投放", "Advertising"));
    }

    if (store.advertisement()) {
        const common::Store* owner = catalog.findStore(store.advertisement()->storeId);
        content.push_back(ui::paint(ui::t("目前版位：", "Current ad: ") +
                                        (owner == nullptr ? ui::t("未知店家", "Unknown store") : owner->name),
                                    ui::color::BOLD));
        content.push_back(store.advertisement()->message);
        if (store.advertisement()->storeId != current->id) {
            content.push_back(ui::paint(ui::t("發布後會取代目前店家的廣告。",
                                              "Publishing will replace this store's ad."),
                                        ui::color::YELLOW));
        }
    } else {
        content.push_back(ui::paint(ui::t("目前沒有投放中的廣告。", "No advertisement is currently active."),
                                    ui::color::GRAY));
    }
    content.push_back("");
    if (!notice.empty()) {
        content.push_back(ui::paint(notice, ui::color::GREEN));
        content.push_back("");
    }

    std::string publishLabel = store.advertisement() && store.advertisement()->storeId == current->id
                                   ? ui::t("更新我的廣告", "Update my ad")
                                   : ui::t("發布我的廣告", "Publish my ad");
    content.push_back(ui::t("店家：", "Store: ") + current->name);
    content.push_back(ui::t("文案上限 54 格；單一版位由最新發布者使用。",
                            "Copy limit: 54 columns; the slot goes to the latest publisher."));
    content.push_back(keys.add([&store, &catalog, &notice, storeId = current->id](ui::Io& io) {
        if (store.advertisement() && store.advertisement()->storeId != storeId) {
            const common::Store* previousOwner = catalog.findStore(store.advertisement()->storeId);
            const std::string ownerName =
                previousOwner == nullptr ? ui::t("未知店家", "Unknown store") : previousOwner->name;
            const auto confirm = readChoice(
                io, ui::t("將取代「", "Replace ") + ownerName + ui::t("」的廣告？1 確認、0 取消：",
                                                                     "'s ad? 1 confirm, 0 cancel: "),
                0, 1);
            if (!confirm || *confirm == 0) {
                notice = ui::t("已取消，原廣告保留。", "Cancelled; the current ad remains.");
                return;
            }
        }
        const auto message = readMessage(io);
        if (!message) {
            notice = ui::t("已取消，廣告未變更。", "Cancelled; the ad was not changed.");
            return;
        }
        const Result result = store.publish(storeId, *message, catalog);
        notice = resultMessage(result);
        if (result == Result::Ok) {
            updateHomeAdvertisement(store, catalog);
        }
    }) + " " + publishLabel);

    if (store.advertisement() && store.advertisement()->storeId == current->id) {
        content.push_back(keys.add([&store, &catalog, &notice, storeId = current->id](ui::Io&) {
            const Result result = store.unpublish(storeId);
            notice = result == Result::Ok ? ui::t("廣告已撤下。", "Advertisement unpublished.")
                                          : resultMessage(result);
            if (result == Result::Ok) {
                updateHomeAdvertisement(store, catalog);
            }
        }) + " " + ui::t("撤下我的廣告", "Unpublish my ad"));
    }
    return ui::box(content, boxWidth(), ui::color::LINE, ui::t("廣告投放", "Advertising"));
}

void showLoadFailure(ui::Io& io, const std::string& error) {
    ui::clearScreen(io.out);
    for (const auto& line : ui::box({ui::paint(error, ui::color::RED)}, boxWidth(), ui::color::LINE,
                                    ui::t("廣告資料錯誤", "Advertisement data error"))) {
        io.out << line << '\n';
    }
    ui::readLine(io, ui::t("按 Enter 返回 > ", "Press Enter to go back > "));
}

}  // namespace

void runAdsScreen(ui::Io& io, AdsStore& store, const menu::StoreCatalog& catalog, const std::string& loadError) {
    if (!loadError.empty()) {
        showLoadFailure(io, loadError);
        return;
    }
    std::string notice;
    ui::runScreen(io, [&](ui::Hotkeys& keys) { return renderAds(keys, store, catalog, notice); });
}

void registerAdsFeature(const std::filesystem::path& path) {
    const auto runtime = std::make_shared<Runtime>();
    bool loaded = false;
    {
        const auto lock = common::FileLock::acquire(path);  // 另一個視窗正在存檔時，等它存完再讀
        loaded = runtime->store.load(path, menu::catalog(), runtime->loadError);
    }
    if (!loaded) {
        ui::setHomeAdvertisement("", "");
    } else {
        updateHomeAdvertisement(runtime->store, menu::catalog());
        // 畫首頁前、直接按 Enter 重新整理時重新讀廣告：後台視窗剛發布的廣告，前台按 Enter 就出現
        ui::addDataRefresher([runtime] {
            if (runtime->store.refresh()) {
                updateHomeAdvertisement(runtime->store, menu::catalog());
            }
        });
    }
    ui::registerFeature(ui::Feature::Ads, [runtime](ui::Io& io) {
        // 進入時重新讀檔：看得到別家店剛發布的廣告；首頁的廣告也跟著換
        if (runtime->loadError.empty() && runtime->store.refresh()) {
            updateHomeAdvertisement(runtime->store, menu::catalog());
        }
        runAdsScreen(io, runtime->store, menu::catalog(), runtime->loadError);
    });
}

}  // namespace ads
