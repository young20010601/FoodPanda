#include <filesystem>
#include <algorithm>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "account/account.h"
#include "account/screen.h"
#include "ui/widgets.h"

namespace {

// 每個測試用自己的暫存資料夾，跑完刪掉，不會碰到 repo 裡的 data/
class AccountFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_account_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        path_ = dir_ / "data" / "accounts.txt";
        account::logout();
    }
    void TearDown() override {
        std::filesystem::remove_all(dir_);
        account::logout();
    }

    void writeFile(const std::string& content) {
        std::filesystem::create_directories(path_.parent_path());
        std::ofstream(path_) << content;
    }

    std::filesystem::path dir_;
    std::filesystem::path path_;
};

const common::User NEW_USER{"B11901099", "小明", "電機系"};

}  // namespace

TEST(StudentIdTest, NormalizesAndValidates) {
    EXPECT_EQ(account::normalizeStudentId("  b12902001 \r"), "B12902001");
    EXPECT_EQ(account::normalizeStudentId("   "), "");
    EXPECT_TRUE(account::isValidStudentId("B12902001"));
    EXPECT_TRUE(account::isValidStudentId("R13921005"));
    EXPECT_FALSE(account::isValidStudentId(""));
    EXPECT_FALSE(account::isValidStudentId("b12902001"));   // 要先轉大寫
    EXPECT_FALSE(account::isValidStudentId("B1290200"));    // 少一位
    EXPECT_FALSE(account::isValidStudentId("B129020011"));  // 多一位
    EXPECT_FALSE(account::isValidStudentId("112902001"));   // 開頭不是字母
    EXPECT_FALSE(account::isValidStudentId("B1290200A"));
    EXPECT_TRUE(account::isValidStudentId("B12A01001"));   // 法律系代碼有字母
    EXPECT_FALSE(account::isValidStudentId("B1A902001"));  // 入學年不能有字母
    EXPECT_FALSE(account::isValidStudentId("B12902A01"));  // 流水號不能有字母
}

TEST(DepartmentTest, DepartmentOfStudentId) {
    EXPECT_EQ(account::departmentOf("B10611018"), "生機系");
    EXPECT_EQ(account::departmentOf("B12902001"), "資工系");
    EXPECT_EQ(account::departmentOf("B11901099"), "電機系");
    EXPECT_EQ(account::departmentOf("B12902101"), "資工系");  // 流水號超過 100 也看前 3 碼
    EXPECT_EQ(account::departmentOf("B12A01001"), "法律系");
    EXPECT_EQ(account::departmentOf("B12508001"), "醫工系");
    EXPECT_EQ(account::departmentOf("B12B02001"), "生技系");
    EXPECT_EQ(account::departmentOf("B1210A001"), std::nullopt);  // 文學院院學士不在清單
    EXPECT_EQ(account::departmentOf("R13921005"), std::nullopt);  // 研究所
    EXPECT_EQ(account::departmentOf("b10611018"), std::nullopt);  // 要先 normalizeStudentId
    EXPECT_EQ(account::departmentOf(""), std::nullopt);
}

TEST(NicknameTest, Validates) {
    EXPECT_TRUE(account::isValidNickname("小明"));
    EXPECT_TRUE(account::isValidNickname("Amy Chen"));
    EXPECT_TRUE(account::isValidNickname("一二三四五六七八"));   // 寬度 16，剛好
    EXPECT_FALSE(account::isValidNickname("一二三四五六七八九"));  // 寬度 18
    EXPECT_FALSE(account::isValidNickname(""));
    EXPECT_FALSE(account::isValidNickname("   "));
    EXPECT_FALSE(account::isValidNickname("a|b"));  // 資料檔分隔符號
    EXPECT_FALSE(account::isValidNickname("a\tb"));
}

TEST(PasswordTest, Validates) {
    EXPECT_TRUE(account::isValidPassword("abc123"));
    EXPECT_TRUE(account::isValidPassword("P@ss!word#2026"));
    EXPECT_TRUE(account::isValidPassword(std::string(32, 'a')));
    EXPECT_FALSE(account::isValidPassword("abc12"));  // 太短
    EXPECT_FALSE(account::isValidPassword(std::string(33, 'a')));
    EXPECT_FALSE(account::isValidPassword("abc 123"));  // 有空白
    EXPECT_FALSE(account::isValidPassword("密碼密碼密碼"));  // 非 ASCII
}

TEST(DepartmentTest, ListIsValid) {
    ASSERT_FALSE(account::departments().empty());
    for (const auto& d : account::departments()) {
        EXPECT_TRUE(account::isValidDepartment(d));
    }
    EXPECT_TRUE(account::isValidDepartment("資工系"));
    EXPECT_TRUE(account::isValidDepartment("生機系"));
    EXPECT_FALSE(account::isValidDepartment("資訊工程"));
    EXPECT_FALSE(account::isValidDepartment("其他"));  // 只收台大的學系
    EXPECT_FALSE(account::isValidDepartment(""));
}

