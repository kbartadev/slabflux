/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * @file rte_flow_controller_bench.cpp
 * @brief Benchmarks for rte::flow_controller backpressure evaluation.
 */

#include <benchmark/benchmark.h>
#include <cstdint>

#include "slabflux/core/spsc_conduit.hpp"
#include "slabflux/rte/flow_controller.hpp"

using namespace slabflux::core;
using namespace slabflux::rte;

static void BM_FlowController_Check(benchmark::State& state) {
    const size_t fill_pct = static_cast<size_t>(state.range(0));
    constexpr size_t CAP = 1024;
    spsc_conduit<uint64_t, CAP> conduit;
    const size_t items = (CAP * fill_pct) / 100;
    for (size_t i = 0; i < items; ++i) {
        conduit.try_push(i);
    }

    flow_controller<spsc_conduit<uint64_t, CAP>, CAP> fc(conduit);

    for (auto _ : state) {
        bool congested = fc.check_backpressure();
        benchmark::DoNotOptimize(congested);
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_FlowController_Check)->Arg(0)->Arg(50)->Arg(90)->UseRealTime();

BENCHMARK_MAIN();
