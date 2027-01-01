#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#include "SPSCQueue.h"
#include "folly/ProducerConsumerQueue.h"
#include "slabflux/core/spsc_ring_conduit.hpp"
#include "slabflux/core/hardware_topology.hpp"
#include "stats.hpp"

using namespace slabflux::core;
using sf_bench::Percentiles;

template <size_t Bytes>
struct Msg {
    uint64_t seq;
    uint8_t data[Bytes > 8 ? Bytes - 8 : 1];
};

static inline uint64_t expected_checksum(uint64_t n) noexcept {
    return n * (n + 1) / 2;
}

template <size_t Bytes, size_t Cap, typename Q, typename PushFn, typename PopFn>
static void run_rtt(const char* impl, int run_id, size_t warmup, size_t samples_n,
                    Q& q_ab, Q& q_ba, PushFn push, PopFn pop, FILE* csv) {
    std::atomic<bool> go{false};
    std::atomic<int> ready{0};
    std::atomic<uint64_t> errors{0};
    std::vector<uint64_t> samples(samples_n);

    std::thread pong([&]() {
        hardware_topology::pin_thread(1);
        ready.fetch_add(1, std::memory_order_release);
        while (!go.load(std::memory_order_acquire)) _mm_pause();
        Msg<Bytes> m{};
        for (size_t i = 0; i < warmup + samples_n; ++i) {
            while (!pop(q_ab, m)) _mm_pause();
            if (m.seq != i) errors.fetch_add(1, std::memory_order_relaxed);
            while (!push(q_ba, m)) _mm_pause();
        }
    });

    hardware_topology::pin_thread(0);
    ready.fetch_add(1, std::memory_order_release);
    while (ready.load(std::memory_order_acquire) < 2) _mm_pause();
    go.store(true, std::memory_order_release);

    Msg<Bytes> m{};
    for (size_t i = 0; i < warmup; ++i) {
        m.seq = i;
        while (!push(q_ab, m)) _mm_pause();
        while (!pop(q_ba, m)) _mm_pause();
        if (m.seq != i) errors.fetch_add(1, std::memory_order_relaxed);
    }
    for (size_t i = 0; i < samples_n; ++i) {
        m.seq = warmup + i;
        uint64_t t0 = sf_bench::now_ns();
        while (!push(q_ab, m)) _mm_pause();
        while (!pop(q_ba, m)) _mm_pause();
        uint64_t t1 = sf_bench::now_ns();
        if (m.seq != warmup + i) errors.fetch_add(1, std::memory_order_relaxed);
        samples[i] = t1 - t0;
    }
    pong.join();
    Percentiles p = sf_bench::compute_percentiles(samples);
    std::fprintf(csv, "B01_RTT,%s,%zu,%zu,%d,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%.2f,0,%lu\n",
                 impl, Bytes, Cap, run_id,
                 p.min_ns, p.p50_ns, p.p95_ns, p.p99_ns, p.p999_ns, p.p9999_ns, p.max_ns,
                 p.mean_ns, errors.load());
}

template <size_t Bytes, size_t Cap, typename Q, typename PushFn, typename PopFn>
static void run_tput(const char* impl, int run_id, size_t ops,
                     Q& q, PushFn push, PopFn pop, FILE* csv) {
    std::atomic<bool> go{false};
    std::atomic<int> ready{0};
    uint64_t sink = 0;
    uint64_t failed_enq = 0;
    uint64_t order_err = 0;

    std::thread cons([&]() {
        hardware_topology::pin_thread(1);
        ready.fetch_add(1, std::memory_order_release);
        while (!go.load(std::memory_order_acquire)) _mm_pause();
        Msg<Bytes> m{};
        uint64_t s = 0;
        for (size_t i = 1; i <= ops; ++i) {
            while (!pop(q, m)) _mm_pause();
            if (m.seq != i) ++order_err;
            s += m.seq;
        }
        sink = s;
    });

    hardware_topology::pin_thread(0);
    ready.fetch_add(1, std::memory_order_release);
    while (ready.load(std::memory_order_acquire) < 2) _mm_pause();
    uint64_t t0 = sf_bench::now_ns();
    go.store(true, std::memory_order_release);
    Msg<Bytes> m{};
    for (size_t i = 1; i <= ops; ++i) {
        m.seq = i;
        while (!push(q, m)) { ++failed_enq; _mm_pause(); }
    }
    cons.join();
    uint64_t dt = sf_bench::now_ns() - t0;
    double mps = (static_cast<double>(ops) / (static_cast<double>(dt) / 1e9)) / 1e6;
    uint64_t errs = order_err + (sink != expected_checksum(ops) ? 1 : 0);
    std::fprintf(csv, "B01_TPUT,%s,%zu,%zu,%d,0,0,0,0,0,0,0,%.2f,%.2f,%lu,%lu\n",
                 impl, Bytes, Cap, run_id, 0.0, mps, errs, failed_enq);
}

