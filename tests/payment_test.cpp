#include "payment/payment.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <string>

#include <gtest/gtest.h>

#include "account/account.h"
#include "payment/screen.h"
#include "ui/features.h"
#include "ui/widgets.h"

namespace {

const std::string CARD_NUMBER = "4111111111111234";
const std::string CVV = "987";

TEST(PaymentCardValidationTest, ValidatesNumberCvvAndExpiryFormats) {
    EXPECT_TRUE(payment::isValidCardNumber(CARD_NUMBER));
    EXPECT_FALSE(payment::isValidCardNumber("411111111111123"));
    EXPECT_FALSE(payment::isValidCardNumber("411111111111123x"));
    EXPECT_TRUE(payment::isValidCvv(CVV));
    EXPECT_FALSE(payment::isValidCvv("98"));
    EXPECT_FALSE(payment::isValidCvv("9x7"));
    EXPECT_EQ(payment::parseExpiryDate("12/99"), std::make_pair(12, 2099));
    EXPECT_FALSE(payment::parseExpiryDate("13/99").has_value());
    EXPECT_FALSE(payment::parseExpiryDate("1/99").has_value());
    EXPECT_TRUE(payment::isValidExpiryDate("02/26", 2026, 2));
    EXPECT_FALSE(payment::isValidExpiryDate("01/26", 2026, 2));
    EXPECT_FALSE(payment::isValidExpiryDate("12/25", 2026, 1));
}

TEST(PaymentCardStoreTest, PersistsMaskedNumberWithoutFullNumberOrCvv) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_payment_mask_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};

    payment::PaymentCardStore cards;
    std::string error;
    ASSERT_TRUE(cards.load(dir / "payment_cards.txt", error)) << error;
    const payment::CardOperationResult added =
        cards.addCard("B12902001", CARD_NUMBER, "12/99", CVV, 2026, 12);
    ASSERT_EQ(added.error, payment::CardError::None);
    ASSERT_TRUE(added.cardId.has_value());

    std::ifstream file(dir / "payment_cards.txt");
    ASSERT_TRUE(file);
    const std::string contents((std::istreambuf_iterator<char>(file)),
                               std::istreambuf_iterator<char>());
    EXPECT_NE(contents.find("****-****-****-1234"), std::string::npos);
    EXPECT_EQ(contents.find(CARD_NUMBER), std::string::npos);
    EXPECT_EQ(contents.find(CVV), std::string::npos);

    payment::PaymentCardStore reloaded;
    ASSERT_TRUE(reloaded.load(dir / "payment_cards.txt", error)) << error;
    const auto card = reloaded.defaultCard("B12902001");
    ASSERT_TRUE(card.has_value());
    EXPECT_EQ(card->maskedNumber(), "****-****-****-1234");
    EXPECT_TRUE(card->isDefault);
}

TEST(PaymentCardStoreTest, RejectsInvalidOrExpiredCardDetails) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_payment_validation_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};

    payment::PaymentCardStore cards;
    std::string error;
    ASSERT_TRUE(cards.load(dir / "payment_cards.txt", error)) << error;
    EXPECT_EQ(cards.addCard("B12902001", "411111111111123", "12/99", CVV, 2026, 12).error,
              payment::CardError::InvalidNumber);
    EXPECT_EQ(cards.addCard("B12902001", CARD_NUMBER, "13/99", CVV, 2026, 12).error,
              payment::CardError::InvalidExpiry);
    EXPECT_EQ(cards.addCard("B12902001", CARD_NUMBER, "11/26", CVV, 2026, 12).error,
              payment::CardError::Expired);
    EXPECT_EQ(cards.addCard("B12902001", CARD_NUMBER, "12/99", "98x", 2026, 12).error,
              payment::CardError::InvalidCvv);
    EXPECT_TRUE(cards.cardsOf("B12902001").empty());
}

