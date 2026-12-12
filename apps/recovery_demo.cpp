#include "replay.hpp"

#include <iostream>
#include <string_view>
#include <vector>

int main(int argc, char** argv) {
    const std::string_view mode = argc > 1 ? argv[1] : "lost";
    Scenario scenario;
    bool dual = false;
    unsigned wait_us = 0;

    if (mode == "lost") {
        scenario = Scenario::lost;
    } else if (mode == "timeout") {
        scenario = Scenario::unavailable;
    } else if (ENABLE_DUAL_FEED && (mode == "backup" || mode == "both-lost")) {
        dual = true;
        wait_us = 7;
        scenario = mode == "backup" ? Scenario::late_b : Scenario::lost;
    } else {
        std::cerr << "Unknown scenario: " << mode << '\n';
        return 2;
    }

    const auto result = replay(scenario, dual, wait_us, true);
    std::cout << "Delivered:";
    for (const auto sequence : result.delivered) {
        std::cout << ' ' << sequence;
    }
    std::cout << "\nResend requests: " << result.requests
              << "\nTimed out: " << (result.timed_out ? "yes" : "no") << '\n';

    if (mode == "timeout") {
        return result.timed_out && result.requests > 1 &&
               result.delivered == std::vector<std::uint64_t>{100} ? 0 : 1;
    }
    const unsigned expected_requests = mode == "backup" ? 0 : 1;
    return !result.timed_out && result.requests == expected_requests &&
           result.delivered == std::vector<std::uint64_t>{100, 101, 102, 103} ? 0 : 1;
}
