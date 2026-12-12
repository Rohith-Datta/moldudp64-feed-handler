#include "replay.hpp"
#include "request.hpp"

#include "moldudp64.hpp"
#include "sequencer.hpp"
#include "udp_socket.hpp"

#include <array>
#include <map>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

constexpr std::string_view session{"DEMO      "};
constexpr unsigned response_delay = 8;
constexpr unsigned retry_interval = 10;
constexpr unsigned recovery_deadline = 35;

struct Event {
    std::uint64_t sequence;
    bool from_b = false;
};

struct Gap {
    std::uint64_t sequence;
    unsigned since;
    unsigned next_request;
};

struct Loopback {
    UdpSocket receiver;
    UdpSocket feed_a;
    UdpSocket feed_b;
};

} // namespace

ReplayResult replay(Scenario scenario, bool dual_feed, unsigned wait_us,
                    bool use_loopback, unsigned variation, std::uint64_t first_sequence,
                    const std::function<void(std::uint64_t, std::string_view)>& commit) {
    if (first_sequence < 100 || first_sequence > 104) throw std::invalid_argument("invalid resume point");
    if (first_sequence == 104) return {};
    constexpr std::array<unsigned, 4> published_at{0, 5, 10, 11};
    constexpr std::array<std::string_view, 4> history{"ABC", "DEF", "GHI", "JKL"};
    std::multimap<unsigned, Event> arrivals{
        {0, {100}}, {10, {102}}, {11, {103}}, {12, {102}}
    };
    const unsigned late_at = 12 + variation % 7;
    if (scenario == Scenario::late_a) {
        arrivals.emplace(late_at, Event{101});
    }
    if (dual_feed) {
        arrivals.emplace(1, Event{100, true});
        arrivals.emplace(12, Event{103, true});
        if (scenario == Scenario::late_b) {
            arrivals.emplace(late_at, Event{101, true});
        }
    }

    std::optional<Loopback> network;
    if (use_loopback) {
        network.emplace();
    }
    std::array<std::uint8_t, 256> incoming{};
    Sequencer sequencer{first_sequence};
    std::optional<Gap> gap;
    ReplayResult result;

    // The scripted clock is identical in socket demos and in-memory replay.
    for (unsigned now = 0; now <= 100; ++now) {
        while (!arrivals.empty() && arrivals.begin()->first == now) {
            const auto event = arrivals.begin()->second;
            arrivals.erase(arrivals.begin());
            const auto index = static_cast<std::size_t>(event.sequence - 100);
            const auto outgoing = moldudp64::encode_data_packet(
                session, event.sequence, std::span{history}.subspan(index, 1));
            moldudp64::Bytes wire{outgoing};

            if (network) {
                const auto& sender = event.from_b ? network->feed_b : network->feed_a;
                sender.send_to(network->receiver.port(), outgoing);
                wire = moldudp64::Bytes{incoming}.first(network->receiver.receive(incoming));
            }

            for (const auto& update : sequencer.accept(moldudp64::decode_data_packet(wire))) {
                const auto expected = first_sequence + result.delivered.size();
                if (update.sequence != expected || update.payload != history.at(expected - 100)) {
                    throw std::runtime_error("consumer received an unexpected update");
                }
                if (commit) commit(update.sequence, update.payload);
                result.delivered.push_back(update.sequence);
                result.delivery_us.push_back(now - published_at.at(expected - 100));
            }
        }

        const auto missing = sequencer.missing();
        if (gap && (!missing || gap->sequence != *missing)) {
            result.gap_recovery_us.push_back(now - gap->since);
            gap.reset();
        }
        if (result.delivered.size() + first_sequence - 100 == history.size()) {
            return result;
        }
        if (missing && !gap) {
            gap = Gap{*missing, now, now + wait_us};
        }
        if (!gap) {
            continue;
        }
        if (now - gap->since >= recovery_deadline) {
            result.timed_out = true;
            return result;
        }
        if (now < gap->next_request) {
            continue;
        }

        const auto request = recovery::request_bytes(gap->sequence);
        moldudp64::Bytes wire{request};
        if (network) {
            network->receiver.send_to(network->feed_a.port(), request);
            wire = moldudp64::Bytes{incoming}.first(network->feed_a.receive(incoming));
        }
        const auto wanted = recovery::request_sequence(wire);
        ++result.requests;
        gap->next_request = now + retry_interval;
        if (scenario != Scenario::unavailable && wanted >= 100 && wanted < 104) {
            arrivals.emplace(now + response_delay, Event{wanted});
        }
    }

    throw std::runtime_error("script ended without delivery or a recovery timeout");
}
