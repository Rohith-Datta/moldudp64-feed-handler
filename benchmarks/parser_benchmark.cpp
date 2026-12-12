#include "moldudp64.hpp"
#include <benchmark/benchmark.h>

static void decode(benchmark::State& state) {
    const std::vector<std::string_view> body(state.range(0), "SYNTHETIC-TICK");
    const auto wire = moldudp64::encode_data_packet("BENCH     ", 100, body);
    for (auto _ : state) {
        auto packet = moldudp64::decode_data_packet(wire);
        auto cursor = packet.messages;
        while (cursor.size()) benchmark::DoNotOptimize(cursor.pop_front().data());
    }
    state.SetItemsProcessed(state.iterations() * state.range(0));
}
BENCHMARK(decode)->Arg(1)->Arg(8)->Arg(32);
