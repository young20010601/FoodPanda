#include "payment/payment.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>

#include "account/account.h"
#include "common/safe_file.h"

namespace payment {

namespace {

constexpr char SEPARATOR = '|';
constexpr const char* FILE_HEADER = "PAYMENT_CARDS|1";

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream stream(line);
    while (std::getline(stream, field, SEPARATOR)) {
        fields.push_back(field);
    }
    if (!line.empty() && line.back() == SEPARATOR) {
        fields.emplace_back();
    }
    return fields;
}

bool parsePositiveInt(const std::string& text, int& value) {
    if (text.empty()) {
        return false;
    }
    int parsed = 0;
    for (const char digit : text) {
        if (digit < '0' || digit > '9') {
            return false;
        }
        if (parsed > (std::numeric_limits<int>::max() - (digit - '0')) / 10) {
            return false;
        }
        parsed = parsed * 10 + digit - '0';
    }
    if (parsed <= 0) {
        return false;
    }
    value = parsed;
    return true;
}

bool parseNonNegativeInt(const std::string& text, int& value) {
    if (text.empty()) {
        return false;
    }
    int parsed = 0;
    for (const char digit : text) {
        if (digit < '0' || digit > '9') {
            return false;
        }
        if (parsed > (std::numeric_limits<int>::max() - (digit - '0')) / 10) {
            return false;
        }
        parsed = parsed * 10 + digit - '0';
    }
    value = parsed;
    return true;
}

bool hasExactlyOneDefaultPerCustomer(const std::vector<CreditCard>& cards) {
    std::set<std::string> customers;
    for (const CreditCard& card : cards) {
        customers.insert(card.studentId);
    }
    for (const std::string& studentId : customers) {
        int defaultCount = 0;
        for (const CreditCard& card : cards) {
            if (card.studentId == studentId && card.isDefault) {
                ++defaultCount;
            }
        }
        if (defaultCount != 1) {
            return false;
        }
    }
    return true;
}

std::pair<int, int> currentYearMonth() {
    const std::chrono::year_month_day today{
        std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now())};
    return {static_cast<int>(today.year()), static_cast<unsigned>(today.month())};
}

bool isExpired(const CreditCard& card, int currentYear, int currentMonth) {
    return card.expiryYear < currentYear ||
           (card.expiryYear == currentYear && card.expiryMonth < currentMonth);
}

}  // namespace

std::string CreditCard::maskedNumber() const {
    return "****-****-****-" + lastFour;
}

bool isValidCardNumber(const std::string& cardNumber) {
    if (cardNumber.size() != 16) {
        return false;
    }
    for (const char digit : cardNumber) {
        if (digit < '0' || digit > '9') {
            return false;
        }
    }
    return true;
}

bool isValidCvv(const std::string& cvv) {
    if (cvv.size() != 3) {
        return false;
    }
    for (const char digit : cvv) {
        if (digit < '0' || digit > '9') {
            return false;
        }
    }
    return true;
}

std::optional<std::pair<int, int>> parseExpiryDate(const std::string& expiry) {
    if (expiry.size() != 5 || expiry[2] != '/' || expiry[0] < '0' || expiry[0] > '9' ||
        expiry[1] < '0' || expiry[1] > '9' || expiry[3] < '0' || expiry[3] > '9' ||
        expiry[4] < '0' || expiry[4] > '9') {
        return std::nullopt;
    }
    const int month = (expiry[0] - '0') * 10 + expiry[1] - '0';
    const int year = 2000 + (expiry[3] - '0') * 10 + expiry[4] - '0';
    if (month < 1 || month > 12) {
        return std::nullopt;
    }
    return std::pair<int, int>{month, year};
}

bool isValidExpiryDate(const std::string& expiry, int currentYear, int currentMonth) {
    if (currentMonth < 1 || currentMonth > 12) {
        return false;
    }
    const auto parsed = parseExpiryDate(expiry);
    if (!parsed) {
        return false;
    }
    const auto [month, year] = *parsed;
    return year > currentYear || (year == currentYear && month >= currentMonth);
}

std::optional<int> totalWithTip(int amountDue, int tipAmount) {
    if (amountDue < 0 || tipAmount < 0 || tipAmount > MAX_TIP ||
        tipAmount > std::numeric_limits<int>::max() - amountDue) {
        return std::nullopt;
    }
    return amountDue + tipAmount;
}

