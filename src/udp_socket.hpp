#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

// Owns one IPv4 UDP socket bound to localhost. The OS picks the port.
class UdpSocket {
public:
    UdpSocket();
    ~UdpSocket();

    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    std::uint16_t port() const;
    void send_to(std::uint16_t destination_port,
                 std::span<const std::uint8_t> payload) const;
    void send_group(const char* group, std::uint16_t port, std::span<const std::uint8_t> payload) const;
    std::size_t receive(std::span<std::uint8_t> buffer) const;

private:
    int fd_;
};