TEST(DepartmentTest, FlatListMatchesColleges) {
    std::vector<std::string> flat;
    std::set<std::string> codes;
    for (const auto& college : account::colleges()) {
        EXPECT_FALSE(college.name.empty());
        EXPECT_FALSE(college.departments.empty());
        for (const auto& d : college.departments) {
            flat.push_back(d.name);
            codes.insert(d.code);
            EXPECT_EQ(d.code.size(), 3u) << d.name;
            EXPECT_EQ(account::departmentOf("B12" + d.code + "001"), d.name);  // 每一系都查得到
        }
    }
    EXPECT_EQ(flat, account::departments());  // 排行榜同單數時依這個順序
    EXPECT_EQ(flat.size(), 55u);
    EXPECT_EQ(codes.size(), flat.size());  // 代碼不可重複
    const std::set<std::string> unique(flat.begin(), flat.end());
    EXPECT_EQ(unique.size(), flat.size());  // 不可重複
    for (const auto& d : flat) {
        EXPECT_TRUE(d.ends_with("系"));
        EXPECT_FALSE(d.contains('|'));
    }
}

TEST(HashTest, DeterministicAndSaltSensitive) {
    const std::string h = account::hashPassword("secret1", "0123456789abcdef");
    EXPECT_EQ(h.size(), 16u);
    EXPECT_EQ(h, account::hashPassword("secret1", "0123456789abcdef"));
    EXPECT_NE(h, account::hashPassword("secret2", "0123456789abcdef"));
    EXPECT_NE(h, account::hashPassword("secret1", "fedcba9876543210"));
    EXPECT_NE(h, "secret1");
}

TEST(HashTest, SaltIsHexAndRandom) {
    const std::string a = account::makeSalt();
    const std::string b = account::makeSalt();
    EXPECT_EQ(a.size(), 16u);
    EXPECT_EQ(a.find_first_not_of("0123456789abcdef"), std::string::npos);
    EXPECT_NE(a, b);
}

TEST_F(AccountFileTest, MissingFileCreatesDemoAccount) {
    account::AccountStore store;
    EXPECT_EQ(store.load(path_), 0);
    EXPECT_TRUE(std::filesystem::exists(path_));
    EXPECT_EQ(store.size(), 1u);
    const auto user = store.login("B12902001", "demo1234");
    ASSERT_TRUE(user.has_value());
    EXPECT_EQ(user->nickname, "示範同學");
}

TEST_F(AccountFileTest, FileDoesNotContainPlainPassword) {
    account::AccountStore store;
    store.load(path_);
    ASSERT_EQ(store.registerUser(NEW_USER, "secret1"), account::RegisterResult::Ok);
    std::ifstream file(path_);
    const std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    EXPECT_EQ(content.find("secret1"), std::string::npos);
    EXPECT_EQ(content.find("demo1234"), std::string::npos);
    EXPECT_NE(content.find("B11901099|小明|電機系|"), std::string::npos);
}

TEST_F(AccountFileTest, FindUserReturnsRegisteredNickname) {
    {
        account::AccountStore store;
        store.load(path_);
        ASSERT_EQ(store.registerUser(NEW_USER, "secret1"), account::RegisterResult::Ok);
    }

    const std::optional<common::User> user = account::findUser(path_, "b11901099");
    ASSERT_TRUE(user.has_value());
    EXPECT_EQ(user->nickname, "小明");
}

TEST_F(AccountFileTest, RegisterThenReloadAndLogin) {
    {
        account::AccountStore store;
        store.load(path_);
        common::User lower = NEW_USER;
        lower.studentId = " b11901099 ";
        EXPECT_EQ(store.registerUser(lower, "secret1"), account::RegisterResult::Ok);
    }
    account::AccountStore reloaded;
    EXPECT_EQ(reloaded.load(path_), 0);
    EXPECT_EQ(reloaded.size(), 2u);
    const auto user = reloaded.login("b11901099", "secret1");
    ASSERT_TRUE(user.has_value());
    EXPECT_EQ(user->studentId, "B11901099");
    EXPECT_EQ(user->department, "電機系");
    EXPECT_FALSE(reloaded.login("B11901099", "secret2").has_value());
    EXPECT_FALSE(reloaded.login("B00000000", "secret1").has_value());
}

