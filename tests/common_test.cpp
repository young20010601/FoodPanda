#include "common/input.h"
#include "common/safe_file.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

TEST(ReadLineTest, ReadsEachLine) {
    std::istringstream in("第一行\n  有空白  \n\nlast");
    EXPECT_EQ(common::readLine(in), "第一行");
    EXPECT_EQ(common::readLine(in), "  有空白  ");  // 只去掉 \r，不動前後空白
    EXPECT_EQ(common::readLine(in), "");           // 空行回傳空字串，不是 nullopt
    EXPECT_EQ(common::readLine(in), "last");       // 最後一行沒有換行也讀得到
    EXPECT_EQ(common::readLine(in), std::nullopt);  // 讀完回傳 nullopt
}

TEST(ReadLineTest, StripsTrailingCarriageReturn) {
    std::istringstream in("abc\r\n\r\n");
    EXPECT_EQ(common::readLine(in), "abc");
    EXPECT_EQ(common::readLine(in), "");
    EXPECT_EQ(common::readLine(in), std::nullopt);
}

TEST(ReadLineTest, EmptyInputReturnsNullopt) {
    std::istringstream in("");
    EXPECT_EQ(common::readLine(in), std::nullopt);
}

TEST(ParseIntTest, AcceptsIntegers) {
    EXPECT_EQ(common::parseInt("42"), 42);
    EXPECT_EQ(common::parseInt("-7"), -7);
    EXPECT_EQ(common::parseInt("  3  "), 3);
    EXPECT_EQ(common::parseInt("5\r"), 5);  // Windows 換行留下的 \r
}

TEST(ParseIntTest, RejectsInvalidInput) {
    EXPECT_EQ(common::parseInt(""), std::nullopt);
    EXPECT_EQ(common::parseInt("   "), std::nullopt);
    EXPECT_EQ(common::parseInt("abc"), std::nullopt);
    EXPECT_EQ(common::parseInt("12abc"), std::nullopt);
    EXPECT_EQ(common::parseInt("1 2"), std::nullopt);
    EXPECT_EQ(common::parseInt("99999999999"), std::nullopt);  // 超出 int 範圍
}

// ── safe_file：兩個程式同時讀寫同一個資料檔 ──

namespace {

using namespace std::chrono_literals;

// 每個測試一個乾淨的暫存資料夾
class SafeFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_safe_file_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        std::filesystem::create_directories(dir_);
        file_ = dir_ / "data.txt";
    }
    void TearDown() override { std::filesystem::remove_all(dir_); }

    std::string read() const {
        std::ifstream in(file_, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    }
    // 資料夾裡除了資料檔以外不能留下任何東西（.lock 目錄、.tmp 檔）
    std::vector<std::string> leftovers() const {
        std::vector<std::string> names;
        for (const auto& entry : std::filesystem::directory_iterator(dir_)) {
            if (entry.path() != file_) {
                names.push_back(entry.path().filename().string());
            }
        }
        return names;
    }
    // 模擬程式被直接關掉（按視窗的 X）：鎖目錄留下來，修改時間是 age 之前
    void leaveLockBehind(std::chrono::milliseconds age) const {
        std::filesystem::create_directory(common::lockPathOf(file_));
        std::filesystem::last_write_time(common::lockPathOf(file_),
                                         std::filesystem::file_time_type::clock::now() - age);
    }

    std::filesystem::path dir_;
    std::filesystem::path file_;
};

// 一行一個編號；回傳所有編號
std::vector<int> idsIn(const std::string& text) {
    std::vector<int> ids;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        ids.push_back(std::stoi(line));
    }
    return ids;
}

}  // namespace

TEST_F(SafeFileTest, AtomicWriteReplacesFileAndLeavesNothingBehind) {
    ASSERT_TRUE(common::writeFileAtomically(file_, "舊\n"));
    ASSERT_TRUE(common::writeFileAtomically(file_, "新的內容\n"));
    EXPECT_EQ(read(), "新的內容\n");
    EXPECT_TRUE(leftovers().empty());
}

TEST_F(SafeFileTest, AtomicWriteFailureKeepsOldFile) {
    ASSERT_TRUE(common::writeFileAtomically(file_, "原本\n"));
    // 資料夾不存在，.tmp 開不起來：回傳 false，原檔不動
    EXPECT_FALSE(common::writeFileAtomically(dir_ / "沒有這個資料夾" / "x.txt", "內容"));
    EXPECT_EQ(read(), "原本\n");
}

