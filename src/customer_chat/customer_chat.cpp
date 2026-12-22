#include "customer_chat/customer_chat.h"

#include <algorithm>
#include <sstream>

#include "common/input.h"
#include "common/safe_file.h"
#include "pickup/pickup.h"
#include "schedule/schedule.h"

namespace customer_chat {

namespace {

const std::string HEADER = "CUSTOMER_CHAT|1";
constexpr std::size_t FIELD_COUNT = 7;  // M、編號、逐店訂單編號、寄件方、時間、已讀、內容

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

// 用「|」切成 FIELD_COUNT 欄；內容是最後一欄（validate 保證內容裡沒有「|」）
std::optional<std::vector<std::string>> split(const std::string& line) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    while (fields.size() + 1 < FIELD_COUNT) {
        const std::size_t bar = line.find('|', start);
        if (bar == std::string::npos) {
            return std::nullopt;
        }
        fields.push_back(line.substr(start, bar - start));
        start = bar + 1;
    }
    fields.push_back(line.substr(start));
    return fields;
}

// 解析整個資料檔；任何一行格式不對就整份拒絕，避免存檔時把看不懂的資料蓋掉
std::optional<std::vector<Message>> parse(const std::string& content, std::string& error) {
    std::vector<Message> messages;
    if (content.empty()) {
        return messages;
    }
    std::istringstream input(content);
    const std::optional<std::string> header = common::readLine(input);
    if (!header || *header != HEADER) {
        error = "顧客訊息資料檔標題不正確：" + pathStorage().string();
        return std::nullopt;
    }
    int lineNumber = 1;
    while (const std::optional<std::string> line = common::readLine(input)) {
        ++lineNumber;
        if (line->find_first_not_of(" \t") == std::string::npos) {
            continue;  // 空白行略過，手動編輯時多按的 Enter 不算錯
        }
        const std::string where = "顧客訊息資料檔第 " + std::to_string(lineNumber) + " 行";
        const std::optional<std::vector<std::string>> fields = split(*line);
        if (!fields || (*fields)[0] != "M") {
            error = where + "格式不正確，應該是「M|編號|逐店訂單編號|C或S|時間|0或1|內容」";
            return std::nullopt;
        }
        Message message;
        const std::optional<int> id = common::parseInt((*fields)[1]);
        const std::optional<int> storeOrderId = common::parseInt((*fields)[2]);
        if (!id || *id <= 0 || !storeOrderId || *storeOrderId <= 0) {
            error = where + "的編號不正確";
            return std::nullopt;
        }
        message.id = *id;
        message.storeOrderId = *storeOrderId;
        if ((*fields)[3] == "C") {
            message.sender = Sender::Customer;
        } else if ((*fields)[3] == "S") {
            message.sender = Sender::Store;
        } else {
            error = where + "的寄件方要是 C（顧客）或 S（店家）";
            return std::nullopt;
        }
        if (!schedule::parseTime((*fields)[4])) {
            error = where + "的時間不正確，應該是「YYYY-MM-DD HH:MM」";
            return std::nullopt;
        }
        message.time = (*fields)[4];
        if ((*fields)[5] != "0" && (*fields)[5] != "1") {
            error = where + "的已讀欄要是 0 或 1";
            return std::nullopt;
        }
        message.readByOther = (*fields)[5] == "1";
        std::string textError;
        const std::optional<std::string> text = validate((*fields)[6], textError);
        if (!text) {
            error = where + "的內容不正確：" + textError;
            return std::nullopt;
        }
        message.text = *text;
        messages.push_back(std::move(message));
    }
    return messages;
}

std::string serialize(const std::vector<Message>& messages) {
    std::ostringstream output;
    output << HEADER << '\n';
    for (const Message& m : messages) {
        output << "M|" << m.id << '|' << m.storeOrderId << '|' << (m.sender == Sender::Customer ? 'C' : 'S') << '|'
               << m.time << '|' << (m.readByOther ? '1' : '0') << '|' << m.text << '\n';
    }
    return output.str();
}

// 讀檔並解析；檔案不存在時當成沒有訊息
std::optional<std::vector<Message>> readAndParse(std::string& error) {
    const std::filesystem::path& path = pathStorage();
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return std::vector<Message>{};
    }
    const std::optional<std::string> content = common::readFile(path);
    if (!content) {
        error = "無法讀取 " + path.string();
        return std::nullopt;
    }
    return parse(*content, error);
}

