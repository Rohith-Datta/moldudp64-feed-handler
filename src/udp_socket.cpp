#include "udp_socket.hpp"

#include <cerrno>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/time.h>
#include <system_error>
#include <unistd.h>

namespace {

sockaddr_in loopback(std::uint16_t port) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return address;
}

[[noreturn]] void socket_error(const char* operation, int error = errno) {
    throw std::system_error(error, std::generic_category(), operation);
}

} // namespace

UdpSocket::UdpSocket() : fd_(::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0)) {
    if (fd_ < 0) {
        socket_error("socket");
    }

    // Port zero lets the OS pick a free port. The timeout keeps a failed demo from hanging.
    const auto address = loopback(0);
    const timeval timeout{2, 0};
    if (::bind(fd_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) < 0 ||
        ::setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
        // A failed constructor skips the destructor, so close the socket here.
        const int error = errno;
        ::close(fd_);
        socket_error("configure loopback socket", error);
    }
}

UdpSocket::~UdpSocket() {
    ::close(fd_);
}

std::uint16_t UdpSocket::port() const {
    sockaddr_in address{};
    socklen_t length = sizeof(address);
    if (::getsockname(fd_, reinterpret_cast<sockaddr*>(&address), &length) < 0) {
        socket_error("getsockname");
    }
    return ntohs(address.sin_port);
}

void UdpSocket::send_to(std::uint16_t destination_port,
                        std::span<const std::uint8_t> payload) const {
    const auto address = loopback(destination_port);
    if (::sendto(fd_, payload.data(), payload.size(), 0,
                 reinterpret_cast<const sockaddr*>(&address), sizeof(address)) < 0) {
        socket_error("sendto");
    }
}

std::size_t UdpSocket::receive(std::span<std::uint8_t> buffer) const {
    // On Linux, MSG_TRUNC reports the full datagram length even if the buffer is smaller.
    const auto length = ::recv(fd_, buffer.data(), buffer.size(), MSG_TRUNC);
    if (length < 0) {
        socket_error("recv");
    }
    const auto size = static_cast<std::size_t>(length);
    if (size > buffer.size()) {
        throw std::runtime_error("UDP datagram exceeded the receive buffer");
    }
    return size;
}

void UdpSocket::send_group(const char* group, std::uint16_t port,
                           std::span<const std::uint8_t> payload) const {
    auto address = loopback(port);
    in_addr interface = address.sin_addr;
    if (setsockopt(fd_, IPPROTO_IP, IP_MULTICAST_IF, &interface, sizeof(interface)) < 0)
        socket_error("select multicast interface");
    address.sin_addr.s_addr = inet_addr(group);
    if (sendto(fd_, payload.data(), payload.size(), 0,
               reinterpret_cast<const sockaddr*>(&address), sizeof(address)) < 0)
        socket_error("send multicast");
}
