#ifndef PAYMENT_PAYMENT_H
#define PAYMENT_PAYMENT_H

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace payment {

inline const std::filesystem::path DEFAULT_PATH{"data/payment_cards.txt"};

struct CreditCard {
    int id = 0;
    std::string studentId;
    std::string lastFour;
    int expiryMonth = 0;
    int expiryYear = 0;
    bool isDefault = false;

    std::string maskedNumber() const;
};

enum class CardError {
    None,
    InvalidStudentId,
    InvalidNumber,
    InvalidExpiry,
    Expired,
    InvalidCvv,
    NotFound,
    StorageUnavailable,
};

struct CardOperationResult {
    CardError error = CardError::None;
    std::optional<int> cardId;
};

enum class PaymentMethod {
    Cash,
    CreditCard,
};

enum class PaymentError {
    None,
    InvalidAmount,
    NoCardSelected,
    CardNotFound,
    CardExpired,
    StorageUnavailable,
};

struct PaymentResult {
    PaymentError error = PaymentError::None;

    bool succeeded() const { return error == PaymentError::None; }
};

bool isValidCardNumber(const std::string& cardNumber);
bool isValidCvv(const std::string& cvv);
std::optional<std::pair<int, int>> parseExpiryDate(const std::string& expiry);
bool isValidExpiryDate(const std::string& expiry, int currentYear, int currentMonth);
std::optional<int> totalWithTip(int amountDue, int tipAmount);

class PaymentCardStore {
public:
    bool load(const std::filesystem::path& path, std::string& error);
    bool save() const;

    CardOperationResult addCard(const std::string& studentId, const std::string& cardNumber,
                                const std::string& expiry, const std::string& cvv);
    CardOperationResult addCard(const std::string& studentId, const std::string& cardNumber,
                                const std::string& expiry, const std::string& cvv,
                                int currentYear, int currentMonth);
    CardError removeCard(const std::string& studentId, int cardId);
    CardError setDefault(const std::string& studentId, int cardId);

    std::vector<CreditCard> cardsOf(const std::string& studentId) const;
    std::optional<CreditCard> findCard(const std::string& studentId, int cardId) const;
    std::optional<CreditCard> defaultCard(const std::string& studentId) const;
    bool ready() const { return storageReady_; }

private:
    std::filesystem::path path_;
    int nextCardId_ = 1;
    std::vector<CreditCard> cards_;
    bool storageReady_ = false;
};

PaymentResult completePayment(const PaymentCardStore& cards, const std::string& studentId,
                              PaymentMethod method, std::optional<int> cardId, int amount);

}  // namespace payment

#endif
