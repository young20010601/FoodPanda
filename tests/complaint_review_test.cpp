#include <filesystem>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "complaint/complaint.h"
#include "complaint_review/screen.h"
#include "menu/screen.h"
#include "pickup/pickup.h"
#include "ui/widgets.h"

namespace {

constexpr int SHOP = 1;
constexpr int OTHER_SHOP = 2;

// 每個測試用自己的暫存資料夾，跑完刪掉，不會碰到 repo 裡的 data/
class ComplaintReviewTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_complaint_review_" +
                std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        path_ = dir_ / "data" / "complaints.txt";
        store_.load(path_);
        menu::catalog().load(dir_ / "data" / "stores.txt");  // 通知上的店名從菜單查
        pickup::notices().load(dir_ / "data" / "pickups.txt");
        ui::setLang(ui::Lang::Zh);
        ui::setAnimationsEnabled(false);
    }
    void TearDown() override {
        pickup::notices() = pickup::NoticeStore{};  // 全域的通知不要留著已經刪掉的暫存路徑
        std::filesystem::remove_all(dir_);
    }

    // 新增一筆客訴，minute 越大越新；回傳客訴編號
    int addComplaint(int storeId, int minute, int refund = 50, const std::string& text = "便當少一顆滷蛋") {
        complaint::Complaint c;
        c.studentId = "B12902001";
        c.orderId = ++orderId_;
        c.storeId = storeId;
        c.time = schedule::parseTime("2026-12-11 10:" + std::string(minute < 10 ? "0" : "") +
                                     std::to_string(minute))
                     .value();
        c.category = complaint::Category::Missing;
        c.description = text;
        c.refund = refund;
        const int id = store_.add(c);
        EXPECT_GT(id, 0);
        return id;
    }

    std::string run(const std::string& input, std::optional<int> storeId = SHOP) {
        std::istringstream in(input);
        std::ostringstream out;
        ui::Io io{in, out};
        complaint_review::runComplaintReview(io, store_, storeId);
        return out.str();
    }

    complaint::Status status(int id) const { return store_.find(id)->status; }

    std::filesystem::path dir_;
    std::filesystem::path path_;
    complaint::ComplaintStore store_;
    int orderId_ = 0;
};

}  // namespace

TEST_F(ComplaintReviewTest, NeedsStoreLogin) {
    const std::string out = run("\n", std::nullopt);
    EXPECT_NE(out.find("請先登入店家帳號"), std::string::npos);
}

TEST_F(ComplaintReviewTest, NoComplaints) {
    const std::string out = run("0\n");
    EXPECT_NE(out.find("0 件待處理"), std::string::npos);
    EXPECT_NE(out.find("還沒有顧客客訴你的店"), std::string::npos);
}

TEST_F(ComplaintReviewTest, ShowsOnlyOwnStoreWithoutStudentId) {
    addComplaint(SHOP, 1, 30);
    addComplaint(OTHER_SHOP, 2, 77);
    const std::string out = run("0\n");
    EXPECT_NE(out.find("申請退款 $30"), std::string::npos);
    EXPECT_EQ(out.find("$77"), std::string::npos);
    EXPECT_NE(out.find("1 件待處理"), std::string::npos);
    EXPECT_EQ(out.find("B12902001"), std::string::npos);
}

TEST_F(ComplaintReviewTest, AcceptRefundFullFlow) {
    const int id = addComplaint(SHOP, 1, 50);
    // 選第 1 筆 → 同意 → 回覆 → 確認 → 離開
    const std::string out = run("1\n1\n已退款，抱歉\n1\n0\n");
    EXPECT_NE(out.find("便當少一顆滷蛋"), std::string::npos);  // 詳細頁看得到說明
    EXPECT_NE(out.find("同意退款 $50"), std::string::npos);
    EXPECT_NE(out.find("已處理，顧客"), std::string::npos);
    EXPECT_EQ(status(id), complaint::Status::Accepted);
    EXPECT_EQ(store_.find(id)->reply, "已退款，抱歉");
    EXPECT_EQ(store_.pendingCount(SHOP), 0);

    complaint::ComplaintStore reloaded;  // 存進檔案了
    reloaded.load(path_);
    EXPECT_EQ(reloaded.find(id)->status, complaint::Status::Accepted);
}

TEST_F(ComplaintReviewTest, RejectAndNoRefundWording) {
    const int id = addComplaint(SHOP, 1, 0);
    const std::string out = run("1\n2\n已確認餐點無誤\n1\n0\n");
    EXPECT_NE(out.find("不申請退款"), std::string::npos);
    EXPECT_NE(out.find("1 已處理"), std::string::npos);  // 沒申請退款時同意叫「已處理」
    EXPECT_EQ(status(id), complaint::Status::Rejected);
}

