#ifndef RANKING_RANKING_H
#define RANKING_RANKING_H

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "common/user.h"
#include "ui/widgets.h"

namespace ranking {

// 各系累計單數的資料檔（相對於執行程式時所在的資料夾）
inline const std::filesystem::path DEFAULT_PATH = "data/dept_orders.txt";

constexpr int TOP_COUNT = 10;  // 排行榜畫面顯示前幾名

struct Entry {
    std::string department;
    int orders = 0;
    int rank = 0;  // 同單數同名次，例如 1、2、2、4
};

class RankingStore {
public:
    // 讀入各系單數。檔案不存在時建立示範單數。格式錯誤的行略過，回傳略過的行數。
    int load(const std::filesystem::path& path);
    // 寫回 load 時的檔案（原子寫入）；寫不進去回傳 false
    bool save() const;
    // 在鎖內重新讀檔（另一個視窗剛記的訂單）；搶不到鎖或讀不到時沿用手上的資料。有重新讀回傳 true
    bool refresh();

    // 記一筆訂單到 user 的系所並立刻存檔：先上鎖、重新讀檔再加一，兩個視窗同時下單不會少算。
    // 系所不在 account::departments()、搶不到鎖或存檔失敗時回傳 false，單數不變。
    bool recordOrder(const common::User& user);

    int ordersOf(const std::string& department) const;
    // 有單數（大於 0）的系所，依單數由多到少排列；同單數依 account::departments() 的順序
    std::vector<Entry> ranking() const;

private:
    void addDefaults();
    // 呼叫前要先拿到鎖：檔案內容跟上次讀到／寫出的不一樣才重新讀
    bool reloadLocked();

    std::filesystem::path path_;
    mutable std::string snapshot_;
    std::map<std::string, int> counts_;
};

// ── 給其他模組用的全域排行榜 ──

// 讀入資料、把前三名放到首頁，並把「系所排行榜」功能（ui::Feature::DeptRanking）接到介面上。main 一開始呼叫一次。
void registerRankingFeature(const std::filesystem::path& path = DEFAULT_PATH);
// 全域的排行資料（registerRankingFeature 讀入的那一份）
RankingStore& store();
// 送出訂單的模組每成立一筆訂單呼叫一次：該系 +1、存檔、首頁前三名立刻更新
bool recordOrder(const common::User& user);

// 排行榜畫面的內容；me 是目前登入的人（沒登入傳 nullptr），會標出他的系所
ui::Block renderRanking(const RankingStore& data, const common::User* me);

}  // namespace ranking

#endif