// 上鎖 → 重讀 → change 修改 → 原子寫入。change 回傳 false 表示不用存檔（沒改到東西）
template <typename Change>
bool modify(std::string& error, Change change) {
    const std::filesystem::path& path = pathStorage();
    const auto lock = common::FileLock::acquire(path);
    if (!lock) {
        error = "顧客訊息資料正在被另一個視窗使用，存檔失敗，請再試一次。";
        return false;
    }
    // 上鎖後才重讀：另一個視窗剛傳的訊息不會被蓋掉，新編號也在這之後才決定
    std::optional<std::vector<Message>> messages = readAndParse(error);
    if (!messages) {
        return false;
    }
    if (!change(*messages)) {
        return true;
    }
    if (!common::writeFileAtomically(path, serialize(*messages))) {
        error = "無法寫入 " + path.string();
        return false;
    }
    return true;
}

int nextIdOf(const std::vector<Message>& messages) {
    int maxId = 0;
    for (const Message& m : messages) {
        maxId = std::max(maxId, m.id);
    }
    return maxId + 1;
}

// 逐店訂單屬於哪一筆顧客交易（拿學號用）；找不到回傳 nullptr
const customer_orders::OrderRecord* ownerOf(const customer_orders::OrderStore& orders,
                                            const customer_orders::StoreOrder& store) {
    for (const customer_orders::OrderRecord* order : orders.ofStore(store.storeId)) {
        for (const customer_orders::StoreOrder& s : order->stores) {
            if (s.id == store.id) {
                return order;
            }
        }
    }
    return nullptr;
}

// 這家店能傳訊息的逐店訂單：待接單、外送中
std::vector<std::pair<const customer_orders::OrderRecord*, const customer_orders::StoreOrder*>> activeOrders(
    const customer_orders::OrderStore& orders, int storeId) {
    std::vector<std::pair<const customer_orders::OrderRecord*, const customer_orders::StoreOrder*>> result;
    for (const customer_orders::OrderRecord* order : orders.ofStore(storeId)) {
        for (const customer_orders::StoreOrder& store : order->stores) {
            if (store.storeId == storeId && canSend(store)) {
                result.push_back({order, &store});
            }
        }
    }
    return result;
}

void notifyCustomer(const customer_orders::OrderRecord& order, const customer_orders::StoreOrder& store) {
    // 通知只是提醒，存不進去也不影響訊息本身
    pickup::notify(order.studentId, store.storeName,
                   "您的店家訂單 #" + std::to_string(store.id) + "（交易 #" + std::to_string(order.id) + "）有店家新訊息，請到店家訊息查看");
}

// 把訊息切成每行不超過 width 個顯示寬度（中文字寬 2）
ui::Block wrap(const std::string& text, std::size_t width) {
    ui::Block lines;
    std::string current;
    std::size_t i = 0;
    while (i < text.size()) {
        std::size_t len = 1;  // 這個 UTF-8 字元有幾個位元組
        const unsigned char lead = static_cast<unsigned char>(text[i]);
        if (lead >= 0xF0) {
            len = 4;
        } else if (lead >= 0xE0) {
            len = 3;
        } else if (lead >= 0xC0) {
            len = 2;
        }
        const std::string ch = text.substr(i, len);
        if (!current.empty() && ui::displayWidth(current + ch) > width) {
            lines.push_back(current);
            current.clear();
        }
        current += ch;
        i += len;
    }
    if (!current.empty()) {
        lines.push_back(current);
    }
    return lines;
}

