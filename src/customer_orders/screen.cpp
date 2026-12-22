#include "customer_orders/screen.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "account/account.h"
#include "cart/screen.h"
#include "common/input.h"
#include "common/safe_file.h"
#include "complaint/complaint.h"
#include "complaint/screen.h"
#include "menu/screen.h"
#include "order_notes/order_notes.h"
#include "order_notes/screen.h"
#include "ui/app.h"
#include "ui/features.h"

namespace customer_orders {

namespace {

std::string& loadNotice() {
    static std::string notice;
    return notice;
}

std::string money(int amount) {
    return "$" + std::to_string(amount);
}

// 現金是外送員送到才收錢：在那之前（等待接單、外送中）不能寫「已付款」「實付」，取消了也沒有款項可以退
bool isCash(const OrderRecord& order) { return order.paymentMethod == payment::PaymentMethod::Cash; }

std::string waitingStatusName(bool cash) {
    return cash ? ui::t("等待店家接單（現金，送達時付款）", "Waiting for the restaurant to accept (cash on delivery)")
                : ui::t("已付款，等待店家接單", "Paid; waiting for the restaurant to accept");
}

// 整筆訂單的金額和它的名稱：信用卡下單時就付清，照舊是「實付」；現金還有沒送到的店家時是「應付」，不含已取消的店家
struct OrderAmount {
    std::string label;
    std::string totalLabel;  // 明細頁那一行用的完整名稱
    int amount = 0;
};

OrderAmount orderAmount(const OrderRecord& order) {
    const OrderAmount paid{ui::t("實付 ", "Paid "), ui::t("實付總額：", "Paid total: "), order.totalPaid};
    if (!isCash(order)) {
        return paid;
    }
    int active = 0;
    bool anyActive = false;
    bool allCompleted = true;
    for (const StoreOrder& store : order.stores) {
        if (store.status == OrderStatus::Cancelled) {
            continue;
        }
        anyActive = true;
        active += store.totalPaid;  // 各店加起來就是訂單總額，存檔時檢查過，不會超出 int
        allCompleted = allCompleted && store.status == OrderStatus::Completed;
    }
    if (!anyActive) {
        return {ui::t("原訂單金額 ", "Order amount "), ui::t("原訂單金額：", "Order amount: "), order.totalPaid};
    }
    if (allCompleted) {
        return {paid.label, paid.totalLabel, active};
    }
    return {ui::t("應付 ", "Due "), ui::t("應付總額：", "Total due: "), active};
}

// 逐店金額的名稱，規則跟 orderAmount 一樣
std::string storeAmountLabel(const StoreOrder& store, bool cash) {
    if (!cash || store.status == OrderStatus::Completed) {
        return ui::t("店家實付：", "Store total: ");
    }
    return store.status == OrderStatus::Cancelled ? ui::t("原訂單金額：", "Order amount: ")
                                                  : ui::t("店家應付：", "Store total due: ");
}

std::string orderStatusName(const OrderRecord& order) {
    bool allCompleted = true;
    bool anyCompleted = false;
    bool anyDelivering = false;
    bool anyActive = false;  // 有沒有沒被取消的店家訂單
    for (const StoreOrder& store : order.stores) {
        if (store.status == OrderStatus::Cancelled) {
            continue;
        }
        anyActive = true;
        allCompleted = allCompleted && store.status == OrderStatus::Completed;
        anyCompleted = anyCompleted || store.status == OrderStatus::Completed;
        anyDelivering = anyDelivering || store.status == OrderStatus::Delivering;
    }
    if (!anyActive) {
        return isCash(order) ? ui::t("已取消，不需付款", "Cancelled; nothing to pay")
                             : ui::t("已取消，款項已退回", "Cancelled; refunded");
    }
    if (allCompleted) {
        return ui::t("已完成", "Completed");
    }
    if (anyCompleted && anyDelivering) {
        return ui::t("部分完成，仍有外送中訂單", "Partially completed; delivery in progress");
    }
    if (anyCompleted) {
        return ui::t("部分完成", "Partially completed");
    }
    if (anyDelivering) {
        return ui::t("外送中", "Delivery in progress");
    }
    return waitingStatusName(isCash(order));
}

std::string storeOrderStatusName(OrderStatus status, bool cash) {
    switch (status) {
        case OrderStatus::Paid:
            return waitingStatusName(cash);
        case OrderStatus::Delivering:
            return ui::t("外送中", "Delivery in progress");
        case OrderStatus::Completed:
            return ui::t("已完成", "Completed");
        case OrderStatus::Cancelled:
            return cash ? ui::t("已取消，不需付款", "Cancelled; nothing to pay")
                        : ui::t("已取消，款項已退回（本機模擬）", "Cancelled; refunded (offline simulation)");
    }
    return ui::t("狀態無法辨識", "Status unavailable");
}

std::string itemSummary(const StoreOrder& store) {
    std::string result;
    for (const OrderLine& item : store.items) {
        if (!result.empty()) {
            result += "、";
        }
        result += item.itemName + "×" + std::to_string(item.quantity);
    }
    return result;
}

std::string storesSummary(const OrderRecord& order) {
    std::string result;
    for (const StoreOrder& store : order.stores) {
        if (!result.empty()) {
            result += "、";
        }
        // 標出店家訂單編號：店家後台、客訴、棄單畫面用的是這個號碼
        result += store.storeName + ui::t("（店家訂單 #", " (store order #") + std::to_string(store.id) + ui::t("）", ")");
    }
    return result;
}

std::string budgetStateName(BudgetState state) {
    switch (state) {
        case BudgetState::NotSet: return ui::t("尚未設定月上限", "No monthly limit set");
        case BudgetState::WithinLimit: return ui::t("預算正常", "Within budget");
        case BudgetState::NearLimit: return ui::t("接近月上限（已達 80%）", "Near monthly limit (80% used)");
        case BudgetState::LimitReached: return ui::t("已達或超過月上限", "Monthly limit reached or exceeded");
    }
    return ui::t("預算狀態無法辨識", "Budget status is unavailable");
}

std::vector<complaint::OrderChoice> complaintOrders(const std::string& studentId) {
    std::vector<complaint::OrderChoice> result;
    std::string refreshError;
    orders().refresh(refreshError);  // 讀失敗時沿用手上的資料
    for (const OrderRecord* order : orders().of(studentId)) {
        for (const StoreOrder& store : order->stores) {
            if (store.status != OrderStatus::Completed) {
                continue;
            }
            // 退款上限是餐點淨額（不含運費、小費），跟財務報表扣退款的算法一樣
            result.push_back({store.id, store.storeId, store.storeName, order->orderedAt, itemSummary(store),
                              store.totalPaid, std::max(store.itemSubtotal - store.itemDiscount, 0)});
        }
    }
    return result;
}

void runOrderDetails(ui::Io& io, OrderStore& store, int orderId, const std::string& studentId) {
    std::string notice;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        const OrderRecord* order = store.find(orderId);
        if (order == nullptr || order->studentId != studentId) {
            return ui::Block{ui::paint(ui::t("找不到這筆訂單。", "Order not found."), ui::color::RED)};
        }

        ui::Block content;
        if (!notice.empty()) {
            content.push_back(ui::paint(notice, ui::color::GRAY));
            content.push_back("");
        }
        content.push_back(ui::t("交易 #", "Transaction #") + std::to_string(order->id));
        const bool cash = isCash(*order);
        content.push_back((cash ? ui::t("下單時間：", "Ordered at: ") : ui::t("付款時間：", "Paid at: ")) +
                          order->orderedAt);
        content.push_back(ui::t("付款方式：", "Payment method: ") +
                          (cash ? ui::t("現金（送達時付款）", "Cash (on delivery)")
                                : ui::t("模擬信用卡", "Simulated card")));
        content.push_back(ui::t("餐點小計：", "Items: ") + money(order->itemSubtotal));
        content.push_back(ui::t("運費：", "Delivery: ") + money(order->deliveryFee));
        content.push_back(ui::t("商品折扣：", "Item discount: ") + money(order->itemDiscount));
        content.push_back(ui::t("運費折抵：", "Delivery discount: ") + money(order->deliveryDiscount));
        content.push_back(ui::t("小費：", "Tip: ") + money(order->tip));
        const OrderAmount total = orderAmount(*order);
        content.push_back(ui::paint(total.totalLabel + money(total.amount), ui::color::BOLD));
        content.push_back("");

        // 顧客下單時寫給店家的備註（存在 order_notes，依逐店訂單編號查）。每次重畫讀一次整個檔；
        // 備註檔讀不到或格式錯誤時當作沒有備註，不影響訂單明細
        std::string notesError;
        const std::map<int, std::string> notes = order_notes::loadAll(notesError).value_or(std::map<int, std::string>{});
        const std::size_t noteWidth = ui::screenWidth() > 16 ? ui::screenWidth() - 16 : 1;

        for (const StoreOrder& storeOrder : order->stores) {
            content.push_back(ui::paint(ui::t("店家訂單 #", "Store order #") + std::to_string(storeOrder.id) + "  " + storeOrder.storeName,
                                        ui::color::BOLD));
            for (const OrderLine& item : storeOrder.items) {
                content.push_back("  " + item.itemName + " ×" + std::to_string(item.quantity) + "  " +
                                  money(item.unitPrice) + ui::t("／份", " each"));
            }
            if (const auto note = notes.find(storeOrder.id); note != notes.end()) {
                const ui::Block noteLines = order_notes::wrapNote(note->second, noteWidth);
                for (std::size_t i = 0; i < noteLines.size(); ++i) {
                    content.push_back((i == 0 ? "  📝 " + ui::t("備註：", "Note: ") : std::string(11, ' ')) +
                                      noteLines[i]);
                }
            }
            content.push_back("  " + storeAmountLabel(storeOrder, cash) + money(storeOrder.totalPaid) + "  " +
                              storeOrderStatusName(storeOrder.status, cash));
            const complaint::Complaint* existingComplaint = complaint::complaints().ofOrder(storeOrder.id);
            if (existingComplaint != nullptr) {
                content.push_back("  " + ui::t("售後：", "After-sales: ") +
                                  complaint::statusName(existingComplaint->status, existingComplaint->refund));
                if (!existingComplaint->reply.empty()) {
                    content.push_back("  " + ui::t("店家回覆：", "Reply: ") + existingComplaint->reply);
                }
            } else if (storeOrder.status == OrderStatus::Paid) {
                // 店家還沒接單：餐點還沒做，不顯示確認收餐按鈕；可以取消（信用卡全額退回，現金還沒付）
                content.push_back("  " + ui::paint(ui::t("店家接單後才能確認收餐。",
                                                         "You can confirm receipt after the restaurant accepts."),
                                                   ui::color::GRAY));
                const int storeOrderId = storeOrder.id;
                content.push_back(keys.add([&store, &notice, storeOrderId, studentId, cash](ui::Io&) {
                                      std::string error;
                                      if (!store.cancelByCustomer(storeOrderId, studentId, error)) {
                                          notice = error;
                                      } else if (cash) {
                                          notice = ui::t("已取消這家店的訂單，不需付款。",
                                                         "Order cancelled; nothing to pay.");
                                      } else {
                                          notice = ui::t("已取消這家店的訂單，款項已退回（本機模擬）。",
                                                         "Order cancelled; refunded (offline simulation).");
                                      }
                                  }) +
                                  " " + ui::t("取消這家店的訂單（店家接單前可取消）", "Cancel this store order (before it is accepted)"));
            } else if (storeOrder.status == OrderStatus::Cancelled) {
                // 已取消：沒有餐點可確認，也不需要售後退款

            } else if (storeOrder.status == OrderStatus::Delivering) {
                const int storeOrderId = storeOrder.id;
                content.push_back(keys.add([&store, &notice, storeOrderId, studentId](ui::Io&) {
                                      std::string error;
                                      if (store.markCompleted(storeOrderId, studentId, error)) {
                                          notice = ui::t("已確認收到餐點。", "Receipt confirmed.");
                                      } else {
                                          notice = error;
                                      }
                                  }) +
                                  " " + ui::t("確認已收到這家店的餐點", "Confirm receipt from this store"));
            } else {
                content.push_back(keys.add([](ui::Io& actionIo) {
                                      ui::openFeature(actionIo, ui::Feature::Complaint);
                                  }) +
                                  " " + ui::t("回報問題／申請退款", "Report an issue / request a refund"));
            }
            content.push_back("");
        }

        content.push_back(keys.add([&notice, order](ui::Io&) {
                              std::vector<cart::CartLine> lines;
                              for (const StoreOrder& storeOrder : order->stores) {
                                  for (const OrderLine& item : storeOrder.items) {
                                      lines.push_back({storeOrder.storeId, storeOrder.storeName, item.itemId,
                                                       item.itemName, item.unitPrice, item.quantity, 0});
                                  }
                              }
                              const cart::CartImportResult result = cart::addCurrentMenuItems(lines);
                              if (!result.succeeded()) {
                                  notice = result.error;
                                  return;
                              }
                              notice = ui::t("已加入購物車 ", "Added to cart: ") +
                                       std::to_string(result.added.size()) +
                                       ui::t(" 種品項。", " item types.");
                              if (!result.skipped.empty()) {
                                  notice += ui::t(" 略過缺貨或已下架品項：", " Skipped unavailable items: ");
                                  for (std::size_t i = 0; i < result.skipped.size(); ++i) {
                                      if (i > 0) {
                                          notice += "、";
                                      }
                                      notice += result.skipped[i].itemName;
                                  }
                              }
                          }) +
                          " " + ui::t("一鍵重新訂購", "Reorder"));
        return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("訂單明細", "Order details"));
    });
}

}  // namespace

