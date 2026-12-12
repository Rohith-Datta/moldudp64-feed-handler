#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <span>
#include <sys/socket.h>

// The producer lends free slots to recvmmsg. A slot becomes reusable only
// after the consumer has finished parsing all views into its datagram.
class Ingress {
public:
    static constexpr unsigned capacity = 128, max_batch = 16, mtu = 2048;
    explicit Ingress(bool multicast);
    ~Ingress();
    Ingress(const Ingress&) = delete;
    Ingress& operator=(const Ingress&) = delete;
    unsigned receive(unsigned batch, int timeout_ms);
    std::uint16_t port() const { return port_; }

    template<class Consumer> unsigned drain(Consumer consume) {
        auto tail = tail_.load(std::memory_order_relaxed);
        const auto end = head_.load(std::memory_order_acquire);
        const auto count = end - tail;
        while (tail != end) {
            const auto& slot = slots_[tail % capacity];
            consume(std::span{slot.bytes}.first(slot.size));
            ++tail;
        }
        tail_.store(tail, std::memory_order_release);
        return count;
    }
private:
    struct Slot { std::array<std::uint8_t, mtu> bytes; unsigned size; };
    std::array<Slot, capacity> slots_;
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    alignas(64) std::atomic<unsigned> head_{0};
    alignas(64) std::atomic<unsigned> tail_{0};
    int socket_ = -1, poller_ = -1;
    std::uint16_t port_{};
};
