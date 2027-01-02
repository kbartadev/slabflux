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
#ifndef _WIN32
#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#endif

#include "slabflux/core/spsc_conduit.hpp"
#include "slabflux/core/spsc_ring_conduit.hpp"
#include "slabflux/core/hardware_topology.hpp"

using namespace slabflux::core;

namespace {
    inline void restore_fair_scheduler() noexcept {
#ifndef _WIN32
        struct sched_param sp{};
        sp.sched_priority = 0;
        pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);
        const long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
        if (ncpu > 0) {
            cpu_set_t mask;
            CPU_ZERO(&mask);
            for (long c = 0; c < ncpu && c < CPU_SETSIZE; ++c) {
                CPU_SET(static_cast<int>(c), &mask);
            }
            pthread_setaffinity_np(pthread_self(), sizeof(mask), &mask);
        }
#endif
    }
}

template <typename Conduit>
static void BM_SPSC_CrossCore_Throughput(benchmark::State& state) {
    static constexpr uint64_t N = 1'000'000;
    Conduit q;
    std::atomic<bool> ready{false};
    std::atomic<bool> start{false};
    std::atomic<bool> done{false};

    restore_fair_scheduler();

    // Dedicated pinned consumer on core 1 (no thread spawn overhead in timed loop)
    std::thread consumer([&]() {
        hardware_topology::pin_thread(1);
        ready.store(true, std::memory_order_release);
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

    while (!ready.load(std::memory_order_acquire)) { std::this_thread::yield(); }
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
    restore_fair_scheduler();
    state.SetItemsProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(N));
}
BENCHMARK_TEMPLATE(BM_SPSC_CrossCore_Throughput, spsc_conduit<uint64_t, 65536>)->UseRealTime();
BENCHMARK_TEMPLATE(BM_SPSC_CrossCore_Throughput, spsc_ring_conduit<uint64_t, 65536>)->UseRealTime();

template <typename Conduit>
static void BM_SPSC_CrossCore_Batch64_Throughput(benchmark::State& state) {
    static constexpr uint64_t N = 1'000'000;
    static constexpr size_t B = 64;
    Conduit q;
    std::atomic<bool> ready{false};
    std::atomic<bool> start{false};
    std::atomic<bool> done{false};

    restore_fair_scheduler();

    std::thread consumer([&]() {
        hardware_topology::pin_thread(1);
        ready.store(true, std::memory_order_release);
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

    while (!ready.load(std::memory_order_acquire)) { std::this_thread::yield(); }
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
    restore_fair_scheduler();
    state.SetItemsProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(N));
}
BENCHMARK_TEMPLATE(BM_SPSC_CrossCore_Batch64_Throughput, spsc_conduit<uint64_t, 65536>)->UseRealTime();

template <typename Conduit>
static void BM_SPSC_CrossCore_RTT(benchmark::State& state) {
    Conduit q1, q2;
    std::atomic<bool> ready{false};
    std::atomic<bool> done{false};

    restore_fair_scheduler();

    std::thread pong([&]() {
        hardware_topology::pin_thread(1);
        ready.store(true, std::memory_order_release);
        uint64_t v = 0;
        while (!done.load(std::memory_order_relaxed)) {
            if (q1.try_pop(v)) {
                while (!q2.try_push(v)) _mm_pause();
            } else {
                _mm_pause();
            }
        }
    });

    while (!ready.load(std::memory_order_acquire)) { std::this_thread::yield(); }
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
    restore_fair_scheduler();
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK_TEMPLATE(BM_SPSC_CrossCore_RTT, spsc_conduit<uint64_t, 1024>)->UseRealTime();
BENCHMARK_TEMPLATE(BM_SPSC_CrossCore_RTT, spsc_ring_conduit<uint64_t, 1024>)->UseRealTime();

BENCHMARK_MAIN();
