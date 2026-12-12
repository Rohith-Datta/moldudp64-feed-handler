#pragma once
#include "moldudp64.hpp"
#include <array>
namespace recovery {
inline constexpr std::string_view session = "DEMO      ";
inline std::array<std::uint8_t, 20> request_bytes(std::uint64_t sequence) {
    std::array<std::uint8_t, 20> wire{};
    for (std::size_t i = 0; i < session.size(); ++i) {
        wire[i] = static_cast<std::uint8_t>(session[i]);
    }
    // Request header: session, first missing sequence, number of messages.
    for (unsigned i = 0; i < 8; ++i) {
        wire[17 - i] = static_cast<std::uint8_t>(sequence >> (8 * i));
    }
    wire[19] = 1;
    return wire;
}

inline std::uint64_t request_sequence(moldudp64::Bytes wire) {
    if (wire.size() != 20 ||
        std::string_view{reinterpret_cast<const char*>(wire.data()), 10} != session ||
        wire[18] != 0 || wire[19] != 1) {
        throw std::runtime_error("invalid one-message resend request");
    }
    std::uint64_t sequence = 0;
    for (const auto byte : wire.subspan(10, 8)) {
        sequence = (sequence << 8) | byte;
    }
    return sequence;
}

}