bool PaymentCardStore::load(const std::filesystem::path& path, std::string& error) {
    path_ = path;
    cards_.clear();
    nextCardId_ = 1;
    storageReady_ = false;

    std::error_code filesystemError;
    if (!std::filesystem::exists(path_, filesystemError)) {
        if (filesystemError) {
            error = "無法檢查信用卡資料檔：" + filesystemError.message();
            return false;
        }
        if (path_.has_parent_path()) {
            std::filesystem::create_directories(path_.parent_path(), filesystemError);
            if (filesystemError) {
                error = "無法建立信用卡資料資料夾：" + filesystemError.message();
                return false;
            }
        }
        const std::string initial = std::string(FILE_HEADER) + "|1\n";
        if (!common::writeFileAtomically(path_, initial)) {
            error = "無法建立信用卡資料檔。";
            return false;
        }
        snapshot_ = initial;
        storageReady_ = true;
        error.clear();
        return true;
    }
    if (filesystemError) {
        error = "無法檢查信用卡資料檔：" + filesystemError.message();
        return false;
    }

    // 快照要在解析之前讀：檔案剛好被另一個視窗換掉時，快照只會比解析的資料舊，不會比較新而漏讀
    const std::string snapshot = common::readFile(path_).value_or("");
    std::ifstream file(path_);
    if (!file) {
        error = "無法讀取信用卡資料檔。";
        return false;
    }
    std::string line;
    if (!std::getline(file, line)) {
        error = "信用卡資料檔缺少版本標記。";
        return false;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    const std::vector<std::string> header = split(line);
    int nextCardId = 0;
    if (header.size() != 3 || header[0] != "PAYMENT_CARDS" || header[1] != "1" ||
        !parsePositiveInt(header[2], nextCardId)) {
        error = "信用卡資料檔版本或標頭格式錯誤。";
        return false;
    }

    std::vector<CreditCard> loadedCards;
    std::set<int> ids;
    int largestId = 0;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const std::vector<std::string> fields = split(line);
        int id = 0;
        int month = 0;
        int year = 0;
        int isDefaultValue = 0;
        if (fields.size() != 7 || fields[0] != "CARD" || !parsePositiveInt(fields[1], id) ||
            !account::isValidStudentId(fields[2]) || fields[3].size() != 19 ||
            fields[3].substr(0, 15) != "****-****-****-" ||
            !parsePositiveInt(fields[4], month) || !parsePositiveInt(fields[5], year) ||
            !parseNonNegativeInt(fields[6], isDefaultValue) || isDefaultValue > 1 || month > 12 ||
            year < 2000 || year > 2099 ||
            !isValidCardNumber("000000000000" + fields[3].substr(15)) ||
            !ids.insert(id).second) {
            error = "信用卡資料檔含有格式錯誤的資料列。";
            return false;
        }
        loadedCards.push_back(
            {id, fields[2], fields[3].substr(15), month, year, isDefaultValue == 1});
        largestId = std::max(largestId, id);
    }
    if (!file.eof() || nextCardId <= largestId || !hasExactlyOneDefaultPerCustomer(loadedCards)) {
        error = "信用卡資料檔內容不完整或預設卡片資料錯誤。";
        return false;
    }

    cards_ = std::move(loadedCards);
    nextCardId_ = nextCardId;
    storageReady_ = true;
    snapshot_ = snapshot;
    error.clear();
    return true;
}

void PaymentCardStore::reloadLocked() {
    const std::optional<std::string> current = common::readFile(path_);
    if (!storageReady_ || !current || *current == snapshot_) {
        return;
    }
    PaymentCardStore fresh;
    std::string error;
    if (fresh.load(path_, error)) {
        *this = std::move(fresh);
    }
}

void PaymentCardStore::refresh() {
    if (!storageReady_) {
        return;
    }
    if (const auto lock = common::FileLock::acquire(path_)) {
        reloadLocked();
    }
}

bool PaymentCardStore::save() const {
    if (!storageReady_ || nextCardId_ <= 0 || !hasExactlyOneDefaultPerCustomer(cards_)) {
        return false;
    }

    std::error_code filesystemError;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), filesystemError);
        if (filesystemError) {
            return false;
        }
    }
    std::ostringstream file;
    file << FILE_HEADER << '|' << nextCardId_ << '\n';
    for (const CreditCard& card : cards_) {
        file << "CARD|" << card.id << '|' << card.studentId << '|' << card.maskedNumber() << '|'
             << card.expiryMonth << '|' << card.expiryYear << '|' << (card.isDefault ? 1 : 0) << '\n';
    }
    if (!common::writeFileAtomically(path_, file.str())) {
        return false;
    }
    snapshot_ = file.str();
    return true;
}

CardOperationResult PaymentCardStore::addCard(const std::string& studentId,
                                              const std::string& cardNumber,
                                              const std::string& expiry,
                                              const std::string& cvv) {
    const auto [year, month] = currentYearMonth();
    return addCard(studentId, cardNumber, expiry, cvv, year, month);
}

