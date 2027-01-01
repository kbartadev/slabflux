#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#include "slabflux/core/spsc_ring_conduit.hpp"
#include "slabflux/core/hardware_topology.hpp"
#include "stats.hpp"

using namespace slabflux::core;
using sf_bench::Percentiles;

struct alignas(64) InputMsg {
    uint64_t seq;
    int64_t  price;
    uint64_t qty;
    uint64_t flags;
    uint32_t checksum;
    uint32_t pad;
};

struct alignas(64) OutputMsg {
    uint64_t seq;
    int64_t  transformed;
    uint64_t state_acc;
    uint32_t checksum;
    uint32_t valid;
};

static inline uint32_t fnv_mix(uint64_t a, int64_t b, uint64_t c) noexcept {
    uint64_t h = 14695981039346656037ULL;
    h = (h ^ a) * 1099511628211ULL;
    h = (h ^ static_cast<uint64_t>(b)) * 1099511628211ULL;
    h = (h ^ c) * 1099511628211ULL;
    return static_cast<uint32_t>(h ^ (h >> 32));
}

// ---------- SlabFlux Static CRTP / Fused 5-Stage Pipeline ----------
struct StaticState {
    uint64_t acc{0};
    InputMsg parsed{};
    bool valid{false};
    int64_t xform{0};
    OutputMsg out{};
};

struct Stage1Parse {
    static inline void run(const InputMsg& in, StaticState& s) noexcept { s.parsed = in; }
};
struct Stage2Validate {
    static inline void run(const InputMsg&, StaticState& s) noexcept {
        s.valid = (fnv_mix(s.parsed.seq, s.parsed.price, s.parsed.qty) == s.parsed.checksum);
    }
};
struct Stage3Transform {
    static inline void run(const InputMsg&, StaticState& s) noexcept {
        if (s.valid) {
            int64_t v = s.parsed.price * 3 + static_cast<int64_t>(s.parsed.qty * 7);
            v ^= (v >> 13);
            s.xform = v;
        } else {
            s.xform = 0;
        }
    }
};
struct Stage4StateUpdate {
    static inline void run(const InputMsg&, StaticState& s) noexcept {
        if (s.valid) s.acc += static_cast<uint64_t>(s.xform) ^ (s.parsed.seq * 0x9E3779B97F4A7C15ULL);
    }
};
struct Stage5Serialize {
    static inline void run(const InputMsg&, StaticState& s) noexcept {
        s.out.seq = s.parsed.seq;
        s.out.transformed = s.xform;
        s.out.state_acc = s.acc;
        s.out.valid = s.valid ? 1u : 0u;
        s.out.checksum = fnv_mix(s.out.seq, s.out.transformed, s.out.state_acc);
    }
};

template <typename... Stages>
struct StaticPipeline {
    static inline void execute(const InputMsg& in, StaticState& s) noexcept {
        (Stages::run(in, s), ...);
    }
};

// ---------- Dynamic Virtual-Dispatch 5-Stage Baseline ----------
struct IDynStage {
    virtual ~IDynStage() = default;
    virtual void run(const InputMsg& in, StaticState& s) noexcept = 0;
};
struct DynS1 final : IDynStage { void run(const InputMsg& in, StaticState& s) noexcept override { Stage1Parse::run(in, s); } };
struct DynS2 final : IDynStage { void run(const InputMsg& in, StaticState& s) noexcept override { Stage2Validate::run(in, s); } };
struct DynS3 final : IDynStage { void run(const InputMsg& in, StaticState& s) noexcept override { Stage3Transform::run(in, s); } };
struct DynS4 final : IDynStage { void run(const InputMsg& in, StaticState& s) noexcept override { Stage4StateUpdate::run(in, s); } };
struct DynS5 final : IDynStage { void run(const InputMsg& in, StaticState& s) noexcept override { Stage5Serialize::run(in, s); } };

static InputMsg make_input(uint64_t seq) noexcept {
    InputMsg m{};
    m.seq = seq;
    m.price = static_cast<int64_t>((seq * 131 + 17) % 100000);
    m.qty = (seq % 50) + 1;
    m.flags = seq & 7;
    m.checksum = fnv_mix(m.seq, m.price, m.qty);
    return m;
}

static void emit_row(FILE* csv, const char* cfg, const char* impl, int run_id,
                     std::vector<uint64_t>& samples, uint64_t errors) {
    Percentiles p = sf_bench::compute_percentiles(samples);
    const uint64_t j9999 = p.p9999_ns - p.p50_ns;
    auto miss_rate = [&](uint64_t d_ns) -> double {
        size_t misses = 0;
        for (uint64_t v : samples) if (v > d_ns) ++misses;
        return static_cast<double>(misses) / static_cast<double>(samples.size());
    };
    std::fprintf(csv, "B03_%s,%s,%d,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%.2f,%lu,%.6f,%.6f,%.6f,%lu\n",
                 cfg, impl, run_id,
                 p.min_ns, p.p50_ns, p.p95_ns, p.p99_ns, p.p999_ns, p.p9999_ns, p.max_ns,
                 p.mean_ns, j9999,
                 miss_rate(1000), miss_rate(5000), miss_rate(10000), errors);
}

