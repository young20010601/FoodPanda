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
constexpr int MAX_TIP = 1000;  // 小費上限（新台幣元），避免輸入極大金額讓記帳統計溢位
std::optional<int> totalWithTip(int amountDue, int tipAmount);

class PaymentCardStore {
public:
    bool load(const std::filesystem::path& path, std::string& error);
    // 原子寫入（先寫 .tmp 再換掉），另一個視窗不會讀到寫一半的檔
    bool save() const;
    // 在鎖內重新讀檔（另一個視窗剛綁的卡）；搶不到鎖、讀不到或格式錯誤時沿用手上的資料。顯示前呼叫
    void refresh();
    // 新增、刪除、設定預設卡都先上鎖、重新讀檔再改；搶不到鎖回傳 StorageUnavailable，什麼都沒改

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
    mutable std::string snapshot_;

    // 呼叫前要先拿到鎖：檔案內容跟上次讀到／寫出的不一樣才重新讀；讀進另一份，成功才換掉
    void reloadLocked();
};

PaymentResult completePayment(const PaymentCardStore& cards, const std::string& studentId,
                              PaymentMethod method, std::optional<int> cardId, int amount);

}  // namespace payment

#endif