template <size_t Bytes, size_t Cap>
static void run_matrix_cell(int runs, FILE* rtt_csv, FILE* tput_csv) {
    const size_t warmup = 10000;
    const size_t rtt_n  = 100000;
    const size_t ops    = 1'000'000;

    for (int r = 0; r < runs; ++r) {
        // Randomize execution order by run % 3
        auto do_sf = [&]() {
            auto a = std::make_unique<spsc_ring_conduit<Msg<Bytes>, Cap>>();
            auto b = std::make_unique<spsc_ring_conduit<Msg<Bytes>, Cap>>();
            auto q = std::make_unique<spsc_ring_conduit<Msg<Bytes>, Cap>>();
            run_rtt<Bytes, Cap>("slabflux_spsc", r, warmup, rtt_n, *a, *b,
                [](auto& x, const Msg<Bytes>& m){ return x.try_push(m); },
                [](auto& x, Msg<Bytes>& m){ return x.try_pop(m); }, rtt_csv);
            run_tput<Bytes, Cap>("slabflux_spsc", r, ops, *q,
                [](auto& x, const Msg<Bytes>& m){ return x.try_push(m); },
                [](auto& x, Msg<Bytes>& m){ return x.try_pop(m); }, tput_csv);
        };
        auto do_rig = [&]() {
            rigtorp::SPSCQueue<Msg<Bytes>> a(Cap), b(Cap), q(Cap);
            run_rtt<Bytes, Cap>("rigtorp_spsc", r, warmup, rtt_n, a, b,
                [](auto& x, const Msg<Bytes>& m){ return x.try_push(m); },
                [](auto& x, Msg<Bytes>& m){
                    Msg<Bytes>* p = x.front();
                    if (!p) return false;
                    m = *p; x.pop(); return true;
                }, rtt_csv);
            run_tput<Bytes, Cap>("rigtorp_spsc", r, ops, q,
                [](auto& x, const Msg<Bytes>& m){ return x.try_push(m); },
                [](auto& x, Msg<Bytes>& m){
                    Msg<Bytes>* p = x.front();
                    if (!p) return false;
                    m = *p; x.pop(); return true;
                }, tput_csv);
        };
        auto do_fol = [&]() {
            folly::ProducerConsumerQueue<Msg<Bytes>> a(Cap), b(Cap), q(Cap);
            run_rtt<Bytes, Cap>("folly_pcq", r, warmup, rtt_n, a, b,
                [](auto& x, const Msg<Bytes>& m){ return x.write(m); },
                [](auto& x, Msg<Bytes>& m){ return x.read(m); }, rtt_csv);
            run_tput<Bytes, Cap>("folly_pcq", r, ops, q,
                [](auto& x, const Msg<Bytes>& m){ return x.write(m); },
                [](auto& x, Msg<Bytes>& m){ return x.read(m); }, tput_csv);
        };

        if (r % 3 == 0)      { do_sf();  do_rig(); do_fol(); }
        else if (r % 3 == 1) { do_rig(); do_fol(); do_sf();  }
        else                 { do_fol(); do_sf();  do_rig(); }
    }
}

int main() {
    std::printf("# clock_overhead_ns=%lu\n", sf_bench::measure_clock_overhead_ns());
    FILE* rtt_csv  = std::fopen("slabflux-bench/results/b01_rtt.csv", "w");
    FILE* tput_csv = std::fopen("slabflux-bench/results/b01_tput.csv", "w");
    std::fprintf(rtt_csv,  "suite,impl,payload_bytes,capacity,run,min_ns,p50_ns,p95_ns,p99_ns,p999_ns,p9999_ns,max_ns,mean_ns,throughput_mps,errors\n");
    std::fprintf(tput_csv, "suite,impl,payload_bytes,capacity,run,min_ns,p50_ns,p95_ns,p99_ns,p999_ns,p9999_ns,max_ns,mean_ns,throughput_mps,errors,failed_enq\n");

    const int RUNS = 10;
    run_matrix_cell<8, 256>(RUNS, rtt_csv, tput_csv);
    run_matrix_cell<8, 4096>(RUNS, rtt_csv, tput_csv);
    run_matrix_cell<8, 65536>(RUNS, rtt_csv, tput_csv);
    run_matrix_cell<64, 4096>(RUNS, rtt_csv, tput_csv);
    run_matrix_cell<256, 4096>(RUNS, rtt_csv, tput_csv);
    run_matrix_cell<1024, 4096>(RUNS, rtt_csv, tput_csv);

    std::fclose(rtt_csv);
    std::fclose(tput_csv);
    std::printf("B01 complete: 10 runs x 6 cells x 3 implementations\n");
    return 0;
}
