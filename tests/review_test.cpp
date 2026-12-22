#include <atomic>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <set>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "account/account.h"
#include "common/safe_file.h"
#include "customer_orders/customer_orders.h"
#include "menu/menu.h"
#include "review/review.h"
#include "review/screen.h"
#include "ui/widgets.h"

namespace {

schedule::Minutes at(const std::string& text) {
    const auto time = schedule::parseTime(text);
    EXPECT_TRUE(time.has_value()) << text;
    return time.value_or(schedule::Minutes{});
}

const std::string NOW = "2026-12-11 12:00";
const common::User ME{"B12902001", "張無忌", "資工系"};

// 一則評論草稿：店家訂單 storeOrderId、店家 storeId
review::Review draft(int storeOrderId, int storeId, int stars, const std::string& time = NOW) {
    review::Review r;
    r.studentId = ME.studentId;
    r.nickname = ME.nickname;
    r.storeOrderId = storeOrderId;
    r.storeId = storeId;
    r.time = at(time);
    r.stars = stars;
    r.text = "好吃";
    return r;
}

// 每個測試用自己的暫存資料夾，跑完刪掉，不會碰到 repo 裡的 data/
class ReviewFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_review_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        path_ = dir_ / "data" / "reviews.txt";
        catalog_.load(dir_ / "data" / "stores.txt");
        std::string error;
        EXPECT_TRUE(orders_.load(dir_ / "data" / "customer_orders.txt", error)) << error;
        store_.load(path_);
        shop_ = catalog_.storesIn(menu::categories().front()).front();
        ui::setLang(ui::Lang::Zh);
        account::logout();
    }
    void TearDown() override {
        account::logout();
        ui::setLang(ui::Lang::Zh);
        std::filesystem::remove_all(dir_);
    }

    void writeFile(const std::string& content) {
        std::filesystem::create_directories(path_.parent_path());
        std::ofstream(path_) << content;
    }

    // 我在 shop_ 下一筆 $total 的訂單，completed 為 true 時確認收餐；回傳店家訂單編號
    int addOrder(int total, bool completed) {
        customer_orders::OrderRecord order;
        order.studentId = ME.studentId;
        order.orderedAt = "2026-12-11 11:30";
        order.paymentMethod = payment::PaymentMethod::Cash;
        order.itemSubtotal = total;
        order.totalPaid = total;
        customer_orders::StoreOrder s;
        s.storeId = shop_->id;
        s.storeName = shop_->name;
        s.itemSubtotal = total;
        s.totalPaid = total;
        s.items.push_back({101, "招牌便當", total, 1});
        order.stores.push_back(std::move(s));
        std::string error;
        const auto id = orders_.add(std::move(order), error);
        EXPECT_TRUE(id.has_value()) << error;
        const int storeOrderId = orders_.find(*id)->stores.front().id;
        if (completed) {
            EXPECT_TRUE(orders_.markDelivering(storeOrderId, shop_->id, error)) << error;  // 店家先接單才能確認收餐
            EXPECT_TRUE(orders_.markCompleted(storeOrderId, ME.studentId, error)) << error;
        }
        return storeOrderId;
    }

    std::string run(const std::string& input) {
        std::istringstream in(input);
        std::ostringstream out;
        ui::Io io{in, out};
        review::runReviews(io, store_, orders_, catalog_, [] { return at(NOW); });
        return out.str();
    }

    std::filesystem::path dir_;
    std::filesystem::path path_;
    menu::StoreCatalog catalog_;
    customer_orders::OrderStore orders_;
    review::ReviewStore store_;
    const common::Store* shop_ = nullptr;
};

}  // namespace