TEST(PaymentCardStoreTest, SupportsCustomerScopedDefaultsAndDeletion) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_payment_crud_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};

    payment::PaymentCardStore cards;
    std::string error;
    ASSERT_TRUE(cards.load(dir / "payment_cards.txt", error)) << error;
    const auto first = cards.addCard("B12902001", CARD_NUMBER, "12/99", CVV, 2026, 12);
    const auto second = cards.addCard("B12902001", "5555444433332222", "11/99", "123", 2026, 12);
    const auto otherCustomer = cards.addCard("B12902002", "5555444433332222", "10/99", "456", 2026, 12);
    ASSERT_TRUE(first.cardId.has_value());
    ASSERT_TRUE(second.cardId.has_value());
    ASSERT_TRUE(otherCustomer.cardId.has_value());
    EXPECT_TRUE(cards.defaultCard("B12902001")->isDefault);

    EXPECT_EQ(cards.setDefault("B12902001", *second.cardId), payment::CardError::None);
    EXPECT_FALSE(cards.findCard("B12902001", *first.cardId)->isDefault);
    EXPECT_TRUE(cards.findCard("B12902001", *second.cardId)->isDefault);
    EXPECT_FALSE(cards.findCard("B12902002", *first.cardId).has_value());
    EXPECT_EQ(cards.removeCard("B12902001", *second.cardId), payment::CardError::None);
    EXPECT_TRUE(cards.defaultCard("B12902001")->isDefault);
    EXPECT_EQ(cards.defaultCard("B12902001")->id, *first.cardId);
    EXPECT_EQ(cards.removeCard("B12902001", *otherCustomer.cardId), payment::CardError::NotFound);
    EXPECT_EQ(cards.cardsOf("B12902002").size(), 1u);
}

// 甲、乙兩個前台視窗各自讀進卡片後各綁一張：兩張都在、編號不重複；甲 refresh() 後看得到檔案裡的最新資料
TEST(PaymentCardStoreTest, TwoWindowsAddingCardsKeepBothWithDistinctIds) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_payment_two_windows_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};
    const std::filesystem::path path = dir / "payment_cards.txt";
    payment::PaymentCardStore a;
    payment::PaymentCardStore b;
    std::string error;
    ASSERT_TRUE(a.load(path, error)) << error;
    ASSERT_TRUE(b.load(path, error)) << error;

    const auto first = a.addCard("B12902001", CARD_NUMBER, "12/99", CVV, 2026, 12);
    const auto second = b.addCard("B12902002", "5555444433332222", "11/99", "123", 2026, 12);
    ASSERT_EQ(first.error, payment::CardError::None);
    ASSERT_EQ(second.error, payment::CardError::None);
    EXPECT_NE(first.cardId, second.cardId);
    EXPECT_TRUE(a.cardsOf("B12902002").empty());
    a.refresh();
    EXPECT_EQ(a.cardsOf("B12902002").size(), 1u);

    payment::PaymentCardStore reloaded;
    ASSERT_TRUE(reloaded.load(path, error)) << error;
    EXPECT_EQ(reloaded.cardsOf("B12902001").size(), 1u);
    EXPECT_EQ(reloaded.cardsOf("B12902002").size(), 1u);
}

TEST(PaymentTest, CompletesCashAndSelectedValidCardButRejectsInvalidCardPayments) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_payment_completion_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};

    payment::PaymentCardStore cards;
    std::string error;
    ASSERT_TRUE(cards.load(dir / "payment_cards.txt", error)) << error;
    const auto added = cards.addCard("B12902001", CARD_NUMBER, "12/99", CVV, 2026, 12);
    ASSERT_TRUE(added.cardId.has_value());

    EXPECT_TRUE(payment::completePayment(cards, "B12902001", payment::PaymentMethod::Cash,
                                         std::nullopt, 100)
                    .succeeded());
    EXPECT_EQ(payment::completePayment(cards, "B12902001", payment::PaymentMethod::CreditCard,
                                       std::nullopt, 100)
                  .error,
              payment::PaymentError::NoCardSelected);
    EXPECT_EQ(payment::completePayment(cards, "B12902002", payment::PaymentMethod::CreditCard,
                                       added.cardId, 100)
                  .error,
              payment::PaymentError::CardNotFound);
    EXPECT_TRUE(payment::completePayment(cards, "B12902001", payment::PaymentMethod::CreditCard,
                                         added.cardId, 100)
                    .succeeded());
    EXPECT_EQ(payment::completePayment(cards, "B12902001", payment::PaymentMethod::Cash,
                                       std::nullopt, -1)
                  .error,
              payment::PaymentError::InvalidAmount);
}

