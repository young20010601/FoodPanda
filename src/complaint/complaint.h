#ifndef COMPLAINT_COMPLAINT_H
#define COMPLAINT_COMPLAINT_H

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "schedule/schedule.h"

namespace complaint {

// 客訴資料檔的預設位置（相對於執行程式時所在的資料夾）
inline const std::filesystem::path DEFAULT_PATH = "data/complaints.txt";

constexpr std::size_t MAX_TEXT_BYTES = 300;  // 說明、店家回覆的長度上限（UTF-8 位元組，中文一個字 3，約 100 字）
// 沒有指定訂單時的退款上限；有指定訂單時，畫面限制不超過那筆訂單的金額
constexpr int MAX_REFUND = 2000;

enum class Category {
    Food,     // 餐點有問題（異物、不新鮮、做錯）
    Missing,  // 少送、漏送
    Late,     // 送太慢
    Service,  // 服務態度
    Other,
};

enum class Status {
    Pending,   // 待店家處理
    Accepted,  // 店家已處理；有申請退款就代表同意退款
    Rejected,  // 店家駁回
};

struct Complaint {
    int id = 0;
    std::string studentId;
    int orderId = 0;  // 客訴哪一筆訂單；0 代表沒有指定（還沒有訂單模組接上 setOrderSource 時）
    int storeId = 0;  // 客訴哪一家店（menu::catalog() 的店家編號），後台用它找到自己店的客訴
    schedule::Minutes time{};  // 送出的時間（台灣時間）
    Category category = Category::Other;
    std::string description;
    int refund = 0;  // 申請退款金額（新台幣元），0 代表不申請退款；沒有指定訂單時最多 MAX_REFUND
    Status status = Status::Pending;
    std::string reply;  // 店家回覆，待處理時是空的
};

const std::vector<Category>& categories();
// 畫面上的名稱，例如「餐點有問題」，會跟著介面語言切換
std::string categoryName(Category category);
std::string statusName(Status status, int refund);

// 說明、回覆：不可空白、不可含 '|'（資料檔分隔符號）或控制字元（含換行）、不超過 MAX_TEXT_BYTES
bool isValidText(const std::string& text);

class ComplaintStore {
public:
    // 讀入客訴；檔案不存在時建立空檔。格式錯誤的行會略過，回傳略過的行數
    int load(const std::filesystem::path& path);
    // 寫回 load 時的檔案（原子寫入）；寫不進去回傳 false
    bool save() const;
    // 在鎖內重新讀 load 時的檔案，看得到另一個同時開著的程式（前台／後台）剛寫的客訴；
    // 還沒 load、檔案不存在、打不開或搶不到鎖時保留記憶體裡的資料。
    // 檔案有被改過時，之前拿到的 Complaint 指標會失效（沒改過就不動）
    void reload();

    // 新增一筆客訴（id、status、reply 會被忽略，一律是新編號、待處理、沒有回覆）並存檔，回傳新的編號。
    // 學號、店家編號、說明或退款金額不對、指定的訂單已經客訴過，或寫不進資料檔，回傳 0，什麼都不改
    int add(const Complaint& draft);
    const Complaint* find(int id) const;
    // 某筆訂單的客訴，沒有回傳 nullptr（之後一筆訂單只能客訴一次；orderId 是 0 一律回傳 nullptr）
    const Complaint* ofOrder(int orderId) const;
    // 某位顧客的客訴，由新到舊
    std::vector<const Complaint*> of(const std::string& studentId) const;

    // ── 給後台「💵 客訴退款」用（後台由負責的組員接，前台不會呼叫）──

    // 某家店收到的客訴，由新到舊
    std::vector<const Complaint*> ofStore(int storeId) const;
    // 某家店還沒處理的客訴有幾件
    int pendingCount(int storeId) const;
    // 店家處理一筆待處理的客訴：status 只能是 Accepted 或 Rejected，回覆要符合 isValidText。成功並存檔回傳 true
    bool resolve(int id, Status status, const std::string& reply);

private:
    // 呼叫前要先拿到鎖：檔案內容跟上次讀到／寫出的不一樣才重新讀
    void reloadLocked();

    std::filesystem::path path_;
    mutable std::string snapshot_;
    std::vector<Complaint> complaints_;
    int nextId_ = 1;
};

// 全域的客訴資料（registerComplaintFeature 會先讀檔）
ComplaintStore& complaints();

}  // namespace complaint

#endif
