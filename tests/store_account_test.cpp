#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>

#include <gtest/gtest.h>

#include "account/account.h"
#include "menu/screen.h"
#include "store_account/screen.h"
#include "store_account/store_account.h"

namespace {

class StoreAccountFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_store_account_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        menuPath_ = dir_ / "data" / "stores.txt";
        path_ = dir_ / "data" / "store_accounts.txt";
        menu::catalog().load(menuPath_);
        store_ = std::make_unique<store_account::StoreAccountStore>(menu::catalog());
        int skippedRows = 0;
        std::string error;
        ASSERT_TRUE(store_->load(path_, skippedRows, error)) << error;
        ASSERT_EQ(skippedRows, 0);
        store_account::logout();
    }

    void TearDown() override {
        store_account::logout();
        std::filesystem::remove_all(dir_);
    }

    std::filesystem::path dir_;
    std::filesystem::path menuPath_;
    std::filesystem::path path_;
    std::unique_ptr<store_account::StoreAccountStore> store_;
};

}  // namespace

TEST(StoreAccountUsernameTest, NormalizesAndValidates) {
    EXPECT_EQ(store_account::normalizeUsername("Shop.One_2"), "shop.one_2");
    EXPECT_TRUE(store_account::isValidUsername("shop.one-2"));
    EXPECT_TRUE(store_account::isValidUsername(std::string(store_account::MAX_USERNAME_LENGTH, 'a')));
    EXPECT_FALSE(store_account::isValidUsername(""));
    EXPECT_FALSE(store_account::isValidUsername("0"));
    EXPECT_FALSE(store_account::isValidUsername("two words"));
    EXPECT_FALSE(store_account::isValidUsername("a|b"));
    EXPECT_FALSE(store_account::isValidUsername(std::string(store_account::MAX_USERNAME_LENGTH + 1, 'a')));
}

TEST_F(StoreAccountFileTest, MissingFileCreatesAnEmptyAccountFile) {
    EXPECT_TRUE(std::filesystem::exists(path_));
    EXPECT_EQ(std::filesystem::file_size(path_), 0u);
    EXPECT_EQ(store_->size(), 0u);
}

TEST_F(StoreAccountFileTest, CreatesAccountAndReloadsHashedCredentials) {
    EXPECT_EQ(store_->createAccount(1, "Shop.One", "secret1"), store_account::Result::Ok);
    EXPECT_TRUE(store_->hasAccountForStore(1));
    EXPECT_FALSE(store_->hasAccountForStore(2));
    EXPECT_EQ(store_->unclaimedStores().size(), menu::catalog().stores().size() - 1);
    EXPECT_EQ(store_->login("shop.one", "secret1"), 1);
    EXPECT_EQ(store_->login("SHOP.ONE", "secret1"), 1);
    EXPECT_FALSE(store_->login("shop.one", "wrong12").has_value());
    EXPECT_TRUE(store_->hasUsername("shop.one"));
    EXPECT_TRUE(store_->hasUsername("SHOP.ONE"));
    EXPECT_FALSE(store_->hasUsername("missing"));
    EXPECT_FALSE(store_->hasUsername("bad name"));

    std::ifstream file(path_);
    const std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    EXPECT_EQ(content.find("secret1"), std::string::npos);

    store_account::StoreAccountStore reloaded(menu::catalog());
    int skippedRows = 0;
    std::string error;
    ASSERT_TRUE(reloaded.load(path_, skippedRows, error)) << error;
    EXPECT_EQ(skippedRows, 0);
    EXPECT_EQ(reloaded.login("SHOP.ONE", "secret1"), 1);
}

TEST_F(StoreAccountFileTest, RejectsInvalidAndDuplicateAccounts) {
    EXPECT_EQ(store_->createAccount(9999, "first", "secret1"), store_account::Result::NoSuchStore);
    EXPECT_EQ(store_->createAccount(1, "first", "secret1"), store_account::Result::Ok);
    EXPECT_EQ(store_->createAccount(1, "second", "secret2"), store_account::Result::StoreAlreadyClaimed);
    EXPECT_EQ(store_->createAccount(2, "FIRST", "secret2"), store_account::Result::DuplicateUsername);
    EXPECT_EQ(store_->createAccount(2, "invalid name", "secret2"), store_account::Result::InvalidUsername);
    EXPECT_EQ(store_->createAccount(2, "second", "short"), store_account::Result::InvalidPassword);
    EXPECT_EQ(store_->size(), 1u);
}

// 兩個後台視窗：各認領不同店家，兩個帳號都在；同一家店不能被兩個視窗各認領一次；
// 另一個視窗 refresh() 後就能用剛建立的帳號登入
TEST_F(StoreAccountFileTest, TwoWindowsClaimingKeepBothAndRejectDoubleClaim) {
    store_account::StoreAccountStore other(menu::catalog());
    int skippedRows = 0;
    std::string error;
    ASSERT_TRUE(other.load(path_, skippedRows, error)) << error;

    EXPECT_EQ(store_->createAccount(1, "shop.one", "secret1"), store_account::Result::Ok);
    EXPECT_EQ(other.createAccount(1, "shop.again", "secret2"), store_account::Result::StoreAlreadyClaimed);
    EXPECT_EQ(other.createAccount(2, "shop.one", "secret2"), store_account::Result::DuplicateUsername);
    EXPECT_EQ(other.createAccount(2, "shop.two", "secret2"), store_account::Result::Ok);

    EXPECT_FALSE(store_->login("shop.two", "secret2").has_value());
    store_->refresh();
    EXPECT_EQ(store_->login("shop.two", "secret2"), 2);

    store_account::StoreAccountStore reloaded(menu::catalog());
    ASSERT_TRUE(reloaded.load(path_, skippedRows, error)) << error;
    EXPECT_EQ(reloaded.size(), 2u);
}

