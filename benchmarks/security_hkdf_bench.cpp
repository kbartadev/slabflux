/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * @file security_hkdf_bench.cpp
 * @brief Benchmarks for SHA-NI hardware HMAC-SHA256.
 */

#include <benchmark/benchmark.h>
#include <cstdint>
#include <vector>

#include "slabflux/security/hkdf_hardware.hpp"

using namespace slabflux::security;

static void BM_HMAC_SHA256_Hardware(benchmark::State& state) {
    const size_t len = static_cast<size_t>(state.range(0));
    const uint8_t key[32] = {
        0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b,
        0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b,
        0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b,
        0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b
    };
    std::vector<uint8_t> msg(len, 0x42);
    uint8_t out[32];

    for (auto _ : state) {
        hmac_sha256_hardware::compute(key, sizeof(key), msg.data(), msg.size(), out);
        benchmark::DoNotOptimize(out);
        benchmark::ClobberMemory();
    }
    state.SetBytesProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(len));
}
BENCHMARK(BM_HMAC_SHA256_Hardware)->Arg(64)->Arg(1024)->Arg(4096)->UseRealTime();

BENCHMARK_MAIN();
