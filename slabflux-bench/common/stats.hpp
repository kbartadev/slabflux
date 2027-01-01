#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace sf_bench {

struct Percentiles {
    uint64_t min_ns{0};
    uint64_t p50_ns{0};
    uint64_t p95_ns{0};
    uint64_t p99_ns{0};
    uint64_t p999_ns{0};
    uint64_t p9999_ns{0};
    uint64_t max_ns{0};
    double mean_ns{0.0};
};

inline Percentiles compute_percentiles(std::vector<uint64_t>& samples) {
    Percentiles p;
    if (samples.empty()) return p;
    std::sort(samples.begin(), samples.end());
    const size_t n = samples.size();
    auto at = [&](double q) -> uint64_t {
        size_t idx = static_cast<size_t>(q * static_cast<double>(n - 1));
        return samples[idx];
    };
    double sum = 0.0;
    for (uint64_t v : samples) sum += static_cast<double>(v);
    p.min_ns   = samples.front();
    p.p50_ns   = at(0.50);
    p.p95_ns   = at(0.95);
    p.p99_ns   = at(0.99);
    p.p999_ns  = at(0.999);
    p.p9999_ns = at(0.9999);
    p.max_ns   = samples.back();
    p.mean_ns  = sum / static_cast<double>(n);
    return p;
}

inline uint64_t now_ns() noexcept {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()
        ).count()
    );
}

inline uint64_t measure_clock_overhead_ns(size_t iters = 100000) noexcept {
    uint64_t sink = 0;
    uint64_t t0 = now_ns();
    for (size_t i = 0; i < iters; ++i) {
        sink += (now_ns() - t0);
    }
    (void)sink;
    uint64_t total = now_ns() - t0;
    return total / iters;
}

} // namespace sf_bench