TEST(ReviewTextTest, ValidatesAndDrawsStars) {
    EXPECT_TRUE(review::isValidText("好吃", false));
    EXPECT_TRUE(review::isValidText("", true));  // 可以只給星等
    EXPECT_FALSE(review::isValidText("", false));
    EXPECT_FALSE(review::isValidText("   ", true));
    EXPECT_FALSE(review::isValidText("a|b", true));
    EXPECT_FALSE(review::isValidText("a\nb", true));
    EXPECT_TRUE(review::isValidText(std::string(300, 'a'), true));
    EXPECT_FALSE(review::isValidText(std::string(301, 'a'), true));
    EXPECT_EQ(review::starsText(4), "★★★★☆");
    EXPECT_EQ(review::starsText(1), "★☆☆☆☆");
}

TEST_F(ReviewFileTest, AddValidatesAndOnePerOrder) {
    EXPECT_TRUE(std::filesystem::exists(path_));  // load 時建立空檔
    EXPECT_EQ(store_.add(draft(1, 1, 0)), 0);     // 星等 0
    EXPECT_EQ(store_.add(draft(1, 1, 6)), 0);     // 星等 6
    EXPECT_EQ(store_.add(draft(0, 1, 5)), 0);     // 沒有訂單
    EXPECT_EQ(store_.add(draft(1, 0, 5)), 0);     // 沒有店家
    review::Review bad = draft(1, 1, 5);
    bad.studentId = "XYZ";
    EXPECT_EQ(store_.add(bad), 0);
    bad = draft(1, 1, 5);
    bad.text = "a|b";
    EXPECT_EQ(store_.add(bad), 0);

    review::Review ok = draft(1, 1, 5);
    ok.reply = "假回覆";  // 會被忽略
    ASSERT_EQ(store_.add(ok), 1);
    EXPECT_TRUE(store_.find(1)->reply.empty());
    EXPECT_EQ(store_.add(draft(1, 1, 3)), 0);  // 同一筆訂單不能評兩次
    review::Review starsOnly = draft(2, 1, 3);
    starsOnly.text = "";
    EXPECT_EQ(store_.add(starsOnly), 2);

    review::ReviewStore unloaded;  // 沒有 load，寫不進去就不算送出
    EXPECT_EQ(unloaded.add(draft(9, 1, 5)), 0);
    EXPECT_EQ(unloaded.find(1), nullptr);
}

TEST_F(ReviewFileTest, SortSummaryReplyAndReload) {
    store_.add(draft(1, 1, 3, "2026-12-11 10:00"));
    store_.add(draft(2, 1, 5, "2026-12-11 09:00"));
    store_.add(draft(3, 1, 4, "2026-12-11 11:00"));
    store_.add(draft(4, 2, 1));  // 別家店

    auto list = store_.ofStore(1);
    ASSERT_EQ(list.size(), 3u);
    EXPECT_EQ(list[0]->stars, 4);  // 最新的在前
    EXPECT_EQ(list[2]->stars, 5);
    list = store_.ofStore(1, review::SortOrder::HighestFirst);
    EXPECT_EQ(list[0]->stars, 5);
    EXPECT_EQ(list[2]->stars, 3);
    list = store_.ofStore(1, review::SortOrder::LowestFirst);
    EXPECT_EQ(list[0]->stars, 3);
    EXPECT_EQ(list[2]->stars, 5);

    EXPECT_EQ(store_.summary(1).count, 3);
    EXPECT_EQ(store_.summary(1).average10, 40);  // (3+5+4)/3 = 4.0
    store_.add(draft(5, 1, 4));
    EXPECT_EQ(store_.summary(1).average10, 40);  // 16/4 = 4.0
    store_.add(draft(6, 1, 5));
    EXPECT_EQ(store_.summary(1).average10, 42);  // 21/5 = 4.2
    store_.add(draft(7, 3, 4));
    store_.add(draft(8, 3, 5));
    store_.add(draft(9, 3, 5));
    EXPECT_EQ(store_.summary(3).average10, 47);  // 14/3 = 4.666… 四捨五入
    EXPECT_EQ(store_.summary(99).count, 0);
    EXPECT_EQ(store_.summary(99).average10, 0);

    EXPECT_FALSE(store_.reply(1, ""));  // 回覆不可空白
    EXPECT_FALSE(store_.reply(99, "謝謝"));
    EXPECT_TRUE(store_.reply(1, "謝謝指教"));
    EXPECT_TRUE(store_.reply(1, "已改進，歡迎再來"));  // 可以修改回覆

    review::ReviewStore reloaded;
    EXPECT_EQ(reloaded.load(path_), 0);
    EXPECT_EQ(reloaded.find(1)->reply, "已改進，歡迎再來");
    EXPECT_EQ(reloaded.find(1)->nickname, "張無忌");
    EXPECT_EQ(reloaded.summary(1).average10, 42);
    EXPECT_EQ(reloaded.add(draft(10, 1, 5)), 10);  // 編號接著用
}