CardOperationResult PaymentCardStore::addCard(const std::string& studentId,
                                              const std::string& cardNumber,
                                              const std::string& expiry,
                                              const std::string& cvv,
                                              int currentYear, int currentMonth) {
    if (!storageReady_) {
        return {CardError::StorageUnavailable, std::nullopt};
    }
    if (!account::isValidStudentId(studentId)) {
        return {CardError::InvalidStudentId, std::nullopt};
    }
    if (!isValidCardNumber(cardNumber)) {
        return {CardError::InvalidNumber, std::nullopt};
    }
    const auto parsedExpiry = parseExpiryDate(expiry);
    if (!parsedExpiry) {
        return {CardError::InvalidExpiry, std::nullopt};
    }
    if (!isValidExpiryDate(expiry, currentYear, currentMonth)) {
        return {CardError::Expired, std::nullopt};
    }
    if (!isValidCvv(cvv)) {
        return {CardError::InvalidCvv, std::nullopt};
    }
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) {
        return {CardError::StorageUnavailable, std::nullopt};  // 另一個視窗拿著鎖太久：當成存不進去，什麼都不改
    }
    reloadLocked();

    const int oldNextCardId = nextCardId_;
    const std::vector<CreditCard> oldCards = cards_;
    const auto [month, year] = *parsedExpiry;
    const bool isFirstCard = cardsOf(studentId).empty();
    if (isFirstCard) {
        for (CreditCard& card : cards_) {
            if (card.studentId == studentId) {
                card.isDefault = false;
            }
        }
    }
    const int cardId = nextCardId_++;
    cards_.push_back({cardId, studentId, cardNumber.substr(cardNumber.size() - 4), month, year,
                      isFirstCard});
    if (!save()) {
        cards_ = oldCards;
        nextCardId_ = oldNextCardId;
        return {CardError::StorageUnavailable, std::nullopt};
    }
    return {CardError::None, cardId};
}

CardError PaymentCardStore::removeCard(const std::string& studentId, int cardId) {
    if (!storageReady_) {
        return CardError::StorageUnavailable;
    }
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) {
        return CardError::StorageUnavailable;  // 另一個視窗拿著鎖太久：當成存不進去，什麼都不改
    }
    reloadLocked();
    auto card = std::find_if(cards_.begin(), cards_.end(), [&](const CreditCard& candidate) {
        return candidate.id == cardId && candidate.studentId == studentId;
    });
    if (card == cards_.end()) {
        return CardError::NotFound;
    }
    const std::vector<CreditCard> oldCards = cards_;
    const bool removedDefault = card->isDefault;
    cards_.erase(card);
    if (removedDefault) {
        const auto replacement = std::find_if(cards_.begin(), cards_.end(), [&](const CreditCard& candidate) {
            return candidate.studentId == studentId;
        });
        if (replacement != cards_.end()) {
            replacement->isDefault = true;
        }
    }
    if (!save()) {
        cards_ = oldCards;
        return CardError::StorageUnavailable;
    }
    return CardError::None;
}

CardError PaymentCardStore::setDefault(const std::string& studentId, int cardId) {
    if (!storageReady_) {
        return CardError::StorageUnavailable;
    }
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) {
        return CardError::StorageUnavailable;  // 另一個視窗拿著鎖太久：當成存不進去，什麼都不改
    }
    reloadLocked();
    const auto selected = std::find_if(cards_.begin(), cards_.end(), [&](const CreditCard& candidate) {
        return candidate.id == cardId && candidate.studentId == studentId;
    });
    if (selected == cards_.end()) {
        return CardError::NotFound;
    }
    const std::vector<CreditCard> oldCards = cards_;
    for (CreditCard& card : cards_) {
        if (card.studentId == studentId) {
            card.isDefault = card.id == cardId;
        }
    }
    if (!save()) {
        cards_ = oldCards;
        return CardError::StorageUnavailable;
    }
    return CardError::None;
}

std::vector<CreditCard> PaymentCardStore::cardsOf(const std::string& studentId) const {
    std::vector<CreditCard> result;
    for (const CreditCard& card : cards_) {
        if (card.studentId == studentId) {
            result.push_back(card);
        }
    }
    return result;
}

std::optional<CreditCard> PaymentCardStore::findCard(const std::string& studentId, int cardId) const {
    const auto card = std::find_if(cards_.begin(), cards_.end(), [&](const CreditCard& candidate) {
        return candidate.id == cardId && candidate.studentId == studentId;
    });
    if (card == cards_.end()) {
        return std::nullopt;
    }
    return *card;
}

std::optional<CreditCard> PaymentCardStore::defaultCard(const std::string& studentId) const {
    const auto card = std::find_if(cards_.begin(), cards_.end(), [&](const CreditCard& candidate) {
        return candidate.studentId == studentId && candidate.isDefault;
    });
    if (card == cards_.end()) {
        return std::nullopt;
    }
    return *card;
}

PaymentResult completePayment(const PaymentCardStore& cards, const std::string& studentId,
                              PaymentMethod method, std::optional<int> cardId, int amount) {
    if (amount < 0) {
        return {PaymentError::InvalidAmount};
    }
    if (method == PaymentMethod::Cash) {
        return {};
    }
    if (!cards.ready()) {
        return {PaymentError::StorageUnavailable};
    }
    if (!cardId) {
        return {PaymentError::NoCardSelected};
    }
    const std::optional<CreditCard> card = cards.findCard(studentId, *cardId);
    if (!card) {
        return {PaymentError::CardNotFound};
    }
    const auto [currentYear, currentMonth] = currentYearMonth();
    if (isExpired(*card, currentYear, currentMonth)) {
        return {PaymentError::CardExpired};
    }
    return {};
}

}  // namespace payment
