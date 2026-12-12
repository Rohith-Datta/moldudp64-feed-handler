// A bounded exchange session with deterministic feed faults and real UDP repair.
#include "ingress.hpp"
#include "journal.hpp"
#include "request.hpp"
#include "sequencer.hpp"
#include "udp_socket.hpp"
#include <algorithm>
#include <vector>
#include <chrono>
#include <iostream>
#include <random>
#include <thread>

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
constexpr unsigned first = 100, end_sequence = 148;

auto packet(unsigned seq) {
    const auto value = "tick/" + std::to_string(seq);
    const std::array<std::string_view, 1> messages{value};
    return moldudp64::encode_data_packet(recovery::session, seq, messages);
}

int run(const char* path) {
    Journal journal(path);
    if (journal.next_sequence() < first || journal.next_sequence() > end_sequence)
        throw std::runtime_error("journal is outside this session");
    Ingress ingress(true);
    UdpSocket exchange, requester;
    // Publish adjacent pairs in reverse order. Both lines lose a three-update burst.
    std::array<Clock::time_point, end_sequence - first> published;
    std::vector<unsigned> commit_us;
    std::mt19937 rng(173);
    for (unsigned i = first; i < end_sequence; i += 2) {
        for (auto seq : {i + 1, i}) {
            const auto wire = packet(seq);
            published[seq - first] = Clock::now();
            if (seq >= 120 && seq <= 122) continue;
            if (rng() % 5) exchange.send_group("239.192.0.1", ingress.port(), wire);
            if (rng() % 3) exchange.send_group("239.192.0.2", ingress.port(), wire);
        }
    }
    auto control = recovery::request_bytes(end_sequence);
    control[18] = control[19] = 0;
    exchange.send_group("239.192.0.1", ingress.port(), control);
    control[18] = control[19] = 255;
    exchange.send_group("239.192.0.2", ingress.port(), control);

    std::exception_ptr io_error;
    std::jthread receiver([&](std::stop_token stop) {
        try {
            while (!stop.stop_requested()) ingress.receive(16, 5);
        } catch (...) { io_error = std::current_exception(); }
    });

    Sequencer book(journal.next_sequence());
    unsigned high_water = first, requests = 0, depth = 0;
    bool ended = false;
    auto deadline = Clock::now() + 3s;
    auto retry_at = Clock::now();
    while (!ended || journal.next_sequence() < high_water) {
        if (Clock::now() >= deadline) throw std::runtime_error("session recovery timed out");
        ingress.drain([&](moldudp64::Bytes wire) {
            if (wire.size() < 20) throw moldudp64::PacketError("short header");
            const std::string_view session(reinterpret_cast<const char*>(wire.data()), 10);
            if (session != recovery::session) return;
            const auto count = unsigned(wire[18]) * 256 + wire[19];
            if (count == 0 || count == 65535) {
                if (wire.size() != 20) throw moldudp64::PacketError("invalid control length");
                std::uint64_t next = 0;
                for (auto byte : wire.subspan(10, 8)) next = (next << 8) | byte;
                if (next > end_sequence) throw std::runtime_error("invalid session watermark");
                high_water = std::max(high_water, static_cast<unsigned>(next));
                ended |= count == 65535;
                return;
            }
            auto decoded = moldudp64::decode_data_packet(wire);
            for (const auto& update : book.accept(decoded)) {
                if (update.payload != "tick/" + std::to_string(update.sequence))
                    throw std::runtime_error("payload mismatch");
                journal.append(update.sequence, update.payload);
                auto delay = Clock::now() - published.at(update.sequence - first);
                commit_us.push_back(std::chrono::duration_cast<std::chrono::microseconds>(delay).count());
            }
            depth = std::max(depth, static_cast<unsigned>(book.depth()));
        });
        if ((book.missing() || journal.next_sequence() < high_water) && Clock::now() >= retry_at) {
            auto request = recovery::request_bytes(journal.next_sequence());
            requester.send_to(exchange.port(), request);
            std::array<std::uint8_t, 32> buffer{};
            auto wanted = recovery::request_sequence(std::span{buffer}.first(exchange.receive(buffer)));
            if (wanted < first || wanted >= end_sequence) throw std::runtime_error("missing history");
            exchange.send_to(ingress.port(), packet(wanted));
            ++requests;
            retry_at = Clock::now() + 1ms;
        }
        std::this_thread::yield();
    }
    receiver.request_stop();
    receiver.join();
    if (io_error) std::rethrow_exception(io_error);
    if (!commit_us.empty()) {
        std::ranges::sort(commit_us);
        auto latency = [&](unsigned permille) {
            return commit_us[(commit_us.size() * permille + 999) / 1000 - 1];
        };
        std::cout << "publish_to_durable_us p50=" << latency(500) << " p99=" << latency(990)
                  << " p99.9=" << latency(999) << '\n';
    }
    std::cout << "next=" << journal.next_sequence() << " requests=" << requests
              << " peak_buffered=" << depth << '\n';
    return journal.next_sequence() == end_sequence ? 0 : 1;
}

int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "usage: multicast_demo JOURNAL\n"; return 2; }
    try { return run(argv[1]); }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
