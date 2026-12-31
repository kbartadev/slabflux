/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * @file sys_clock_blackbox_bench.cpp
 * @brief Benchmarks for sys::hlc_clock and sys::blackbox_recorder.
 */

#include <benchmark/benchmark.h>
#include <cstdint>
#include <cstdio>

#include "slabflux/sys/hlc_clock.hpp"
#include "slabflux/sys/blackbox_recorder.hpp"

using namespace slabflux::sys;

static void BM_HLC_Clock_Sample(benchmark::State& state) {
    static hlc_clock clock;
    uint64_t t = 1'000'000'000ULL;

    for (auto _ : state) {
        hlc_t ts = clock.sample(t++);
        benchmark::DoNotOptimize(ts);
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_HLC_Clock_Sample)->ThreadRange(1, 6)->UseRealTime();

static void BM_BlackboxRecorder_Record(benchmark::State& state) {
    const char* path = "/tmp/slabflux_bm_blackbox.bin";
    blackbox_recorder<4096> rec(path);
    if (!rec.is_valid()) {
        state.SkipWithError("blackbox_recorder mmap failed");
        return;
    }

    cycle_stats s{100, 120, 140, 20, 160, 1000, 0.01f, 0.01f, 0};

    for (auto _ : state) {
        s.ingress_tsc++;
        rec.record(s);
    }
    benchmark::ClobberMemory();
    state.SetItemsProcessed(state.iterations());
    std::remove(path);
}
BENCHMARK(BM_BlackboxRecorder_Record)->UseRealTime();

BENCHMARK_MAIN();
