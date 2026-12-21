#include <filesystem>
#include <optional>
#include <sstream>
#include <string>

#include <gtest/gtest.h>

#include "menu/screen.h"
#include "pickup/pickup.h"
#include "review/review.h"
#include "review_reply/screen.h"
#include "ui/widgets.h"

namespace {

constexpr int SHOP = 1;
constexpr int OTHER_SHOP = 2;

// 每個測試用自己的暫存資料夾，跑完刪掉，不會碰到 repo 裡的 data/
class ReviewReplyTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_review_reply_" +
                std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        path_ = dir_ / "data" / "reviews.txt";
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

    // 新增一則評論，minute 越大越新；回傳評論編號
    int addReview(int storeId, int minute, const std::string& text = "好吃") {
        review::Review r;
        r.studentId = "B12902001";
        r.nickname = "張無忌";
        r.storeOrderId = ++orderId_;
        r.storeId = storeId;
        r.time = schedule::parseTime("2026-12-11 10:" + std::string(minute < 10 ? "0" : "") +
                                     std::to_string(minute))
                     .value();
        r.stars = 4;
        r.text = text;
        const int id = store_.add(r);
        EXPECT_GT(id, 0);
        return id;
    }

    std::string run(const std::string& input, std::optional<int> storeId = SHOP) {
        std::istringstream in(input);
        std::ostringstream out;
        ui::Io io{in, out};
        review_reply::runReviewReply(io, store_, storeId);
        return out.str();
    }

    std::string reply(int id) const { return store_.find(id)->reply; }

    std::filesystem::path dir_;
    std::filesystem::path path_;
    review::ReviewStore store_;
    int orderId_ = 0;
};

}  // namespace

TEST_F(ReviewReplyTest, NoReviews) {
    const std::string out = run("0\n");
    EXPECT_NE(out.find("尚無評論"), std::string::npos);
    EXPECT_NE(out.find("還沒有顧客評論你的店"), std::string::npos);
}

TEST_F(ReviewReplyTest, ShowsOnlyOwnStoreWithFullNicknameAndNoStudentId) {
    addReview(SHOP, 1, "我家的評論");
    addReview(OTHER_SHOP, 2, "別家的評論");
    const std::string out = run("0\n");
    EXPECT_NE(out.find("我家的評論"), std::string::npos);
    EXPECT_EQ(out.find("別家的評論"), std::string::npos);
    EXPECT_NE(out.find("張無忌"), std::string::npos);
    EXPECT_EQ(out.find("B12902001"), std::string::npos);
    EXPECT_NE(out.find("4.0 ★ · 1 則評論 · 1 則待回覆"), std::string::npos);
    EXPECT_NE(out.find("未回覆"), std::string::npos);
}

TEST_F(ReviewReplyTest, ReplySavesToFile) {
    const int id = addReview(SHOP, 1);
    const std::string out = run("1\n謝謝光臨\n0\n");
    EXPECT_EQ(reply(id), "謝謝光臨");
    EXPECT_NE(out.find("已回覆"), std::string::npos);
    EXPECT_NE(out.find("店家回覆：謝謝光臨"), std::string::npos);

    review::ReviewStore reloaded;
    reloaded.load(path_);
    EXPECT_EQ(reloaded.find(id)->reply, "謝謝光臨");
    EXPECT_EQ(review_reply::pendingCount(reloaded, SHOP), 0);
}

TEST_F(ReviewReplyTest, EditExistingReply) {
    const int id = addReview(SHOP, 1);
    ASSERT_TRUE(store_.reply(id, "舊回覆"));
    const std::string out = run("1\n新回覆\n0\n");
    EXPECT_NE(out.find("修改回覆"), std::string::npos);
    EXPECT_EQ(reply(id), "新回覆");
}

TEST_F(ReviewReplyTest, InvalidReplyAsksAgain) {
    const int id = addReview(SHOP, 1);
    const std::string tooLong(review::MAX_TEXT_BYTES + 1, 'a');
    const std::string out = run("1\n   \na|b\n" + tooLong + "\n好的\n0\n");
    EXPECT_EQ(reply(id), "好的");
    std::size_t errors = 0;
    for (auto pos = out.find("請重新輸入"); pos != std::string::npos; pos = out.find("請重新輸入", pos + 1)) {
        ++errors;
    }
    EXPECT_EQ(errors, 3u);
}

