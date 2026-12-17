#include "roulette/roulette.h"

#include <algorithm>

namespace roulette {

std::vector<const common::Store*> eligibleStores(const std::vector<common::Store>& stores,
                                                 const std::string& category) {
    std::vector<const common::Store*> eligible;
    for (const common::Store& store : stores) {
        if (store.category != category) {
            continue;
        }
        const bool hasAvailableItem =
            std::any_of(store.items.begin(), store.items.end(), [](const common::MenuItem& item) {
                return item.stock != 0;
            });
        if (hasAvailableItem) {
            eligible.push_back(&store);
        }
    }
    return eligible;
}

}  // namespace roulette
