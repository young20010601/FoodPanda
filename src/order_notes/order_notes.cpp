#include "order_notes/order_notes.h"

#include <algorithm>
#include <sstream>

#include "common/input.h"
#include "common/safe_file.h"

namespace order_notes {

namespace {

const std::string HEADER = "ORDER_NOTES|1";

std::filesystem::path& pathStorage() {
    static std::filesystem::path path = DEFAULT_PATH;
    return path;
}

// UTF-8 字元數：只算每個字元的第一個位元組（後續位元組是 10xxxxxx）
std::size_t charCount(const std::string& text) {
    std::size_t count = 0;
    for (const char c : text) {
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) {
            ++count;
        }
    }
    return count;
}

// 解析整個資料檔；任何一行格式不對就整份拒絕，避免存檔時把看不懂的資料蓋掉
std::optional<std::map<int, std::string>> parse(const std::string& content, std::string& error) {
    std::map<int, std::string> notes;
    if (content.empty()) {
        return notes;
    }
    std::istringstream input(content);
    const std::optional<std::string> header = common::readLine(input);
    if (!header || *header != HEADER) {
        error = "訂單備註資料檔標題不正確：" + pathStorage().string();
        return std::nullopt;
    }
    int lineNumber = 1;
    while (const std::optional<std::string> line = common::readLine(input)) {
        ++lineNumber;
        if (line->find_first_not_of(" \t") == std::string::npos) {
            continue;  // 空白行略過，手動編輯時多按的 Enter 不算錯
        }
        const std::string where = "訂單備註資料檔第 " + std::to_string(lineNumber) + " 行";
        const std::size_t first = line->find('|');
        const std::size_t second = first == std::string::npos ? first : line->find('|', first + 1);
        if (second == std::string::npos || line->substr(0, first) != "N") {
            error = where + "格式不正確，應該是「N|逐店訂單編號|備註」";
            return std::nullopt;
        }
        const std::optional<int> id = common::parseInt(line->substr(first + 1, second - first - 1));
        if (!id || *id <= 0) {
            error = where + "的逐店訂單編號不正確";
            return std::nullopt;
        }
        std::string noteError;
        const std::optional<std::string> note = validate(line->substr(second + 1), noteError);
        if (!note || note->empty()) {
            error = where + "的備註不正確" + (noteError.empty() ? "" : "：" + noteError);
            return std::nullopt;
        }
        notes[*id] = *note;  // 同一個編號出現兩次時以後面那行為準
    }
    return notes;
}

std::string serialize(const std::map<int, std::string>& notes) {
    std::ostringstream output;
    output << HEADER << '\n';
    for (const auto& [id, note] : notes) {
        output << "N|" << id << '|' << note << '\n';
    }
    return output.str();
}

// 讀檔並解析；檔案不存在時當成沒有備註
std::optional<std::map<int, std::string>> readAndParse(std::string& error) {
    const std::filesystem::path& path = pathStorage();
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return std::map<int, std::string>{};
    }
    const std::optional<std::string> content = common::readFile(path);
    if (!content) {
        error = "無法讀取 " + path.string();
        return std::nullopt;
    }
    return parse(*content, error);
}

}  // namespace

void setDataPath(const std::filesystem::path& path) {
    pathStorage() = path;
}

const std::filesystem::path& dataPath() {
    return pathStorage();
}

std::optional<std::string> validate(const std::string& text, std::string& error) {
    const std::size_t begin = text.find_first_not_of(" \t");
    if (begin == std::string::npos) {
        return std::string{};
    }
    const std::size_t end = text.find_last_not_of(" \t");
    std::string trimmed = text.substr(begin, end - begin + 1);
    for (const char c : trimmed) {
        const unsigned char byte = static_cast<unsigned char>(c);
        if (c == '|') {
            error = "備註不能含「|」";
            return std::nullopt;
        }
        // 換行、ANSI 跳脫字元等控制字元會弄亂後台畫面
        if (byte < 0x20 || byte == 0x7F) {
            error = "備註不能含換行或控制字元";
            return std::nullopt;
        }
    }
    if (charCount(trimmed) > MAX_CHARS) {
        error = "備註最多 " + std::to_string(MAX_CHARS) + " 個字";
        return std::nullopt;
    }
    return trimmed;
}

bool save(int storeOrderId, const std::string& text, std::string& error) {
    if (storeOrderId <= 0) {
        error = "逐店訂單編號不正確";
        return false;
    }
    const std::optional<std::string> note = validate(text, error);
    if (!note) {
        return false;
    }
    const std::filesystem::path& path = pathStorage();
    const auto lock = common::FileLock::acquire(path);
    if (!lock) {
        error = "訂單備註資料正在被另一個視窗使用，存檔失敗，請再試一次。";
        return false;
    }
    // 上鎖後才重讀：另一個視窗剛存的備註不會被蓋掉
    std::optional<std::map<int, std::string>> notes = readAndParse(error);
    if (!notes) {
        return false;
    }
    if (note->empty()) {
        notes->erase(storeOrderId);
    } else {
        (*notes)[storeOrderId] = *note;
    }
    if (!common::writeFileAtomically(path, serialize(*notes))) {
        error = "無法寫入 " + path.string();
        return false;
    }
    return true;
}

std::optional<std::map<int, std::string>> loadAll(std::string& error) {
    return readAndParse(error);
}

std::string noteOf(int storeOrderId) {
    std::string error;
    const std::optional<std::map<int, std::string>> notes = readAndParse(error);
    if (!notes) {
        return "";
    }
    const auto found = notes->find(storeOrderId);
    return found == notes->end() ? "" : found->second;
}

bool ensureDataFile(std::string& error) {
    const std::filesystem::path& path = pathStorage();
    std::error_code ec;
    if (std::filesystem::exists(path, ec)) {
        return true;
    }
    const auto lock = common::FileLock::acquire(path);  // 會順便建立 data/ 資料夾
    if (!lock) {
        error = "訂單備註資料正在被另一個視窗使用，請再試一次。";
        return false;
    }
    if (std::filesystem::exists(path, ec)) {
        return true;  // 等鎖的時候另一個視窗已經建好了
    }
    if (!common::writeFileAtomically(path, HEADER + "\n")) {
        error = "無法建立 " + path.string();
        return false;
    }
    return true;
}

std::vector<NoteEntry> activeNotes(const customer_orders::OrderStore& orders, int storeId,
                                   const std::map<int, std::string>& notes) {
    std::vector<NoteEntry> result;
    for (const customer_orders::OrderRecord* order : orders.ofStore(storeId)) {
        for (const customer_orders::StoreOrder& store : order->stores) {
            if (store.storeId != storeId || store.status == customer_orders::OrderStatus::Completed ||
                store.status == customer_orders::OrderStatus::Cancelled) {
                continue;
            }
            const auto found = notes.find(store.id);
            if (found != notes.end()) {
                result.push_back({order, &store, found->second});
            }
        }
    }
    std::sort(result.begin(), result.end(),
              [](const NoteEntry& a, const NoteEntry& b) { return a.store->id > b.store->id; });
    return result;
}

}  // namespace order_notes