// 兩個前台視窗：各自註冊不同學號，兩個帳號都在；同一個學號不能在兩個視窗各註冊一次；
// 另一個視窗 refresh() 後就能用剛註冊的帳號登入
TEST_F(AccountFileTest, TwoWindowsRegisteringKeepBothAccounts) {
    account::AccountStore a;
    account::AccountStore b;
    a.load(path_);
    b.load(path_);
    common::User first = NEW_USER;
    first.studentId = "B11901001";
    common::User second = NEW_USER;
    second.studentId = "B11901002";
    EXPECT_EQ(a.registerUser(first, "secret1"), account::RegisterResult::Ok);
    EXPECT_EQ(b.registerUser(second, "secret2"), account::RegisterResult::Ok);
    EXPECT_EQ(b.registerUser(first, "other99"), account::RegisterResult::DuplicateStudentId);

    EXPECT_FALSE(a.login("B11901002", "secret2").has_value());
    a.refresh();
    EXPECT_TRUE(a.login("B11901002", "secret2").has_value());

    // 4 個執行緒同時各註冊 5 個學號：20 個都在
    std::vector<std::thread> windows;
    for (int w = 0; w < 4; ++w) {
        windows.emplace_back([this, w] {
            account::AccountStore window;
            window.load(path_);
            for (int i = 0; i < 5; ++i) {
                common::User user = NEW_USER;
                user.studentId = "B1190" + std::to_string(2000 + w * 10 + i);
                EXPECT_EQ(window.registerUser(user, "secret1"), account::RegisterResult::Ok);
            }
        });
    }
    for (auto& window : windows) {
        window.join();
    }
    account::AccountStore reloaded;
    reloaded.load(path_);
    EXPECT_EQ(reloaded.size(), 1u + 2u + 20u);  // 示範帳號 + 2 + 20
}

TEST_F(AccountFileTest, RegisterRejectsInvalidData) {
    account::AccountStore store;
    store.load(path_);
    common::User u = NEW_USER;
    EXPECT_EQ(store.registerUser(u, "123"), account::RegisterResult::InvalidPassword);
    u.studentId = "B12902001";
    EXPECT_EQ(store.registerUser(u, "secret1"), account::RegisterResult::DuplicateStudentId);
    u.studentId = "XYZ";
    EXPECT_EQ(store.registerUser(u, "secret1"), account::RegisterResult::InvalidStudentId);
    u = NEW_USER;
    u.nickname = "";
    EXPECT_EQ(store.registerUser(u, "secret1"), account::RegisterResult::InvalidNickname);
    u = NEW_USER;
    u.studentId = "B1210A001";  // 格式對，但學系代碼不在清單
    EXPECT_EQ(store.registerUser(u, "secret1"), account::RegisterResult::InvalidDepartment);
    EXPECT_EQ(store.size(), 1u);  // 都沒有建立
}

TEST_F(AccountFileTest, RegisterUsesDepartmentFromStudentId) {
    account::AccountStore store;
    store.load(path_);
    common::User u = NEW_USER;
    u.studentId = "B10611018";
    u.department = "資工系";  // 傳錯也沒關係，以學號為準
    ASSERT_EQ(store.registerUser(u, "secret1"), account::RegisterResult::Ok);
    EXPECT_EQ(store.login("B10611018", "secret1")->department, "生機系");
}

TEST_F(AccountFileTest, RegisterWithoutFileFails) {
    account::AccountStore store;  // 沒有 load，不知道要存到哪裡
    EXPECT_EQ(store.registerUser(NEW_USER, "secret1"), account::RegisterResult::SaveFailed);
    EXPECT_EQ(store.size(), 0u);
}

TEST_F(AccountFileTest, SkipsBrokenLines) {
    const std::string salt = "0123456789abcdef";
    const std::string hash = account::hashPassword("secret1", salt);
    writeFile("B11901099|小明|電機系|" + salt + "|" + hash + "\r\n" +  // Windows 換行也要能讀
              "\n" +                                                 // 空行不算錯
              "壞掉的一行\n" +
              "B11902098|少欄位|電機系|" + salt + "\n" +
              "BAD|阿華|電機系|" + salt + "|" + hash + "\n" +
              "B11902097|阿華|電機系|nothex|" + hash + "\n" +
              "B11901099|重複|電機系|" + salt + "|" + hash + "\n");
    account::AccountStore store;
    EXPECT_EQ(store.load(path_), 5);
    EXPECT_EQ(store.size(), 1u);
    EXPECT_TRUE(store.login("B11901099", "secret1").has_value());
}

TEST_F(AccountFileTest, EmptyFileStaysEmpty) {
    writeFile("");
    account::AccountStore store;
    EXPECT_EQ(store.load(path_), 0);
    EXPECT_EQ(store.size(), 0u);  // 檔案存在就不補示範帳號
}

TEST(CurrentUserTest, LoginAndLogout) {
    account::logout();
    EXPECT_EQ(account::currentUser(), nullptr);
    account::setCurrentUser(NEW_USER);
    ASSERT_NE(account::currentUser(), nullptr);
    EXPECT_EQ(account::currentUser()->nickname, "小明");
    account::logout();
    EXPECT_EQ(account::currentUser(), nullptr);
}