TEST_F(ReviewReplyTest, SaveFailureShowsRedAndKeepsReply) {
    const int id = addReview(SHOP, 1);
    // 資料檔換成同名資料夾，存檔一定失敗
    std::filesystem::remove(path_);
    std::filesystem::create_directory(path_);
    const std::string out = run("1\n謝謝\n0\n");
    EXPECT_EQ(reply(id), "");
    EXPECT_NE(out.find(ui::paint("回覆存檔失敗，請稍後再試。", ui::color::RED)), std::string::npos);
    EXPECT_EQ(out.find("顧客在前台馬上看得到"), std::string::npos);
    EXPECT_TRUE(pickup::notices().of("B12902001").empty());  // 沒存成功就不通知
}

// 回覆存好馬上通知顧客（🔔）：第一次回覆和修改回覆文字不同；取消、內容沒變都不通知
TEST_F(ReviewReplyTest, ReplyNotifiesCustomer) {
    const std::string me = "B12902001";
    addReview(SHOP, 1);
    run("1\n0\n0\n");
    EXPECT_TRUE(pickup::notices().of(me).empty());

    run("1\n謝謝光臨\n0\n");
    ASSERT_EQ(pickup::notices().of(me).size(), 1U);
    EXPECT_EQ(pickup::notices().of(me).front()->message, "店家回覆了您的評論，請到「評論」查看");
    EXPECT_EQ(pickup::notices().of(me).front()->storeName, menu::catalog().findStore(SHOP)->name);

    run("1\n謝謝光臨\n0\n");
    EXPECT_EQ(pickup::notices().of(me).size(), 1U);

    run("1\n謝謝，歡迎再來\n0\n");
    pickup::NoticeStore customer;  // 顧客視窗重新讀檔
    customer.load(dir_ / "data" / "pickups.txt");
    ASSERT_EQ(customer.of(me).size(), 2U);
    EXPECT_EQ(customer.of(me).front()->message, "店家修改了評論回覆，請到「評論」查看");
}

TEST_F(ReviewReplyTest, CancelKeepsReply) {
    const int id = addReview(SHOP, 1);
    const std::string out = run("1\n0\n0\n");
    EXPECT_EQ(reply(id), "");
    EXPECT_NE(out.find("已取消回覆"), std::string::npos);
}

TEST_F(ReviewReplyTest, PagesTenReviewsAtATime) {
    for (int minute = 1; minute <= 12; ++minute) {
        addReview(SHOP, minute, "第" + std::to_string(minute) + "則");
    }
    // 第 1 頁是最新的 10 則（12～3），11 是下一頁；第 2 頁是 2、1，按 2 回覆最舊的那則
    const std::string out = run("11\n2\n最舊的回覆\n0\n");
    EXPECT_NE(out.find("第 1 / 2 頁"), std::string::npos);
    EXPECT_NE(out.find("第 2 / 2 頁"), std::string::npos);
    EXPECT_EQ(reply(1), "最舊的回覆");
    EXPECT_EQ(review_reply::pendingCount(store_, SHOP), 11);
}

TEST_F(ReviewReplyTest, EofDoesNotHang) {
    const int id = addReview(SHOP, 1);
    for (const std::string input : {"", "1\n", "1\na|b\n", "abc\n", "99\n"}) {
        run(input);
        EXPECT_EQ(reply(id), "") << input;
    }
}

TEST_F(ReviewReplyTest, NotLoggedIn) {
    EXPECT_NE(run("\n", std::nullopt).find("請先登入店家帳號"), std::string::npos);
}

TEST_F(ReviewReplyTest, PendingCountOnlyOwnUnreplied) {
    const int replied = addReview(SHOP, 1);
    addReview(SHOP, 2);
    addReview(OTHER_SHOP, 3);
    ASSERT_TRUE(store_.reply(replied, "謝謝"));
    EXPECT_EQ(review_reply::pendingCount(store_, SHOP), 1);
    EXPECT_EQ(review_reply::pendingCount(store_, OTHER_SHOP), 1);
    EXPECT_EQ(review_reply::pendingCount(store_, 99), 0);
}
