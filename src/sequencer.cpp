#include "sequencer.hpp"

#include <limits>
#include <stdexcept>
#include <utility>

std::vector<Update> Sequencer::accept(const moldudp64::DataPacket& packet) {
    std::vector<Update> delivered;

    auto cursor = packet.messages;
    for (std::size_t i = 0; i < packet.messages.size(); ++i) {
        const auto sequence = packet.first_sequence + i;
        const auto bytes = cursor.pop_front();
        if (!next_ || sequence < *next_) {
            continue; // We already delivered this sequence.
        }
        if (sequence - *next_ >= window) {
            throw std::runtime_error("update is outside the reorder window");
        }

        // Copy the payload so it survives reuse of the UDP receive buffer.
        pending_.try_emplace(sequence, bytes.begin(), bytes.end());
        while (next_) {
            const auto ready = pending_.find(*next_);
            if (ready == pending_.end()) {
                break;
            }
            delivered.push_back({ready->first, std::move(ready->second)});
            pending_.erase(ready);

            if (*next_ == std::numeric_limits<std::uint64_t>::max()) {
                next_.reset();
            } else {
                ++*next_;
            }
        }
    }
    return delivered;
}

std::optional<std::uint64_t> Sequencer::missing() const {
    // A later update in the buffer is evidence that the expected one is missing.
    return pending_.empty() ? std::nullopt : next_;
}
