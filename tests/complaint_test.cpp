#include <atomic>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <set>
#include <thread>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "account/account.h"
#include "common/safe_file.h"
#include "complaint/complaint.h"
#include "complaint/screen.h"
#include "menu/menu.h"
#include "ui/widgets.h"

namespace {

schedule::Minutes at(const std::string& text) {
    const auto time = schedule::parseTime(text);
    EXPECT_TRUE(time.has_value()) << text;
    return time.value_or(schedule::Minutes{});
}

const std::string NOW = "2026-12-09 12:00";
const common::User ME{"B12902001", "小明", "資工系"};

// 一筆待處理的客訴草稿：店家 storeId，沒有指定訂單
complaint::Complaint draft(int storeId = 1, int orderId = 0) {
    complaint::Complaint c;
    c.studentId = ME.studentId;
    c.orderId = orderId;
    c.storeId = storeId;
    c.time = at(NOW);
    c.category = complaint::Category::Missing;
    c.description = "少了一顆滷蛋";
    c.refund = 15;
    return c;
}

// 每個測試用自己的暫存資料夾，跑完刪掉，不會碰到 repo 裡的 data/
class ComplaintFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_complaint_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        path_ = dir_ / "data" / "complaints.txt";
        catalog_.load(dir_ / "data" / "stores.txt");
        store_.load(path_);
        ui::setLang(ui::Lang::Zh);
        account::logout();
    }
    void TearDown() override {
        complaint::setOrderSource(nullptr);  // 恢復成選店家，不影響其他測試
        account::logout();
        ui::setLang(ui::Lang::Zh);
        std::filesystem::remove_all(dir_);
    }

    void writeFile(const std::string& content) {
        std::filesystem::create_directories(path_.parent_path());
        std::ofstream(path_) << content;
    }

    std::string run(const std::string& input) {
        std::istringstream in(input);
        std::ostringstream out;
        ui::Io io{in, out};
        complaint::runComplaint(io, store_, catalog_, [] { return at(NOW); });
        return out.str();
    }

    std::filesystem::path dir_;
    std::filesystem::path path_;
    menu::StoreCatalog catalog_;
    complaint::ComplaintStore store_;
};

}  // namespace

TEST(ComplaintTextTest, Validates) {
    EXPECT_TRUE(complaint::isValidText("少了一顆滷蛋"));
    EXPECT_TRUE(complaint::isValidText(std::string(300, 'a')));
    EXPECT_FALSE(complaint::isValidText(std::string(301, 'a')));
    EXPECT_FALSE(complaint::isValidText(""));
    EXPECT_FALSE(complaint::isValidText("   "));
    EXPECT_FALSE(complaint::isValidText("a|b"));  // 資料檔分隔符號
    EXPECT_FALSE(complaint::isValidText("a\tb"));
}

TEST(ComplaintTextTest, WrapsByDisplayWidth) {
    EXPECT_TRUE(complaint::wrapText("", 10).empty());
    const auto lines = complaint::wrapText("一二三四五六七", 6);  // 中文一個字寬 2，一行 3 個字
    ASSERT_EQ(lines.size(), 3u);
    EXPECT_EQ(lines[0], "一二三");
    EXPECT_EQ(lines[2], "七");
    EXPECT_EQ(complaint::wrapText("abcdef", 4), (std::vector<std::string>{"abcd", "ef"}));
}

