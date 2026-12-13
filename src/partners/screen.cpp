#include "partners/screen.h"

#include <string>

#include "menu/screen.h"
#include "partners/partners.h"
#include "ui/features.h"

namespace partners {

void runPartnersScreen(ui::Io& io) {
    ui::runScreen(
        io,
        [](ui::Hotkeys& keys) {
            ui::Block content = {
                ui::paint(ui::t("以下為示範名單，並非真實簽約店家。",
                                "Demo list only; these stores are not actual partners."),
                          ui::color::YELLOW),
                ui::t("登入帳號符合系統資格時，個人結帳餐點可享 9 折；運費不折。",
                      "Eligible logged-in accounts get 10% off items at checkout; delivery is excluded."),
                "",
            };
            bool foundStore = false;
            for (int storeId : partnerStoreIds()) {
                const common::Store* store = menu::catalog().findStore(storeId);
                if (store == nullptr) {
                    content.push_back(ui::paint(
                        ui::t("合作名單中的店家編號不存在：", "Unknown partner store ID: ") +
                            std::to_string(storeId),
                        ui::color::RED));
                    continue;
                }

                foundStore = true;
                const std::string storeName = store->name;
                content.push_back(
                    keys.add([storeName](ui::Io& actionIo) {
                        ui::openFeature(actionIo, ui::Feature::Menu, storeName);
                    }) +
                    " " + storeName + "  " +
                    ui::paint(ui::t("9 折（示範）", "10% off (demo)"), ui::color::GREEN));
            }
            if (!foundStore) {
                content.push_back(ui::t("目前沒有可顯示的合作店家。",
                                        "No partner stores are available."));
            }
            content.push_back("");
            content.push_back(ui::paint(
                ui::t("學生折扣不與其他優惠疊加；以結帳時實際採用的優惠為準。",
                      "Student discount does not stack; checkout applies the best available offer."),
                ui::color::GRAY));
            return ui::box(content, ui::screenWidth(), ui::color::MAGENTA,
                           ui::t("🤝 合作店家", "🤝 Partner stores"));
        },
        {"合作店家", "Partner stores"});
}

void registerPartnersFeature() {
    ui::registerFeature(ui::Feature::Partners, runPartnersScreen);
}

}  // namespace partners