TEST_F(ReviewFileTest, TwoProgramsDoNotOverwriteEachOther) {
    // store_ 是前台、backend 是同時開著的後台，兩個都在一開始讀檔
    review::ReviewStore backend;
    backend.load(path_);
    const int first = store_.add(draft(1, shop_->id, 4));
    ASSERT_GT(first, 0);

    // 後台回覆前台剛寫的評論，不會蓋掉它
    EXPECT_TRUE(backend.reply(first, "謝謝"));
    // 前台再寫一則，不會蓋掉後台的回覆，編號也不重複
    const int second = store_.add(draft(2, shop_->id, 5));
    EXPECT_GT(second, first);
    // 同一筆訂單在另一個程式已經評過，不能再評
    EXPECT_EQ(backend.add(draft(1, shop_->id, 3)), 0);

    review::ReviewStore reloaded;
    reloaded.load(path_);
    ASSERT_NE(reloaded.find(first), nullptr);
    EXPECT_EQ(reloaded.find(first)->reply, "謝謝");
    EXPECT_NE(reloaded.find(second), nullptr);
    EXPECT_EQ(reloaded.ofStore(shop_->id).size(), 2u);

    // 檔案讀不到（這裡換成同名資料夾）時不重新讀，記憶體裡的評論不會被清掉
    std::filesystem::remove(path_);
    std::filesystem::create_directory(path_);
    EXPECT_EQ(store_.add(draft(3, shop_->id, 5)), 0);
    EXPECT_NE(store_.find(first), nullptr);
    EXPECT_EQ(store_.ofStore(shop_->id).size(), 2u);
}

// 顧客視窗顯示評論前 refresh()，就看得到店家視窗剛寫的回覆
TEST_F(ReviewFileTest, CustomerSeesReplyFromStoreWindowAfterRefresh) {
    review::ReviewStore backend;
    backend.load(path_);
    const int id = store_.add(draft(1, shop_->id, 4));
    ASSERT_GT(id, 0);
    ASSERT_TRUE(backend.reply(id, "下次再來"));
    EXPECT_EQ(store_.find(id)->reply, "");
    store_.refresh();
    EXPECT_EQ(store_.find(id)->reply, "下次再來");
}

// 4 個視窗同時各寫 10 則評論（不同訂單）：40 則都在、編號不重複
TEST_F(ReviewFileTest, ConcurrentWindowsKeepEveryReviewWithDistinctIds) {
    std::vector<std::thread> windows;
    std::atomic<int> failures{0};
    for (int w = 0; w < 4; ++w) {
        windows.emplace_back([this, w, &failures] {
            review::ReviewStore window;
            window.load(path_);
            for (int i = 0; i < 10; ++i) {
                if (window.add(draft(w * 100 + i + 1, shop_->id, 5)) == 0) {
                    ++failures;
                }
            }
        });
    }
    for (auto& window : windows) {
        window.join();
    }
    EXPECT_EQ(failures, 0);
    review::ReviewStore reloaded;
    reloaded.load(path_);
    const auto all = reloaded.ofStore(shop_->id);
    ASSERT_EQ(all.size(), 40u);
    std::set<int> ids;
    for (const auto* r : all) {
        ids.insert(r->id);
    }
    EXPECT_EQ(ids.size(), 40u);
    EXPECT_FALSE(std::filesystem::exists(common::lockPathOf(path_)));
}

