#include "accept_orders/screen.h"

#include <ostream>
#include <vector>

#include "account/account.h"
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
            ui::t("訂單編號：", "Order: ") + ui::paint(selected, ui::color::BOLD),
            ui::t("下單時間：", "Ordered at: ") + pending.order->orderedAt,
            ui::t("顧客：", "Customer: ") + nicknameOf(pending.order->studentId),
            ui::t("餐點：", "Items: ") + itemSummary(*pending.store),
            ui::t("金額：", "Total: ") + ui::paint(money(pending.store->totalPaid), ui::color::BOLD),
            "",
        };
    };
    ui::Block details = detailsOf(*entry);
    bool accepted = false;
    std::string error;
    ui::runScreen(
        io,
        [&](ui::Hotkeys& keys) {
            ui::Block content;
            if (accepted) {
                content = details;
                content.push_back(ui::paint(ui::t("已接單，訂單改成外送中。", "Accepted. The order is now out for delivery."),
                                            ui::color::GREEN));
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
                    content.push_back(keys.add([&](ui::Io&) {
                        accepted = orders.markDelivering(*storeOrderId, storeId, error);
                    }) + " " + ui::t("接單並開始外送", "Accept and start delivery"));
                }
            }
            content.push_back(ui::paint(ui::lastUpdatedText(), ui::color::GRAY));
            return ui::box(content, boxWidth(), ui::color::LINE, "📥 " + ui::t("接單", "Accept order"));
        },
        {}, {}, ui::BlankInput::Refresh);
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
            // 目前的訂單都是外送、沒有備註欄位
            rows.push_back({"#" + std::to_string(entry.store->id), itemSummary(*entry.store), entry.store->totalPaid,
                            true, ""});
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
        const std::optional<PendingEntry> accepted =
            runAcceptOrder(io, customer_orders::orders(), *storeId, ui::selectedItem(), nicknameOf);
        if (accepted) {
            // 通知顧客：前台 🔔 會跳數字。送不出去（格式不對）不影響已經接好的單
            pickup::notify(accepted->order->studentId, accepted->store->storeName, "店家已接單，餐點外送中");
        }
    });
}

}  // namespace accept_orders
