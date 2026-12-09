#ifndef BLACKLIST_SCREEN_H
#define BLACKLIST_SCREEN_H

#include <string>

#include "ui/widgets.h"

namespace blacklist {

void registerBlacklistFeature();
void runBlacklistScreen(ui::Io& io);
void runCustomerRecordScreen(ui::Io& io, const std::string& studentId,
                             const std::string& nickname, const std::string& orderedAt);

}  // namespace blacklist

#endif