std::string budgetAlert(const std::string& studentId, schedule::Minutes now) {
    SpendingSummary summary;
    std::string error;
    if (!orders().spendingSummary(studentId, now, summary, error)) {
        return ui::t("無法計算本月餐費：", "Could not calculate monthly spending: ") + error;
    }
    switch (orders().budgetState(studentId, summary.thisMonth)) {
        case BudgetState::NotSet:
        case BudgetState::WithinLimit: return "";
        case BudgetState::NearLimit:
            return ui::t("提醒：本月餐費已達月上限 80%。", "Reminder: this month's spending reached 80% of the limit.");
        case BudgetState::LimitReached:
            return ui::t("提醒：本月餐費已達或超過月上限。",
                         "Reminder: this month's spending reached or exceeded the limit.");
    }
    return "";
}

void runCustomerOrders(ui::Io& io, OrderStore& store, const schedule::Clock& clock) {
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        ui::runScreen(io, [](ui::Hotkeys&) {
            return ui::Block{ui::paint(ui::t("請先登入顧客帳號。", "Log in to your customer account first."),
                                       ui::color::RED)};
        });
        return;
    }
    if (!store.ready()) {
        ui::runScreen(io, [](ui::Hotkeys&) {
            return ui::Block{ui::paint(loadNotice(), ui::color::RED)};
        });
        return;
    }
    const std::string studentId = user->studentId;
    std::string notice;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        ui::Block content;
        if (!notice.empty()) {
            content.push_back(ui::paint(notice, ui::color::GRAY));
            content.push_back("");
        }
        SpendingSummary summary;
        std::string error;
        if (!store.spendingSummary(studentId, clock(), summary, error)) {
            content.push_back(ui::paint(ui::t("記帳統計失敗：", "Could not calculate spending: ") + error,
                                        ui::color::RED));
        } else {
            content.push_back(ui::t("今日：", "Today: ") + money(summary.today) + "  " +
                              ui::t("本週：", "This week: ") + money(summary.thisWeek) + "  " +
                              ui::t("本月：", "This month: ") + money(summary.thisMonth));
            const std::optional<int> budget = store.monthlyBudgetOf(studentId);
            content.push_back(budget ? ui::t("月上限：", "Monthly limit: ") + money(*budget) + "  " +
                                               budgetStateName(store.budgetState(studentId, summary.thisMonth))
                                       : budgetStateName(BudgetState::NotSet));
        }
        content.push_back(keys.add([&store, &notice, studentId](ui::Io& actionIo) {
                              const std::optional<int> amount =
                                  ui::readInt(actionIo, ui::t("設定每月餐費上限（元）> ", "Set monthly food limit > "), 1,
                                          std::numeric_limits<int>::max());
                              if (!amount) {
                                  return;
                              }
                              std::string saveError;
                              if (store.setMonthlyBudget(studentId, *amount, saveError)) {
                                  notice = ui::t("月上限已保存。", "Monthly limit saved.");
                              } else {
                                  notice = saveError;
                              }
                          }) +
                          " " + ui::t("設定／修改月上限", "Set / change monthly limit"));

        // 棄單轉賣是面交、不經過店家，沒有訂單編號：只列一行，不能點進明細
        const std::vector<const ResaleRecord*> resales = store.resalesOf(studentId);
        if (!resales.empty()) {
            content.push_back("");
        }
        for (const ResaleRecord* resale : resales) {
            const bool bought = resale->buyerStudentId == studentId;
            content.push_back((bought ? ui::t("購買棄單", "Bought abandoned meal")
                                      : ui::t("棄單已轉賣", "Abandoned meal resold")) +
                              "  " + resale->soldAt + "  " + resale->storeName + "｜" + resale->itemName + "  " +
                              (bought ? money(resale->amount) + ui::t("（面交）", " (hand-over)")
                                      : ui::t("退回 ", "refunded ") + money(resale->amount)));
        }

        const std::vector<const OrderRecord*> history = store.of(studentId);
        if (history.empty()) {
            content.push_back("");
            content.push_back(ui::t("目前沒有訂單。", "There are no orders yet."));
        }
        for (const OrderRecord* order : history) {
            const OrderAmount total = orderAmount(*order);
            const ui::Block card = ui::card(
                keys, [&, orderId = order->id](ui::Io& actionIo) {
                    runOrderDetails(actionIo, store, orderId, studentId);
                },
                {order->orderedAt, storesSummary(*order),
                 orderStatusName(*order) + "  " + total.label + money(total.amount)},
                72, ui::color::LINE, "#" + std::to_string(order->id) + ui::t("（交易）", " (transaction)"));
            content.insert(content.end(), card.begin(), card.end());
            content.push_back("");
        }
        return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("訂單與記帳", "Orders and spending"));
    });
}

