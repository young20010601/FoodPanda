#include "cart/cart.h"

#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "account/account.h"
#include "cart/screen.h"
#include "menu/screen.h"
#include "ui/features.h"
#include "ui/widgets.h"

namespace {

cart::CartLine burger(int quantity, int price = 100) {
    return {1, "測試便當店", 101, "招牌便當", price, quantity};
}

cart::CartLine tea(int quantity, int price = 50) {
    return {2, "測試飲料店", 201, "紅茶", price, quantity};
}

std::vector<cart::DeliveryCharge> twoStoreFees(int first = 20, int second = 15) {
    return {{1, first}, {2, second}};
}

TEST(CartModelTest, AddsAndCombinesItemsWithinStock) {
    cart::Cart cart;
    EXPECT_EQ(cart.addItem(burger(1), 3), cart::CartChangeResult::Ok);
    EXPECT_EQ(cart.addItem(burger(2), 3), cart::CartChangeResult::Ok);
    ASSERT_EQ(cart.items().size(), 1u);
    EXPECT_EQ(cart.items()[0].quantity, 3);
    EXPECT_EQ(cart.addItem(burger(1), 3), cart::CartChangeResult::InsufficientStock);
}

TEST(CartModelTest, RejectsSoldOutItemsAndSupportsQuantityChangesAndRemoval) {
    cart::Cart cart;
    EXPECT_EQ(cart.addItem(burger(1), 0), cart::CartChangeResult::SoldOut);
    EXPECT_EQ(cart.addItem(burger(1), -2), cart::CartChangeResult::InvalidItem);
    ASSERT_EQ(cart.addItem(burger(1), 5), cart::CartChangeResult::Ok);
    EXPECT_EQ(cart.setQuantity(101, 4, 5), cart::CartChangeResult::Ok);
    EXPECT_EQ(cart.setQuantity(101, 6, 5), cart::CartChangeResult::InsufficientStock);
    EXPECT_EQ(cart.setQuantity(101, 0), cart::CartChangeResult::InvalidItem);
    EXPECT_EQ(cart.setQuantity(999, 1), cart::CartChangeResult::ItemNotFound);
    EXPECT_TRUE(cart.removeItem(101));
    EXPECT_FALSE(cart.removeItem(101));
    EXPECT_TRUE(cart.empty());
}

TEST(CartPricingTest, ReturnsOriginalTotalWhenNoPromotionApplies) {
    const auto result = cart::findBestPrice({burger(2), tea(1)}, twoStoreFees(20, 15), {});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->itemSubtotal, 250);
    EXPECT_EQ(result.quote->deliveryFee, 35);
    EXPECT_EQ(result.quote->originalTotal, 285);
    EXPECT_TRUE(result.quote->promotionName.empty());
    EXPECT_EQ(result.quote->totalDiscount, 0);
    EXPECT_EQ(result.quote->amountDue, 285);
}

TEST(CartPricingTest, ChoosesTheLowestSingleEligiblePromotion) {
    const std::vector<cart::Promotion> promotions = {
        cart::StorePercentPromotion{"指定店家 9 折", 1, 10},
        cart::ItemPercentPromotion{"紅茶半價", 201, 50},
        cart::OrderPercentPromotion{"棄單 8 折券", 20},
        cart::FreeShippingPromotion{"滿額免運"},
    };
    const auto result = cart::findBestPrice({burger(2), tea(1)}, twoStoreFees(), promotions);

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->promotionName, "棄單 8 折券");
    EXPECT_EQ(result.quote->itemDiscount, 50);
    EXPECT_EQ(result.quote->deliveryDiscount, 0);
    EXPECT_EQ(result.quote->amountDue, 235);
}

TEST(CartPricingTest, DoesNotStackPromotions) {
    const std::vector<cart::Promotion> promotions = {
        cart::StorePercentPromotion{"店家折扣", 1, 10},
        cart::ItemPercentPromotion{"商品折扣", 201, 50},
    };
    const auto result = cart::findBestPrice({burger(2), tea(1)}, twoStoreFees(), promotions);

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->promotionName, "商品折扣");
    EXPECT_EQ(result.quote->itemDiscount, 25);
    EXPECT_EQ(result.quote->amountDue, 260);
}

TEST(CartPricingTest, AppliesFreeShippingPerStoreAtTheThreshold) {
    const auto result = cart::findBestPrice(
        {burger(1, 179), tea(1, 178)}, twoStoreFees(20, 15),
        {cart::FreeShippingPromotion{"滿 $179 免運"}});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->promotionName, "滿 $179 免運");
    EXPECT_EQ(result.quote->deliveryDiscount, 20);
    ASSERT_EQ(result.quote->stores.size(), 2u);
    EXPECT_EQ(result.quote->stores[0].storeId, 1);
    EXPECT_EQ(result.quote->stores[0].deliveryPayable, 0);
    EXPECT_EQ(result.quote->stores[1].storeId, 2);
    EXPECT_EQ(result.quote->stores[1].deliveryPayable, 15);
}