TEST_F(StoreAccountFileTest, SkipsMalformedDuplicateAndUnknownStoreRows) {
    const std::string salt = "0123456789abcdef";
    const std::string hash = account::hashPassword("secret1", salt);
    std::ofstream(path_) << "1|owner|" << salt << '|' << hash << "\r\n"
                         << "1|other|" << salt << '|' << hash << '\n'
                         << "2|OWNER|" << salt << '|' << hash << '\n'
                         << "9999|unknown|" << salt << '|' << hash << '\n'
                         << "broken row\n";

    int skippedRows = 0;
    std::string error;
    ASSERT_TRUE(store_->load(path_, skippedRows, error)) << error;
    EXPECT_EQ(skippedRows, 4);
    EXPECT_EQ(store_->size(), 1u);
    EXPECT_EQ(store_->login("owner", "secret1"), 1);
}

TEST_F(StoreAccountFileTest, SaveFailureDoesNotLeaveAccountInMemory) {
    std::filesystem::remove(path_);
    std::filesystem::create_directories(path_);
    EXPECT_EQ(store_->createAccount(1, "owner", "secret1"), store_account::Result::SaveFailed);
    EXPECT_EQ(store_->size(), 0u);
    EXPECT_FALSE(store_->hasAccountForStore(1));
}

TEST_F(StoreAccountFileTest, FailedSavePreservesExistingAccountFile) {
    ASSERT_EQ(store_->createAccount(1, "existing", "secret1"), store_account::Result::Ok);
    std::ifstream originalFile(path_);
    const std::string originalContent((std::istreambuf_iterator<char>(originalFile)), std::istreambuf_iterator<char>());

    const std::filesystem::path temporaryPath = path_.string() + ".tmp";
    std::filesystem::create_directories(temporaryPath);
    std::ofstream(temporaryPath / "blocker") << "keep the temporary path unavailable";

    EXPECT_EQ(store_->createAccount(2, "new-owner", "secret2"), store_account::Result::SaveFailed);

    std::ifstream preservedFile(path_);
    const std::string preservedContent((std::istreambuf_iterator<char>(preservedFile)), std::istreambuf_iterator<char>());
    EXPECT_EQ(preservedContent, originalContent);

    store_account::StoreAccountStore reloaded(menu::catalog());
    int skippedRows = 0;
    std::string error;
    ASSERT_TRUE(reloaded.load(path_, skippedRows, error)) << error;
    EXPECT_EQ(reloaded.login("existing", "secret1"), 1);
    EXPECT_FALSE(reloaded.login("new-owner", "secret2").has_value());
}

TEST_F(StoreAccountFileTest, DefaultAccountsLetEveryStoreLogIn) {
    ASSERT_EQ(store_->createAccount(2, "owner.two", "secret2"), store_account::Result::Ok);
    const int stores = static_cast<int>(menu::catalog().stores().size());
    EXPECT_EQ(store_->addDefaultAccounts(), stores - 1);  // 已經有帳號的店不會被蓋掉
    EXPECT_EQ(store_->addDefaultAccounts(), 0);
    EXPECT_TRUE(store_->unclaimedStores().empty());
    EXPECT_EQ(store_->login("owner.two", "secret2"), 2);
    EXPECT_FALSE(store_->login("store2", store_account::defaultPassword(2)).has_value());
    EXPECT_EQ(store_account::defaultPassword(1).size(), 8u);
    EXPECT_NE(store_account::defaultPassword(1), store_account::defaultPassword(3));

    std::istringstream input("1\nstore1\n" + store_account::defaultPassword(1) + "\n");
    std::ostringstream output;
    ui::Io io{input, output};

    ASSERT_TRUE(store_account::runStoreAccountScreen(io, *store_));
    ASSERT_EQ(store_account::currentStoreId(), 1);
    ASSERT_NE(store_account::currentStore(), nullptr);
    EXPECT_EQ(store_account::currentStore()->id, 1);
    EXPECT_NE(output.str().find("密碼輸入會顯示在終端機"), std::string::npos);
}

TEST_F(StoreAccountFileTest, FailedLoginCanRetryAndCancel) {
    ASSERT_EQ(store_->createAccount(1, "owner.one", "secret1"), store_account::Result::Ok);
    std::istringstream input("1\nbad name\nnobody\nOWNER.ONE\nwrong12\nsecret1\n");
    std::ostringstream output;
    ui::Io io{input, output};

    ASSERT_TRUE(store_account::runStoreAccountScreen(io, *store_));
    EXPECT_EQ(store_account::currentStoreId(), 1);
    EXPECT_NE(output.str().find("帳號限 1～32"), std::string::npos);
    EXPECT_NE(output.str().find("查無此帳號"), std::string::npos);
    EXPECT_NE(output.str().find("密碼錯誤"), std::string::npos);
    store_account::logout();

    // 密碼階段輸入 0 退回重輸帳號；帳號階段輸入 0 返回登入／認領選單，再輸入 0 離開。
    std::istringstream cancelInput("1\nowner.one\n0\n0\n0\n");
    std::ostringstream cancelOutput;
    ui::Io cancelIo{cancelInput, cancelOutput};
    EXPECT_FALSE(store_account::runStoreAccountScreen(cancelIo, *store_));
    EXPECT_FALSE(store_account::currentStoreId().has_value());
}