TEST_F(ComplaintFileTest, AddValidates) {
    EXPECT_TRUE(std::filesystem::exists(path_));  // load 時建立空檔
    complaint::Complaint bad = draft();
    bad.studentId = "XYZ";
    EXPECT_EQ(store_.add(bad), 0);
    EXPECT_EQ(store_.add(draft(0)), 0);  // 沒有店家
    bad = draft();
    bad.description = "";
    EXPECT_EQ(store_.add(bad), 0);
    bad = draft();
    bad.refund = -1;
    EXPECT_EQ(store_.add(bad), 0);
    bad.refund = complaint::MAX_REFUND + 1;
    EXPECT_EQ(store_.add(bad), 0);

    complaint::Complaint ok = draft();
    ok.refund = complaint::MAX_REFUND;
    ok.status = complaint::Status::Accepted;  // 會被忽略
    ok.reply = "假回覆";
    const int id = store_.add(ok);
    ASSERT_EQ(id, 1);
    EXPECT_EQ(store_.find(id)->status, complaint::Status::Pending);
    EXPECT_TRUE(store_.find(id)->reply.empty());
    EXPECT_EQ(store_.add(draft()), 2);  // 沒指定訂單時，同一家店可以客訴好幾次

    complaint::ComplaintStore unloaded;  // 沒有 load，寫不進去就不算送出
    EXPECT_EQ(unloaded.add(draft()), 0);
    EXPECT_EQ(unloaded.find(1), nullptr);
}

TEST_F(ComplaintFileTest, ReservedOrderIdIsOnePerOrder) {
    EXPECT_EQ(store_.ofOrder(0), nullptr);
    EXPECT_EQ(store_.add(draft(1, 7)), 1);
    EXPECT_EQ(store_.ofOrder(7)->id, 1);
    EXPECT_EQ(store_.add(draft(1, 7)), 0);  // 之後串接訂單時，一筆訂單只能客訴一次
}

TEST_F(ComplaintFileTest, ResolveAndStoreQueries) {
    const int a = store_.add(draft(1));
    const int b = store_.add(draft(1));
    store_.add(draft(2));
    EXPECT_EQ(store_.pendingCount(1), 2);
    EXPECT_EQ(store_.ofStore(1).size(), 2u);
    EXPECT_EQ(store_.ofStore(2).size(), 1u);
    EXPECT_EQ(store_.ofStore(1).front()->id, b);  // 由新到舊

    EXPECT_FALSE(store_.resolve(a, complaint::Status::Pending, "好"));  // 不能改回待處理
    EXPECT_FALSE(store_.resolve(a, complaint::Status::Accepted, ""));   // 一定要回覆
    EXPECT_FALSE(store_.resolve(99, complaint::Status::Accepted, "好"));
    EXPECT_TRUE(store_.resolve(a, complaint::Status::Accepted, "已退款，抱歉"));
    EXPECT_FALSE(store_.resolve(a, complaint::Status::Rejected, "改主意"));  // 處理過就不能再改
    EXPECT_EQ(store_.pendingCount(1), 1);

    complaint::ComplaintStore reloaded;
    EXPECT_EQ(reloaded.load(path_), 0);
    const complaint::Complaint* c = reloaded.find(a);
    ASSERT_NE(c, nullptr);
    EXPECT_EQ(c->status, complaint::Status::Accepted);
    EXPECT_EQ(c->reply, "已退款，抱歉");
    EXPECT_EQ(c->category, complaint::Category::Missing);
    EXPECT_EQ(c->refund, 15);
    EXPECT_EQ(c->time, at(NOW));
    EXPECT_EQ(reloaded.add(draft(1)), 4);  // 編號接著用
}

