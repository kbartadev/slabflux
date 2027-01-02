/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * ============================================================================
 * SLABFLUX SOFTWARE ENGINE
 * Copyright (c) 2026 Kristóf Barta (https://github.com/kbartadev)
 * ============================================================================
 */

#include <benchmark/benchmark.h>
#include <atomic>
#include <thread>
#include <immintrin.h>
#ifndef _WIN32
#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#endif
#include "slabflux/compute/timing_invariant.hpp"
#include "slabflux/core/hardware_topology.hpp"
using namespace slabflux::compute;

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

struct payload { uint64_t metric; }; // Reduced to 8 bytes for native lock-free atomic operations

/**
 * @brief Baseline: Standard std::atomic Exchange
 * Often suffers from severe MESI protocol False Sharing under contention.
 */
static void BM_Observer_Baseline_Atomic_Contention(benchmark::State& state) {
    std::atomic<payload> shared_state{};
    std::atomic<bool> ready{false};
    std::atomic<bool> running{true};

    restore_fair_scheduler();

    std::thread reader([&]() {
        slabflux::core::hardware_topology::pin_thread(1);
        ready.store(true, std::memory_order_release);
        while (running.load(std::memory_order_relaxed)) {
            payload p = shared_state.load(std::memory_order_acquire);
            benchmark::DoNotOptimize(p);
        }
    });

    while (!ready.load(std::memory_order_acquire)) { std::this_thread::yield(); }
    slabflux::core::hardware_topology::pin_thread(0);
    payload update_val = {1};

    for (auto _ : state) {
        shared_state.store(update_val, std::memory_order_release);
    }

    running.store(false, std::memory_order_release);
    reader.join();
    restore_fair_scheduler();
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_Observer_Baseline_Atomic_Contention)->UseRealTime();

/**
 * @brief SlabFlux: Sovereign Observer
 * Measures the throughput when using explicit cache-line isolation 
 * and lock-free seqlock logic with `_mm_prefetch`.
 */
static void BM_Observer_Sovereign_Contention(benchmark::State& state) {
    sovereign_observer<payload> observer;
    std::atomic<bool> ready{false};
    std::atomic<bool> running{true};

    restore_fair_scheduler();

    std::thread reader([&]() {
        slabflux::core::hardware_topology::pin_thread(1);
        ready.store(true, std::memory_order_release);
        payload p;
        while (running.load(std::memory_order_relaxed)) {
            if (observer.try_read(p)) {
                benchmark::DoNotOptimize(p);
            } else {
                _mm_pause();
            }
        }
    });

    while (!ready.load(std::memory_order_acquire)) { std::this_thread::yield(); }
    slabflux::core::hardware_topology::pin_thread(0);
    payload update_val = {1};

    for (auto _ : state) {
        observer.update(update_val);
    }

    running.store(false, std::memory_order_release);
    reader.join();
    restore_fair_scheduler();
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_Observer_Sovereign_Contention)->UseRealTime();
