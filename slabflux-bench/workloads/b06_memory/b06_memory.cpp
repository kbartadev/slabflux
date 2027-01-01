#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <sys/resource.h>
#include <vector>
#include <algorithm>

#include "slabflux/core/spsc_ring_conduit.hpp"
#include "slabflux/core/mpmc_sharded_conduit.hpp"
#include "slabflux/core/pool.hpp"
#include "slabflux/core/local_pool.hpp"
#include "slabflux/core/global_string_pool.hpp"
#include "slabflux/transport/baremetal_parser.hpp"

// ============================================================================
// Global post-ignition heap allocation trap
// ============================================================================
static std::atomic<bool> g_armed{false};
static std::atomic<uint64_t> g_alloc_count{0};
static std::atomic<uint64_t> g_alloc_bytes{0};
static std::atomic<uint64_t> g_free_count{0};

void* operator new(std::size_t n) {
    if (g_armed.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1, std::memory_order_relaxed);
        g_alloc_bytes.fetch_add(n, std::memory_order_relaxed);
    }
    void* p = std::malloc(n ? n : 1);
    if (!p) throw std::bad_alloc();
    return p;
}

void* operator new[](std::size_t n) {
    if (g_armed.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1, std::memory_order_relaxed);
        g_alloc_bytes.fetch_add(n, std::memory_order_relaxed);
    }
    void* p = std::malloc(n ? n : 1);
    if (!p) throw std::bad_alloc();
    return p;
}

void operator delete(void* p) noexcept {
    if (g_armed.load(std::memory_order_relaxed)) {
        g_free_count.fetch_add(1, std::memory_order_relaxed);
    }
    std::free(p);
}

void operator delete(void* p, std::size_t) noexcept {
    if (g_armed.load(std::memory_order_relaxed)) {
        g_free_count.fetch_add(1, std::memory_order_relaxed);
    }
    std::free(p);
}

void operator delete[](void* p) noexcept {
    if (g_armed.load(std::memory_order_relaxed)) {
        g_free_count.fetch_add(1, std::memory_order_relaxed);
    }
    std::free(p);
}

void operator delete[](void* p, std::size_t) noexcept {
    if (g_armed.load(std::memory_order_relaxed)) {
        g_free_count.fetch_add(1, std::memory_order_relaxed);
    }
    std::free(p);
}

void* operator new(std::size_t n, std::align_val_t al) {
    if (g_armed.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1, std::memory_order_relaxed);
        g_alloc_bytes.fetch_add(n, std::memory_order_relaxed);
    }
    std::size_t align = static_cast<std::size_t>(al);
    std::size_t sz = (n + align - 1) & ~(align - 1);
    void* p = std::aligned_alloc(align, sz ? sz : align);
    if (!p) throw std::bad_alloc();
    return p;
}

void operator delete(void* p, std::align_val_t) noexcept {
    if (g_armed.load(std::memory_order_relaxed)) {
        g_free_count.fetch_add(1, std::memory_order_relaxed);
    }
    std::free(p);
}

void operator delete(void* p, std::size_t, std::align_val_t) noexcept {
    if (g_armed.load(std::memory_order_relaxed)) {
        g_free_count.fetch_add(1, std::memory_order_relaxed);
    }
    std::free(p);
}

namespace {

struct alignas(64) TestSlot {
    uint64_t seq;
    uint64_t payload[7];
};

struct RssSample {
    long rss_kb;
    long minflt;
    long majflt;
};

RssSample sample_os() {
    struct rusage ru{};
    getrusage(RUSAGE_SELF, &ru);
    long rss_kb = ru.ru_maxrss;
    std::ifstream statm("/proc/self/statm");
    if (statm) {
        long size_pages = 0, resident_pages = 0;
        statm >> size_pages >> resident_pages;
        long page_kb = sysconf(_SC_PAGESIZE) / 1024;
        if (page_kb > 0) rss_kb = resident_pages * page_kb;
    }
    return {rss_kb, ru.ru_minflt, ru.ru_majflt};
}

inline uint64_t now_ns() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
}

