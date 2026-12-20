#include "payment/screen.h"

#include <algorithm>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "account/account.h"
#include "common/input.h"
#include "common/safe_file.h"
#include "ui/features.h"

namespace payment {

namespace {

PaymentCardStore& globalCardStore() {
    static PaymentCardStore cards;
    return cards;
}

std::string& loadNotice() {
    static std::string notice;
    return notice;
}

std::string expirationText(const CreditCard& card) {
    std::ostringstream text;
    text << std::setfill('0') << std::setw(2) << card.expiryMonth << '/'
         << std::setw(2) << card.expiryYear % 100;
    return text.str();
}

void addCard(ui::Io& io, PaymentCardStore& cards, const std::string& studentId,
             std::string& notice) {
    io.out << ui::paint(
                  ui::t("注意：這是離線模擬，請勿輸入真實卡號；卡號與 CVV 輸入時會顯示。",
                        "Offline simulation only. Do not enter real card details; number and CVV are visible while typing."),
                  ui::color::YELLOW)
           << '\n';
    const auto cardNumber = ui::readLine(io, ui::t("輸入 16 碼卡號 > ", "Enter the 16-digit card number > "));
    if (!cardNumber) {
        return;
    }
    const auto expiry = ui::readLine(io, ui::t("輸入有效期限 MM/YY > ", "Enter expiry MM/YY > "));
    if (!expiry) {
        return;
    }
    const auto cvv = ui::readLine(io, ui::t("輸入 3 碼 CVV > ", "Enter the 3-digit CVV > "));
    if (!cvv) {
        return;
    }
    const CardOperationResult result = cards.addCard(studentId, *cardNumber, *expiry, *cvv);
    notice = result.error == CardError::None ? ui::t("信用卡已綁定。", "Card added.")
                                             : cardErrorMessage(result.error);
}

void deleteCard(ui::Io& io, PaymentCardStore& cards, int cardId, const std::string& studentId,
                std::string& notice) {
    const auto confirmation = ui::readLine(
        io, ui::t("確定刪除這張卡？（1 確認，0 取消）> ", "Delete this card? (1 yes, 0 no) > "));
    if (!confirmation) {
        return;
    }
    const auto choice = common::parseInt(*confirmation);
    if (!choice || (*choice != 0 && *choice != 1)) {
        notice = ui::t("請輸入 1 確認或 0 取消。", "Enter 1 to confirm or 0 to cancel.");
        return;
    }
    if (*choice == 0) {
        notice = ui::t("已取消刪除。", "Deletion cancelled.");
        return;
    }
    const CardError result = cards.removeCard(studentId, cardId);
    notice = result == CardError::None ? ui::t("信用卡已刪除。", "Card deleted.")
                                       : cardErrorMessage(result);
}

void renderCard(ui::Hotkeys& keys, ui::Block& content, PaymentCardStore& cards,
                const CreditCard& card, const std::string& studentId, std::string& notice) {
    content.push_back(card.maskedNumber() + "  " +
                      ui::t("有效期限 ", "Expires ") + expirationText(card) +
                      (card.isDefault ? ui::paint(ui::t("  預設", "  Default"), ui::color::GREEN) : ""));
    if (!card.isDefault) {
        const int cardId = card.id;
        const std::string customerId = studentId;
        content.push_back(keys.add([&cards, cardId, customerId, &notice](ui::Io&) {
                              const CardError result = cards.setDefault(customerId, cardId);
                              notice = result == CardError::None
                                           ? ui::t("已設為預設信用卡。", "Default card updated.")
                                           : cardErrorMessage(result);
                          }) +
                          " " + ui::t("設為預設", "Set as default"));
    }
    const int cardId = card.id;
    const std::string customerId = studentId;
    content.push_back(keys.add([&cards, cardId, customerId, &notice](ui::Io& actionIo) {
                          deleteCard(actionIo, cards, cardId, customerId, notice);
                      }) +
                      " " + ui::t("刪除", "Delete"));
}

}  // namespace

PaymentCardStore& cardStore() {
    return globalCardStore();
}

std::optional<int> chooseTip(ui::Io& io, int amountDue) {
    if (!totalWithTip(amountDue, 0)) {
        io.out << ui::paint(paymentErrorMessage(PaymentError::InvalidAmount), ui::color::RED) << '\n';
        return std::nullopt;
    }
    const int maximumTip = std::min(MAX_TIP, std::numeric_limits<int>::max() - amountDue);
    while (true) {
        const auto line = ui::readLine(
            io, ui::t("輸入小費整數金額（0 表示不給）> ", "Enter a whole-dollar tip (0 for none) > "));
        if (!line) {
            return std::nullopt;
        }
        const auto tipAmount = common::parseInt(*line);
        if (tipAmount && *tipAmount >= 0 && *tipAmount <= maximumTip) {
            return tipAmount;
        }
        io.out << ui::paint(
                      ui::t("小費請輸入 0 到 ", "Enter a tip from 0 to ") +
                          std::to_string(maximumTip) + ui::t(" 的整數。", " as a whole-dollar amount."),
                      ui::color::RED)
               << '\n';
    }
}

std::string cardErrorMessage(CardError error) {
    switch (error) {
        case CardError::None: return ui::t("完成。", "Done.");
        case CardError::InvalidStudentId: return ui::t("顧客帳號資料無效。", "Invalid customer account.");
        case CardError::InvalidNumber: return ui::t("卡號必須是 16 位數字。", "Card number must contain 16 digits.");
        case CardError::InvalidExpiry: return ui::t("有效期限格式須為 MM/YY，月份須為 01～12。",
                                                    "Expiry must be MM/YY with a month from 01 to 12.");
        case CardError::Expired: return ui::t("信用卡已過期。", "The card has expired.");
        case CardError::InvalidCvv: return ui::t("CVV 必須是 3 位數字。", "CVV must contain 3 digits.");
        case CardError::NotFound: return ui::t("找不到這張信用卡。", "Card not found.");
        case CardError::StorageUnavailable:
            return ui::t("信用卡資料無法讀寫，請檢查資料檔。", "Card storage is unavailable.");
    }
    return ui::t("信用卡操作失敗。", "Card operation failed.");
}

std::string paymentErrorMessage(PaymentError error) {
    switch (error) {
        case PaymentError::None: return ui::t("付款成功（本機模擬）。", "Payment successful (offline simulation).");
        case PaymentError::InvalidAmount: return ui::t("付款金額無效。", "Invalid payment amount.");
        case PaymentError::NoCardSelected: return ui::t("請選擇一張已綁定的信用卡。", "Select a bound card.");
        case PaymentError::CardNotFound: return ui::t("找不到所選信用卡。", "Selected card not found.");
        case PaymentError::CardExpired: return ui::t("所選信用卡已過期。", "Selected card has expired.");
        case PaymentError::StorageUnavailable:
            return ui::t("信用卡資料無法讀取，不能使用信用卡付款。",
                         "Card storage is unavailable; card payment cannot be used.");
    }
    return ui::t("付款失敗。", "Payment failed.");
}

void runPaymentScreen(ui::Io& io, PaymentCardStore& cards) {
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        io.out << ui::paint(ui::t("請先登入顧客帳號。", "Log in to your customer account first."),
                            ui::color::RED)
               << '\n';
        ui::waitEnter(io);
        return;
    }
    std::string notice = loadNotice();
    loadNotice().clear();
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        ui::Block content;
        if (!notice.empty()) {
            content.push_back(ui::paint(notice, ui::color::GRAY));
            content.push_back("");
        }
        content.push_back(ui::t("信用卡資訊只保存遮罩卡號與有效期限；完整卡號及 CVV 不會存檔。",
                                "Only the masked number and expiry are stored; full card number and CVV are not saved."));
        content.push_back(ui::paint(
            ui::t("本功能為離線模擬、不會扣款，請勿輸入真實卡片資料。",
                  "Offline simulation only; no charge is made. Do not enter real card details."),
            ui::color::YELLOW));
        content.push_back("");
        if (!cards.ready()) {
            content.push_back(ui::paint(cardErrorMessage(CardError::StorageUnavailable), ui::color::RED));
        } else {
            const std::vector<CreditCard> customerCards = cards.cardsOf(user->studentId);
            if (customerCards.empty()) {
                content.push_back(ui::t("尚未綁定信用卡。", "No cards are bound."));
            } else {
                for (const CreditCard& card : customerCards) {
                    renderCard(keys, content, cards, card, user->studentId, notice);
                }
            }
            content.push_back("");
            content.push_back(keys.add([&cards, &notice, studentId = user->studentId](ui::Io& actionIo) {
                                  addCard(actionIo, cards, studentId, notice);
                              }) +
                              " " + ui::t("新增信用卡", "Add card"));
        }
        return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("💳 付款方式", "💳 Payment methods"));
    });
}

