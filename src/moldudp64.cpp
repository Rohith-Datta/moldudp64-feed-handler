#include "moldudp64.hpp"

#include <limits>
#include <string>

namespace moldudp64 {
namespace {

// The header is 10 bytes for the session, 8 for the sequence, and 2 for the count.
constexpr std::size_t session_size = 10;
constexpr std::size_t header_size = 20;
constexpr std::size_t max_udp_payload = 65'507;

std::uint64_t read_big_endian(Bytes bytes) {
    // The packet puts the most significant byte first. Shift it left as we read more bytes.
    std::uint64_t value = 0;
    for (auto byte : bytes) {
        value = (value << 8) | byte;
    }
    return value;
}

void append_big_endian(std::vector<std::uint8_t>& out, std::uint64_t value,
                       unsigned width) {
    for (unsigned remaining = width; remaining > 0; --remaining) {
        out.push_back(static_cast<std::uint8_t>(value >> ((remaining - 1) * 8)));
    }
}

bool fits_sequence_range(std::uint64_t first_sequence, std::size_t count) {
    // Data packets have at least one message. Check the last sequence without adding to it.
    return count - 1 <= std::numeric_limits<std::uint64_t>::max() - first_sequence;
}

} // namespace

DataPacket decode_data_packet(Bytes datagram) {
    if (datagram.size() < header_size) {
        throw PacketError("header is truncated");
    }

    const auto first_sequence = read_big_endian(datagram.subspan(session_size, 8));
    const auto count = read_big_endian(datagram.subspan(18, 2));
    // These counts mark a heartbeat or end of session. This decoder handles data packets.
    if (count == 0 || count == 0xffff) {
        throw PacketError("expected a data packet");
    }
    if (!fits_sequence_range(first_sequence, count)) {
        throw PacketError("message sequence overflows");
    }

    auto remaining = datagram.subspan(header_size);

    // Each block has a two-byte length followed by its payload. Check both before slicing.
    for (std::uint64_t i = 0; i < count; ++i) {
        if (remaining.size() < 2) {
            throw PacketError("message length field is truncated");
        }
        const auto length = read_big_endian(remaining.first(2));
        remaining = remaining.subspan(2);
        if (length > remaining.size()) {
            throw PacketError("update " + std::to_string(first_sequence + i) +
                              " declares " + std::to_string(length) + " bytes, but only " +
                              std::to_string(remaining.size()) + " remain");
        }
        remaining = remaining.subspan(length);
    }

    if (!remaining.empty()) {
        throw PacketError("unexpected bytes after the last message");
    }
    // The caller gets the packet only after every block has passed validation.
    return {std::string_view{reinterpret_cast<const char*>(datagram.data()), session_size},
            first_sequence, datagram.subspan(header_size), static_cast<unsigned>(count)};
}

std::vector<std::uint8_t> encode_data_packet(
    std::string_view session, std::uint64_t first_sequence,
    std::span<const std::string_view> messages) {
    if (session.size() != session_size || messages.empty() ||
        messages.size() >= 0xffff || !fits_sequence_range(first_sequence, messages.size())) {
        throw PacketError("invalid data packet header");
    }

    std::vector<std::uint8_t> bytes(session.begin(), session.end());
    append_big_endian(bytes, first_sequence, 8);
    append_big_endian(bytes, messages.size(), 2);
    for (const auto message : messages) {
        // Leave room for the length field as well as the message itself.
        if (message.size() > max_udp_payload - bytes.size() ||
            max_udp_payload - bytes.size() - message.size() < 2) {
            throw PacketError("messages do not fit in one UDP datagram");
        }
        append_big_endian(bytes, message.size(), 2);
        bytes.insert(bytes.end(), message.begin(), message.end());
    }
    return bytes;
}

} // namespace moldudp64