struct Result {
    std::string subsystem;
    uint64_t ops;
    uint64_t allocs;
    uint64_t alloc_bytes;
    uint64_t frees;
    long delta_rss_kb;
    long delta_minflt;
    long delta_majflt;
    uint64_t p50_ns;
    uint64_t p99_ns;
    uint64_t p999_ns;
    uint64_t p9999_ns;
    uint64_t max_ns;
    uint64_t errors;
};

void compute_percentiles(std::vector<uint64_t>& samples, Result& r) {
    if (samples.empty()) return;
    std::sort(samples.begin(), samples.end());
    auto at = [&](double p) -> uint64_t {
        size_t idx = static_cast<size_t>(p * static_cast<double>(samples.size() - 1));
        return samples[idx];
    };
    r.p50_ns = at(0.50);
    r.p99_ns = at(0.99);
    r.p999_ns = at(0.999);
    r.p9999_ns = at(0.9999);
    r.max_ns = samples.back();
}

template <typename Fn>
Result run_subsystem(const std::string& name, uint64_t ops, std::vector<uint64_t>& lats, Fn&& fn) {
    lats.clear();
    // Warm up
    for (uint64_t i = 0; i < 4096; ++i) fn(i);

    g_alloc_count.store(0, std::memory_order_relaxed);
    g_alloc_bytes.store(0, std::memory_order_relaxed);
    g_free_count.store(0, std::memory_order_relaxed);
    auto before = sample_os();

    g_armed.store(true, std::memory_order_release);
    uint64_t errors = 0;
    for (uint64_t i = 0; i < ops; ++i) {
        uint64_t t0 = now_ns();
        if (!fn(i)) ++errors;
        uint64_t t1 = now_ns();
        if (i < lats.capacity()) lats.push_back(t1 - t0);
    }
    g_armed.store(false, std::memory_order_release);

    auto after = sample_os();
    Result r{};
    r.subsystem = name;
    r.ops = ops;
    r.allocs = g_alloc_count.load(std::memory_order_relaxed);
    r.alloc_bytes = g_alloc_bytes.load(std::memory_order_relaxed);
    r.frees = g_free_count.load(std::memory_order_relaxed);
    r.delta_rss_kb = after.rss_kb - before.rss_kb;
    r.delta_minflt = after.minflt - before.minflt;
    r.delta_majflt = after.majflt - before.majflt;
    r.errors = errors;
    compute_percentiles(lats, r);
    return r;
}

} // namespace

