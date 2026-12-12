#include "ingress.hpp"
#include "moldudp64.hpp"
#include "udp_socket.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>

using Clock = std::chrono::steady_clock;
constexpr unsigned burst = 32, packets = 8192;

void run(unsigned trial, bool worker, unsigned batch) {
    Ingress ingress(false);
    UdpSocket sender;
    const auto port = ingress.port();
    std::vector<std::vector<std::uint8_t>> wire;
    const std::array<std::string_view, 1> body{"SYNTHETIC-TICK"};
    for (unsigned i = 0; i < packets; ++i)
        wire.push_back(moldudp64::encode_data_packet("BENCH     ", i, body));
    std::array<Clock::time_point, burst> sent;
    std::vector<std::uint64_t> delays;
    delays.reserve(packets);
    unsigned delivered = 0, reads = 0;
    std::exception_ptr failure;
    std::atomic<bool> failed{false};
    std::jthread reader;
    if (worker) {
        reader = std::jthread([&](std::stop_token stop) {
            try {
                while (!stop.stop_requested())
                    if (ingress.receive(batch, 1)) ++reads;
            } catch (...) {
                failure = std::current_exception();
                failed.store(true);
            }
        });
    }
    const auto start = Clock::now();
    for (unsigned base = 0; base < packets; base += burst) {
        for (unsigned i = 0; i < burst; ++i) {
            sent[i] = Clock::now();
            sender.send_to(port, wire[base + i]);
        }
        const auto deadline = Clock::now() + std::chrono::seconds(2);
        while (delivered < base + burst) {
            if (failed.load()) std::rethrow_exception(failure);
            if (Clock::now() > deadline) throw std::runtime_error("dropped benchmark packet");
            if (!worker && ingress.receive(batch, 1)) ++reads;
            auto count = ingress.drain([&](moldudp64::Bytes bytes) {
                auto tick = moldudp64::decode_data_packet(bytes);
                if (tick.first_sequence != delivered || tick.messages.size() != 1)
                    throw std::runtime_error("unexpected benchmark delivery");
                auto elapsed = Clock::now() - sent[delivered % burst];
                delays.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count());
                ++delivered;
            });
            if (!count && worker) std::this_thread::yield();
        }
    }
    const auto seconds = std::chrono::duration<double>(Clock::now() - start).count();
    if (worker) {
        reader.request_stop();
        reader.join();
        if (failure) std::rethrow_exception(failure);
    }
    std::ranges::sort(delays);
    auto percentile = [&](unsigned permille) {
        return delays[(packets * permille + 999) / 1000 - 1];
    };
    if (trial) std::cout << trial << ',' << (worker ? "spsc" : "direct") << ',' << batch
                         << ',' << packets << ',' << reads << ',' << static_cast<unsigned>(packets / seconds)
                         << ',' << percentile(500) << ',' << percentile(990) << ',' << percentile(999) << '\n';
}

int main() {
    std::cout << "trial,path,batch,packets,successful_reads,packets_per_s,p50_ns,p99_ns,p999_ns\n";
    for (unsigned trial = 0; trial <= 5; ++trial) {
        for (unsigned i = 0; i < 4; ++i) {
            unsigned mode = (i + trial) % 4;
            run(trial, mode >= 2, mode % 2 ? 16 : 1);
        }
    }
}