void registerCustomerOrdersFeature(const std::filesystem::path& path) {
    loadNotice().clear();
    bool loaded = false;
    {
        const auto lock = common::FileLock::acquire(path);  // 另一個視窗正在存檔時，等它存完再讀
        loaded = orders().load(path, loadNotice());
    }
    if (!loaded) {
        ui::registerFeature(ui::Feature::OrderHistory, [](ui::Io& io) {
            ui::runScreen(io, [](ui::Hotkeys&) {
                return ui::Block{ui::paint(ui::t("訂單資料載入失敗：", "Failed to load order data: ") +
                                               loadNotice(),
                                           ui::color::RED)};
            });
        });
    } else {
        ui::registerFeature(ui::Feature::OrderHistory, [](ui::Io& io) {
            std::string refreshError;
            orders().refresh(refreshError);  // 進入時重新讀檔，看得到店家剛接的單；讀失敗時沿用手上的資料
            complaint::complaints().reload();  // 訂單明細會顯示售後結果，店家剛處理的也要看得到
            runCustomerOrders(io, orders(), schedule::nowTaipei);
        });
    }
    complaint::setOrderSource(complaintOrders);
    // 畫首頁前、直接按 Enter 重新整理時重新讀訂單；畫面每次重畫都用編號重新找訂單
    ui::addDataRefresher([] {
        std::string refreshError;
        orders().refresh(refreshError);  // 讀失敗時沿用手上的資料
    });
    // 前台首頁「再點一次」：目前登入顧客最近點過的店（同一家店只留最新一筆，最多 4 家），
    // 店名、餐點、金額跟「訂單與記帳」明細頁一樣（店家實付）。上面的 refresher 已經在畫首頁前用 safe_file 重讀，這裡只讀記憶體
    ui::setOrderAgainProvider([] {
        std::vector<ui::PastOrder> result;
        const common::User* user = account::currentUser();
        if (user == nullptr) {
            return result;
        }
        std::set<int> seen;
        for (const OrderRecord* order : orders().of(user->studentId)) {
            for (const StoreOrder& store : order->stores) {
                if (result.size() < 4 && seen.insert(store.storeId).second) {
                    result.push_back({store.storeName, itemSummary(store), store.totalPaid});
                }
            }
        }
        return result;
    });
}

}  // namespace customer_orders
