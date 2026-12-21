#include "search/favorites.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "account/account.h"
#include "common/input.h"
#include "common/safe_file.h"
#include "menu/screen.h"
#include "search/search.h"
#include "ui/app.h"
#include "ui/features.h"

namespace search {

namespace {

struct Favorite {
    std::string studentId;
    int storeId = 0;
};

// 「學號<TAB>店家編號」；格式不對回傳 nullopt（那一行原樣保留，不當成收藏）
std::optional<Favorite> parseLine(std::string line) {
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    const std::size_t tab = line.find('\t');
    if (tab == std::string::npos || tab == 0) {
        return std::nullopt;
    }
    const std::optional<int> storeId = common::parseInt(line.substr(tab + 1));
    if (!storeId || *storeId <= 0) {
        return std::nullopt;
    }
    return Favorite{line.substr(0, tab), *storeId};
}

bool sameFavorite(const std::string& line, const std::string& studentId, int storeId) {
    const std::optional<Favorite> favorite = parseLine(line);
    return favorite && favorite->studentId == studentId && favorite->storeId == storeId;
}

// 新增收藏時一次最多列幾家店
constexpr std::size_t MAX_CANDIDATES = 10;

enum class Mode { List, Adding, Removing };

struct FavoritesState {
    Mode mode = Mode::List;
    std::vector<int> candidates;  // Adding：搜尋到、可以加入的店家編號
    std::string keyword;
    bool moreCandidates = false;  // 搜尋到的店超過 MAX_CANDIDATES
    std::string notice;
    bool noticeIsError = false;
};

void setNotice(FavoritesState& state, std::string text, bool isError) {
    state.notice = std::move(text);
    state.noticeIsError = isError;
}

std::string resultNotice(FavoriteResult result, const std::string& storeName, bool adding) {
    switch (result) {
        case FavoriteResult::Done:
            return adding ? ui::t("已收藏「", "Added \"") + storeName + ui::t("」。", "\" to favorites.")
                          : ui::t("已移除「", "Removed \"") + storeName + ui::t("」。", "\" from favorites.");
        case FavoriteResult::AlreadyFavorite:
            return ui::t("「", "\"") + storeName + ui::t("」已經收藏過了。", "\" is already a favorite.");
        case FavoriteResult::NotFavorite:
            return ui::t("「", "\"") + storeName + ui::t("」不在收藏裡。", "\" is not a favorite.");
        case FavoriteResult::SaveFailed: break;
    }
    return ui::t("存檔失敗，請再試一次。", "Could not save. Please try again.");
}

// 這位顧客收藏、而且店家還在目錄裡的店（店家被刪掉的收藏不顯示，也不報錯）
std::vector<const common::Store*> favoriteStores(const std::string& studentId) {
    std::vector<const common::Store*> stores;
    for (const int id : favorites().storesOf(studentId)) {
        if (const common::Store* store = menu::catalog().findStore(id)) {
            stores.push_back(store);
        }
    }
    return stores;
}

// 用 search 找店：店名、種類、商圈或餐點符合的店家，同一家只列一次
void searchCandidates(FavoritesState& state, const std::string& keyword) {
    state.candidates.clear();
    state.moreCandidates = false;
    state.keyword = keyword;
    for (const SearchResult& result : searchStores(menu::catalog().stores(), keyword)) {
        const common::Store* store = menu::catalog().findStore(result.storeName);
        if (store == nullptr ||
            std::find(state.candidates.begin(), state.candidates.end(), store->id) != state.candidates.end()) {
            continue;
        }
        if (state.candidates.size() == MAX_CANDIDATES) {
            state.moreCandidates = true;
            break;
        }
        state.candidates.push_back(store->id);
    }
}

// 店名一行（號碼、圖示、店名，已收藏的標示「已收藏」）和評分、外送費一行，數字跟首頁推薦卡同一個來源
void pushStoreLines(ui::Block& content, const std::string& key, const common::Store& store, const std::string& tag) {
    const ui::StoreCard card = menu::storeCard(store);
    const std::size_t nameWidth = ui::screenWidth() > 24 ? ui::screenWidth() - 24 : 10;
    content.push_back(key + " " + card.icon + " " + ui::paint(ui::fit(card.name, nameWidth), ui::color::BOLD) +
                      (tag.empty() ? "" : "  " + ui::paint(tag, ui::color::GRAY)));
    content.push_back("      " + ui::storeRatingLine(card) + "   " + ui::storeFeeLine(card));
}

ui::Block renderFavorites(ui::Hotkeys& keys, FavoritesState& state, const FavoriteOpener& openStore) {
    const std::string title = "💖 " + ui::t("收藏店家", "Favorites");
    ui::Block content;
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        content.push_back(ui::t("收藏店家要先登入。", "Please log in first."));
        content.push_back("");
        content.push_back(keys.add(ui::opener(ui::Feature::Register)) + " 👤 " + ui::t("登入／註冊", "Log in / Sign up"));
        return ui::box(content, ui::screenWidth(), ui::color::LINE, title);
    }
    const std::string studentId = user->studentId;
    if (!state.notice.empty()) {
        content.push_back(ui::paint(state.notice, state.noticeIsError ? ui::color::RED : ui::color::GREEN));
        content.push_back("");
        state.notice.clear();
    }
    const std::vector<const common::Store*> stores = favoriteStores(studentId);