TEST_F(ComplaintFileTest, TwoProgramsDoNotOverwriteEachOther) {
    // store_ 是前台、backend 是同時開著的後台，兩個都在一開始讀檔
    complaint::ComplaintStore backend;
    backend.load(path_);
    const int first = store_.add(draft(1, 11));
    ASSERT_GT(first, 0);

    // 後台處理前台剛送的客訴，不會蓋掉它
    EXPECT_TRUE(backend.resolve(first, complaint::Status::Accepted, "已退款"));
    // 前台再送一筆，不會蓋掉後台的處理結果，編號也不重複
    const int second = store_.add(draft(1, 12));
    EXPECT_GT(second, first);
    // 同一筆訂單在另一個程式已經客訴過，不能再送
    EXPECT_EQ(backend.add(draft(1, 11)), 0);

    complaint::ComplaintStore reloaded;
    reloaded.load(path_);
    ASSERT_NE(reloaded.find(first), nullptr);
    EXPECT_EQ(reloaded.find(first)->status, complaint::Status::Accepted);
    EXPECT_NE(reloaded.find(second), nullptr);

    // reload 看得到另一個程式寫的資料
    backend.reload();
    EXPECT_NE(backend.find(second), nullptr);

    // 檔案讀不到（換成同名資料夾）時不重新讀，記憶體裡的客訴不會被清掉
    std::filesystem::remove(path_);
    std::filesystem::create_directory(path_);
    EXPECT_EQ(store_.add(draft(1, 13)), 0);
    EXPECT_EQ(store_.ofStore(1).size(), 2u);
}

// 顧客視窗打開客訴前 reload()，就看得到店家視窗剛處理的結果和回覆
TEST_F(ComplaintFileTest, CustomerSeesStoreDecisionAfterReload) {
    complaint::ComplaintStore backend;
    backend.load(path_);
    const int id = store_.add(draft(1, 10));
    ASSERT_GT(id, 0);
    ASSERT_TRUE(backend.resolve(id, complaint::Status::Accepted, "已退款"));
    EXPECT_EQ(store_.find(id)->status, complaint::Status::Pending);
    store_.reload();
    EXPECT_EQ(store_.find(id)->status, complaint::Status::Accepted);
    EXPECT_EQ(store_.find(id)->reply, "已退款");
}

// 4 個視窗同時各送 10 筆客訴：40 筆都在、編號不重複、沒有留下鎖
TEST_F(ComplaintFileTest, ConcurrentWindowsKeepEveryComplaintWithDistinctIds) {
    std::vector<std::thread> windows;
    std::atomic<int> failures{0};
    for (int w = 0; w < 4; ++w) {
        windows.emplace_back([this, w, &failures] {
            complaint::ComplaintStore window;
            window.load(path_);
            for (int i = 0; i < 10; ++i) {
                if (window.add(draft(1, w * 100 + i + 1)) == 0) {
                    ++failures;
                }
            }
        });
    }
    for (auto& window : windows) {
        window.join();
    }
    EXPECT_EQ(failures, 0);
    complaint::ComplaintStore reloaded;
    reloaded.load(path_);
    const auto all = reloaded.ofStore(1);
    ASSERT_EQ(all.size(), 40u);
    std::set<int> ids;
    for (const auto* c : all) {
        ids.insert(c->id);
    }
    EXPECT_EQ(ids.size(), 40u);
    EXPECT_FALSE(std::filesystem::exists(common::lockPathOf(path_)));
}

TEST_F(ComplaintFileTest, SkipsBrokenLines) {
    writeFile("C|1|B12902001|0|1|2026-12-09 12:00|missing|15|pending|少蛋|\r\n"  // Windows 換行也要能讀
              "\n"
              "壞掉的一行\n"
              "C|2|B12902001|0|1|2026-12-09 12:00|missing|15|pending|少蛋|待處理不該有回覆\n"
              "C|3|B12902001|0|1|2026-12-09 12:00|missing|15|accepted|少蛋|\n"  // 處理過要有回覆
              "C|4|B12902001|0|1|2026-12-09 12:00|unknown|15|pending|少蛋|\n"
              "C|5|B12902001|0|1|2026-12-09 12:00|missing|-5|pending|少蛋|\n"
              "C|6|B12902001|0|1|2026-12-09 12:00|missing|9999|pending|少蛋|\n"
              "C|1|B12902001|0|1|2026-12-09 12:00|missing|15|pending|重複編號|\n"
              "C|7|B12902001|0|1|2026-12-09 12:00|missing|0|rejected|太慢|照片看起來沒問題\n");
    complaint::ComplaintStore store;
    EXPECT_EQ(store.load(path_), 7);
    EXPECT_NE(store.find(1), nullptr);
    ASSERT_NE(store.find(7), nullptr);
    EXPECT_EQ(store.find(7)->status, complaint::Status::Rejected);
}