TEST(CartPricingTest, RoundsPercentageDiscountHalfUpToWholeDollars) {
    const auto result = cart::findBestPrice(
        {burger(1, 15)}, {{1, 0}}, {cart::StorePercentPromotion{"9 折", 1, 10}});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->itemDiscount, 2);
    EXPECT_EQ(result.quote->amountDue, 13);
}

TEST(CartPricingTest, HandlesMaximumWholeDollarDiscountWithoutOverflow) {
    const auto result = cart::findBestPrice(
        {burger(std::numeric_limits<int>::max(), 1)}, {{1, 0}},
        {cart::OrderPercentPromotion{"全額折抵", 100}});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->itemDiscount, std::numeric_limits<int>::max());
    EXPECT_EQ(result.quote->amountDue, 0);
}

TEST(CartPricingTest, CalculatesBuyXGetYForRepeatedGroups) {
    const auto result = cart::findBestPrice(
        {burger(6)}, {{1, 0}}, {cart::BuyXGetYPromotion{"買二送一", 101, 2, 1}});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->itemDiscount, 200);
    EXPECT_EQ(result.quote->amountDue, 400);
}

TEST(CartPricingTest, BreaksPriceTiesByPromotionName) {
    const auto result = cart::findBestPrice(
        {burger(1)}, {{1, 0}},
        {cart::OrderPercentPromotion{"B優惠", 10}, cart::OrderPercentPromotion{"A優惠", 10}});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->promotionName, "A優惠");
}

TEST(CartPricingTest, ReportsInvalidAndIncompleteInputs) {
    EXPECT_EQ(cart::findBestPrice({}, {}, {}).error, cart::PricingError::EmptyCart);
    EXPECT_EQ(cart::findBestPrice({burger(1)}, {}, {}).error, cart::PricingError::MissingDeliveryCharge);
    EXPECT_EQ(cart::findBestPrice({burger(1)}, {{2, 10}}, {}).error,
              cart::PricingError::UnexpectedDeliveryCharge);
    EXPECT_EQ(cart::findBestPrice({burger(1)}, {{1, -1}}, {}).error,
              cart::PricingError::InvalidDeliveryCharge);
    EXPECT_EQ(cart::findBestPrice({burger(1)}, {{1, 0}, {1, 1}}, {}).error,
              cart::PricingError::InvalidDeliveryCharge);
    EXPECT_EQ(cart::findBestPrice({burger(1), burger(2)}, {{1, 0}}, {}).error,
              cart::PricingError::DuplicateItem);
    EXPECT_EQ(cart::findBestPrice({{1, "同店", 101, "餐點甲", 10, 1},
                                   {1, "不同店名", 102, "餐點乙", 10, 1}},
                                  {{1, 0}}, {})
                  .error,
              cart::PricingError::InvalidCartLine);
    EXPECT_EQ(cart::findBestPrice({{1, "測試店", 101, "無價格餐點", 0, 1}}, {{1, 0}}, {}).error,
              cart::PricingError::InvalidCartLine);
    EXPECT_EQ(cart::findBestPrice({burger(1)}, {{1, 0}},
                                  {cart::OrderPercentPromotion{"無效折扣", 101}})
                  .error,
              cart::PricingError::InvalidPromotion);
    EXPECT_EQ(cart::findBestPrice({burger(1)}, {{1, 0}},
                                  {cart::OrderPercentPromotion{"", 20}})
                  .error,
              cart::PricingError::InvalidPromotion);
}

TEST(CartPricingTest, RejectsAmountsThatOverflowInt) {
    const auto result = cart::findBestPrice(
        {burger(std::numeric_limits<int>::max())}, {{1, 0}}, {});
    EXPECT_EQ(result.error, cart::PricingError::AmountOverflow);
    EXPECT_FALSE(result.quote.has_value());
}

TEST(CartScreenTest, MenuSelectionAddsItemAndCheckoutShowsPriceBreakdown) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_cart_screen_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            account::logout();
            std::filesystem::remove_all(path);
            ui::setLang(ui::Lang::Zh);
        }
    } cleanup{dir};

    ui::setLang(ui::Lang::Zh);
    menu::registerMenuFeature(dir / "stores.txt");
    cart::registerCartFeatures(dir / "cart_data.txt");
    account::setCurrentUser({"B12902001", "測試顧客", "資工系"});

    ASSERT_FALSE(menu::catalog().stores().empty());
    const common::Store& store = menu::catalog().stores().front();
    ASSERT_FALSE(store.items.empty());
    const common::MenuItem& item = store.items.front();
    const std::string selection = store.name + "｜" + item.name;

    std::istringstream cartInput("0\n");
    std::ostringstream cartOutput;
    ui::Io cartIo{cartInput, cartOutput};
    ui::openFeature(cartIo, ui::Feature::Cart, selection);
    EXPECT_NE(cartOutput.str().find("已加入購物車"), std::string::npos);

    std::istringstream checkoutInput("0\n1\n\n0\n");
    std::ostringstream checkoutOutput;
    ui::Io checkoutIo{checkoutInput, checkoutOutput};
    ui::openFeature(checkoutIo, ui::Feature::PlaceOrder);
    EXPECT_NE(checkoutOutput.str().find("原價"), std::string::npos);
    EXPECT_NE(checkoutOutput.str().find("折後應付"), std::string::npos);
    EXPECT_NE(checkoutOutput.str().find("棄單 8 折券已加入可用優惠"), std::string::npos);
}

