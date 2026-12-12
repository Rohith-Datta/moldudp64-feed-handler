#include "replay.hpp"
#include <gtest/gtest.h>

TEST(Recovery, BackupBeatsTimer) {
    auto result = replay(Scenario::late_b, true, 7, false);
    EXPECT_EQ(result.requests, 0u);
    EXPECT_EQ(result.delivered, (std::vector<std::uint64_t>{100,101,102,103}));
}
TEST(Recovery, MissingHistoryPreservesPrefix) {
    auto result = replay(Scenario::unavailable, true, 7, false);
    EXPECT_TRUE(result.timed_out);
    EXPECT_EQ(result.delivered, (std::vector<std::uint64_t>{100}));
}
