/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * @file ai_policy_bench.cpp
 * @brief Benchmarks for ai::fast_inference_policy deterministic activations vs std::exp.
 */

#include <benchmark/benchmark.h>
#include <cmath>
#include <cstddef>
#include <vector>

#include "slabflux/ai/deterministic_ai_core.hpp"

using namespace slabflux::ai;

static void BM_AI_FastSigmoid(benchmark::State& state) {
    constexpr size_t N = 1024;
    std::vector<float> in(N);
    std::vector<float> out(N);
    for (size_t i = 0; i < N; ++i) {
        in[i] = -6.0f + (12.0f * static_cast<float>(i) / static_cast<float>(N));
    }

    for (auto _ : state) {
        for (size_t i = 0; i < N; ++i) {
            out[i] = fast_inference_policy::sigmoid(in[i]);
        }
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(N));
}
BENCHMARK(BM_AI_FastSigmoid)->UseRealTime();

static void BM_AI_StdSigmoid_Baseline(benchmark::State& state) {
    constexpr size_t N = 1024;
    std::vector<float> in(N);
    std::vector<float> out(N);
    for (size_t i = 0; i < N; ++i) {
        in[i] = -6.0f + (12.0f * static_cast<float>(i) / static_cast<float>(N));
    }

    for (auto _ : state) {
        for (size_t i = 0; i < N; ++i) {
            out[i] = 1.0f / (1.0f + std::exp(-in[i]));
        }
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(N));
}
BENCHMARK(BM_AI_StdSigmoid_Baseline)->UseRealTime();

static void BM_AI_FastReLU(benchmark::State& state) {
    constexpr size_t N = 1024;
    std::vector<float> in(N);
    std::vector<float> out(N);
    for (size_t i = 0; i < N; ++i) {
        in[i] = -6.0f + (12.0f * static_cast<float>(i) / static_cast<float>(N));
    }

    for (auto _ : state) {
        for (size_t i = 0; i < N; ++i) {
            out[i] = fast_inference_policy::activate(in[i]);
        }
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(N));
}
BENCHMARK(BM_AI_FastReLU)->UseRealTime();

BENCHMARK_MAIN();