int main() {
    constexpr uint64_t kOps = 1'000'000;
    std::vector<uint64_t> lats(kOps, 0);

    // Pre-allocate all SlabFlux subsystems BEFORE ignition
    auto spsc = std::make_unique<slabflux::core::spsc_ring_conduit<uint64_t, 4096>>();
    auto mpmc = std::make_unique<slabflux::core::mpmc_sharded_conduit<uint64_t, 4096, 4>>();
    auto mpmc_pool = std::make_unique<slabflux::core::pool<TestSlot, 4096>>();
    auto local_pool = std::make_unique<slabflux::core::local_pool<TestSlot, 4096>>();
    slabflux::core::init_global_string_pool(4096);
    auto& str_svc = slabflux::core::get_global_string_service();
    slabflux::core::fragmented_string fs{};
    constexpr std::string_view kHttpReq =
        "GET /api/v1/orders/12345 HTTP/1.1\r\n"
        "Host: trade.example.com\r\n"
        "Content-Length: 0\r\n\r\n";

    std::vector<Result> results;
    results.reserve(8);

    results.push_back(run_subsystem("slabflux_spsc_ring_conduit", kOps, lats, [&](uint64_t i) {
        if (!spsc->try_push(i)) return false;
        uint64_t out = 0;
        if (!spsc->try_pop(out)) return false;
        return out == i;
    }));

    results.push_back(run_subsystem("slabflux_mpmc_sharded_conduit", kOps, lats, [&](uint64_t i) {
        if (!mpmc->try_push(i)) return false;
        uint64_t out = 0;
        if (!mpmc->try_pop(out)) return false;
        return out == i;
    }));

    results.push_back(run_subsystem("slabflux_mpmc_pool_lifecycle", kOps, lats, [&](uint64_t i) {
        auto item = mpmc_pool->make();
        if (!item) return false;
        item->seq = i;
        item->payload[0] = i ^ 0x5A5A5A5AULL;
        bool ok = (item->seq == i);
        mpmc_pool->release(item);
        return ok;
    }));

    results.push_back(run_subsystem("slabflux_local_pool_lifecycle", kOps, lats, [&](uint64_t i) {
        auto item = local_pool->make();
        if (!item) return false;
        item->seq = i;
        item->payload[0] = i ^ 0xA5A5A5A5ULL;
        bool ok = (item->seq == i);
        local_pool->release(item);
        return ok;
    }));

    results.push_back(run_subsystem("slabflux_string_service_sso_and_chain", kOps / 4, lats, [&](uint64_t i) {
        const std::string_view sv = (i & 1)
            ? std::string_view("SHORT_SYM")
            : std::string_view("SLABFLUX_ZERO_ALLOC_FRAGMENTED_STRING_PAYLOAD_VERIFICATION_64B_TEST");
        str_svc.assign(fs, sv);
        bool ok = str_svc.equals(fs, sv);
        str_svc.clear(fs);
        return ok;
    }));

    results.push_back(run_subsystem("slabflux_baremetal_http_parser", kOps, lats, [&](uint64_t) {
        slabflux::transport::http_frame frame{};
        auto st = slabflux::transport::baremetal_parser::parse(kHttpReq, frame);
        return st == slabflux::transport::parser_status::OK;
    }));

    // Baseline comparison: standard heap make_unique / delete (escape prevented via opaque pointer sink)
    TestSlot* volatile sink_ptr = nullptr;
    results.push_back(run_subsystem("baseline_std_new_delete_64B", kOps, lats, [&](uint64_t i) {
        auto p = std::make_unique<TestSlot>();
        p->seq = i;
        p->payload[0] = i ^ 0x5A5A5A5AULL;
        sink_ptr = p.get();
        return sink_ptr->seq == i;
    }));

    std::ofstream csv("slabflux-bench/results/b06_memory.csv");
    csv << "subsystem,ops,allocs,alloc_bytes,frees,delta_rss_kb,delta_minflt,delta_majflt,p50_ns,p99_ns,p999_ns,p9999_ns,max_ns,errors\n";
    std::printf("%-38s %10s %8s %8s %8s %7s %7s %6s %6s %6s %7s %9s %5s\n",
                "subsystem", "ops", "allocs", "bytes", "frees", "dRSS_KB", "minflt", "p50", "p99", "p99.9", "p99.99", "max_ns", "errs");

    bool slabflux_violation = false;
    for (const auto& r : results) {
        std::printf("%-38s %10llu %8llu %8llu %8llu %7ld %7ld %6llu %6llu %6llu %7llu %9llu %5llu\n",
                    r.subsystem.c_str(),
                    static_cast<unsigned long long>(r.ops),
                    static_cast<unsigned long long>(r.allocs),
                    static_cast<unsigned long long>(r.alloc_bytes),
                    static_cast<unsigned long long>(r.frees),
                    r.delta_rss_kb, r.delta_minflt,
                    static_cast<unsigned long long>(r.p50_ns),
                    static_cast<unsigned long long>(r.p99_ns),
                    static_cast<unsigned long long>(r.p999_ns),
                    static_cast<unsigned long long>(r.p9999_ns),
                    static_cast<unsigned long long>(r.max_ns),
                    static_cast<unsigned long long>(r.errors));
        csv << r.subsystem << ',' << r.ops << ',' << r.allocs << ',' << r.alloc_bytes << ','
            << r.frees << ',' << r.delta_rss_kb << ',' << r.delta_minflt << ',' << r.delta_majflt << ','
            << r.p50_ns << ',' << r.p99_ns << ',' << r.p999_ns << ',' << r.p9999_ns << ','
            << r.max_ns << ',' << r.errors << '\n';
        if (r.subsystem.rfind("slabflux_", 0) == 0 && (r.allocs != 0 || r.frees != 0 || r.errors != 0)) {
            slabflux_violation = true;
        }
    }

    if (slabflux_violation) {
        std::fprintf(stderr, "FAIL: SlabFlux subsystem violated zero-allocation-after-ignition invariant!\n");
        return 1;
    }
    std::printf("\nPASS: All 6 SlabFlux subsystems executed zero heap allocs/frees and 0 errors after ignition.\n");
    return 0;
}
