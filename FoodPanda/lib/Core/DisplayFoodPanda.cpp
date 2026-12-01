#include "DisplayFoodPanda.h"
#include <iomanip>
#include <iostream>

namespace{
constexpr int kInnerWidth = 60;

void printBorder(char edge){
    std::cout << edge << std::string(kInnerWidth, '-') << edge << '\n';
}

void printCentered(const std::string& text){
    const int padding = kInnerWidth - static_cast<int>(text.size());
    const int left = padding>0 ? padding/2 : 0;
    const int right = padding>0 ? padding-left:0;
    std::cout << '|' << std::string(left, ' ') << text
              << std::string(right, ' ') << "|\n";
}
} // namespace

void displayFoodPanda(const RestaurantBrowser& browser, const std::string& message){
    const auto items = browser.getCurrentItems();
    const int totalPages = browser.getTotalPages();
    const char* sort = browser.getSortMode() == SortMode::IdAscending ? "ID ascending"
                     : browser.getSortMode() == SortMode::DeliveryFeeAscending ? "Fee ascending"
                     : "Rating descending";

    printBorder(' ');
    printCentered("FoodPanda Restaurant Browser");
    printBorder('|');
    std::cout << "| "  << std::left << std::setw(10) << "ID"
              << " | " << std::setw(24) << "Restaurant"
              << " | " << std::right << std::setw(9) << "Fee"
              << " | " << std::setw(6) << "Rating" << " |\n";
    printBorder('|');
    for (const auto& r:items){
        const std::string rating = std::to_string(r.rating/10) + "."
                                 + std::to_string(r.rating%10);
        std::cout << "| "  << std::right << std::setw(10) << r.id
                  << " | " << std::left << std::setw(24) << r.name.substr(0, 24)
                  << " | " << std::right << std::setw(9) << r.deliveryFee
                  << " | " << std::setw(6) << rating << " |\n";
    }
    if (items.empty()) printCentered("No matching restaurants");
    printBorder('|');
    printCentered("Page " + std::to_string(browser.getCurrentPage()) + " / "
                  + std::to_string(totalPages));
    printBorder(' ');
    std::cout << std::left
              << "Max fee: " << browser.getMaxDeliveryFee()
              << " | Min rating: " << browser.getMinRating()
              << " (-1 = off) | Sort: " << sort << '\n'
              << "\n[n] next page    [p] previous page    [q] quit\n"
              << "[fee N] max fee    [rating N] min rating    [clear] reset filters\n"
              << "[sort id/fee/rating] sort    [update ID FEE RATING] update restaurant\n"
              << ">> " << message << "\n\ncommand> " << std::flush;
}
