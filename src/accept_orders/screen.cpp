#include "accept_orders/screen.h"

#include <ostream>
#include <vector>

#include "account/account.h"
#include "order_notes/order_notes.h"
#include "pickup/pickup.h"
#include "store_account/screen.h"
#include "ui/app.h"
#include "ui/features.h"

namespace accept_orders {

namespace {

// 框跟畫面一樣寬（全螢幕時跟著視窗寬度）
std::size_t boxWidth() { return ui::screenWidth(); }

std::string money(int amount) { return "$" + std::to_string(amount); }

}  // namespace

std::optional<PendingEntry> runAcceptOrder(ui::Io& io, customer_orders::OrderStore& orders, int storeId,
                                           const std::string& selected, const NicknameLookup& nicknameOf) {
    const std::optional<int> storeOrderId = parseOrderId(selected);
    const std::optional<PendingEntry> entry =
        storeOrderId ? findPending(orders, storeId, *storeOrderId) : std::nullopt;
    if (!entry) {
        ui::clearScreen(io.out);
        for (const auto& line : ui::box({ui::paint(ui::t("這筆訂單已處理或不存在。", "This order was handled or doesn't exist."),
                                                   ui::color::RED)},
                                        boxWidth(), ui::color::LINE, "📥 " + ui::t("接單", "Accept order"))) {
            io.out << line << '\n';
        }
        ui::waitEnter(io);
        return std::nullopt;
    }

    // 訂單明細：每次重畫都用重新讀檔後的資料算（接單後沿用最後一次的內容）
    const auto detailsOf = [&nicknameOf, &selected](const PendingEntry& pending) {
        return ui::Block{
            ui::t("店家訂單 ", "Store order ") + ui::paint(selected, ui::color::BOLD) + ui::t("（顧客交易 #", " (customer transaction #") +
                std::to_string(pending.order->id) + ui::t("）", ")"),
            ui::t("下單時間：", "Ordered at: ") + pending.order->orderedAt,
            ui::t("顧客：", "Customer: ") + nicknameOf(pending.order->studentId),
            ui::t("餐點：", "Items: ") + itemSummary(*pending.store),
            ui::t("金額：", "Total: ") + ui::paint(money(pending.store->totalPaid), ui::color::BOLD),
            "",
        };
    };
    ui::Block details = detailsOf(*entry);
    bool accepted = false;
    bool rejected = false;
    // 現金是送達時才收：拒單時顧客還沒付錢，不能寫「退款」
    const bool cash = entry->order->paymentMethod == payment::PaymentMethod::Cash;
    std::string error;
    ui::runScreen(
        io,
        [&](ui::Hotkeys& keys) {
            ui::Block content;
            if (accepted || rejected) {
                content = details;
                const std::string result =
                    accepted ? ui::t("已接單，訂單改成外送中。", "Accepted. The order is now out for delivery.")
                    : cash   ? ui::t("已拒單；這筆是現金訂單，顧客還沒付款，不需退款。",
                                     "Rejected. This was a cash order, so there is nothing to refund.")
                             : ui::t("已拒單，款項已全額退回顧客（本機模擬）。",
                                     "Rejected. The customer was fully refunded (offline simulation).");
                content.push_back(ui::paint(result, ui::color::GREEN));
                content.push_back(ui::paint(ui::t("按 0 回到後台", "Press 0 to go back"), ui::color::GRAY));
            } else {
                // 重新讀檔再用編號找（直接按 Enter 就重新整理）：另一個視窗可能剛接走或改了這筆單；讀失敗時沿用手上的資料
                std::string refreshError;
                orders.refresh(refreshError);
                const std::optional<PendingEntry> fresh = findPending(orders, storeId, *storeOrderId);
                if (!fresh) {
                    content.push_back(ui::paint(ui::t("這筆訂單已處理或不存在。", "This order was handled or doesn't exist."),
                                                ui::color::RED));
                } else {
                    details = detailsOf(*fresh);
                    content = details;
                    if (!error.empty()) {
                        content.push_back(ui::paint(error, ui::color::RED));
                    }
                    content.push_back(keys.add([&, studentId = fresh->order->studentId,
                                                storeName = fresh->store->storeName](ui::Io&) {
                        accepted = orders.markDelivering(*storeOrderId, storeId, error);
                        if (accepted) {
                            // 接單成功當下就通知（前台 🔔 跳數字），不能等離開畫面：輸入「~」回首頁時後面的程式不會執行。
                            // 送不出去（格式不對）不影響已經接好的單
                            pickup::notify(studentId, storeName, "店家已接單，餐點外送中");
                        }
                    }) + " " + ui::t("接單並開始外送", "Accept and start delivery"));
                    // 拒單（例如今日休息、餐點不供應）：訂單改成已取消並通知顧客；信用卡全額退款，現金還沒收不用退
                    content.push_back(keys.add([&, studentId = fresh->order->studentId,
                                                storeName = fresh->store->storeName](ui::Io&) {
                        rejected = orders.rejectByStore(*storeOrderId, storeId, error);
                        if (rejected) {
                            pickup::notify(studentId, storeName, cash ? "店家無法接單，訂單已取消，不需付款"
                                                                      : "店家無法接單，訂單已取消並全額退款");
                        }
                    }) + " " + (cash ? ui::t("拒單（現金未收，不需退款）", "Reject (cash not collected)")
                                       : ui::t("拒單並全額退款", "Reject and refund in full")));
                }
            }
            return ui::box(content, boxWidth(), ui::color::LINE, "📥 " + ui::t("接單", "Accept order"));
        });
    if (!accepted) {
        return std::nullopt;
    }
    // 接單時在鎖內重新讀過檔，另一個視窗改過訂單的話 entry 的指標已經失效：用編號重新找一次
    for (const customer_orders::OrderRecord* order : orders.ofStore(storeId)) {
        for (const customer_orders::StoreOrder& store : order->stores) {
            if (store.id == *storeOrderId) {
                return PendingEntry{order, &store};
            }
        }
    }
    return std::nullopt;
}

void registerAcceptOrdersFeature() {
    ui::setPendingOrdersProvider([]() {
        std::vector<ui::PendingOrder> rows;
        const std::optional<int> storeId = store_account::currentStoreId();
        if (!storeId) {
            return rows;
        }
        // 每次畫後台首頁都重新讀檔，顧客視窗剛下的單按 Enter 就出現；讀失敗時沿用手上的資料
        std::string refreshError;
        customer_orders::orders().refresh(refreshError);
        for (const PendingEntry& entry : pendingOrders(customer_orders::orders(), *storeId)) {
            // 目前的訂單都是外送；備註由 order_notes 依逐店訂單編號查
            rows.push_back({"#" + std::to_string(entry.store->id), itemSummary(*entry.store), entry.store->totalPaid,
                            true, order_notes::noteOf(entry.store->id)});
        }
        return rows;
    });
    ui::setOrderCountCounter([]() {
        const std::optional<int> storeId = store_account::currentStoreId();
        std::string refreshError;
        customer_orders::orders().refresh(refreshError);
        return storeId ? todayOrderCount(customer_orders::orders(), *storeId, schedule::nowTaipei()) : 0;
    });
    ui::registerFeature(ui::Feature::AcceptOrders, [](ui::Io& io) {
        const std::optional<int> storeId = store_account::currentStoreId();
        if (!storeId) {
            return;
        }
        const NicknameLookup nicknameOf = [](const std::string& studentId) {
            const std::optional<common::User> user = account::findUser(account::DEFAULT_PATH, studentId);
            return user ? user->nickname : ui::t("顧客", "Customer");
        };
        std::string refreshError;
        customer_orders::orders().refresh(refreshError);  // 進入時重新讀檔：顧客可能剛確認收餐或又下了單
        runAcceptOrder(io, customer_orders::orders(), *storeId, ui::selectedItem(), nicknameOf);
    });
}

}  // namespace accept_orders