TEST_F(AccountFileTest, ScreenRegisterWithRetries) {
    account::AccountStore store;
    store.load(path_);
    // 註冊：學號格式錯一次、重複一次、學系代碼查不到一次；密碼太短一次、確認不一致一次；最後 0 離開
    std::istringstream in("2\nabc\nB12902001\nB1210A001\nb11901099\n小明\n123\nsecret1\nsecret2\nsecret1\nsecret1\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    account::runAccountScreen(io, store);

    ASSERT_NE(account::currentUser(), nullptr);
    EXPECT_EQ(account::currentUser()->studentId, "B11901099");
    EXPECT_EQ(account::currentUser()->department, "電機系");
    EXPECT_TRUE(store.login("B11901099", "secret1").has_value());
    EXPECT_NE(out.str().find("註冊成功"), std::string::npos);
}

TEST_F(AccountFileTest, ScreenLoginFailThenSucceed) {
    account::AccountStore store;
    store.load(path_);
    std::istringstream in("1\nB12902001\nwrong1\n1\nB12902001\ndemo1234\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    account::runAccountScreen(io, store);
    EXPECT_NE(out.str().find("學號或密碼錯誤"), std::string::npos);
    ASSERT_NE(account::currentUser(), nullptr);
    EXPECT_EQ(account::currentUser()->nickname, "示範同學");

    // 登入後帳號畫面沒有登出按鈕（離開前台才登出），按 1 不會登出
    std::istringstream in2("1\n0\n");
    std::ostringstream out2;
    ui::Io io2{in2, out2};
    account::runAccountScreen(io2, store);
    EXPECT_NE(account::currentUser(), nullptr);
    EXPECT_NE(out2.str().find("自動登出"), std::string::npos);
}

TEST_F(AccountFileTest, LoginGateLogsIn) {
    account::AccountStore store;
    store.load(path_);
    std::istringstream in("1\nB12902001\ndemo1234\n");
    std::ostringstream out;
    ui::Io io{in, out};
    EXPECT_TRUE(account::runLoginGate(io, store));
    ASSERT_NE(account::currentUser(), nullptr);
    EXPECT_EQ(account::currentUser()->studentId, "B12902001");
}

TEST_F(AccountFileTest, LoginGateRetriesWrongPasswordAndBadInput) {
    account::AccountStore store;
    store.load(path_);
    std::istringstream in("1\nB12902001\nwrong1\nabc\n9\n\n1\nB12902001\ndemo1234\n");
    std::ostringstream out;
    ui::Io io{in, out};
    EXPECT_TRUE(account::runLoginGate(io, store));
    EXPECT_NE(out.str().find("學號或密碼錯誤"), std::string::npos);
    EXPECT_NE(out.str().find("請輸入 0、1 或 2"), std::string::npos);
    EXPECT_NE(account::currentUser(), nullptr);
}

TEST_F(AccountFileTest, LoginGateRegisterLogsIn) {
    account::AccountStore store;
    store.load(path_);
    std::istringstream in("2\nB11901099\n小明\nsecret1\nsecret1\n");
    std::ostringstream out;
    ui::Io io{in, out};
    EXPECT_TRUE(account::runLoginGate(io, store));
    ASSERT_NE(account::currentUser(), nullptr);
    EXPECT_EQ(account::currentUser()->studentId, "B11901099");
}

TEST_F(AccountFileTest, LoginGateBackAndEofReturnFalse) {
    account::AccountStore store;
    store.load(path_);
    std::ostringstream out;
    for (const std::string input : {"0\n", "", "1\nB12902001\n\n0\n"}) {
        std::istringstream in(input);
        ui::Io io{in, out};
        EXPECT_FALSE(account::runLoginGate(io, store)) << input;
        EXPECT_EQ(account::currentUser(), nullptr);
    }
}

TEST_F(AccountFileTest, LoginGateSkipsWhenAlreadyLoggedIn) {
    account::setCurrentUser(NEW_USER);
    account::AccountStore store;
    std::istringstream in;
    std::ostringstream out;
    ui::Io io{in, out};
    EXPECT_TRUE(account::runLoginGate(io, store));
    EXPECT_TRUE(out.str().empty());
}

TEST_F(AccountFileTest, ScreenCancelAndEofDoNotHang) {
    account::AccountStore store;
    store.load(path_);
    // 註冊途中直接按 Enter 取消，回到帳號畫面；之後輸入結束（EOF）要能離開
    std::istringstream in("2\nB11901099\n\n1\nB12902001\n");
    std::ostringstream out;
    ui::Io io{in, out};
    account::runAccountScreen(io, store);
    EXPECT_EQ(account::currentUser(), nullptr);
    EXPECT_EQ(store.size(), 1u);
}
