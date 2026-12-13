#include "distance/screen.h"

#include <optional>
#include <string>

#include "account/account.h"
#include "distance/distance.h"
#include "menu/screen.h"
#include "ui/features.h"

namespace distance {

namespace {

std::string originName() {
    if (const common::User* user = account::currentUser()) {
        return loadPreference(PREFERENCE_DEFAULT_PATH, user->studentId);
    }
    return "台大總圖";
}

}  // namespace

void runDistanceScreen(ui::Io& io) {
    DistanceStore store;
    store.load();
    std::string selectedName = originName();
    const Location* origin = store.findLocation(selectedName);
    if (origin == nullptr) {
        selectedName = "台大總圖";
        origin = store.findLocation(selectedName);
    }
    std::string notice;

    ui::runScreen(io, [&store, &origin, &selectedName, &notice](ui::Hotkeys& keys) {
        ui::Block content;
        content.push_back(ui::paint(ui::t("離線估算", "Offline estimate"), ui::color::BOLD));
        content.push_back(ui::t("起點：", "Origin: ") + selectedName);
        content.push_back(ui::paint(ui::t("示範座標，結果不代表即時路況",
                                          "Demo coordinates; no live traffic"), ui::color::GRAY));

        for (const Location& location : store.locations()) {
            const std::string locationName = location.name;
            content.push_back(keys.add([&store, &origin, &selectedName, locationName](ui::Io&) {
                selectedName = locationName;
                origin = store.findLocation(locationName);
                if (const common::User* user = account::currentUser()) {
                    savePreference(PREFERENCE_DEFAULT_PATH, user->studentId, locationName);
                }
            }) + " " + locationName);
        }
        content.push_back(keys.add([&store, &selectedName, &origin, &notice](ui::Io& customIo) {
            const std::optional<std::string> name = ui::readLine(customIo,
                ui::t("輸入已知地點名稱：", "Enter a known location name: "));
            if (!name) {
                return;
            }
            if (const Location* match = store.findLocation(*name)) {
                selectedName = match->name;
                origin = match;
                notice.clear();
                if (const common::User* user = account::currentUser()) {
                    savePreference(PREFERENCE_DEFAULT_PATH, user->studentId, match->name);
                }
            } else {
                notice = ui::t("找不到已知地點，請使用列表中的名稱。",
                               "Unknown location. Use one of the listed names.");
            }
        }) + " " + ui::t("輸入已知地點名稱", "Enter a known location"));

        if (origin != nullptr) {
            content.push_back("");
            const menu::StoreCatalog& catalog = menu::catalog();
            for (const common::Store* storePointer : catalog.storesIn("便當")) {
                if (storePointer == nullptr) {
                    continue;
                }
                const Estimate estimate = store.estimate(*origin, storePointer->area, storePointer->id);
                content.push_back(storePointer->name + "：" + std::to_string(estimate.distanceM) +
                                  " m｜步行 " + std::to_string(estimate.walkMinutes) +
                                  " 分｜自行車 " + std::to_string(estimate.bicycleMinutes) +
                                  " 分｜摩托車 " + std::to_string(estimate.motorcycleMinutes) +
                                  " 分｜運費 " + std::to_string(estimate.deliveryFee) + " 元");
                content.push_back("路線估算：" + selectedName + " → " + storePointer->area +
                                  " → " + storePointer->name);
                break;
            }
        }
        if (!notice.empty()) {
            content.push_back(ui::paint(notice, ui::color::RED));
        }
        return ui::box(content, ui::screenWidth(), ui::color::LINE,
                       ui::t("📍 使用者與餐廳距離", "📍 Distance estimate"));
    });
}

void registerDistanceFeature() {
    ui::registerFeature(ui::Feature::Distance, [](ui::Io& io) {
        runDistanceScreen(io);
    });
    ui::registerFeature(ui::Feature::DeliveryMap, [](ui::Io& io) {
        runDistanceScreen(io);
    });
}

}  // namespace distance
