#include "complaint/complaint.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>

#include "account/account.h"
#include "common/input.h"
#include "common/safe_file.h"
#include "ui/widgets.h"

namespace complaint {

namespace {

constexpr char SEPARATOR = '|';
constexpr std::size_t FIELD_COUNT = 11;  // C|編號|學號|訂單編號|店家編號|時間|類別|退款|狀態|說明|回覆

// 資料檔裡用英文代號存，畫面上的名稱改了也不影響舊資料
struct CategoryCode {
    Category category;
    const char* code;
};
constexpr CategoryCode CATEGORY_CODES[] = {
    {Category::Food, "food"},       {Category::Missing, "missing"}, {Category::Late, "late"},
    {Category::Service, "service"}, {Category::Other, "other"},
};

struct StatusCode {
    Status status;
    const char* code;
};
constexpr StatusCode STATUS_CODES[] = {
    {Status::Pending, "pending"},
    {Status::Accepted, "accepted"},
    {Status::Rejected, "rejected"},
};

std::string codeOf(Category category) {
    for (const auto& c : CATEGORY_CODES) {
        if (c.category == category) {
            return c.code;
        }
    }
    return "other";
}

std::optional<Category> categoryFromCode(const std::string& code) {
    for (const auto& c : CATEGORY_CODES) {
        if (code == c.code) {
            return c.category;
        }
    }
    return std::nullopt;
}

std::string codeOf(Status status) {
    for (const auto& s : STATUS_CODES) {
        if (s.status == status) {
            return s.code;
        }
    }
    return "pending";
}

std::optional<Status> statusFromCode(const std::string& code) {
    for (const auto& s : STATUS_CODES) {
        if (code == s.code) {
            return s.status;
        }
    }
    return std::nullopt;
}

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream stream(line);
    while (std::getline(stream, field, SEPARATOR)) {
        fields.push_back(field);
    }
    if (!line.empty() && line.back() == SEPARATOR) {
        fields.emplace_back();  // getline 不會回傳最後一個空欄位
    }
    return fields;
}

// 由新到舊；同一分鐘的用編號排，後送出的在前
void newestFirst(std::vector<const Complaint*>& list) {
    std::sort(list.begin(), list.end(), [](const Complaint* a, const Complaint* b) {
        return a->time != b->time ? a->time > b->time : a->id > b->id;
    });
}

}  // namespace

const std::vector<Category>& categories() {
    static const std::vector<Category> list = {Category::Food, Category::Missing, Category::Late, Category::Service,
                                               Category::Other};
    return list;
}

std::string categoryName(Category category) {
    switch (category) {
        case Category::Food: return ui::t("餐點有問題", "Food problem");
        case Category::Missing: return ui::t("少送／漏送", "Missing items");
        case Category::Late: return ui::t("送太慢", "Too late");
        case Category::Service: return ui::t("服務態度", "Service");
        case Category::Other: return ui::t("其他", "Other");
    }
    return ui::t("其他", "Other");
}

std::string statusName(Status status, int refund) {
    switch (status) {
        case Status::Pending: return ui::t("待處理", "Pending");
        case Status::Accepted:
            return refund > 0 ? ui::t("已同意退款", "Refund approved") : ui::t("已處理", "Resolved");
        case Status::Rejected: return ui::t("已駁回", "Rejected");
    }
    return ui::t("待處理", "Pending");
}

bool isValidText(const std::string& text) {
    if (text.empty() || text.size() > MAX_TEXT_BYTES || text.find_first_not_of(' ') == std::string::npos) {
        return false;
    }
    return std::all_of(text.begin(), text.end(), [](char c) {
        const auto byte = static_cast<unsigned char>(c);
        return c != SEPARATOR && byte >= 0x20 && byte != 0x7F;
    });
}

int ComplaintStore::load(const std::filesystem::path& path) {
    path_ = path;
    common::retire(complaints_);  // 畫面可能還拿著舊客訴的指標：留到回首頁才釋放
    complaints_.clear();
    nextId_ = 1;
    snapshot_ = common::readFile(path).value_or("");

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        save();  // 建立空檔；存不進去也沒關係，送出客訴時會再試一次
        return 0;
    }
    std::ifstream file(path);
    int skipped = 0;
    while (const auto line = common::readLine(file)) {
        if (line->empty()) {
            continue;
        }
        const auto f = split(*line);
        if (f.size() == FIELD_COUNT && f[0] == "C") {
            const auto id = common::parseInt(f[1]);
            const auto orderId = common::parseInt(f[3]);
            const auto storeId = common::parseInt(f[4]);
            const auto time = schedule::parseTime(f[5]);
            const auto category = categoryFromCode(f[6]);
            const auto refund = common::parseInt(f[7]);
            const auto status = statusFromCode(f[8]);
            // 待處理的不會有回覆；處理過的一定有回覆
            const bool replyOk = status && (*status == Status::Pending ? f[10].empty() : isValidText(f[10]));
            if (id && *id > 0 && !find(*id) && account::isValidStudentId(f[2]) && orderId && *orderId >= 0 &&
                !ofOrder(*orderId) && storeId && *storeId > 0 && time && category && refund && *refund >= 0 &&
                (*orderId > 0 || *refund <= MAX_REFUND) && status && isValidText(f[9]) && replyOk) {
                complaints_.push_back(
                    {*id, f[2], *orderId, *storeId, *time, *category, f[9], *refund, *status, f[10]});
                nextId_ = std::max(nextId_, *id + 1);
                continue;
            }
        }
        ++skipped;
    }
    return skipped;
}

