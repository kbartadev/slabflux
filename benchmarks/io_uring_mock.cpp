/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * ============================================================================
 * SLABFLUX SOFTWARE ENGINE
 * Copyright (c) 2026 Kristóf Barta (https://github.com/kbartadev)
 * ============================================================================
 * SOURCE-AVAILABLE CODEBASE
 *
 * This source file is distributed under the conditions of the SLABFLUX 
 * SOURCE-AVAILABLE AND ECOSYSTEM LICENSE (the "License").
 *
 * ----------------------------------------------------------------------------
 * CRITICAL WARNING
 * ----------------------------------------------------------------------------
 * This module may execute outside standard OS mediation layers. Incorrect 
 * integration, misconfiguration, or unsafe deployment can result in:
 *
 *   • irreversible data corruption
 *   • kernel instability or panics
 *   • NIC or PCIe bus desynchronization
 *   • undefined hardware state transitions
 *   • permanent loss of system integrity
 *
 * Use only in controlled environments with full understanding of the 
 * architectural constraints and hardware implications.
 *
 * ----------------------------------------------------------------------------
 * USAGE GUIDELINES
 * ----------------------------------------------------------------------------
 * Execution, integration, and deployment by developers is permitted strictly 
 * subject to the conditional grants and structural limitations defined within 
 * the License. Please refer to the License for full terms regarding corporate 
 * deployment and replication.
 *
 * ----------------------------------------------------------------------------
 * LIMITATION OF LIABILITY
 * ----------------------------------------------------------------------------
 * TO THE MAXIMUM EXTENT PERMITTED BY LAW, IN NO EVENT SHALL THE AUTHOR OR 
 * COPYRIGHT HOLDER BE LIABLE FOR ANY CLAIM, DAMAGES, OR OTHER LIABILITY, 
 * WHETHER IN AN ACTION OF CONTRACT, TORT, OR OTHERWISE, ARISING FROM, OUT OF, 
 * OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * ----------------------------------------------------------------------------
 * DISCLAIMER OF WARRANTY
 * ----------------------------------------------------------------------------
 * THIS SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR 
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, 
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 *
 * See accompanying LICENSE and NOTICE files for the integrated terms of use.
 * ============================================================================*/

#include <benchmark/benchmark.h>
#include <liburing.h>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <vector>
#include <stdexcept>
#include <thread>
#include "slabflux/io/uring_shim.hpp"
#include <chrono>

#include "slabflux/core/hardware_topology.hpp"
#include "slabflux/core/hot_path_alignment.hpp"

using namespace slabflux;
using namespace slabflux::io;

namespace {
    inline void set_fair_affinity(int cpu_id) noexcept {
        struct sched_param sp{};
        sp.sched_priority = 0;
        pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);

        const long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
        if (ncpu > 0) {
            cpu_set_t set;
            CPU_ZERO(&set);
            CPU_SET(cpu_id % static_cast<int>(ncpu), &set);
            pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
        }
    }

    inline void restore_fair_scheduler() noexcept {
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
    }
}

// Mock event structure
struct mock_event {
    uint64_t data[8]; // 64 bytes
};

// Mock io_uring setup for measuring internal overheads
class MockUring {
public:
    io_uring ring{};
    static constexpr int QUEUE_DEPTH = 256;

    explicit MockUring(int sq_cpu) {
        io_uring_params params{};
        params.flags = IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF;
        params.sq_thread_cpu = static_cast<uint32_t>(sq_cpu);
        params.sq_thread_idle = 2000;
        if (::io_uring_queue_init_params(QUEUE_DEPTH, &ring, &params) < 0) {
            throw std::runtime_error("io_uring_queue_init_params failed");
        }
    }

    ~MockUring() {
        io_uring_queue_exit(&ring);
    }
};