TEST_F(ReviewFileTest, SkipsBrokenLines) {
    writeFile("R|1|B12902001|張無忌|1|1|2026-12-11 12:00|5|好吃|\r\n"  // Windows 換行也要能讀
              "\n"
              "壞掉的一行\n"
              "R|2|B12902001|張無忌|2|1|2026-12-11 12:00|9|星等不對|\n"
              "R|3|B12902001|張無忌|1|1|2026-12-11 12:00|4|同一筆訂單|\n"
              "R|1|B12902001|張無忌|4|1|2026-12-11 12:00|4|重複編號|\n"
              "R|5|BAD|張無忌|5|1|2026-12-11 12:00|4|學號不對|\n"
              "R|6|B12902001|張無忌|6|1|昨天|4|時間不對|\n"
              "R|7|B12902001|張無忌|7|1|2026-12-11 12:00|3||店家回覆了只給星等的評論\n");
    review::ReviewStore store;
    EXPECT_EQ(store.load(path_), 6);
    EXPECT_NE(store.find(1), nullptr);
    ASSERT_NE(store.find(7), nullptr);
    EXPECT_TRUE(store.find(7)->text.empty());
}

TEST_F(ReviewFileTest, NeedsLogin) {
    EXPECT_NE(run("0\n").find("評論要先登入"), std::string::npos);
}

TEST_F(ReviewFileTest, OnlyCompletedOrdersCanBeReviewed) {
    addOrder(120, false);  // 還沒確認收餐
    account::setCurrentUser(ME);
    EXPECT_NE(run("1\n0\n").find("還沒有可以評論的訂單"), std::string::npos);
}

TEST_F(ReviewFileTest, WriteReviewWithRetries) {
    const int storeOrderId = addOrder(120, true);
    account::setCurrentUser(ME);
    // 寫評論：訂單號碼打錯一次；星等打錯一次再給 4；文字含 | 一次再寫；確認
    const std::string out = run("1\n9\n1\n6\n4\na|b\n排骨很嫩\n1\n0\n");
    EXPECT_NE(out.find("評論已送出"), std::string::npos);
    EXPECT_NE(out.find("請輸入 1～1 的數字"), std::string::npos);
    EXPECT_NE(out.find("請輸入 1～5 的數字"), std::string::npos);
    EXPECT_NE(out.find("不可含「|」"), std::string::npos);
    EXPECT_NE(out.find("張O忌"), std::string::npos);  // 我的評論用遮罩暱稱

    const review::Review* r = store_.ofOrder(storeOrderId);
    ASSERT_NE(r, nullptr);
    EXPECT_EQ(r->storeId, shop_->id);
    EXPECT_EQ(r->stars, 4);
    EXPECT_EQ(r->text, "排骨很嫩");
    EXPECT_EQ(r->nickname, "張無忌");
    EXPECT_EQ(r->time, at(NOW));

    // 同一筆不能再評
    const std::string again = run("1\n1\n\n0\n");
    EXPECT_NE(again.find("已評論"), std::string::npos);
    EXPECT_NE(again.find("已經評論過了"), std::string::npos);
}

TEST_F(ReviewFileTest, StarsOnlyReview) {
    const int storeOrderId = addOrder(120, true);
    account::setCurrentUser(ME);
    run("1\n1\n5\n\n1\n0\n");  // 文字直接按 Enter：只給星等
    const review::Review* r = store_.ofOrder(storeOrderId);
    ASSERT_NE(r, nullptr);
    EXPECT_EQ(r->stars, 5);
    EXPECT_TRUE(r->text.empty());
}