TEST_F(ComplaintReviewTest, BadInputsRetry) {
    const int id = addComplaint(SHOP, 1);
    // 選項打錯字、超出範圍，回覆含 |，確認打錯，都要重新輸入
    const std::string out = run("1\nabc\n9\n1\n壞|回覆\n\n好的\n5\n1\n0\n");
    EXPECT_NE(out.find("請輸入 0～2"), std::string::npos);
    EXPECT_NE(out.find("回覆不可空白"), std::string::npos);
    EXPECT_NE(out.find("請輸入 0～1"), std::string::npos);
    EXPECT_EQ(status(id), complaint::Status::Accepted);
    EXPECT_EQ(store_.find(id)->reply, "好的");
}

TEST_F(ComplaintReviewTest, CancelAtEveryStepKeepsPending) {
    const int id = addComplaint(SHOP, 1);
    run("1\n0\n0\n");                // 選項按 0
    run("1\n1\n0\n0\n");             // 回覆按 0
    const std::string out = run("1\n1\n好\n0\n0\n");  // 確認按 0
    EXPECT_NE(out.find("已取消，客訴仍待處理"), std::string::npos);
    EXPECT_EQ(status(id), complaint::Status::Pending);
}

// 處理完馬上通知顧客（🔔）：同意退款、沒申請退款的已處理、駁回各有自己的文字；取消不通知
TEST_F(ComplaintReviewTest, ResolvingNotifiesCustomer) {
    const std::string me = "B12902001";
    struct Case {
        int refund;
        std::string choice;
        std::string message;
    };
    const std::vector<Case> cases = {
        {50, "1", "客訴已同意退款 $50，請到「客訴」看店家回覆"},
        {0, "1", "客訴已處理，請到「客訴」看店家回覆"},
        {50, "2", "客訴已駁回，請到「客訴」看店家回覆"},
    };
    std::size_t sent = 0;
    for (const Case& c : cases) {
        addComplaint(SHOP, static_cast<int>(sent) + 1, c.refund);  // 最新的在最前面，號碼一定是 1
        run("1\n" + c.choice + "\n了解\n0\n0\n");                 // 確認按 0 取消
        EXPECT_EQ(pickup::notices().of(me).size(), sent);
        run("1\n" + c.choice + "\n了解\n1\n0\n");
        ++sent;
        pickup::NoticeStore customer;  // 顧客視窗重新讀檔
        customer.load(dir_ / "data" / "pickups.txt");
        ASSERT_EQ(customer.of(me).size(), sent);
        EXPECT_EQ(customer.of(me).front()->message, c.message);
        EXPECT_EQ(customer.of(me).front()->storeName, menu::catalog().findStore(SHOP)->name);
    }
}

TEST_F(ComplaintReviewTest, ResolvedHasNoActions) {
    const int id = addComplaint(SHOP, 1);
    ASSERT_TRUE(store_.resolve(id, complaint::Status::Rejected, "不符合退款條件"));
    const std::string out = run("1\n\n0\n");
    EXPECT_NE(out.find("店家回覆：不符合退款條件"), std::string::npos);
    EXPECT_EQ(out.find("2 駁回"), std::string::npos);
    EXPECT_EQ(status(id), complaint::Status::Rejected);
}

TEST_F(ComplaintReviewTest, PagesNewestFirst) {
    for (int i = 1; i <= 11; ++i) {
        addComplaint(SHOP, i, 100 + i);  // 最新的是 $111，最舊的是 $101
    }
    // 第一頁有 $111 沒有 $101；按 11 到下一頁看到 $101
    const std::string out = run("11\n0\n");
    const std::size_t firstPageEnd = out.find("第 1 / 2 頁");  // 頁碼在列表下面，之後才是第 2 頁
    ASSERT_NE(firstPageEnd, std::string::npos);
    EXPECT_NE(out.find("第 2 / 2 頁", firstPageEnd), std::string::npos);
    EXPECT_LT(out.find("申請退款 $111"), firstPageEnd);
    EXPECT_NE(out.find("申請退款 $101", firstPageEnd), std::string::npos);
    EXPECT_EQ(out.substr(0, firstPageEnd).find("申請退款 $101"), std::string::npos);
}

TEST_F(ComplaintReviewTest, EofDoesNotHang) {
    addComplaint(SHOP, 1);
    run("");
    run("1\n");
    run("1\n1\n");
    run("1\n1\n好\n");
    SUCCEED();
}

// 店家看客訴詳細頁：號碼標成「店家訂單 #」，跟店家後台、顧客訂單明細同一個號碼
TEST_F(ComplaintReviewTest, DetailLabelsStoreOrderNumber) {
    addComplaint(SHOP, 1);
    const std::string out = run("1\n0\n0\n");
    EXPECT_NE(out.find("店家訂單 #1"), std::string::npos) << out;
}
