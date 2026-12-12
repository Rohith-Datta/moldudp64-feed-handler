#include "sequencer.hpp"
#include <array>
#include <limits>
#include <stdexcept>
#include <random>
#include <algorithm>

auto add(Sequencer& book, std::uint64_t sequence) {
    auto value = std::to_string(sequence);
    const std::array<std::string_view, 1> payload{value};
    auto wire = moldudp64::encode_data_packet("DEMO      ", sequence, payload);
    return book.accept(moldudp64::decode_data_packet(wire));
}
int main() {
    std::mt19937 rng(177);
    for (unsigned trial = 0; trial < 256; ++trial) {
        Sequencer book(0);
        std::array<unsigned,64> order{};
        std::iota(order.begin(), order.end(), 0);
        std::shuffle(order.begin(), order.end(), rng);
        unsigned next = 0;
        for (auto seq : order) {
            for (auto& u : add(book, seq)) {
                if (u.sequence != next || u.payload != std::to_string(next))
                    throw std::runtime_error("oracle mismatch");
                ++next;
            }
            if (!add(book, seq).empty()) throw std::runtime_error("duplicate delivered");
        }
        if (next != 64 || book.missing()) throw std::runtime_error("incomplete stream");
    }
    const auto last = std::numeric_limits<std::uint64_t>::max();
    Sequencer final(last);
    if (add(final, last).size() != 1 || !add(final, last).empty())
        throw std::runtime_error("sequence rollover");
    Sequencer bounded(0);
    try { add(bounded, 64); } catch (const std::runtime_error&) { return 0; }
    throw std::runtime_error("window overflow accepted");
}