TEST_F(ReviewFileTest, BrowseStoreReviewsAndSort) {
    store_.add(draft(1, shop_->id, 2, "2026-12-11 10:00"));
    review::Review best = draft(2, shop_->id, 5, "2026-12-11 09:00");
    best.text = "最好吃的一家";
    store_.add(best);
    ASSERT_TRUE(store_.reply(1, "抱歉，會改進"));
    account::setCurrentUser(ME);

    // 看店家評論：第 1 種 → 第 1 家；預設最新，再切「星等高到低」
    const std::string out = run("2\n1\n1\n2\n0\n0\n");
    EXPECT_NE(out.find(shop_->name), std::string::npos);
    EXPECT_NE(out.find("3.5 ★ · 2 則評論"), std::string::npos);  // (2+5)/2
    EXPECT_NE(out.find("[最新]"), std::string::npos);
    EXPECT_NE(out.find("[星等高到低]"), std::string::npos);
    EXPECT_NE(out.find("店家回覆：抱歉，會改進"), std::string::npos);
    const auto sorted = out.rfind("[星等高到低]");
    EXPECT_LT(out.find("最好吃的一家", sorted), out.find("★★☆☆☆", sorted));  // 切換後 5 星排在 2 星前面
}

TEST_F(ReviewFileTest, CancelAndEofDoNotHang) {
    addOrder(120, true);
    account::setCurrentUser(ME);
    for (const std::string input : {"1\n\n0\n", "1\n1\n\n0\n", "1\n1\n4\n好吃\n\n0\n", "1\n1\n4\n", "2\n\n0\n",
                                    "2\n1\n\n0\n", "2\n1\n", ""}) {
        run(input);
        EXPECT_TRUE(store_.of(ME.studentId).empty()) << input;
    }
}

// 寫評論到一半（已經選了星等、寫了文字，還沒確認）輸入 ~：回到前台首頁，評論沒有送出、資料檔沒寫、沒有殘留的鎖
TEST_F(ReviewFileTest, TildeWhileWritingReturnsHomeWithoutPosting) {
    const int storeOrderId = addOrder(120, true);
    account::setCurrentUser(ME);
    int homeRenders = 0;
    std::istringstream in("1\n1\n1\n4\n排骨很嫩\n~\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runHome(io, [&](ui::Hotkeys& keys) {
        ++homeRenders;
        keys.add([this](ui::Io& inner) { review::runReviews(inner, store_, orders_, catalog_, [] { return at(NOW); }); });
        return ui::Block{"首頁"};
    }, {"首頁", "Home"});

    EXPECT_EQ(homeRenders, 2);
    EXPECT_EQ(store_.ofOrder(storeOrderId), nullptr);
    review::ReviewStore reloaded;
    reloaded.load(path_);
    EXPECT_EQ(reloaded.ofOrder(storeOrderId), nullptr);
    for (const auto& entry : std::filesystem::recursive_directory_iterator(dir_)) {
        EXPECT_EQ(entry.path().string().find(".lock"), std::string::npos) << entry.path();
    }
}

// 第 3 步直接按 Enter 是「只給星等」：那一步不顯示「直接按 Enter 取消」，前兩步照樣顯示
TEST_F(ReviewFileTest, StepThreeHasNoEnterToCancelHint) {
    addOrder(120, true);
    account::setCurrentUser(ME);
    const std::string out = run("1\n1\n5\n\n1\n0\n");
    const auto step3 = out.find("第 3 步");
    const auto confirm = out.find("請確認評論內容");
    ASSERT_NE(step3, std::string::npos);
    ASSERT_NE(confirm, std::string::npos);
    EXPECT_EQ(out.substr(step3, confirm - step3).find("（直接按 Enter 取消）"), std::string::npos);
    EXPECT_NE(out.substr(0, step3).find("（直接按 Enter 取消）"), std::string::npos);
    EXPECT_NE(out.substr(step3).find("直接按 Enter 只給星等"), std::string::npos);
}