TEST_F(SafeFileTest, ReadFileReturnsExactContentOrNothing) {
    EXPECT_EQ(common::readFile(file_), std::nullopt);  // 不存在
    ASSERT_TRUE(common::writeFileAtomically(file_, "第一行\r\n第二行"));
    EXPECT_EQ(common::readFile(file_), "第一行\r\n第二行");  // 原樣，不轉換換行
    ASSERT_TRUE(common::writeFileAtomically(file_, ""));
    EXPECT_EQ(common::readFile(file_), "");
}

TEST_F(SafeFileTest, LockIsReleasedWhenLeavingScopeEvenOnException) {
    {
        const auto lock = common::FileLock::acquire(file_);
        ASSERT_TRUE(lock);
        EXPECT_TRUE(std::filesystem::exists(common::lockPathOf(file_)));
    }
    EXPECT_FALSE(std::filesystem::exists(common::lockPathOf(file_)));
    try {
        const auto lock = common::FileLock::acquire(file_);
        ASSERT_TRUE(lock);
        throw std::runtime_error("修改到一半出錯");
    } catch (const std::runtime_error&) {
    }
    EXPECT_FALSE(std::filesystem::exists(common::lockPathOf(file_)));
    EXPECT_TRUE(leftovers().empty());
}

TEST_F(SafeFileTest, MovedLockIsReleasedOnce) {
    auto first = common::FileLock::acquire(file_);
    ASSERT_TRUE(first);
    std::optional<common::FileLock> second = std::move(first);
    first.reset();  // 搬走後的空殼放掉不影響鎖
    EXPECT_TRUE(std::filesystem::exists(common::lockPathOf(file_)));
    second.reset();
    EXPECT_FALSE(std::filesystem::exists(common::lockPathOf(file_)));
}

TEST_F(SafeFileTest, TimesOutWhenLockIsHeldAndKeepsData) {
    ASSERT_TRUE(common::writeFileAtomically(file_, "原本\n"));
    const auto holder = common::FileLock::acquire(file_);
    ASSERT_TRUE(holder);
    std::chrono::milliseconds waited{0};
    common::LockOptions options;
    options.sleep = [&waited](std::chrono::milliseconds d) { waited += d; };
    EXPECT_FALSE(common::FileLock::acquire(file_, options));
    EXPECT_EQ(waited, 8000ms);  // 預設等滿 8 秒才放棄
    EXPECT_EQ(read(), "原本\n");
    EXPECT_TRUE(std::filesystem::exists(common::lockPathOf(file_)));  // 別人的鎖不能被拿走
}

TEST_F(SafeFileTest, StaleLockFromClosedWindowIsCleared) {
    // 另一個程式被直接關掉、鎖留下來而且已經超過 5 秒：不用等，直接清掉並拿到鎖
    leaveLockBehind(6000ms);
    std::chrono::milliseconds waited{0};
    common::LockOptions options;
    options.sleep = [&waited](std::chrono::milliseconds d) { waited += d; };
    EXPECT_TRUE(common::FileLock::acquire(file_, options));
    EXPECT_EQ(waited, 0ms);
}

TEST_F(SafeFileTest, FreshLockFromClosedWindowIsClearedWithinStaleTime) {
    // 剛被關掉（鎖是新的）：每「等」一次就把鎖的修改時間往前推，模擬時間經過。
    // 用預設的 5 秒／8 秒：累計等到 5 秒左右就清掉殘留的鎖、拿到鎖，不會等到 8 秒逾時失敗
    leaveLockBehind(0ms);
    std::chrono::milliseconds waited{0};
    common::LockOptions options;
    options.sleep = [&](std::chrono::milliseconds d) {
        waited += d;
        leaveLockBehind(waited);
    };
    EXPECT_TRUE(common::FileLock::acquire(file_, options));
    EXPECT_GE(waited, 5000ms);
    EXPECT_LE(waited, 5040ms);
}

