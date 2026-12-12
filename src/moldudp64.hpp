#pragma once

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace moldudp64 {

using Bytes = std::span<const std::uint8_t>;

struct PacketError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// A lightweight cursor over blocks already validated by decode_data_packet.
class MessageCursor {
public:
    Bytes pop_front() {
        if (!count_) throw std::out_of_range("no more messages");
        const auto length = unsigned(bytes_[0]) * 256 + bytes_[1];
        auto value = bytes_.subspan(2, length);
        bytes_ = bytes_.subspan(2 + length);
        --count_;
        return value;
    }
    auto size() const { return count_; }
private:
    friend struct DataPacket;
    MessageCursor(Bytes bytes, unsigned count) : bytes_(bytes), count_(count) {}
    Bytes bytes_;
    unsigned count_;
};

struct DataPacket {
    std::string_view session;
    // Message i has sequence first_sequence + i. The packet carries only the first number.
    std::uint64_t first_sequence;
    MessageCursor messages;
private:
    friend DataPacket decode_data_packet(Bytes);
    DataPacket(std::string_view id, std::uint64_t first, Bytes blocks, unsigned count)
        : session(id), first_sequence(first), messages(blocks, count) {}
};

// The returned views borrow the datagram bytes. Use them before reusing the buffer.
DataPacket decode_data_packet(Bytes datagram);

std::vector<std::uint8_t> encode_data_packet(
    std::string_view session, std::uint64_t first_sequence,
    std::span<const std::string_view> messages);

} // namespace moldudp64
