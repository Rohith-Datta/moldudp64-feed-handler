#pragma once

#include <cstdint>
#include <vector>
#include <functional>
#include <string_view>

enum class Scenario { late_a, late_b, lost, unavailable };

struct ReplayResult {
    unsigned requests = 0;
    bool timed_out = false;
    std::vector<std::uint64_t> delivered;
    std::vector<unsigned> delivery_us;
    std::vector<unsigned> gap_recovery_us;
};

ReplayResult replay(Scenario scenario, bool dual_feed, unsigned wait_us,
                    bool use_loopback, unsigned variation = 0,
                    std::uint64_t first_sequence = 100,
                    const std::function<void(std::uint64_t, std::string_view)>& commit = {});
