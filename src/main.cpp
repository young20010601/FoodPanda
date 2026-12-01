#include "common/input.h"

#include <iostream>
#include <string>

int main() {
    while (true) {
        std::cout << "\x1b[2J\x1b[H";  // 清畫面並把游標移到左上角
        std::cout << "=== 訂餐系統 ===\n"
                  << "1. 開始點餐\n"
                  << "0. 離開\n";

        const auto choice = common::readInt("請選擇：", 0, 1);
        if (!choice || *choice == 0) {
            break;
        }

        // 各模組完成後，在這裡接上對應的功能
        std::cout << "這個功能還沒做好，按 Enter 回到主選單。";
        std::string line;
        if (!std::getline(std::cin, line)) {
            break;
        }
    }
    std::cout << "再見！\n";
}
