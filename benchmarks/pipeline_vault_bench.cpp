/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * @file pipeline_vault_bench.cpp
 * @brief Benchmarks for pipeline::context_vault compile-time context lookup.
 */

#include <benchmark/benchmark.h>
#include <cstdint>
#include <tuple>

#include "slabflux/pipeline/context_vault.hpp"

using namespace slabflux::core;

struct alignas(64) ctx_a { uint64_t v = 1; };
struct alignas(64) ctx_b { uint64_t v = 2; };
struct alignas(64) ctx_c { uint64_t v = 3; };
struct alignas(64) ctx_d { uint64_t v = 4; };

static void BM_ContextVault_Access(benchmark::State& state) {
    context_vault<ctx_a, ctx_b, ctx_c, ctx_d> vault;

    for (auto _ : state) {
        vault.get<ctx_a>().v += 1;
        vault.get<ctx_b>().v += 2;
        vault.get<ctx_c>().v += 3;
        vault.get<ctx_d>().v += 4;
        benchmark::DoNotOptimize(vault);
    }
    state.SetItemsProcessed(state.iterations() * 4);
}
BENCHMARK(BM_ContextVault_Access)->UseRealTime();

static void BM_StdTuple_Baseline_Access(benchmark::State& state) {
    std::tuple<ctx_a, ctx_b, ctx_c, ctx_d> tup;

    for (auto _ : state) {
        std::get<ctx_a>(tup).v += 1;
        std::get<ctx_b>(tup).v += 2;
        std::get<ctx_c>(tup).v += 3;
        std::get<ctx_d>(tup).v += 4;
        benchmark::DoNotOptimize(tup);
    }
    state.SetItemsProcessed(state.iterations() * 4);
}
BENCHMARK(BM_StdTuple_Baseline_Access)->UseRealTime();

BENCHMARK_MAIN();