TEST_F(ComplaintFileTest, NeedsLogin) {
    EXPECT_NE(run("0\n").find("客訴要先登入"), std::string::npos);
}

TEST_F(ComplaintFileTest, FileComplaintWithRetries) {
    account::setCurrentUser(ME);
    const common::Store* shop = catalog_.storesIn(menu::categories().front()).front();
    // 新增客訴：種類號碼打錯一次、選第 1 種；店家選第 1 家；問題選「少送」；說明含 | 一次；
    // 退款超過上限一次、再輸入 30；確認
    const std::string out = run("1\n99\n1\n1\n2\na|b\n少了一顆滷蛋\n9999\n30\n1\n0\n");
    EXPECT_NE(out.find("客訴已送出"), std::string::npos);
    EXPECT_NE(out.find("不可含「|」"), std::string::npos);
    EXPECT_NE(out.find("請輸入 0～2000 的數字"), std::string::npos);
    EXPECT_NE(out.find("待處理"), std::string::npos);

    const auto mine = store_.of(ME.studentId);
    ASSERT_EQ(mine.size(), 1u);
    const complaint::Complaint& c = *mine.front();
    EXPECT_EQ(c.storeId, shop->id);  // 後台用店家編號找到自己店的客訴
    EXPECT_EQ(c.orderId, 0);
    EXPECT_EQ(c.category, complaint::Category::Missing);
    EXPECT_EQ(c.description, "少了一顆滷蛋");
    EXPECT_EQ(c.refund, 30);
    EXPECT_EQ(c.time, at(NOW));
    EXPECT_EQ(store_.ofStore(shop->id).size(), 1u);
}

TEST_F(ComplaintFileTest, DetailShowsStoreReply) {
    account::setCurrentUser(ME);
    const common::Store* shop = catalog_.storesIn(menu::categories().front()).front();
    const int id = store_.add(draft(shop->id));
    // 我的客訴點進去：還沒回覆
    EXPECT_NE(run("2\n\n0\n").find("店家還沒回覆"), std::string::npos);
    // 店家（後台）處理後，前台看得到狀態、回覆和店名
    ASSERT_TRUE(store_.resolve(id, complaint::Status::Accepted, "已補送滷蛋並退款"));
    const std::string out = run("2\n\n0\n");
    EXPECT_NE(out.find("已補送滷蛋並退款"), std::string::npos);
    EXPECT_NE(out.find("已同意退款"), std::string::npos);
    EXPECT_NE(out.find(shop->name), std::string::npos);
}

TEST_F(ComplaintFileTest, OnlySeeMyComplaints) {
    complaint::Complaint other = draft();
    other.studentId = "B11901099";
    store_.add(other);
    account::setCurrentUser(ME);
    EXPECT_NE(run("0\n").find("還沒有客訴"), std::string::npos);
}

TEST_F(ComplaintFileTest, CancelAndEofDoNotHang) {
    account::setCurrentUser(ME);
    for (const std::string input : {"1\n\n0\n", "1\n1\n\n0\n", "1\n1\n1\n\n0\n", "1\n1\n1\n1\n\n0\n",
                                    "1\n1\n1\n1\n說明\n\n0\n", "1\n1\n1\n1\n說明\n0\n\n0\n", "1\n1\n", ""}) {
        run(input);
        EXPECT_TRUE(store_.of(ME.studentId).empty()) << input;
    }
}

