/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * @file spsc_hft_bench.cpp
 * @brief Apples-to-apples cross-core SPSC throughput & RTT benchmark
 *        (comparable to rigtorp/SPSCQueue, DPDK rte_ring, moodycamel methodology).
 */

#include <benchmark/benchmark.h>
#include <atomic>
#include <cstdint>
#include <thread>

#include "slabflux/core/spsc_conduit.hpp"
#include "slabflux/core/spsc_ring_conduit.hpp"
#include "slabflux/core/hardware_topology.hpp"

using namespace slabflux::core;

template <typename Conduit>
static void BM_SPSC_CrossCore_Throughput(benchmark::State& state) {
    static constexpr uint64_t N = 1'000'000;
    Conduit q;
    std::atomic<bool> start{false};
    std::atomic<bool> done{false};

    // Dedicated pinned consumer on core 1 (no thread spawn overhead in timed loop)
    std::thread consumer([&]() {
        hardware_topology::pin_thread(1);
        while (!done.load(std::memory_order_acquire)) {
            if (!start.load(std::memory_order_acquire)) {
                _mm_pause();
                continue;
            }
            uint64_t v = 0;
            for (uint64_t i = 0; i < N; ++i) {
                while (!q.try_pop(v)) {
                    _mm_pause();
                }
                benchmark::DoNotOptimize(v);
            }
            start.store(false, std::memory_order_release);
        }
    });

    hardware_topology::pin_thread(0);

    for (auto _ : state) {
        start.store(true, std::memory_order_release);
        for (uint64_t i = 0; i < N; ++i) {
            while (!q.try_push(i)) {
                _mm_pause();
            }
        }
        while (start.load(std::memory_order_acquire)) {
            _mm_pause();
        }
    }

    done.store(true, std::memory_order_release);
    consumer.join();
    state.SetItemsProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(N));
}
BENCHMARK_TEMPLATE(BM_SPSC_CrossCore_Throughput, spsc_conduit<uint64_t, 65536>)->UseRealTime();
BENCHMARK_TEMPLATE(BM_SPSC_CrossCore_Throughput, spsc_ring_conduit<uint64_t, 65536>)->UseRealTime();

template <typename Conduit>
static void BM_SPSC_CrossCore_Batch64_Throughput(benchmark::State& state) {
    static constexpr uint64_t N = 1'000'000;
    static constexpr size_t B = 64;
    Conduit q;
    std::atomic<bool> start{false};
    std::atomic<bool> done{false};

    std::thread consumer([&]() {
        hardware_topology::pin_thread(1);
        alignas(64) uint64_t out[B];
        while (!done.load(std::memory_order_acquire)) {
            if (!start.load(std::memory_order_acquire)) {
                _mm_pause();
                continue;
            }
            uint64_t got = 0;
            while (got < N) {
                size_t n = q.pop_batch(out, B);
                if (n == 0) {
                    _mm_pause();
                } else {
                    got += n;
                    benchmark::DoNotOptimize(out[0]);
                }
            }
            start.store(false, std::memory_order_release);
        }
    });

    hardware_topology::pin_thread(0);
    alignas(64) uint64_t in[B];
    for (size_t i = 0; i < B; ++i) in[i] = i;

    for (auto _ : state) {
        start.store(true, std::memory_order_release);
        uint64_t sent = 0;
        while (sent < N) {
            size_t chunk = (N - sent < B) ? (N - sent) : B;
            while (!q.push_batch(in, chunk)) {
                _mm_pause();
            }
            sent += chunk;
        }
        while (start.load(std::memory_order_acquire)) {
            _mm_pause();
        }
    }

    done.store(true, std::memory_order_release);
    consumer.join();
    state.SetItemsProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(N));
}
BENCHMARK_TEMPLATE(BM_SPSC_CrossCore_Batch64_Throughput, spsc_conduit<uint64_t, 65536>)->UseRealTime();

template <typename Conduit>
static void BM_SPSC_CrossCore_RTT(benchmark::State& state) {
    Conduit q1, q2;
    std::atomic<bool> done{false};

    std::thread pong([&]() {
        hardware_topology::pin_thread(1);
        uint64_t v = 0;
        while (!done.load(std::memory_order_relaxed)) {
            if (q1.try_pop(v)) {
                while (!q2.try_push(v)) _mm_pause();
            } else {
                _mm_pause();
            }
        }
    });

    hardware_topology::pin_thread(0);
    uint64_t v = 1;
    uint64_t out = 0;
    for (auto _ : state) {
        while (!q1.try_push(v)) _mm_pause();
        while (!q2.try_pop(out)) _mm_pause();
        benchmark::DoNotOptimize(out);
        ++v;
    }

    done.store(true, std::memory_order_release);
    pong.join();
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK_TEMPLATE(BM_SPSC_CrossCore_RTT, spsc_conduit<uint64_t, 1024>)->UseRealTime();
BENCHMARK_TEMPLATE(BM_SPSC_CrossCore_RTT, spsc_ring_conduit<uint64_t, 1024>)->UseRealTime();

BENCHMARK_MAIN();