TEST_F(SafeFileTest, LiveLockIsNotTreatedAsStale) {
    // 拿著鎖的程式還活著（鎖是新的）：等的一方不能把它清掉
    const auto holder = common::FileLock::acquire(file_);
    ASSERT_TRUE(holder);
    common::LockOptions options;
    options.timeout = 100ms;
    options.sleep = [](std::chrono::milliseconds) {};
    EXPECT_FALSE(common::FileLock::acquire(file_, options));
    EXPECT_TRUE(std::filesystem::exists(common::lockPathOf(file_)));
}

TEST_F(SafeFileTest, ConcurrentWritersLoseNothingAndNeverDuplicateIds) {
    // 8 個執行緒各 50 次「上鎖 → 重新讀檔 → 取下一個編號 → 原子寫入」：400 個編號都在、沒有重複
    ASSERT_TRUE(common::writeFileAtomically(file_, ""));
    constexpr int THREADS = 8;
    constexpr int ROUNDS = 50;
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < THREADS; ++t) {
        threads.emplace_back([this, &failures] {
            for (int i = 0; i < ROUNDS; ++i) {
                common::LockOptions options;
                options.timeout = 60000ms;
                options.retryEvery = 1ms;
                const auto lock = common::FileLock::acquire(file_, options);
                if (!lock) {
                    ++failures;
                    continue;
                }
                std::string text = read();
                const std::vector<int> ids = idsIn(text);
                const int next = ids.empty() ? 1 : *std::max_element(ids.begin(), ids.end()) + 1;
                text += std::to_string(next) + "\n";
                if (!common::writeFileAtomically(file_, text)) {
                    ++failures;
                }
            }
        });
    }
    for (auto& thread : threads) {
        thread.join();
    }
    EXPECT_EQ(failures, 0);
    std::vector<int> ids = idsIn(read());
    ASSERT_EQ(ids.size(), static_cast<std::size_t>(THREADS * ROUNDS));
    std::sort(ids.begin(), ids.end());
    for (int i = 0; i < THREADS * ROUNDS; ++i) {
        EXPECT_EQ(ids[static_cast<std::size_t>(i)], i + 1);
    }
    EXPECT_TRUE(leftovers().empty());
}

TEST_F(SafeFileTest, ReadersNeverSeeHalfWrittenFile) {
    // 一邊不停寫入（每次整份內容都是同一個字元、以 END 結尾），一邊不停讀：讀到的一定是完整的一份
    ASSERT_TRUE(common::writeFileAtomically(file_, std::string(100000, 'a') + "END"));
    std::atomic<bool> done{false};
    std::thread writer([this, &done] {
        for (int i = 0; i < 200; ++i) {
            const auto lock = common::FileLock::acquire(file_);
            common::writeFileAtomically(file_, std::string(100000, static_cast<char>('a' + i % 26)) + "END");
        }
        done = true;
    });
    int reads = 0;
    int bad = 0;
    while (!done) {
        std::string text;
        {
            const auto lock = common::FileLock::acquire(file_);
            text = read();
        }
        ++reads;
        const bool complete = text.size() == 100003 && text.ends_with("END") &&
                              text.find_first_not_of(text[0]) == 100000;
        bad += complete ? 0 : 1;
    }
    writer.join();
    EXPECT_GT(reads, 0);
    EXPECT_EQ(bad, 0);
}

TEST_F(SafeFileTest, ExpiredLockTakenOverIsNotDeletedByOldOwner) {
    // A 拿著鎖太久（超過 5 秒）被 B 當成過期接手；A 之後放鎖時，識別碼已經不是自己的，不能刪掉 B 的鎖
    auto first = common::FileLock::acquire(file_);
    ASSERT_TRUE(first);
    std::filesystem::last_write_time(common::lockPathOf(file_),
                                     std::filesystem::file_time_type::clock::now() - 6000ms);
    common::LockOptions options;
    options.sleep = [](std::chrono::milliseconds) {};
    auto second = common::FileLock::acquire(file_, options);
    ASSERT_TRUE(second);
    first.reset();  // A 放鎖
    EXPECT_TRUE(std::filesystem::exists(common::lockPathOf(file_)));
    // B 還拿著：第三個人搶不到
    options.timeout = 100ms;
    EXPECT_FALSE(common::FileLock::acquire(file_, options));
    second.reset();  // B 放鎖：自己的鎖照常刪掉，什麼都不留
    EXPECT_TRUE(leftovers().empty());
}
