#include "moldudp64.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <random>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t*, std::size_t);
int main() {
    std::mt19937 rng(20261201);
    const std::array<std::string_view, 2> messages{"ABC", "DEFG"};
    const auto seed = moldudp64::encode_data_packet("DEMO      ", 100, messages);
    for (unsigned i = 0; i < 10000; ++i) {
        auto bytes = seed;
        for (unsigned n = 1 + rng() % 6; n; --n) {
            switch (rng() % 3) {
            case 0: bytes.resize(rng() % 128); break;
            case 1: bytes.push_back(static_cast<std::uint8_t>(rng())); break;
            case 2: if (!bytes.empty()) bytes[rng() % bytes.size()] ^= 1u << (rng() % 8); break;
            }
        }
        LLVMFuzzerTestOneInput(bytes.data(), bytes.size());
    }
    std::cout << "10000 seeded parser mutations passed\n";
}
