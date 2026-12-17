#ifndef ROULETTE_ROULETTE_H
#define ROULETTE_ROULETTE_H

#include <string>
#include <vector>

#include "common/store.h"

namespace roulette {

std::vector<const common::Store*> eligibleStores(const std::vector<common::Store>& stores,
                                                 const std::string& category);

}  // namespace roulette

#endif
