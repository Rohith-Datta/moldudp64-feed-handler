#include "replay.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <vector>

unsigned p99(std::vector<unsigned>& samples) {
    std::ranges::sort(samples);
    const auto rank = (99 * samples.size() + 99) / 100;
    return samples.at(rank - 1);
}

int main() {
    std::cout << "feed,policy,requests,p99_gap_us,p99_delivery_us,p99_clean_us,p99_gap_affected_us,requests_per_gap\n";
    for (const bool dual : {false, true}) {
        for (const unsigned wait : {0u, 7u}) {
            unsigned requests = 0;
            std::vector<unsigned> deliveries;
            std::vector<unsigned> gaps, clean, affected;
            for (unsigned trial = 0; trial < 120; ++trial) {
                const auto scenario = trial % 3 == 0 ? Scenario::late_a
                                    : trial % 3 == 1 ? Scenario::late_b
                                                     : Scenario::lost;
                const auto result = replay(scenario, dual, wait, false, trial / 3);
                if (result.timed_out || result.delivered.size() != 4 ||
                    result.gap_recovery_us.size() != 1) {
                    throw std::runtime_error("replay violated its delivery expectation");
                }
                requests += result.requests;
                deliveries.insert(deliveries.end(), result.delivery_us.begin(),
                                  result.delivery_us.end());
                // Sequence 100 arrives before the gap. Sequences 101–103
                // either close it or wait behind it in every scenario.
                clean.push_back(result.delivery_us.front());
                affected.insert(affected.end(), result.delivery_us.begin() + 1, result.delivery_us.end());
                gaps.push_back(result.gap_recovery_us.front());
            }
            std::cout << (dual ? "A+B" : "A") << ',' << (wait ? "wait" : "immediate")
                      << ',' << requests << ',' << p99(gaps) << ',' << p99(deliveries)
                      << ',' << p99(clean) << ',' << p99(affected)
                      << ',' << static_cast<double>(requests) / gaps.size() << '\n';
        }
    }
}
