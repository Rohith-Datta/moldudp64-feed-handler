#include "moldudp64.hpp"

#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    try {
        moldudp64::decode_data_packet({data, size});
    } catch (const moldudp64::PacketError&) {
        // Malformed input is a normal rejection. Sanitizer errors still fail the run.
    }
    return 0;
}
