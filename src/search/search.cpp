#include "search/search.h"

namespace search {

namespace {

// 只把英文字母 A～Z 轉小寫；中文的 UTF-8 位元組都大於 127，不會被動到
std::string lowerAscii(std::string_view text) {
    std::string lower(text);
    for (char& c : lower) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return lower;
}

std::string_view trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

}  // namespace

bool matches(std::string_view text, std::string_view keyword) {
    if (keyword.empty()) {
        return false;
    }
    // UTF-8 的設計讓位元組子字串比對不會把一個中文字的後半段誤認成別的字
    return lowerAscii(text).find(lowerAscii(keyword)) != std::string::npos;
}

std::vector<SearchResult> searchStores(const std::vector<common::Store>& stores, std::string_view keyword) {
    const std::string_view key = trim(keyword);
    std::vector<SearchResult> results;
    if (key.empty()) {
        return results;
    }
    for (const auto& store : stores) {
        if (matches(store.name, key)) {
            results.push_back({MatchKind::StoreName, store.name, store.category, store.area, "", 0, false});
        } else if (matches(store.category, key)) {
            results.push_back({MatchKind::StoreCategory, store.name, store.category, store.area, "", 0, false});
        } else if (matches(store.area, key)) {
            results.push_back({MatchKind::StoreArea, store.name, store.category, store.area, "", 0, false});
        }
    }
    for (const auto& store : stores) {
        for (const auto& item : store.items) {
            if (matches(item.name, key)) {
                results.push_back(
                    {MatchKind::Item, store.name, store.category, store.area, item.name, item.price, item.stock == 0});
            }
        }
    }
    return results;
}

std::size_t pageCount(std::size_t total) { return total == 0 ? 1 : (total + PAGE_SIZE - 1) / PAGE_SIZE; }

}  // namespace search
