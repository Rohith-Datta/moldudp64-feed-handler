#pragma once

#include "moldudp64.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

struct Update {
    std::uint64_t sequence;
    std::string payload;
};

class Sequencer {
public:
    explicit Sequencer(std::uint64_t first_sequence) : next_(first_sequence) {}

    auto next() const { return next_; }
    auto depth() const { return pending_.size(); }
    std::vector<Update> accept(const moldudp64::DataPacket& packet);
    std::optional<std::uint64_t> missing() const;

private:
    static constexpr std::uint64_t window = 64;

    std::optional<std::uint64_t> next_;
    std::map<std::uint64_t, std::string> pending_;
};