Thread makeThread(const customer_orders::OrderRecord* order, const customer_orders::StoreOrder* store,
                  const std::vector<Message>& messages, Sender viewer) {
    Thread thread{order, store, 0, std::nullopt};
    for (const Message& m : messages) {
        if (m.storeOrderId != store->id) {
            continue;
        }
        if (m.sender != viewer && !m.readByOther) {
            ++thread.unread;
        }
        thread.last = m;
    }
    return thread;
}

void sortThreads(std::vector<Thread>& threads) {
    std::sort(threads.begin(), threads.end(), [](const Thread& a, const Thread& b) {
        if ((a.unread > 0) != (b.unread > 0)) {
            return a.unread > 0;
        }
        return a.store->id > b.store->id;
    });
}

// 把 reader 的對方傳來、還沒讀的訊息標成已讀
bool markRead(int storeOrderId, Sender reader, std::string& error) {
    return modify(error, [storeOrderId, reader](std::vector<Message>& messages) {
        bool changed = false;
        for (Message& m : messages) {
            if (m.storeOrderId == storeOrderId && m.sender != reader && !m.readByOther) {
                m.readByOther = true;
                changed = true;
            }
        }
        return changed;
    });
}

// 寫一則新訊息（已經檢查過權限和內容）
bool append(int storeOrderId, Sender sender, const std::string& text, std::string& error) {
    const std::string time = schedule::formatTime(schedule::nowTaipei());
    return modify(error, [&](std::vector<Message>& messages) {
        messages.push_back({nextIdOf(messages), storeOrderId, sender, time, false, text});
        return true;
    });
}

}  // namespace

void setDataPath(const std::filesystem::path& path) {
    pathStorage() = path;
}

const std::filesystem::path& dataPath() {
    return pathStorage();
}