namespace {

// 假的訂單模組：我有兩筆訂單，第 1 筆金額超過 MAX_REFUND
std::vector<complaint::OrderChoice> myOrders(const std::string& studentId) {
    if (studentId != ME.studentId) {
        return {};
    }
    return {
        {12, 3, "三米三", "2026-12-09 11:30", "牛肉麵×10", 3000},
        {11, 1, "悟饕池上飯包", "2026-12-08 12:05", "池上飯包×2、滷蛋×1", 205},
        {0, 1, "壞資料", "2026-12-08 12:05", "編號是 0", 100},  // 訂單模組給錯的會被略過
    };
}

}  // namespace

TEST_F(ComplaintFileTest, OrderSourcePicksOrder) {
    complaint::setOrderSource(myOrders);
    account::setCurrentUser(ME);
    // 選第 1 筆訂單（三米三）；問題選「少送」；說明；退款超過訂單金額一次、再輸入 2500（訂單金額內，可超過 MAX_REFUND）；確認
    const std::string out = run("1\n3\n1\n2\n少了一碗\n3001\n2500\n1\n0\n");
    EXPECT_NE(out.find("第 1 步：要客訴哪一筆訂單？"), std::string::npos);
    EXPECT_EQ(out.find("壞資料"), std::string::npos);
    EXPECT_NE(out.find("請輸入 1～2 的數字"), std::string::npos);
    EXPECT_NE(out.find("請輸入 0～3000 的數字"), std::string::npos);
    EXPECT_NE(out.find("客訴已送出"), std::string::npos);

    const complaint::Complaint* c = store_.ofOrder(12);
    ASSERT_NE(c, nullptr);
    EXPECT_EQ(c->storeId, 3);  // 店家跟著訂單
    EXPECT_EQ(c->refund, 2500);

    // 同一筆不能再客訴；換第 2 筆可以；詳細頁看得到訂單編號
    const std::string again = run("1\n1\n2\n1\n1\n沒附餐具\n0\n1\n2\n\n0\n");
    EXPECT_NE(again.find("已經客訴過了"), std::string::npos);
    EXPECT_NE(again.find("已客訴"), std::string::npos);
    ASSERT_NE(store_.ofOrder(11), nullptr);
    EXPECT_EQ(store_.ofOrder(11)->storeId, 1);
    EXPECT_NE(again.find("#11"), std::string::npos);
}

TEST_F(ComplaintFileTest, OrderSourceWithoutOrders) {
    complaint::setOrderSource([](const std::string&) { return std::vector<complaint::OrderChoice>{}; });
    account::setCurrentUser(ME);
    EXPECT_NE(run("1\n0\n").find("還沒有訂單"), std::string::npos);
    EXPECT_TRUE(store_.of(ME.studentId).empty());

    complaint::setOrderSource(nullptr);  // 拿掉後回到選店家
    EXPECT_NE(run("1\n\n0\n").find("第 1 步：要客訴哪一種店？"), std::string::npos);
}

TEST_F(ComplaintFileTest, LinkedOrderRefundNotCappedByMaxRefund) {
    EXPECT_EQ(store_.add(draft(1, 0)), 1);
    complaint::Complaint big = draft(1, 0);
    big.refund = complaint::MAX_REFUND + 1;
    EXPECT_EQ(store_.add(big), 0);  // 沒指定訂單，受上限限制
    big.orderId = 5;
    EXPECT_EQ(store_.add(big), 2);  // 有指定訂單，上限由畫面用訂單金額把關

    complaint::ComplaintStore reloaded;
    EXPECT_EQ(reloaded.load(path_), 0);
    EXPECT_EQ(reloaded.ofOrder(5)->refund, complaint::MAX_REFUND + 1);
}

// 客訴詳細頁的號碼標成「店家訂單 #」，跟顧客訂單明細、店家後台同一個號碼
TEST_F(ComplaintFileTest, DetailLabelsStoreOrderNumber) {
    ASSERT_GT(store_.add(draft(1, 11)), 0);
    account::setCurrentUser(ME);
    const std::string out = run("2\n\n0\n");
    EXPECT_NE(out.find("店家訂單 #11"), std::string::npos) << out;
}