TEST(CartScreenTest, PersistsCartChangesPerCustomerAcrossReloads) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_cart_persistence_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            account::logout();
            std::filesystem::remove_all(path);
            ui::setLang(ui::Lang::Zh);
        }
    } cleanup{dir};

    ui::setLang(ui::Lang::Zh);
    menu::registerMenuFeature(dir / "stores.txt");
    const std::filesystem::path cartPath = dir / "cart_data.txt";
    cart::registerCartFeatures(cartPath);
    EXPECT_TRUE(std::filesystem::exists(cartPath));

    const common::Store* selectedStore = nullptr;
    const common::MenuItem* selectedItem = nullptr;
    for (const common::Store& store : menu::catalog().stores()) {
        for (const common::MenuItem& item : store.items) {
            if (item.stock != 0) {
                selectedStore = &store;
                selectedItem = &item;
                break;
            }
        }
        if (selectedItem != nullptr) {
            break;
        }
    }
    ASSERT_NE(selectedStore, nullptr);
    ASSERT_NE(selectedItem, nullptr);
    const std::string selection = selectedStore->name + "｜" + selectedItem->name;

    account::setCurrentUser({"B12902001", "顧客甲", "資工系"});
    std::istringstream addInput("0\n");
    std::ostringstream addOutput;
    ui::Io addIo{addInput, addOutput};
    ui::openFeature(addIo, ui::Feature::Cart, selection);
    EXPECT_NE(addOutput.str().find("已加入購物車"), std::string::npos);

    account::setCurrentUser({"B12902002", "顧客乙", "資工系"});
    std::istringstream otherUserInput("0\n");
    std::ostringstream otherUserOutput;
    ui::Io otherUserIo{otherUserInput, otherUserOutput};
    ui::openFeature(otherUserIo, ui::Feature::Cart);
    EXPECT_EQ(otherUserOutput.str().find(selectedItem->name), std::string::npos);

    cart::registerCartFeatures(cartPath);
    account::setCurrentUser({"B12902001", "顧客甲", "資工系"});
    std::istringstream changeInput("1\n2\n0\n");
    std::ostringstream changeOutput;
    ui::Io changeIo{changeInput, changeOutput};
    ui::openFeature(changeIo, ui::Feature::Cart);
    EXPECT_NE(changeOutput.str().find("×2"), std::string::npos);

    cart::registerCartFeatures(cartPath);
    std::istringstream reloadInput("0\n");
    std::ostringstream reloadOutput;
    ui::Io reloadIo{reloadInput, reloadOutput};
    ui::openFeature(reloadIo, ui::Feature::Cart);
    EXPECT_NE(reloadOutput.str().find("×2"), std::string::npos);

    std::istringstream removeInput("2\n0\n");
    std::ostringstream removeOutput;
    ui::Io removeIo{removeInput, removeOutput};
    ui::openFeature(removeIo, ui::Feature::Cart);
    EXPECT_NE(removeOutput.str().find("購物車目前是空的"), std::string::npos);

    cart::registerCartFeatures(cartPath);
    std::istringstream emptyInput("0\n");
    std::ostringstream emptyOutput;
    ui::Io emptyIo{emptyInput, emptyOutput};
    ui::openFeature(emptyIo, ui::Feature::Cart);
    EXPECT_EQ(emptyOutput.str().find(selectedItem->name), std::string::npos);
}

TEST(CartScreenTest, SkipsInvalidRowsAndReportsTheLoadWarning) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_cart_invalid_data_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            account::logout();
            std::filesystem::remove_all(path);
            ui::setLang(ui::Lang::Zh);
        }
    } cleanup{dir};

    ui::setLang(ui::Lang::Zh);
    menu::registerMenuFeature(dir / "stores.txt");
    ASSERT_FALSE(menu::catalog().stores().empty());
    const common::Store& store = menu::catalog().stores().front();
    ASSERT_FALSE(store.items.empty());
    const common::MenuItem& item = store.items.front();
    const std::filesystem::path cartPath = dir / "cart_data.txt";
    std::filesystem::create_directories(dir);
    std::ofstream file(cartPath);
    ASSERT_TRUE(file);
    file << "CART|1\n"
         << "I|B12902001|" << store.id << '|' << item.id << "|1\n"
         << "I|INVALID|1|1|1\n";
    file.close();

    cart::registerCartFeatures(cartPath);
    account::setCurrentUser({"B12902001", "測試顧客", "資工系"});
    std::istringstream input("0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    ui::openFeature(io, ui::Feature::Cart);

    EXPECT_NE(output.str().find(item.name), std::string::npos);
    EXPECT_NE(output.str().find("無效或已不可購買的餐點，已略過"), std::string::npos);
}

}  // namespace