void ComplaintStore::reloadLocked() {
    if (path_.empty()) {
        return;
    }
    const std::optional<std::string> current = common::readFile(path_);
    if (!current || *current == snapshot_) {
        return;  // 讀不到就保留記憶體資料，否則接著存檔會把其他客訴洗掉；沒被改過也不用重讀
    }
    load(path_);
}

void ComplaintStore::reload() {
    if (path_.empty()) {
        return;
    }
    if (const auto lock = common::FileLock::acquire(path_)) {
        reloadLocked();
    }
}

bool ComplaintStore::save() const {
    if (path_.empty()) {
        return false;
    }
    std::error_code ec;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), ec);
    }
    std::ostringstream file;
    for (const auto& c : complaints_) {
        file << 'C' << SEPARATOR << c.id << SEPARATOR << c.studentId << SEPARATOR << c.orderId << SEPARATOR
             << c.storeId << SEPARATOR
             << schedule::formatTime(c.time) << SEPARATOR << codeOf(c.category) << SEPARATOR << c.refund << SEPARATOR
             << codeOf(c.status) << SEPARATOR << c.description << SEPARATOR << c.reply << '\n';
    }
    // 先寫暫存檔再整個換掉，另一個視窗不會讀到寫一半的檔
    if (!common::writeFileAtomically(path_, file.str())) {
        return false;
    }
    snapshot_ = file.str();
    return true;
}

int ComplaintStore::add(const Complaint& draft) {
    // 前台、後台可能是兩個同時開著的程式：上鎖後讀最新的檔案再改，存檔才不會蓋掉對方剛寫的資料，編號也不重複
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return 0;  // 另一個視窗拿著鎖太久：當成存不進去，什麼都不改
    }
    reloadLocked();
    if (!account::isValidStudentId(draft.studentId) || draft.orderId < 0 || ofOrder(draft.orderId) ||
        draft.storeId <= 0 || !isValidText(draft.description) || draft.refund < 0 ||
        (draft.orderId == 0 && draft.refund > MAX_REFUND)) {
        return 0;
    }
    Complaint c = draft;
    c.id = nextId_;
    c.status = Status::Pending;
    c.reply.clear();
    complaints_.push_back(c);
    if (!save()) {
        complaints_.pop_back();  // 存不進去就不算送出，避免顧客以為店家收到了
        return 0;
    }
    ++nextId_;
    return c.id;
}

const Complaint* ComplaintStore::find(int id) const {
    const auto it = std::find_if(complaints_.begin(), complaints_.end(), [id](const Complaint& c) { return c.id == id; });
    return it == complaints_.end() ? nullptr : &*it;
}

const Complaint* ComplaintStore::ofOrder(int orderId) const {
    if (orderId == 0) {
        return nullptr;  // 0 代表沒有指定訂單
    }
    const auto it = std::find_if(complaints_.begin(), complaints_.end(),
                                 [orderId](const Complaint& c) { return c.orderId == orderId; });
    return it == complaints_.end() ? nullptr : &*it;
}

std::vector<const Complaint*> ComplaintStore::of(const std::string& studentId) const {
    std::vector<const Complaint*> result;
    for (const auto& c : complaints_) {
        if (c.studentId == studentId) {
            result.push_back(&c);
        }
    }
    newestFirst(result);
    return result;
}

std::vector<const Complaint*> ComplaintStore::ofStore(int storeId) const {
    std::vector<const Complaint*> result;
    for (const auto& c : complaints_) {
        if (c.storeId == storeId) {
            result.push_back(&c);
        }
    }
    newestFirst(result);
    return result;
}

int ComplaintStore::pendingCount(int storeId) const {
    return static_cast<int>(std::count_if(complaints_.begin(), complaints_.end(), [storeId](const Complaint& c) {
        return c.storeId == storeId && c.status == Status::Pending;
    }));
}

bool ComplaintStore::resolve(int id, Status status, const std::string& reply) {
    if (status == Status::Pending || !isValidText(reply)) {
        return false;
    }
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return false;
    }
    reloadLocked();
    const auto it = std::find_if(complaints_.begin(), complaints_.end(), [id](const Complaint& c) { return c.id == id; });
    if (it == complaints_.end() || it->status != Status::Pending) {
        return false;
    }
    const Complaint before = *it;
    it->status = status;
    it->reply = reply;
    if (!save()) {
        *it = before;
        return false;
    }
    return true;
}

ComplaintStore& complaints() {
    static ComplaintStore data;
    return data;
}

}  // namespace complaint