// Benchmark for io_uring SQE submission overhead (no actual I/O)
static void BM_IoUring_SqeSubmission(benchmark::State& state) {
    const int ncpus = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
    const int tid = static_cast<int>(state.thread_index());
    const int user_cpu = tid % ncpus;
    const int sq_cpu = (tid + std::max(1, ncpus / 2)) % ncpus;
    const bool disjoint_cores = (state.threads() * 2 <= ncpus) && (user_cpu != sq_cpu);

    MockUring mock_uring(sq_cpu);

    // Only use SCHED_FIFO when user threads and kernel SQPOLL threads occupy strictly
    // disjoint cores; otherwise a SCHED_FIFO 99 spinner starves the SCHED_OTHER io_uring-sq thread.
    if (disjoint_cores) {
        slabflux::core::hardware_topology::pin_thread(user_cpu);
    } else {
        set_fair_affinity(user_cpu);
    }

    mock_event ev_data{};

    // Submit in batches to reflect real-world io_uring usage
    constexpr int SUBMISSION_BATCH_SIZE = MockUring::QUEUE_DEPTH / 4;
    int sqe_count = 0;

    for (auto _ : state) {
        io_uring_sqe* sqe = slabflux::io::uring_shim::get_sqe(&mock_uring.ring);
        while (SL_UNLIKELY(!sqe)) {
            if (sqe_count > 0) {
                slabflux::io::uring_shim::submit(&mock_uring.ring);
                sqe_count = 0;
            }

            io_uring_cqe* cqe;
            while (io_uring_peek_cqe(&mock_uring.ring, &cqe) == 0) {
                ::io_uring_cqe_seen(&mock_uring.ring, cqe);
            }

            if (disjoint_cores) {
                _mm_pause();
            } else {
                std::this_thread::yield();
            }
            sqe = slabflux::io::uring_shim::get_sqe(&mock_uring.ring);
        }
        io_uring_prep_nop(sqe);
        io_uring_sqe_set_data64(sqe, reinterpret_cast<uint64_t>(&ev_data));
        sqe_count++;

        if (sqe_count >= SUBMISSION_BATCH_SIZE) {
            slabflux::io::uring_shim::submit(&mock_uring.ring);
            sqe_count = 0;
        }
    }

    if (sqe_count > 0) {
        slabflux::io::uring_shim::submit(&mock_uring.ring);
    }

    io_uring_cqe* cqe;
    while (io_uring_peek_cqe(&mock_uring.ring, &cqe) == 0) {
        ::io_uring_cqe_seen(&mock_uring.ring, cqe);
    }
    state.SetItemsProcessed(state.iterations());
    restore_fair_scheduler();
}
BENCHMARK(BM_IoUring_SqeSubmission)->ThreadRange(1, 4)->UseRealTime();

// Benchmark for io_uring CQE reaping overhead (no actual I/O)
static void BM_IoUring_CqeReaping(benchmark::State& state) {
    const int ncpus = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
    const int tid = static_cast<int>(state.thread_index());
    const int user_cpu = tid % ncpus;
    const int sq_cpu = (tid + std::max(1, ncpus / 2)) % ncpus;
    const bool disjoint_cores = (state.threads() * 2 <= ncpus) && (user_cpu != sq_cpu);

    MockUring mock_uring(sq_cpu);

    if (disjoint_cores) {
        slabflux::core::hardware_topology::pin_thread(user_cpu);
    } else {
        set_fair_affinity(user_cpu);
    }

    mock_event ev_data{};

    for (int i = 0; i < MockUring::QUEUE_DEPTH / 2; ++i) {
        io_uring_sqe* sqe = io_uring_get_sqe(&mock_uring.ring);
        io_uring_prep_nop(sqe);
        io_uring_sqe_set_data64(sqe, reinterpret_cast<uint64_t>(&ev_data));
    }
    io_uring_submit(&mock_uring.ring);

    for (auto _ : state) {
        io_uring_cqe* cqe;
        while (io_uring_peek_cqe(&mock_uring.ring, &cqe) == 0) {
            io_uring_cqe_seen(&mock_uring.ring, cqe);
        }
    }
    state.SetItemsProcessed(state.iterations());
    restore_fair_scheduler();
}
BENCHMARK(BM_IoUring_CqeReaping)->ThreadRange(1, 4)->UseRealTime();

BENCHMARK_MAIN();
