#ifndef COMMON_SAFE_FILE_H
#define COMMON_SAFE_FILE_H

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace common {

// 兩個程式（例如顧客一個視窗、店家一個視窗）同時讀寫同一個資料檔時用的工具，只用標準函式庫。
// 用法：修改資料一律「上鎖 → 重新讀檔 → 修改 → writeFileAtomically → 解鎖（鎖離開範圍自動放掉）」；
// 顯示前也在鎖內重新讀檔。鎖只包住讀寫檔那一下，絕不在等使用者輸入時拿著鎖。

struct LockOptions {
    // 搶不到鎖時最多等多久
    std::chrono::milliseconds timeout{8000};
    // 鎖目錄超過這麼久沒更新，就當成程式當掉（例如直接按視窗的 X）留下的，自動清掉
    std::chrono::milliseconds staleAfter{5000};
    // 搶不到時每隔多久再試一次
    std::chrono::milliseconds retryEvery{20};
    // 等待的方式；沒設定時用 std::this_thread::sleep_for。測試換成假的，記下等了多久、不用真的等
    std::function<void(std::chrono::milliseconds)> sleep;
};

// 資料檔的鎖：用 create_directory 建立「資料檔名.lock」目錄，建得起來就是拿到鎖（建目錄是原子的，
// 兩個程式不會同時建成功）。拿到後在目錄裡寫一個只屬於這次的識別碼（owner 檔）；
// 離開範圍（包含丟例外）時先確認識別碼還是自己的才刪目錄：拿太久被當成過期、被別的視窗接手時，不會刪到別人的鎖。
// 只能搬移，不能複製。
class FileLock {
public:
    // 搶 file 的鎖；累計等了 timeout 還搶不到就回傳 std::nullopt（呼叫端當成存檔失敗，資料不動）
    static std::optional<FileLock> acquire(const std::filesystem::path& file, const LockOptions& options = {});

    FileLock(FileLock&& other) noexcept;
    FileLock& operator=(FileLock&& other) noexcept;
    FileLock(const FileLock&) = delete;
    FileLock& operator=(const FileLock&) = delete;
    ~FileLock();

private:
    FileLock(std::filesystem::path directory, std::string token);
    void release() noexcept;

    std::filesystem::path directory_;
    std::string token_;  // 寫在鎖目錄 owner 檔裡的識別碼
};

// file 的鎖目錄路徑：「資料檔名.lock」，例如 data/reviews.txt.lock
std::filesystem::path lockPathOf(const std::filesystem::path& file);

// 原子寫入：先寫到「資料檔名.tmp」，flush、關檔確認沒出錯後，用 rename 蓋過原檔。
// 別的程式讀檔時只會讀到完整的舊檔或完整的新檔，不會讀到寫一半的檔。
// rename 失敗（Windows 上別的程式剛好開著這個檔）會短暫重試；最後還是失敗就刪掉 .tmp、回傳 false，原檔不動。
bool writeFileAtomically(const std::filesystem::path& file, const std::string& content);

// 把整個檔讀成字串（原樣，不轉換換行）。檔案不存在、讀失敗，或讀到的長度跟檔案大小不同
// （讀的同時被改了）都回傳 std::nullopt，不會把讀到一半的內容當成正確資料。
// 各模組用它記住上次讀到的內容：重新讀檔時內容沒變就不動記憶體裡的資料，原本拿到的指標也不會失效
std::optional<std::string> readFile(const std::filesystem::path& file);

// 重新讀檔時，換下來的舊資料先留著、不要馬上釋放：畫面（或外層畫面）手上可能還拿著指向舊資料的指標，
// 直接按 Enter 重新整理後回到外層畫面也不會讀到已經釋放的記憶體。ui 在畫首頁之前（沒有任何畫面拿著指標）
// 呼叫 releaseRetired 一次放掉。用法：重新讀檔成功、換掉資料之前呼叫 retire(orders_)
void keepRetired(std::shared_ptr<void> old);
void releaseRetired();
// 把 data 搬進保留區（容器搬移後元素的位址不變），data 變成空的
template <typename T>
void retire(T& data) {
    keepRetired(std::make_shared<T>(std::move(data)));
}

}  // namespace common

#endif
