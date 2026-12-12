#include "ingress.hpp"
#include "udp_socket.hpp"
#include <stdexcept>

// Fill every slot, leave one datagram waiting in the kernel, then reuse slot 0.
int main() {
    Ingress rx(false);
    UdpSocket tx;
    for (unsigned seq = 0; seq <= Ingress::capacity; ++seq) {
        std::array<std::uint8_t, 1> wire{static_cast<std::uint8_t>(seq)};
        tx.send_to(rx.port(), wire);
        unsigned count = rx.receive(1, 100);
        if (count != (seq < Ingress::capacity ? 1u : 0u))
            throw std::runtime_error("incorrect ring capacity");
    }
    unsigned next = 0;
    auto check = [&](auto bytes) {
        if (bytes.size() != 1 || bytes[0] != next++) throw std::runtime_error("overwritten slot");
    };
    rx.drain(check);
    if (rx.receive(16, 100) != 1) throw std::runtime_error("kernel backlog lost");
    rx.drain(check);
    std::array<std::uint8_t, Ingress::mtu + 1> large{};
    tx.send_to(rx.port(), large);
    try { rx.receive(1, 100); }
    catch (const std::runtime_error&) { return next == Ingress::capacity + 1 ? 0 : 1; }
    throw std::runtime_error("truncation was accepted");
}
