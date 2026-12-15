#ifndef REVIEW_REVIEW_H
#define REVIEW_REVIEW_H

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "schedule/schedule.h"

namespace review {

// 評論資料檔的預設位置（相對於執行程式時所在的資料夾）
inline const std::filesystem::path DEFAULT_PATH = "data/reviews.txt";

constexpr int MIN_STARS = 1;
constexpr int MAX_STARS = 5;
constexpr std::size_t MAX_TEXT_BYTES = 300;  // 評論文字、店家回覆的長度上限（UTF-8 位元組，約 100 個中文字）

// 一則評論：顧客對某筆已完成的店家訂單給星等，可以加文字
struct Review {
    int id = 0;
    std::string studentId;
    std::string nickname;   // 寫評論當下的暱稱，畫面上遮罩顯示
    int storeOrderId = 0;   // customer_orders 的店家訂單編號，一筆只能評一次
    int storeId = 0;
    schedule::Minutes time{};  // 送出的時間（台灣時間）
    int stars = 0;             // 1～5
    std::string text;          // 可以是空的（只給星等）
    std::string reply;         // 店家回覆，沒回覆是空的
};

// 看某家店評論的排序方式
enum class SortOrder {
    Newest,       // 最新的在前
    HighestFirst, // 星等高到低，同星等新的在前
    LowestFirst,  // 星等低到高，同星等新的在前
};

// 某家店的評分摘要
struct Summary {
    int count = 0;     // 評論數
    int average10 = 0; // 平均星等乘以 10（四捨五入），例如 43 代表 4.3；沒有評論是 0
};

// 評論文字、回覆：不可含 '|'（資料檔分隔符號）或控制字元（含換行）、不超過 MAX_TEXT_BYTES。
// allowEmpty 為 true 時空字串也算合法（評論可以只給星等）
bool isValidText(const std::string& text, bool allowEmpty);

// 星等畫成「★★★★☆」
std::string starsText(int stars);

class ReviewStore {
public:
    // 讀入評論；檔案不存在時建立空檔。格式錯誤的行會略過，回傳略過的行數
    int load(const std::filesystem::path& path);
    // 寫回 load 時的檔案（原子寫入）；寫不進去回傳 false
    bool save() const;
    // 在鎖內重新讀檔（另一個視窗剛寫的評論、回覆）；搶不到鎖或讀不到時沿用手上的資料。顯示前呼叫
    void refresh();

    // 新增一則評論（id、reply 會被忽略）並存檔，回傳新的編號。
    // 學號、暱稱、訂單或店家編號、星等、文字不對、這筆店家訂單已經評過，或寫不進資料檔，回傳 0，什麼都不改
    int add(const Review& draft);
    const Review* find(int id) const;
    // 某筆店家訂單的評論，沒有回傳 nullptr
    const Review* ofOrder(int storeOrderId) const;
    // 某位顧客寫的評論，由新到舊
    std::vector<const Review*> of(const std::string& studentId) const;
    // 某家店的評論，依 order 排序
    std::vector<const Review*> ofStore(int storeId, SortOrder order = SortOrder::Newest) const;
    Summary summary(int storeId) const;

    // ── 給後台「回覆評論」用（後台由負責的組員接，前台不會呼叫）──

    // 店家回覆一則評論（可以修改已有的回覆）；回覆不可空白、要符合 isValidText。成功並存檔回傳 true
    bool reply(int id, const std::string& text);

private:
    // 已經 load 過、檔案也讀得到時重新讀檔（add、reply 修改前呼叫，呼叫前要先拿到鎖）。
    // 內容跟上次讀到／寫出的一樣就不動，原本拿到的指標不會失效
    void reloadIfLoaded();

    std::filesystem::path path_;
    mutable std::string snapshot_;
    std::vector<Review> reviews_;
    int nextId_ = 1;
};

// 全域的評論資料（registerReviewFeature 會先讀檔）
ReviewStore& reviews();

}  // namespace review

#endif
