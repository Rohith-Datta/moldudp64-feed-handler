#include "ingress.hpp"
#include <arpa/inet.h>
#include <cerrno>
#include <algorithm>
#include <stdexcept>
#include <system_error>
#include <sys/epoll.h>
#include <unistd.h>

namespace {
int checked(int value, const char* operation) {
    if (value < 0) throw std::system_error(errno, std::generic_category(), operation);
    return value;
}
}

Ingress::Ingress(bool multicast) {
    try {
        socket_ = checked(socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0), "socket");
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(multicast ? INADDR_ANY : INADDR_LOOPBACK);
        checked(bind(socket_, reinterpret_cast<sockaddr*>(&address), sizeof(address)), "bind");
        socklen_t length = sizeof(address);
        checked(getsockname(socket_, reinterpret_cast<sockaddr*>(&address), &length), "getsockname");
        port_ = ntohs(address.sin_port);
        if (multicast) {
            for (const auto group : {"239.192.0.1", "239.192.0.2"}) {
                ip_mreq membership{};
                membership.imr_interface.s_addr = htonl(INADDR_LOOPBACK);
                membership.imr_multiaddr.s_addr = inet_addr(group);
                checked(setsockopt(socket_, IPPROTO_IP, IP_ADD_MEMBERSHIP, &membership,
                                   sizeof(membership)), "join multicast");
            }
        }
        poller_ = checked(epoll_create1(EPOLL_CLOEXEC), "epoll_create1");
        epoll_event event{};
        event.events = EPOLLIN;
        checked(epoll_ctl(poller_, EPOLL_CTL_ADD, socket_, &event), "register UDP socket");
    } catch (...) {
        if (socket_ >= 0) close(socket_);
        if (poller_ >= 0) close(poller_);
        throw;
    }
}

Ingress::~Ingress() {
    close(poller_);
    close(socket_);
}

unsigned Ingress::receive(unsigned batch, int timeout_ms) {
    if (batch < 1 || batch > max_batch) throw std::invalid_argument("invalid batch size");
    const auto head = head_.load(std::memory_order_relaxed);
    const auto used = head - tail_.load(std::memory_order_acquire);
    batch = std::min(batch, capacity - used);
    if (!batch) return 0;
    epoll_event event{};
    auto ready = epoll_wait(poller_, &event, 1, timeout_ms);
    if (ready < 0 && errno == EINTR) return 0;
    if (!checked(ready, "epoll_wait")) return 0;
    std::array<mmsghdr, max_batch> messages{};
    std::array<iovec, max_batch> buffers{};
    for (unsigned i = 0; i < batch; ++i) {
        auto& slot = slots_[(head + i) % capacity];
        buffers[i] = {slot.bytes.data(), slot.bytes.size()};
        messages[i].msg_hdr.msg_iov = &buffers[i];
        messages[i].msg_hdr.msg_iovlen = 1;
    }
    auto count = recvmmsg(socket_, messages.data(), batch, MSG_DONTWAIT, nullptr);
    if (count < 0 && (errno == EAGAIN || errno == EINTR)) return 0;
    checked(count, "recvmmsg");
    for (int i = 0; i < count; ++i) {
        if (messages[i].msg_hdr.msg_flags & MSG_TRUNC) throw std::runtime_error("datagram exceeds ingress MTU");
        slots_[(head + i) % capacity].size = messages[i].msg_len;
    }
    head_.store(head + count, std::memory_order_release);
    return count;
}
