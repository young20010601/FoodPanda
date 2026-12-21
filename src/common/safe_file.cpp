#include "common/safe_file.h"

#include <fstream>
#include <atomic>
#include <iterator>
#include <random>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace common {

namespace {

constexpr int RENAME_RETRIES = 100;
constexpr std::chrono::milliseconds RENAME_RETRY_DELAY{20};

// 鎖目錄裡記識別碼的檔名
constexpr const char* OWNER_FILE = "owner";

// 這次拿鎖專用的識別碼：亂數＋現在時間＋這個程式裡的流水號，兩個視窗、同一個視窗的兩次都不會一樣
std::string makeToken() {
    static std::atomic<unsigned long long> counter{0};
    std::random_device device;
    const auto now = std::chrono::system_clock::now().time_since_epoch().count();
    return std::to_string(device()) + "-" + std::to_string(device()) + "-" + std::to_string(now) + "-" +
           std::to_string(++counter);
}

// 鎖目錄 owner 檔裡的識別碼；讀不到回傳空字串
std::string ownerOf(const std::filesystem::path& directory) {
    std::ifstream input(directory / OWNER_FILE, std::ios::binary);
    std::string token;
    std::getline(input, token);
    return token;
}

// 目錄存在而且超過 staleAfter 沒更新：是當掉的程式留下的
bool isStale(const std::filesystem::path& directory, std::chrono::milliseconds staleAfter) {
    std::error_code ec;
    const auto modified = std::filesystem::last_write_time(directory, ec);
    return !ec && std::filesystem::file_time_type::clock::now() - modified > staleAfter;
}

// 清掉殘留的鎖。先搶「.lock.clean」這把小鎖再檢查一次，避免兩個程式同時清：
// 不然 A 清掉舊鎖、建好新鎖後，B 可能把 A 的新鎖當成舊鎖刪掉
void removeStaleLock(const std::filesystem::path& directory, std::chrono::milliseconds staleAfter) {
    std::filesystem::path cleaner = directory;
    cleaner += ".clean";
    std::error_code ec;
    if (!std::filesystem::create_directory(cleaner, ec)) {
        // 清的人自己也當掉了（只會發生在清除那一瞬間）：小鎖也一樣過期就清掉，下次再試
        if (isStale(cleaner, staleAfter)) {
            std::filesystem::remove(cleaner, ec);
        }
        return;
    }
    if (isStale(directory, staleAfter)) {
        std::filesystem::remove_all(directory, ec);  // 目錄裡有 owner 檔，要連檔案一起刪
    }
    std::filesystem::remove(cleaner, ec);
}

}  // namespace

namespace {
std::vector<std::shared_ptr<void>>& retired() {
    static std::vector<std::shared_ptr<void>> data;
    return data;
}
// 測試會用多個執行緒模擬好幾個視窗同時重新讀檔，暫存清單要上鎖才不會同時被改壞
std::mutex& retiredMutex() {
    static std::mutex mutex;
    return mutex;
}
}  // namespace

void keepRetired(std::shared_ptr<void> old) {
    const std::lock_guard<std::mutex> guard(retiredMutex());
    retired().push_back(std::move(old));
}

void releaseRetired() {
    std::vector<std::shared_ptr<void>> old;
    {
        const std::lock_guard<std::mutex> guard(retiredMutex());
        old.swap(retired());
    }
    // 舊資料在鎖外面才真的釋放
}

std::filesystem::path lockPathOf(const std::filesystem::path& file) {
    std::filesystem::path directory = file;
    directory += ".lock";
    return directory;
}

std::optional<FileLock> FileLock::acquire(const std::filesystem::path& file, const LockOptions& options) {
    const std::filesystem::path directory = lockPathOf(file);
    std::error_code ec;
    if (directory.has_parent_path()) {
        std::filesystem::create_directories(directory.parent_path(), ec);  // data/ 不存在時先建立
    }
    // 逾時用「累計等了多久」算，不看時鐘：測試換掉 sleep 就能檢查等待，不用真的等
    for (std::chrono::milliseconds waited{0};; waited += options.retryEvery) {
        if (std::filesystem::create_directory(directory, ec)) {
            std::string token = makeToken();
            {
                // 寫不進去也照樣算拿到鎖；放鎖時讀不到識別碼就不刪，交給過期規則清掉
                std::ofstream owner(directory / OWNER_FILE, std::ios::binary | std::ios::trunc);
                owner << token << '\n';
            }
            return FileLock(directory, std::move(token));
        }
        if (isStale(directory, options.staleAfter)) {
            removeStaleLock(directory, options.staleAfter);
            continue;
        }
        if (waited >= options.timeout) {
            return std::nullopt;
        }
        if (options.sleep) {
            options.sleep(options.retryEvery);
        } else {
            std::this_thread::sleep_for(options.retryEvery);
        }
    }
}

FileLock::FileLock(std::filesystem::path directory, std::string token)
    : directory_(std::move(directory)), token_(std::move(token)) {}

FileLock::FileLock(FileLock&& other) noexcept
    : directory_(std::exchange(other.directory_, {})), token_(std::exchange(other.token_, {})) {}

FileLock& FileLock::operator=(FileLock&& other) noexcept {
    if (this != &other) {
        release();
        directory_ = std::exchange(other.directory_, {});
        token_ = std::exchange(other.token_, {});
    }
    return *this;
}

FileLock::~FileLock() { release(); }

void FileLock::release() noexcept {
    if (directory_.empty()) {
        return;
    }
    try {
        // 識別碼不是自己的：這把鎖拿太久被當成過期，已經被別的視窗清掉、重新拿走了，不能刪
        if (!token_.empty() && ownerOf(directory_) == token_) {
            std::error_code ec;
            std::filesystem::remove_all(directory_, ec);
        }
    } catch (...) {
        // 放鎖不能丟例外（解構時呼叫）；刪不掉的鎖之後會被過期規則清掉
    }
    directory_.clear();
    token_.clear();
}

bool writeFileAtomically(const std::filesystem::path& file, const std::string& content) {
    std::filesystem::path temporary = file;
    temporary += ".tmp";
    std::error_code ec;
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output << content;
        output.close();  // 關檔時才真正寫進磁碟，關完再檢查
        if (!output) {
            std::filesystem::remove(temporary, ec);
            return false;
        }
    }
    for (int attempt = 0; attempt < RENAME_RETRIES; ++attempt) {
        std::filesystem::rename(temporary, file, ec);
        if (!ec) {
            return true;
        }
        std::this_thread::sleep_for(RENAME_RETRY_DELAY);
    }
    std::filesystem::remove(temporary, ec);
    return false;
}

std::optional<std::string> readFile(const std::filesystem::path& file) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(file, ec);
    if (ec) {
        return std::nullopt;
    }
    std::ifstream input(file, std::ios::binary);
    if (!input) {
        return std::nullopt;
    }
    std::string content(std::istreambuf_iterator<char>(input), {});
    if (input.bad() || content.size() != size) {
        return std::nullopt;
    }
    return content;
}

}  // namespace common