bool ensureDataFile(std::string& error) {
    const std::filesystem::path& path = pathStorage();
    std::error_code ec;
    if (std::filesystem::exists(path, ec)) {
        return true;
    }
    const auto lock = common::FileLock::acquire(path);  // 會順便建立 data/ 資料夾
    if (!lock) {
        error = "顧客訊息資料正在被另一個視窗使用，請再試一次。";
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

std::optional<std::string> validate(const std::string& text, std::string& error) {
    const std::size_t begin = text.find_first_not_of(" \t");
    if (begin == std::string::npos) {
        error = "訊息不能空白";
        return std::nullopt;
    }
    const std::size_t end = text.find_last_not_of(" \t");
    std::string trimmed = text.substr(begin, end - begin + 1);
    for (const char c : trimmed) {
        const unsigned char byte = static_cast<unsigned char>(c);
        if (c == '|') {
            error = "訊息不能含「|」";
            return std::nullopt;
        }
        // 換行、ANSI 跳脫字元等控制字元會弄亂畫面
        if (byte < 0x20 || byte == 0x7F) {
            error = "訊息不能含換行或控制字元";
            return std::nullopt;
        }
    }
    if (charCount(trimmed) > MAX_CHARS) {
        error = "訊息最多 " + std::to_string(MAX_CHARS) + " 個字";
        return std::nullopt;
    }
    return trimmed;
}

std::optional<std::vector<Message>> loadAll(std::string& error) {
    return readAndParse(error);
}

std::vector<Message> messagesOf(const std::vector<Message>& messages, int storeOrderId) {
    std::vector<Message> result;
    for (const Message& m : messages) {
        if (m.storeOrderId == storeOrderId) {
            result.push_back(m);
        }
    }
    return result;
}

bool canSend(const customer_orders::StoreOrder& store) {
    return store.status != customer_orders::OrderStatus::Completed &&
           store.status != customer_orders::OrderStatus::Cancelled;
}

bool sendFromStore(const customer_orders::OrderStore& orders, int storeOrderId, int storeId,
                   const std::string& text, std::string& error) {
    const customer_orders::StoreOrder* store = orders.findStoreOrder(storeOrderId);
    const customer_orders::OrderRecord* order = store ? ownerOf(orders, *store) : nullptr;
    if (store == nullptr || order == nullptr || store->storeId != storeId) {
        error = "找不到這家店的這筆訂單";
        return false;
    }
    if (!canSend(*store)) {
        error = "這筆訂單已完成，不能再傳訊息";
        return false;
    }
    const std::optional<std::string> checked = validate(text, error);
    if (!checked || !append(storeOrderId, Sender::Store, *checked, error)) {
        return false;
    }
    notifyCustomer(*order, *store);
    return true;
}

bool sendFromCustomer(const customer_orders::OrderStore& orders, int storeOrderId, const std::string& studentId,
                      const std::string& text, std::string& error) {
    const customer_orders::StoreOrder* store = orders.findStoreOrder(storeOrderId);
    const customer_orders::OrderRecord* order = store ? ownerOf(orders, *store) : nullptr;
    if (store == nullptr || order == nullptr || order->studentId != studentId) {
        error = "找不到您的這筆訂單";
        return false;
    }
    if (!canSend(*store)) {
        error = "這筆訂單已完成，不能再傳訊息";
        return false;
    }
    const std::optional<std::string> checked = validate(text, error);
    return checked && append(storeOrderId, Sender::Customer, *checked, error);
}

std::optional<int> broadcast(const customer_orders::OrderStore& orders, int storeId, const std::string& text,
                             std::string& error) {
    const std::optional<std::string> checked = validate(text, error);
    if (!checked) {
        return std::nullopt;
    }
    const auto targets = activeOrders(orders, storeId);
    if (targets.empty()) {
        error = "目前沒有進行中的訂單";
        return std::nullopt;
    }
    const std::string time = schedule::formatTime(schedule::nowTaipei());
    // 一次上鎖寫完全部，不會有一半訂單收到、一半沒收到
    const bool saved = modify(error, [&](std::vector<Message>& messages) {
        for (const auto& target : targets) {
            messages.push_back({nextIdOf(messages), target.second->id, Sender::Store, time, false, *checked});
        }
        return true;
    });
    if (!saved) {
        return std::nullopt;
    }
    for (const auto& [order, store] : targets) {
        notifyCustomer(*order, *store);
    }
    return static_cast<int>(targets.size());
}

int activeOrderCount(const customer_orders::OrderStore& orders, int storeId) {
    return static_cast<int>(activeOrders(orders, storeId).size());
}

bool markReadByStore(const customer_orders::OrderStore& orders, int storeOrderId, int storeId, std::string& error) {
    const customer_orders::StoreOrder* store = orders.findStoreOrder(storeOrderId);
    if (store == nullptr || store->storeId != storeId) {
        error = "找不到這家店的這筆訂單";
        return false;
    }
    return markRead(storeOrderId, Sender::Store, error);
}

bool markReadByCustomer(const customer_orders::OrderStore& orders, int storeOrderId, const std::string& studentId,
                        std::string& error) {
    const customer_orders::StoreOrder* store = orders.findStoreOrder(storeOrderId);
    const customer_orders::OrderRecord* order = store ? ownerOf(orders, *store) : nullptr;
    if (order == nullptr || order->studentId != studentId) {
        error = "找不到您的這筆訂單";
        return false;
    }
    return markRead(storeOrderId, Sender::Customer, error);
}

int unreadForStore(const customer_orders::OrderStore& orders, int storeId) {
    std::string error;
    const std::optional<std::vector<Message>> messages = loadAll(error);
    if (!messages) {
        return 0;
    }
    int total = 0;
    for (const Thread& thread : threadsOfStore(orders, storeId, *messages)) {
        total += thread.unread;
    }
    return total;
}

int unreadForCustomer(const customer_orders::OrderStore& orders, const std::string& studentId) {
    std::string error;
    const std::optional<std::vector<Message>> messages = loadAll(error);
    if (!messages) {
        return 0;
    }
    int total = 0;
    for (const Thread& thread : threadsOfCustomer(orders, studentId, *messages)) {
        total += thread.unread;
    }
    return total;
}

std::vector<Thread> threadsOfStore(const customer_orders::OrderStore& orders, int storeId,
                                   const std::vector<Message>& messages) {
    std::vector<Thread> threads;
    for (const customer_orders::OrderRecord* order : orders.ofStore(storeId)) {
        for (const customer_orders::StoreOrder& store : order->stores) {
            if (store.storeId != storeId) {
                continue;
            }
            Thread thread = makeThread(order, &store, messages, Sender::Store);
            if (canSend(store) || thread.last) {
                threads.push_back(std::move(thread));
            }
        }
    }
    sortThreads(threads);
    return threads;
}

std::vector<Thread> threadsOfCustomer(const customer_orders::OrderStore& orders, const std::string& studentId,
                                      const std::vector<Message>& messages) {
    std::vector<Thread> threads;
    for (const customer_orders::OrderRecord* order : orders.of(studentId)) {
        for (const customer_orders::StoreOrder& store : order->stores) {
            Thread thread = makeThread(order, &store, messages, Sender::Customer);
            if (canSend(store) || thread.last) {
                threads.push_back(std::move(thread));
            }
        }
    }
    sortThreads(threads);
    return threads;
}

ui::Block threadLines(const std::vector<Message>& messages, int storeOrderId, Sender viewer, std::size_t width) {
    const std::vector<Message> mine = messagesOf(messages, storeOrderId);
    const std::size_t first = mine.size() > MAX_SHOWN ? mine.size() - MAX_SHOWN : 0;
    const std::size_t bubble = std::max<std::size_t>(width * BUBBLE_PERCENT / 100, 10);
    ui::Block lines;
    for (std::size_t i = first; i < mine.size(); ++i) {
        const Message& m = mine[i];
        const bool own = m.sender == viewer;
        // 時間只顯示「MM-DD HH:MM」，年份在聊天室裡用不到
        const std::string time = m.time.size() > 5 ? m.time.substr(5) : m.time;
        const std::string name = m.sender == Sender::Store ? ui::t("店家", "Store") : ui::t("顧客", "Customer");
        const bool unread = !own && !m.readByOther;
        const std::string header = name + " " + time;
        const ui::Block body = wrap(m.text, bubble);
        if (i != first) {
            lines.push_back("");
        }
        // 自己的訊息前面補空白推到右邊：標題單獨靠右；內容換行後整塊一起靠右，塊裡每行左邊對齊
        const auto padFor = [&](std::size_t shown) { return own && shown < width ? width - shown : 0; };
        const std::size_t headerPad = padFor(ui::displayWidth(header));  // 先用沒上色的文字算寬度
        lines.push_back(std::string(headerPad, ' ') +
                        (unread ? ui::paint("●", ui::color::RED) + " " : "") + ui::paint(header, ui::color::GRAY));
        std::size_t bodyWidth = 0;
        for (const std::string& line : body) {
            bodyWidth = std::max(bodyWidth, ui::displayWidth(line));
        }
        for (const std::string& line : body) {
            lines.push_back(std::string(padFor(bodyWidth), ' ') + line);
        }
    }
    return lines;
}

const std::array<std::string, 3>& templates() {
    static const std::array<std::string, 3> texts{
        "請問備註的細節是？",
        "本店今日休息，造成不便請見諒",
        "這份餐點今日不供應，請問要換成什麼？",
    };
    return texts;
}

}  // namespace customer_chat
