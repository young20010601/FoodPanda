#include "partners/partners.h"

#include <algorithm>

namespace partners {

const std::vector<int>& partnerStoreIds() {
    static const std::vector<int> storeIds = {6, 9, 11};  // 示範名單：三米三、59 麵館、阿孟河粉。
    return storeIds;
}

bool isPartnerStore(int storeId) {
    const std::vector<int>& storeIds = partnerStoreIds();
    return std::find(storeIds.begin(), storeIds.end(), storeId) != storeIds.end();
}

}  // namespace partners
