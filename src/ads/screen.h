#ifndef ADS_SCREEN_H
#define ADS_SCREEN_H

#include <filesystem>
#include <string>

#include "ads/ads.h"
#include "menu/menu.h"
#include "ui/widgets.h"

namespace ads {

void registerAdsFeature(const std::filesystem::path& path = DEFAULT_PATH);
void runAdsScreen(ui::Io& io, AdsStore& store, const menu::StoreCatalog& catalog,
                  const std::string& loadError = "");

}  // namespace ads

#endif
