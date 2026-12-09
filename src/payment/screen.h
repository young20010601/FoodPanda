#ifndef PAYMENT_SCREEN_H
#define PAYMENT_SCREEN_H

#include <filesystem>
#include <optional>
#include <string>

#include "payment/payment.h"
#include "ui/widgets.h"

namespace payment {

void registerPaymentFeature(const std::filesystem::path& path = DEFAULT_PATH);
PaymentCardStore& cardStore();
void runPaymentScreen(ui::Io& io, PaymentCardStore& cards);
std::optional<int> chooseTip(ui::Io& io, int amountDue);
std::optional<int> chooseCard(ui::Io& io, const std::string& studentId, std::string& notice);
std::string cardErrorMessage(CardError error);
std::string paymentErrorMessage(PaymentError error);

}  // namespace payment

#endif
