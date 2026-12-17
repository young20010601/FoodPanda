#ifndef ROULETTE_SCREEN_H
#define ROULETTE_SCREEN_H

#include <functional>
#include <string>
#include <vector>

#include "common/store.h"
#include "ui/widgets.h"

namespace roulette {

using StoreOpener = std::function<void(ui::Io&, const std::string&)>;

void runRoulette(ui::Io& io, const std::vector<common::Store>& stores, const StoreOpener& openStore);
void registerRouletteFeature();

}  // namespace roulette

#endif
