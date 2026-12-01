#include "RestaurantBrowser.h"
#include <algorithm>
#include <set>
#include <stdexcept>

// Submit only RestaurantBrowser.cpp. Do not change the header or add main().
// Validate before changing state. Exceptions must leave all existing state unchanged.
// Successful filter, sort, and update calls reset to page 1, even if values are unchanged.
// The placeholder returns and (void) casts only make this skeleton compile.

RestaurantBrowser::RestaurantBrowser(const std::vector<Restaurant> &restaurants, int pageSize)
    : restaurants_(restaurants), pageSize_(pageSize) {
    // TODO 1: Require pageSize in 1..8, positive unique IDs, fees >= 0,
    // and ratings in 0..50. Throw std::invalid_argument for invalid input.
    // Empty data is valid. Start on page 1 with no filters and ID ascending.
    // The page size stays fixed after construction.
    if (pageSize < 1 || pageSize > 8)
        throw std::invalid_argument("Page size must be between 1 and 8.");

    std::set<int> id_set;
    for (const Restaurant &restaurant : restaurants_) {
        if (restaurant.id <= 0)
            throw std::invalid_argument("Restaurant ID must be positive.");
        if (restaurant.deliveryFee < 0)
            throw std::invalid_argument("Delivery fee must be non-negative.");
        if (restaurant.rating < 0 || restaurant.rating > 50)
            throw std::invalid_argument("Rating must be between 0 and 50.");
        if (id_set.find(restaurant.id) != id_set.end())
            throw std::invalid_argument("Restaurant IDs must be unique.");
        id_set.insert(restaurant.id);
    }

    std::sort(restaurants_.begin(), restaurants_.end(),
              [this](const Restaurant &a, const Restaurant &b) { return a.id < b.id; });
}
void RestaurantBrowser::setMaxDeliveryFee(int fee) {
    // TODO 2: Require fee >= 0, otherwise throw std::invalid_argument.
    // Set an inclusive maximum fee and reset to page 1. Keep other settings.
    if (fee < 0) {
        throw std::invalid_argument("Max delivery fee must be non-negative.");
    }
    this->maxDeliveryFee_ = fee;
    this->page_ = 1; // Reset to page 1
}
void RestaurantBrowser::setMinRating(int rating) {
    // TODO 3: Require rating in 0..50, otherwise throw std::invalid_argument.
    // Set an inclusive minimum rating and reset to page 1. Keep other settings.
    if (rating < 0 || rating > 50) {
        throw std::invalid_argument("Min rating must be between 0 and 50.");
    }
    this->minRating_ = rating;
    this->page_ = 1; // Reset to page 1
}
void RestaurantBrowser::clearFilters() {
    // TODO 4: Set both filters to disabled and reset to page 1.
    // Keep the current sort mode.
    this->maxDeliveryFee_ = -1;
    this->minRating_ = -1;
    this->page_ = 1;
}
void RestaurantBrowser::setSortMode(SortMode mode) {
    // TODO 5: Accept only the three defined modes, otherwise throw std::invalid_argument.
    // Save the mode and reset to page 1. Keep both filters.
    switch (mode) {
    case SortMode::IdAscending:
    case SortMode::DeliveryFeeAscending:
    case SortMode::RatingDescending:
        this->sortMode_ = mode;
        this->page_ = 1; // Reset to page 1
        break;
    default:
        throw std::invalid_argument("Invalid sort mode.");
    }
}
bool RestaurantBrowser::updateRestaurant(int id, int deliveryFee, int rating) {
    // TODO 6: Validate fee and rating first, using the constructor's limits.
    // Throw std::invalid_argument for invalid values, even if the ID is missing.
    // Search all restaurants, including those hidden by filters.
    // If found, change only fee and rating, reset to page 1, and return true.
    // Keep the ID, name, filters, and sort mode. Do not add new restaurants.
    // If not found, return false and leave all state unchanged.
    // Support repeated updates on up to 100,000 restaurants efficiently.
    if (deliveryFee < 0)
        throw std::invalid_argument("Delivery fee must be non-negative.");
    if (rating < 0 || rating > 50)
        throw std::invalid_argument("Rating must be between 0 and 50.");

    auto it =
        std::lower_bound(this->restaurants_.begin(), this->restaurants_.end(), id,
                         [](const Restaurant &restaurant, int id) { return restaurant.id < id; });

    if (it != this->restaurants_.end() && it->id == id) {
        it->deliveryFee = deliveryFee;
        it->rating = rating;
        this->page_ = 1; // Reset to page 1
        return true;
    }

    return false;
}
std::vector<Restaurant> RestaurantBrowser::getFilteredAndSorted() const {
    // TODO 7: Select restaurants that meet both filters (-1 means disabled).
    // Sort by ID ascending, fee ascending, or rating descending as selected.
    // Break fee/rating ties by ID ascending. Return a copy, preserve source data.
    std::vector<Restaurant> filteredRestaurants;
    for (const Restaurant &restaurant : this->restaurants_) {
        if (this->maxDeliveryFee_ != -1)
            if (restaurant.deliveryFee > this->maxDeliveryFee_)
                continue;
        if (this->minRating_ != -1)
            if (restaurant.rating < this->minRating_)
                continue;
        filteredRestaurants.push_back(restaurant);
    }

    std::sort(filteredRestaurants.begin(), filteredRestaurants.end(),
              [this](const Restaurant &a, const Restaurant &b) {
                  switch (this->sortMode_) {
                  case SortMode::IdAscending:
                      return a.id < b.id;
                  case SortMode::DeliveryFeeAscending:
                      if (a.deliveryFee != b.deliveryFee)
                          return a.deliveryFee < b.deliveryFee;
                      else
                          return a.id < b.id;
                  case SortMode::RatingDescending:
                      if (a.rating != b.rating)
                          return a.rating > b.rating;
                      else
                          return a.id < b.id;
                  }
              });

    return filteredRestaurants;
}
int RestaurantBrowser::getTotalPages() const {
    // TODO 8: Compute pages from the filtered count and pageSize_, rounding up.
    // Return at least 1, even with no matches. Do not change the current page.
    int filteredCount = static_cast<int>(this->getFilteredAndSorted().size());
    if (filteredCount == 0) {
        return 1;
    }
    return (filteredCount + this->pageSize_ - 1) / this->pageSize_; // Round up
}
void RestaurantBrowser::nextPage() {
    // TODO 9: Advance one page unless already on the last page. Do not throw.
    if (this->page_ < this->getTotalPages()) {
        this->page_ = this->page_ + 1;
    }
}
void RestaurantBrowser::prevPage() {
    // TODO 10: Go back one page unless already on page 1. Do not throw.
    if (this->page_ > 1) {
        this->page_ = this->page_ - 1;
    }
}
std::vector<Restaurant> RestaurantBrowser::getCurrentItems() const {
    // TODO 11: Filter and sort first, then return this page (up to pageSize_ items).
    // The last page may be shorter. Return an empty vector if there are no matches.
    // Return a copy without changing data or the current page.
    std::vector<Restaurant> filteredAndSorted = this->getFilteredAndSorted();
    int startIndex = (this->page_ - 1) * this->pageSize_;
    if (startIndex >= filteredAndSorted.size()) {
        return {}; // Return empty vector if startIndex is out of bounds
    }
    int endIndex =
        std::min(startIndex + this->pageSize_, static_cast<int>(filteredAndSorted.size()));
    return std::vector<Restaurant>(filteredAndSorted.begin() + startIndex,
                                   filteredAndSorted.begin() + endIndex);
}