    if (state.mode == Mode::Adding) {
        content.push_back(ui::t("搜尋「", "Results for \"") + state.keyword + ui::t("」：選號碼加入收藏", "\": pick a number to add"));
        content.push_back("");
        if (state.candidates.empty()) {
            content.push_back(ui::paint(ui::t("找不到符合的店家。", "No matching stores."), ui::color::GRAY));
        }
        for (const int id : state.candidates) {
            const common::Store* store = menu::catalog().findStore(id);
            if (store == nullptr) {
                continue;
            }
            const bool already = favorites().contains(studentId, id);
            const std::string key = keys.add([&state, studentId, id, name = store->name](ui::Io&) {
                const FavoriteResult result = favorites().add(studentId, id);
                setNotice(state, resultNotice(result, name, true), result != FavoriteResult::Done);
                state.mode = Mode::List;
            });
            pushStoreLines(content, key, *store, already ? ui::t("已收藏", "Saved") : "");
        }
        if (state.moreCandidates) {
            content.push_back(ui::paint(ui::t("只列出前 10 家，請輸入更精確的關鍵字。",
                                              "Showing the first 10 stores; try a more specific keyword."),
                                        ui::color::GRAY));
        }
        content.push_back("");
        content.push_back(keys.add([&state](ui::Io&) { state.mode = Mode::List; }) + " " +
                          ui::t("取消，回收藏清單", "Cancel, back to favorites"));
        return ui::box(content, ui::screenWidth(), ui::color::LINE, title);
    }

    if (state.mode == Mode::Removing && stores.empty()) {
        state.mode = Mode::List;
    }
    if (state.mode == Mode::Removing) {
        content.push_back(ui::t("選號碼移除收藏：", "Pick a number to remove:"));
        content.push_back("");
        for (const common::Store* store : stores) {
            const std::string key = keys.add([&state, studentId, id = store->id, name = store->name](ui::Io&) {
                const FavoriteResult result = favorites().remove(studentId, id);
                setNotice(state, resultNotice(result, name, false), result != FavoriteResult::Done);
                state.mode = Mode::List;
            });
            pushStoreLines(content, key, *store, "");
        }
        content.push_back("");
        content.push_back(keys.add([&state](ui::Io&) { state.mode = Mode::List; }) + " " +
                          ui::t("取消，回收藏清單", "Cancel, back to favorites"));
        return ui::box(content, ui::screenWidth(), ui::color::LINE, title);
    }

    // 新增收藏：輸入關鍵字（直接按 Enter 或輸入結束就不搜尋）
    const ui::Action startAdding = [&state](ui::Io& io) {
        const std::optional<std::string> keyword =
            ui::readLine(io, ui::t("輸入店名、種類、商圈或餐點關鍵字 > ", "Store, category, area or dish keyword > "));
        if (!keyword || keyword->find_first_not_of(" \t") == std::string::npos) {
            return;
        }
        searchCandidates(state, *keyword);
        state.mode = Mode::Adding;
    };
    if (stores.empty()) {
        content.push_back(ui::paint(ui::t("還沒有收藏的店家，按 1 新增收藏。", "No favorites yet. Press 1 to add one."),
                                    ui::color::GRAY));
        content.push_back("");
        content.push_back(keys.add(startAdding) + " ➕ " + ui::t("新增收藏", "Add a favorite"));
        return ui::box(content, ui::screenWidth(), ui::color::LINE, title);
    }
    for (const common::Store* store : stores) {
        pushStoreLines(content, keys.add([&openStore, name = store->name](ui::Io& io) { openStore(io, name); }), *store, "");
    }
    content.push_back("");
    // 號碼要依序登記：同一個運算式裡兩次 keys.add 的先後順序 C++ 沒有規定
    const std::string addKey = keys.add(startAdding);
    const std::string removeKey = keys.add([&state](ui::Io&) { state.mode = Mode::Removing; });
    content.push_back(addKey + " ➕ " + ui::t("新增收藏", "Add a favorite") + "    " + removeKey + " ➖ " +
                      ui::t("移除收藏", "Remove a favorite"));
    return ui::box(content, ui::screenWidth(), ui::color::LINE, title);
}

}  // namespace

