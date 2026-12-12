#include "moldudp64.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

void check(bool expected, std::string_view message) {
    if (!expected) {
        throw std::runtime_error(std::string{message});
    }
}

int main() {
    // Hand-write the packet so the decoder test does not depend on the encoder.
    constexpr std::uint8_t wire[]{
        'D', 'E', 'M', 'O', ' ', ' ', ' ', ' ', ' ', ' ',
        0, 0, 0, 0, 0, 0, 0, 100, 0, 2,
        0, 3, 'A', 'B', 'C',
        0, 12, 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L'
    };
    const auto packet = moldudp64::decode_data_packet(wire);
    check(packet.session == "DEMO      ", "session ID mismatch");
    check(packet.first_sequence == 100, "first sequence must be 100");
    check(packet.messages.size() == 2, "expected two messages");
    auto cursor = packet.messages;
    auto first = cursor.pop_front();
    auto second = cursor.pop_front();
    check(first.size() == 3 && first[0] == 'A',
          "first message bytes mismatch");
    check(second.size() == 12 && second[11] == 'L',
          "second message bytes mismatch");

    const std::array<std::string_view, 2> updates{"ABC", "ABCDEFGHIJKL"};
    const auto encoded = moldudp64::encode_data_packet("DEMO      ", 100, updates);
    check(std::ranges::equal(encoded, wire), "encoder did not match the fixture");

    // Cut the packet at every byte boundary to cover partial headers, lengths, and payloads.
    for (std::size_t length = 0; length < std::size(wire); ++length) {
        try {
            moldudp64::decode_data_packet(moldudp64::Bytes{wire}.first(length));
        } catch (const moldudp64::PacketError&) {
            continue;
        }
        throw std::runtime_error("a truncated packet was accepted");
    }
    std::cout << "Protocol fixture and all truncated prefixes passed\n";
}
