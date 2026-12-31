/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * @file net_delta_bench.cpp
 * @brief Benchmarks for AVX-512 delta_compressor.
 */

#include <benchmark/benchmark.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "slabflux/net/delta_compressor.hpp"

using namespace slabflux::net;

struct alignas(64) delta_page {
    uint64_t words[8];
};

static void BM_DeltaCompressor_Scan(benchmark::State& state) {
    const size_t blocks = static_cast<size_t>(state.range(0));
    const size_t pct_dirty = static_cast<size_t>(state.range(1));

    auto* prev = static_cast<delta_page*>(std::aligned_alloc(64, blocks * sizeof(delta_page)));
    auto* curr = static_cast<delta_page*>(std::aligned_alloc(64, blocks * sizeof(delta_page)));
    std::vector<delta_block> out(blocks);

    std::memset(prev, 0x11, blocks * sizeof(delta_page));
    std::memset(curr, 0x11, blocks * sizeof(delta_page));
    if (pct_dirty > 0) {
        size_t step = (100 / pct_dirty);
        if (step == 0) step = 1;
        for (size_t i = 0; i < blocks; i += step) {
            curr[i].words[0] ^= 0xDEADBEEFCAFEBABEULL;
        }
    }

    for (auto _ : state) {
        size_t count = delta_compressor::generate_delta(curr, prev, blocks, out.data());
        benchmark::DoNotOptimize(count);
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }
    state.SetBytesProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(blocks * sizeof(delta_page)));

    std::free(prev);
    std::free(curr);
}
BENCHMARK(BM_DeltaCompressor_Scan)
    ->Args({64, 0})      // 4 KiB, clean
    ->Args({64, 10})     // 4 KiB, 10% dirty
    ->Args({1024, 0})    // 64 KiB, clean
    ->Args({1024, 10})   // 64 KiB, 10% dirty
    ->UseRealTime();

BENCHMARK_MAIN();