TEST(PaymentTest, AddsOnlyNonnegativeTipsWithoutIntegerOverflow) {
    const std::optional<int> withTip = payment::totalWithTip(100, 25);
    const std::optional<int> withoutTip = payment::totalWithTip(100, 0);
    ASSERT_TRUE(withTip.has_value());
    ASSERT_TRUE(withoutTip.has_value());
    EXPECT_EQ(*withTip, 125);
    EXPECT_EQ(*withoutTip, 100);
    EXPECT_FALSE(payment::totalWithTip(-1, 0).has_value());
    EXPECT_FALSE(payment::totalWithTip(100, -1).has_value());
    EXPECT_FALSE(payment::totalWithTip(std::numeric_limits<int>::max(), 1).has_value());
    EXPECT_TRUE(payment::totalWithTip(100, payment::MAX_TIP).has_value());
    EXPECT_FALSE(payment::totalWithTip(100, payment::MAX_TIP + 1).has_value());
}

TEST(PaymentScreenTest, RepeatsTipPromptUntilAValidNonnegativeIntegerIsEntered) {
    std::istringstream input(std::to_string(std::numeric_limits<int>::max()) +
                             "\nabc\n-5\n18\n");
    std::ostringstream output;
    ui::Io io{input, output};

    const std::optional<int> tip = payment::chooseTip(io, 100);

    ASSERT_TRUE(tip.has_value());
    EXPECT_EQ(*tip, 18);
    const std::string expectedRange =
        "小費請輸入 0 到 " + std::to_string(payment::MAX_TIP) + " 的整數";
    EXPECT_NE(output.str().find(expectedRange), std::string::npos);
}

TEST(PaymentTest, RejectsAnExpiredStoredCardAtCheckout) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_expired_payment_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};
    std::filesystem::create_directories(dir);
    const std::filesystem::path path = dir / "payment_cards.txt";
    {
        std::ofstream file(path);
        ASSERT_TRUE(file);
        file << "PAYMENT_CARDS|1|2\n"
                "CARD|1|B12902001|****-****-****-1234|1|2025|1\n";
    }

    payment::PaymentCardStore cards;
    std::string error;
    ASSERT_TRUE(cards.load(path, error)) << error;
    EXPECT_EQ(payment::completePayment(cards, "B12902001", payment::PaymentMethod::CreditCard,
                                       1, 100)
                  .error,
              payment::PaymentError::CardExpired);
}

TEST(PaymentScreenTest, AddsCardAndOnlyShowsMaskedNumber) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_payment_screen_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            account::logout();
            ui::setLang(ui::Lang::Zh);
            std::filesystem::remove_all(path);
        }
    } cleanup{dir};

    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    account::setCurrentUser({"B12902001", "測試顧客", "資工系"});
    payment::registerPaymentFeature(dir / "payment_cards.txt");

    std::istringstream input("1\n" + CARD_NUMBER + "\n12/99\n" + CVV + "\n0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    ui::openFeature(io, ui::Feature::Payment);

    EXPECT_NE(output.str().find("****-****-****-1234"), std::string::npos);
    EXPECT_EQ(output.str().find(CARD_NUMBER), std::string::npos);
    EXPECT_EQ(output.str().find(CVV), std::string::npos);
    std::ifstream file(dir / "payment_cards.txt");
    const std::string contents((std::istreambuf_iterator<char>(file)),
                               std::istreambuf_iterator<char>());
    EXPECT_EQ(contents.find(CARD_NUMBER), std::string::npos);
    EXPECT_EQ(contents.find(CVV), std::string::npos);
}

}  // namespace