int main() {
    FILE* csv = std::fopen("slabflux-bench/results/b03_pipeline.csv", "w");
    std::fprintf(csv, "suite,impl,run,min_ns,p50_ns,p95_ns,p99_ns,p999_ns,p9999_ns,max_ns,mean_ns,j9999_ns,miss_1us,miss_5us,miss_10us,errors\n");

    const int RUNS = 10;
    const size_t WARMUP = 20000;
    const size_t N = 200000;

    DynS1 d1; DynS2 d2; DynS3 d3; DynS4 d4; DynS5 d5;
    std::array<IDynStage*, 5> dyn_stages{&d1, &d2, &d3, &d4, &d5};

    // Reference byte-identical final output checksum
    StaticState ref_s{};
    for (size_t i = 0; i < N; ++i) {
        StaticPipeline<Stage1Parse, Stage2Validate, Stage3Transform, Stage4StateUpdate, Stage5Serialize>::execute(make_input(i), ref_s);
    }
    const OutputMsg ref_out = ref_s.out;

    // P1: Single core (core 0)
    for (int r = 0; r < RUNS; ++r) {
        hardware_topology::pin_thread(0);
        auto run_static = [&]() {
            StaticState st{};
            for (size_t i = 0; i < WARMUP; ++i)
                StaticPipeline<Stage1Parse, Stage2Validate, Stage3Transform, Stage4StateUpdate, Stage5Serialize>::execute(make_input(i), st);
            st = StaticState{};
            std::vector<uint64_t> samples(N);
            for (size_t i = 0; i < N; ++i) {
                InputMsg in = make_input(i);
                uint64_t t0 = sf_bench::now_ns();
                StaticPipeline<Stage1Parse, Stage2Validate, Stage3Transform, Stage4StateUpdate, Stage5Serialize>::execute(in, st);
                asm volatile("" : : "m"(st.out) : "memory");
                samples[i] = sf_bench::now_ns() - t0;
            }
            uint64_t err = (std::memcmp(&st.out, &ref_out, sizeof(OutputMsg)) == 0) ? 0 : 1;
            emit_row(csv, "P1_1C", "slabflux_static", r, samples, err);
        };
        auto run_dyn = [&]() {
            StaticState st{};
            for (size_t i = 0; i < WARMUP; ++i) {
                InputMsg in = make_input(i);
                for (auto* sg : dyn_stages) sg->run(in, st);
            }
            st = StaticState{};
            std::vector<uint64_t> samples(N);
            for (size_t i = 0; i < N; ++i) {
                InputMsg in = make_input(i);
                uint64_t t0 = sf_bench::now_ns();
                for (auto* sg : dyn_stages) sg->run(in, st);
                asm volatile("" : : "m"(st.out) : "memory");
                samples[i] = sf_bench::now_ns() - t0;
            }
            uint64_t err = (std::memcmp(&st.out, &ref_out, sizeof(OutputMsg)) == 0) ? 0 : 1;
            emit_row(csv, "P1_1C", "virtual_dynamic", r, samples, err);
        };
        if (r % 2 == 0) { run_static(); run_dyn(); } else { run_dyn(); run_static(); }
    }

    // P2: Two cores (core 0 stages 1-2 -> SPSC -> core 1 stages 3-5 -> SPSC -> core 0)
    for (int r = 0; r < RUNS; ++r) {
        spsc_ring_conduit<StaticState, 4096> q_fwd;
        spsc_ring_conduit<OutputMsg, 4096> q_ret;
        std::atomic<bool> go{false};
        std::atomic<int> ready{0};

        std::thread worker([&]() {
            hardware_topology::pin_thread(1);
            ready.fetch_add(1, std::memory_order_release);
            while (!go.load(std::memory_order_acquire)) _mm_pause();
            uint64_t acc = 0;
            StaticState st{};
            for (size_t i = 0; i < WARMUP + N; ++i) {
                if (i == WARMUP) acc = 0;
                while (!q_fwd.try_pop(st)) _mm_pause();
                st.acc = acc;
                InputMsg dummy{};
                Stage3Transform::run(dummy, st);
                Stage4StateUpdate::run(dummy, st);
                Stage5Serialize::run(dummy, st);
                acc = st.acc;
                while (!q_ret.try_push(st.out)) _mm_pause();
            }
        });

        hardware_topology::pin_thread(0);
        ready.fetch_add(1, std::memory_order_release);
        while (ready.load(std::memory_order_acquire) < 2) _mm_pause();
        go.store(true, std::memory_order_release);

        OutputMsg out{};
        for (size_t i = 0; i < WARMUP; ++i) {
            StaticState st{};
            Stage1Parse::run(make_input(i), st);
            Stage2Validate::run(make_input(i), st);
            while (!q_fwd.try_push(st)) _mm_pause();
            while (!q_ret.try_pop(out)) _mm_pause();
        }
        std::vector<uint64_t> samples(N);
        for (size_t i = 0; i < N; ++i) {
            InputMsg in = make_input(i);
            uint64_t t0 = sf_bench::now_ns();
            StaticState st{};
            Stage1Parse::run(in, st);
            Stage2Validate::run(in, st);
            while (!q_fwd.try_push(st)) _mm_pause();
            while (!q_ret.try_pop(out)) _mm_pause();
            samples[i] = sf_bench::now_ns() - t0;
        }
        worker.join();
        uint64_t err = (std::memcmp(&out, &ref_out, sizeof(OutputMsg)) == 0) ? 0 : 1;
        emit_row(csv, "P2_2C", "slabflux_2core_spsc", r, samples, err);
    }

    // P3: Four cores (core 0 S1 -> core 1 S2 -> core 2 S3+S4 -> core 3 S5 -> core 0)
    for (int r = 0; r < RUNS; ++r) {
        spsc_ring_conduit<StaticState, 4096> q01, q12, q23;
        spsc_ring_conduit<OutputMsg, 4096> q30;
        std::atomic<bool> go{false};
        std::atomic<int> ready{0};

        std::thread t1([&]() {
            hardware_topology::pin_thread(1);
            ready.fetch_add(1, std::memory_order_release);
            while (!go.load(std::memory_order_acquire)) _mm_pause();
            StaticState st{};
            InputMsg dummy{};
            for (size_t i = 0; i < WARMUP + N; ++i) {
                while (!q01.try_pop(st)) _mm_pause();
                Stage2Validate::run(dummy, st);
                while (!q12.try_push(st)) _mm_pause();
            }
        });
        std::thread t2([&]() {
            hardware_topology::pin_thread(2);
            ready.fetch_add(1, std::memory_order_release);
            while (!go.load(std::memory_order_acquire)) _mm_pause();
            uint64_t acc = 0;
            StaticState st{};
            InputMsg dummy{};
            for (size_t i = 0; i < WARMUP + N; ++i) {
                if (i == WARMUP) acc = 0;
                while (!q12.try_pop(st)) _mm_pause();
                st.acc = acc;
                Stage3Transform::run(dummy, st);
                Stage4StateUpdate::run(dummy, st);
                acc = st.acc;
                while (!q23.try_push(st)) _mm_pause();
            }
        });
        std::thread t3([&]() {
            hardware_topology::pin_thread(3);
            ready.fetch_add(1, std::memory_order_release);
            while (!go.load(std::memory_order_acquire)) _mm_pause();
            StaticState st{};
            InputMsg dummy{};
            for (size_t i = 0; i < WARMUP + N; ++i) {
                while (!q23.try_pop(st)) _mm_pause();
                Stage5Serialize::run(dummy, st);
                while (!q30.try_push(st.out)) _mm_pause();
            }
        });

        hardware_topology::pin_thread(0);
        ready.fetch_add(1, std::memory_order_release);
        while (ready.load(std::memory_order_acquire) < 4) _mm_pause();
        go.store(true, std::memory_order_release);

        OutputMsg out{};
        for (size_t i = 0; i < WARMUP; ++i) {
            StaticState st{};
            Stage1Parse::run(make_input(i), st);
            while (!q01.try_push(st)) _mm_pause();
            while (!q30.try_pop(out)) _mm_pause();
        }
        std::vector<uint64_t> samples(N);
        for (size_t i = 0; i < N; ++i) {
            InputMsg in = make_input(i);
            uint64_t t0 = sf_bench::now_ns();
            StaticState st{};
            Stage1Parse::run(in, st);
            while (!q01.try_push(st)) _mm_pause();
            while (!q30.try_pop(out)) _mm_pause();
            samples[i] = sf_bench::now_ns() - t0;
        }
        t1.join();
        t2.join();
        t3.join();
        uint64_t err = (std::memcmp(&out, &ref_out, sizeof(OutputMsg)) == 0) ? 0 : 1;
        emit_row(csv, "P3_4C", "slabflux_4core_spsc", r, samples, err);
    }

    std::fclose(csv);
    std::printf("B03 complete: P1 (static vs virtual) + P2 (2-core SPSC) + P3 (4-core SPSC), 10 runs each\n");
    return 0;
}