std::optional<int> chooseCard(ui::Io& io, const std::string& studentId, std::string& notice) {
    PaymentCardStore& cards = cardStore();
    if (!cards.ready()) {
        notice = cardErrorMessage(CardError::StorageUnavailable);
        return std::nullopt;
    }
    cards.refresh();  // 另一個視窗剛綁的卡也選得到
    const std::vector<CreditCard> customerCards = cards.cardsOf(studentId);
    if (customerCards.empty()) {
        notice = ui::t("尚未綁定信用卡，請先到「付款」功能新增。", "No cards are bound. Add one in Payment first.");
        return std::nullopt;
    }

    while (true) {
        io.out << ui::t("選擇付款信用卡：\n", "Choose a payment card:\n");
        for (std::size_t index = 0; index < customerCards.size(); ++index) {
            const CreditCard& card = customerCards[index];
            io.out << index + 1 << ". " << card.maskedNumber();
            if (card.isDefault) {
                io.out << ui::t("（預設）", " (default)");
            }
            io.out << '\n';
        }
        const auto line = ui::readLine(io, ui::t("卡片編號（0 返回）> ", "Card number (0 back) > "));
        if (!line) {
            return std::nullopt;
        }
        const auto choice = common::parseInt(*line);
        if (choice && *choice == 0) {
            return std::nullopt;
        }
        if (choice && *choice > 0 && static_cast<std::size_t>(*choice) <= customerCards.size()) {
            return customerCards[static_cast<std::size_t>(*choice - 1)].id;
        }
        io.out << ui::paint(ui::t("輸入無效，請重新選擇。", "Invalid selection. Try again."),
                            ui::color::RED)
               << '\n';
    }
}

void registerPaymentFeature(const std::filesystem::path& path) {
    std::string error;
    bool loaded = false;
    {
        const auto lock = common::FileLock::acquire(path);  // 另一個視窗正在存檔時，等它存完再讀
        loaded = cardStore().load(path, error);
    }
    if (!loaded) {
        loadNotice() = std::move(error);
    } else {
        loadNotice().clear();
    }
    // 畫首頁前、直接按 Enter 重新整理時重新讀信用卡（畫面每次重畫都複製一份資料）
    ui::addDataRefresher([] { cardStore().refresh(); });
    ui::registerFeature(ui::Feature::Payment, [](ui::Io& io) {
        cardStore().refresh();  // 進入時重新讀檔
        runPaymentScreen(io, cardStore());
    });
}

}  // namespace payment