FavoriteStore::FavoriteStore(std::filesystem::path path) : path_(std::move(path)) {}

bool FavoriteStore::reloadLocked() {
    std::error_code ec;
    if (!std::filesystem::exists(path_, ec)) {
        if (ec) {
            return false;
        }
        lines_.clear();  // 檔案不存在：當作沒有收藏
        return true;
    }
    const std::optional<std::string> text = common::readFile(path_);
    if (!text) {
        return false;
    }
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start < text->size()) {
        std::size_t end = text->find('\n', start);
        if (end == std::string::npos) {
            end = text->size();
        }
        std::string line = text->substr(start, end - start);
        if (!line.empty() && line != "\r") {  // 空行沒有資料，不保留
            lines.push_back(std::move(line));
        }
        start = end + 1;
    }
    lines_ = std::move(lines);
    return true;
}

bool FavoriteStore::refresh() {
    const auto lock = common::FileLock::acquire(path_);
    return lock && reloadLocked();
}

std::string FavoriteStore::serialize() const {
    std::string text;
    for (const std::string& line : lines_) {
        text += line + "\n";
    }
    return text;
}

std::vector<int> FavoriteStore::storesOf(const std::string& studentId) const {
    std::vector<int> ids;
    for (const std::string& line : lines_) {
        const std::optional<Favorite> favorite = parseLine(line);
        if (favorite && favorite->studentId == studentId &&
            std::find(ids.begin(), ids.end(), favorite->storeId) == ids.end()) {
            ids.push_back(favorite->storeId);
        }
    }
    return ids;
}

bool FavoriteStore::contains(const std::string& studentId, int storeId) const {
    return std::any_of(lines_.begin(), lines_.end(),
                       [&](const std::string& line) { return sameFavorite(line, studentId, storeId); });
}

FavoriteResult FavoriteStore::add(const std::string& studentId, int storeId) {
    const auto lock = common::FileLock::acquire(path_);
    if (!lock || !reloadLocked()) {
        return FavoriteResult::SaveFailed;
    }
    if (contains(studentId, storeId)) {  // 用重讀後的資料判斷：另一個視窗剛加的也算
        return FavoriteResult::AlreadyFavorite;
    }
    std::vector<std::string> before = lines_;
    lines_.push_back(studentId + "\t" + std::to_string(storeId));
    if (!common::writeFileAtomically(path_, serialize())) {
        lines_ = std::move(before);
        return FavoriteResult::SaveFailed;
    }
    return FavoriteResult::Done;
}

FavoriteResult FavoriteStore::remove(const std::string& studentId, int storeId) {
    const auto lock = common::FileLock::acquire(path_);
    if (!lock || !reloadLocked()) {
        return FavoriteResult::SaveFailed;
    }
    std::vector<std::string> before = lines_;
    // 只刪這位顧客這家店的行；壞掉的行、別人的收藏都原樣留著
    std::erase_if(lines_, [&](const std::string& line) { return sameFavorite(line, studentId, storeId); });
    if (lines_.size() == before.size()) {
        return FavoriteResult::NotFavorite;
    }
    if (!common::writeFileAtomically(path_, serialize())) {
        lines_ = std::move(before);
        return FavoriteResult::SaveFailed;
    }
    return FavoriteResult::Done;
}

FavoriteStore& favorites() {
    static FavoriteStore store;
    return store;
}

void setFavoritesPath(const std::filesystem::path& path) {
    favorites() = FavoriteStore(path);  // 進入收藏畫面、按 Enter 重新整理時才讀檔
}

void runFavorites(ui::Io& io, const FavoriteOpener& openStore) {
    favorites().refresh();  // 進來時重讀：看得到另一個視窗剛加的收藏
    FavoritesState state;
    ui::runScreen(io, [&state, &openStore](ui::Hotkeys& keys) { return renderFavorites(keys, state, openStore); });
}

void registerFavoritesFeature() {
    // 直接按 Enter 重新整理時重新讀檔：另一個視窗新增、移除的收藏馬上看得到
    ui::addDataRefresher([] { favorites().refresh(); });
    ui::registerFeature(ui::Feature::Favorites, [](ui::Io& io) {
        runFavorites(io, [](ui::Io& inner, const std::string& storeName) {
            ui::openFeature(inner, ui::Feature::Menu, storeName);
        });
    });
}

}  // namespace search
