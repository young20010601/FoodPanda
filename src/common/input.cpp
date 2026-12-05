#include "common/input.h"

#include <charconv>
#include <iostream>
#include <system_error>

namespace common {

std::optional<std::string> readLine(std::istream& in) {
    std::string line;
    if (!std::getline(in, line)) {
        return std::nullopt;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    return line;
}

std::optional<int> parseInt(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos) {
        return std::nullopt;
    }
    const auto last = text.find_last_not_of(" \t\r");
    const char* begin = text.data() + first;
    const char* end = text.data() + last + 1;

    int value = 0;
    const auto [ptr, ec] = std::from_chars(begin, end, value);
    if (ec != std::errc() || ptr != end) {
        return std::nullopt;
    }
    return value;
}

std::optional<int> readInt(const std::string& prompt, int min, int max) {
    std::string line;
    while (true) {
        std::cout << prompt;
        if (!std::getline(std::cin, line)) {
            return std::nullopt;
        }
        const auto value = parseInt(line);
        if (value && *value >= min && *value <= max) {
            return value;
        }
        std::cout << "請輸入 " << min << " 到 " << max << " 之間的整數。\n";
    }
}

}  // namespace common
