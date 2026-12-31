/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * @file math_logic_bench.cpp
 * @brief Benchmarks for math::fast_div, math::fixed_topology_synthesis, and logic::blend.
 */

#include <benchmark/benchmark.h>
#include <cstdint>
#include <vector>

#include "slabflux/math/fixed_math.hpp"
#include "slabflux/logic/logic.hpp"

using namespace slabflux::math;
using namespace slabflux::logic;

static void BM_Math_FastDiv_By13(benchmark::State& state) {
    constexpr size_t N = 1024;
    std::vector<uint32_t> in(N);
    for (size_t i = 0; i < N; ++i) in[i] = static_cast<uint32_t>(i * 97 + 13);

    uint32_t acc = 0;
    for (auto _ : state) {
        for (size_t i = 0; i < N; ++i) {
            acc += fast_div<13>(in[i]);
        }
        benchmark::DoNotOptimize(acc);
    }
    state.SetItemsProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(N));
}
BENCHMARK(BM_Math_FastDiv_By13)->UseRealTime();

static void BM_Math_RuntimeDiv_Baseline(benchmark::State& state) {
    constexpr size_t N = 1024;
    std::vector<uint32_t> in(N);
    for (size_t i = 0; i < N; ++i) in[i] = static_cast<uint32_t>(i * 97 + 13);
    volatile uint32_t d = 13;

    uint32_t acc = 0;
    for (auto _ : state) {
        uint32_t div = d;
        for (size_t i = 0; i < N; ++i) {
            acc += in[i] / div;
        }
        benchmark::DoNotOptimize(acc);
    }
    state.SetItemsProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(N));
}
BENCHMARK(BM_Math_RuntimeDiv_Baseline)->UseRealTime();

static void BM_Math_FixedPoint_RoundTrip(benchmark::State& state) {
    using Q16 = fixed_topology_synthesis<16>;
    constexpr size_t N = 1024;
    std::vector<double> in(N);
    for (size_t i = 0; i < N; ++i) in[i] = static_cast<double>(i) * 0.125;

    double acc = 0.0;
    for (auto _ : state) {
        for (size_t i = 0; i < N; ++i) {
            acc += Q16::to_double(Q16::from_double(in[i]));
        }
        benchmark::DoNotOptimize(acc);
    }
    state.SetItemsProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(N));
}
BENCHMARK(BM_Math_FixedPoint_RoundTrip)->UseRealTime();

static void BM_Logic_Blend_Manifold(benchmark::State& state) {
    constexpr size_t N = 1024;
    logic_manifold<uint64_t, N> m{};
    for (size_t i = 0; i < N; ++i) m.elements[i] = i;

    uint64_t acc = 0;
    for (auto _ : state) {
        for (size_t i = 0; i < N; ++i) {
            acc += blend((i & 3) == 0, m.elements[i], acc ^ i);
        }
        benchmark::DoNotOptimize(acc);
    }
    state.SetItemsProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(N));
}
BENCHMARK(BM_Logic_Blend_Manifold)->UseRealTime();

BENCHMARK_MAIN();
