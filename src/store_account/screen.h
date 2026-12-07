#ifndef STORE_ACCOUNT_SCREEN_H
#define STORE_ACCOUNT_SCREEN_H

#include <filesystem>
#include <optional>
#include <string>

#include "common/store.h"
#include "store_account/store_account.h"
#include "ui/widgets.h"

namespace store_account {

void registerStoreAccountFeature(const std::filesystem::path& path = DEFAULT_PATH);
bool runStoreAccountScreen(ui::Io& io, StoreAccountStore& store, const std::string& initialNotice = "");
std::optional<int> currentStoreId();
const common::Store* currentStore();
void logout();

}  // namespace store_account

#endif
