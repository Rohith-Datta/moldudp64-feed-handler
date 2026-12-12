#include "moldudp64.hpp"
#include "sequencer.hpp"

#include <array>
#include <iostream>
#include <string_view>
#include <vector>

int main() {
    Sequencer sequencer{100};
    std::vector<std::uint64_t> seen;
    for (const auto sequence : {100, 102, 102, 101}) {
        const std::array<std::string_view, 1> body{"demo"};
        const auto wire = moldudp64::encode_data_packet("DEMO      ", sequence, body);
        for (const auto& update : sequencer.accept(moldudp64::decode_data_packet(wire))) {
            seen.push_back(update.sequence);
            std::cout << update.sequence << '\n';
        }
    }
    return seen == std::vector<std::uint64_t>{100, 101, 102} ? 0 : 1;
}
