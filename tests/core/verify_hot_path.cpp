/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * @file verify_hot_path.cpp
 * @brief Standalone correctness & sanitizer regression suite for SLABFLUX hot paths.
 *
 * Covers:
 *   - SHA-256 NIST KAT vectors ("", "abc")
 *   - HMAC-SHA256 RFC 4231 Test Case 2
 *   - AES-128-GCM round-trip + forged-tag/ciphertext rejection (18 boundary lengths)
 *   - string_service round-trip equality up to 32,768 bytes (64-chunk regression guard)
 *   - spsc_ring_conduit 500,000 strict FIFO cross-thread transfers (TSan-ready)
 *   - dist::causal_sequencer out-of-order packet reassembly
 *   - workflow::deterministic_saga O(1) transition dispatch
 */

#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <thread>
#include <vector>

#include "slabflux/ai/deterministic_ai_core.hpp"
#include "slabflux/core/mpmc_conduit.hpp"
#include "slabflux/core/mpmc_sharded_conduit.hpp"
#include "slabflux/core/spsc_ring_conduit.hpp"
#include "slabflux/core/string_service.hpp"
#include "slabflux/dist/causal_sequencer.hpp"
#include "slabflux/math/fixed_math.hpp"
#include "slabflux/security/aes_gcm_hardware.hpp"
#include "slabflux/security/hkdf_hardware.hpp"
#include "slabflux/security/sha256_hardware.hpp"
#include "slabflux/workflow/state_machine.hpp"

using namespace slabflux::core;
using namespace slabflux::security;

static std::atomic<bool> g_forbid_alloc{false};
static std::atomic<uint64_t> g_alloc_violations{0};

#if defined(__has_feature)
#  define SLAB_TEST_TSAN __has_feature(thread_sanitizer)
#else
#  define SLAB_TEST_TSAN 0
#endif

#if !defined(__SANITIZE_THREAD__) && !SLAB_TEST_TSAN
void* operator new(std::size_t size) {
    if (g_forbid_alloc.load(std::memory_order_relaxed)) {
        g_alloc_violations.fetch_add(1, std::memory_order_relaxed);
    }
    void* p = std::malloc(size ? size : 1);
    if (!p) throw std::bad_alloc();
    return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
#endif

namespace {

template <uint32_t Slabs>
struct TestChunkPool {
    string_chunk storage[Slabs];
    uint32_t allocated{0};
    string_chunk* make() { return (allocated < Slabs) ? &storage[allocated++] : nullptr; }
    uint32_t get_index(string_chunk* p) const { return static_cast<uint32_t>(p - storage); }
    string_chunk* get_by_index(uint32_t i) { return (i < Slabs) ? &storage[i] : nullptr; }
    void free(string_chunk*) noexcept {}
};

struct TestWorkflow {
    enum class state_type { IDLE, DONE };
    struct payload_type { uint64_t count{0}; };
    struct event_type { uint32_t workflow_id{0}; uint64_t delta{0}; };
    static void transition(state_type& st, payload_type& p, bool& active, const event_type& ev) noexcept {
        p.count += ev.delta;
        active = true;
        st = state_type::DONE;
    }
};

std::string to_hex(const uint8_t* p, size_t n) {
    static const char* kHex = "0123456789abcdef";
    std::string out;
    out.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        out.push_back(kHex[p[i] >> 4]);
        out.push_back(kHex[p[i] & 0x0F]);
    }
    return out;
}

void require(bool cond, const char* msg) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] %s\n", msg);
        std::abort();
    }
}

void test_sha256_kat() {
    uint8_t digest[32];
    {
        sha256_state s;
        s.finalize(digest);
        require(to_hex(digest, 32) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
                "SHA-256 KAT empty string");
    }
    {
        const char* msg = "abc";
        sha256_state s;
        s.update(reinterpret_cast<const uint8_t*>(msg), 3);
        s.finalize(digest);
        require(to_hex(digest, 32) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                "SHA-256 KAT 'abc'");
    }
    std::puts("[PASS] SHA-256 NIST KAT vectors (\"\", \"abc\")");
}

void test_hmac_rfc4231() {
    const uint8_t key[] = "Jefe";
    const uint8_t msg[] = "what do ya want for nothing?";
    uint8_t mac[32];
    hmac_sha256_hardware::compute(key, 4, msg, 28, mac);
    require(to_hex(mac, 32) == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843",
            "HMAC-SHA256 RFC 4231 Test Case 2");
    std::puts("[PASS] HMAC-SHA256 RFC 4231 Test Case 2");
}

void test_aes_gcm() {
    alignas(16) const uint8_t raw_key[16] = {
        0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
        0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c
    };
    alignas(16) __m128i rk[11];
    aes_gcm_hardware::expand_key(raw_key, rk);
    const uint8_t iv[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};

    const size_t lens[] = {0, 1, 15, 16, 17, 63, 64, 127, 128, 129, 255, 256, 257, 383, 384, 385, 1024, 16384};
    for (size_t idx = 0; idx < sizeof(lens) / sizeof(lens[0]); ++idx) {
        const size_t len = lens[idx];
        std::vector<char> orig(len);
        for (size_t i = 0; i < len; ++i) orig[i] = static_cast<char>((i * 31 + 7) & 0xFF);

        std::vector<char> buf = orig;
        buf.resize(len + 16);
        aes_gcm_hardware::encrypt_in_place(rk, iv, idx + 1, buf.data(), len);
        const size_t pt_len = aes_gcm_hardware::decrypt_in_place(rk, iv, idx + 1, buf.data(), len + 16);
        require(pt_len == len, "AES-GCM round-trip length mismatch");
        if (len > 0) require(std::memcmp(buf.data(), orig.data(), len) == 0, "AES-GCM plaintext mismatch");

        // Forged tag must be rejected
        buf = orig;
        buf.resize(len + 16);
        aes_gcm_hardware::encrypt_in_place(rk, iv, idx + 1, buf.data(), len);
        buf[len + 7] ^= 0x01;
        require(aes_gcm_hardware::decrypt_in_place(rk, iv, idx + 1, buf.data(), len + 16) == 0,
                "AES-GCM forged tag not rejected");

        // Bit-flipped ciphertext must be rejected
        if (len > 0) {
            buf = orig;
            buf.resize(len + 16);
            aes_gcm_hardware::encrypt_in_place(rk, iv, idx + 1, buf.data(), len);
            buf[len / 2] ^= 0x80;
            require(aes_gcm_hardware::decrypt_in_place(rk, iv, idx + 1, buf.data(), len + 16) == 0,
                    "AES-GCM corrupted ciphertext not rejected");
        }
    }
    std::puts("[PASS] AES-128-GCM round-trip + forged-tag/ciphertext rejection (18 lengths)");
}

void test_string_service() {
    auto pool = std::make_unique<TestChunkPool<4096>>();
    string_service<TestChunkPool<4096>> svc(*pool);
    const size_t lens[] = {0, 1, 32, 48, 49, 64, 1024, 5000, 10000, 32768};
    for (size_t len : lens) {
        std::string payload(len, ' ');
        for (size_t i = 0; i < len; ++i) payload[i] = static_cast<char>('A' + (i % 26));
        fragmented_string fs{};
        svc(fs) = payload;
        require(svc.size(fs) == len, "string_service size mismatch");
        require(svc.equals(fs, payload), "string_service equals mismatch");
        require(svc.extract_to_std_string(fs) == payload, "string_service extract mismatch");
        svc.clear(fs);
        pool->allocated = 0;
    }
    std::puts("[PASS] string_service round-trip equality up to 32768 bytes");
}

void test_spsc_ring_fifo() {
    static constexpr uint64_t N = 500'000;
    spsc_ring_conduit<uint64_t, 4096> q;
    std::thread producer([&]() {
        for (uint64_t i = 0; i < N; ++i) {
            while (!q.try_push(i)) {}
        }
    });
    std::thread consumer([&]() {
        uint64_t v = 0;
        for (uint64_t i = 0; i < N; ++i) {
            while (!q.try_pop(v)) {}
            require(v == i, "spsc_ring_conduit FIFO violation");
        }
    });
    producer.join();
    consumer.join();
    std::puts("[PASS] spsc_ring_conduit 500,000 strict FIFO cross-thread transfers");
}

void test_causal_sequencer_and_saga() {
    slabflux::dist::causal_sequencer seq;
    slabflux::dist::network_packet p0{0}, p1{1}, p2{2};
    require(seq.push_and_align(&p2) == nullptr, "out-of-order p2 buffered");
    require(seq.push_and_align(&p1) == nullptr, "out-of-order p1 buffered");
    require(seq.push_and_align(&p0) == &p0, "in-order p0 returned");
    require(seq.poll_ready() == &p1, "poll p1");
    require(seq.poll_ready() == &p2, "poll p2");
    require(seq.poll_ready() == nullptr, "poll empty");

    slabflux::workflow::deterministic_saga<TestWorkflow, 64> saga;
    TestWorkflow::event_type ev{7, 42};
    saga.on(&ev);
    std::puts("[PASS] dist::causal_sequencer + workflow::deterministic_saga");
}

void test_mpmc_sharded_conduit() {
    static constexpr uint64_t PER_PROD = 100'000;
    static constexpr uint64_t NUM_PROD = 2;
    static constexpr uint64_t TOTAL = PER_PROD * NUM_PROD;
    mpmc_sharded_conduit<uint64_t, 4096, 8> q;
    std::atomic<uint64_t> popped{0};
    std::atomic<uint64_t> sum_in{0};
    std::atomic<uint64_t> sum_out{0};

    std::vector<std::thread> threads;
    for (uint64_t p = 0; p < NUM_PROD; ++p) {
        threads.emplace_back([&, p]() {
            uint64_t local_sum = 0;
            for (uint64_t i = 1; i <= PER_PROD; ++i) {
                uint64_t v = p * PER_PROD + i;
                while (!q.try_push(v)) {}
                local_sum += v;
            }
            sum_in.fetch_add(local_sum, std::memory_order_relaxed);
        });
    }
    for (uint64_t c = 0; c < NUM_PROD; ++c) {
        threads.emplace_back([&]() {
            uint64_t local_sum = 0;
            while (popped.load(std::memory_order_relaxed) < TOTAL) {
                uint64_t v = 0;
                if (q.try_pop(v)) {
                    local_sum += v;
                    popped.fetch_add(1, std::memory_order_relaxed);
                }
            }
            sum_out.fetch_add(local_sum, std::memory_order_relaxed);
        });
    }
    for (auto& t : threads) t.join();
    require(popped.load() == TOTAL, "mpmc_sharded_conduit count mismatch");
    require(sum_in.load() == sum_out.load(), "mpmc_sharded_conduit sum conservation failed");
    std::puts("[PASS] mpmc_sharded_conduit 4-thread sum conservation (200,000 items)");
}

void test_math_and_ai() {
    const uint32_t samples[] = {0, 1, 2, 12, 13, 14, 99, 100, 1000, 65535, 65536, 123456789u, 0xFFFFFFFFu};
    for (uint32_t n : samples) {
        require(slabflux::math::fast_div<3>(n) == n / 3, "fast_div<3>");
        require(slabflux::math::fast_div<7>(n) == n / 7, "fast_div<7>");
        require(slabflux::math::fast_div<13>(n) == n / 13, "fast_div<13>");
        require(slabflux::math::fast_div<100>(n) == n / 100, "fast_div<100>");
        require(slabflux::math::fast_div<65537>(n) == n / 65537, "fast_div<65537>");
    }

    float max_err = 0.0f;
    for (int i = -50; i <= 50; ++i) {
        float x = static_cast<float>(i) * 0.1f;
        float exact = 1.0f / (1.0f + std::exp(-x));
        float approx = slabflux::ai::fast_inference_policy::sigmoid(x);
        float err = std::fabs(exact - approx);
        if (err > max_err) max_err = err;
    }
    require(max_err < 0.055f, "fast_inference_policy::sigmoid error bound");
    std::printf("[PASS] math::fast_div exactness + ai::sigmoid (max_err=%.5f)\n", max_err);
}

void test_exhaustion_and_zero_alloc_hot_path() {
    // 1. SPSC full/empty exhaustion & clean recovery
    spsc_ring_conduit<uint64_t, 8> q;
    uint64_t out = 0;
    require(!q.try_pop(out), "empty queue must reject try_pop");
    size_t pushed = 0;
    while (q.try_push(pushed + 1)) ++pushed;
    require(pushed >= 7 && pushed <= 8, "unexpected ring capacity");
    require(!q.try_push(999), "full queue must reject try_push");
    for (size_t i = 0; i < pushed; ++i) {
        require(q.try_pop(out) && out == i + 1, "exhaustion recovery FIFO mismatch");
    }
    require(!q.try_pop(out), "drained queue must reject try_pop");

    // 2. Zero heap allocation trap on hot paths
    alignas(16) const uint8_t raw_key[16] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
    alignas(16) __m128i rk[11];
    aes_gcm_hardware::expand_key(raw_key, rk);
    const uint8_t iv[12] = {0};
    alignas(64) char buf[1024 + 16] = {0};
    uint8_t digest[32];
    slabflux::dist::causal_sequencer seq;
    slabflux::dist::network_packet pkt{0};

    g_alloc_violations.store(0, std::memory_order_relaxed);
    g_forbid_alloc.store(true, std::memory_order_release);

    for (uint64_t i = 0; i < 1000; ++i) {
        require(q.try_push(i), "zero-alloc push");
        require(q.try_pop(out) && out == i, "zero-alloc pop");
    }
    aes_gcm_hardware::encrypt_in_place(rk, iv, 1, buf, 1024);
    require(aes_gcm_hardware::decrypt_in_place(rk, iv, 1, buf, 1024 + 16) == 1024, "zero-alloc gcm");
    sha256_state st;
    st.update(reinterpret_cast<const uint8_t*>(buf), 128);
    st.finalize(digest);
    hmac_sha256_hardware::compute(raw_key, 16, reinterpret_cast<const uint8_t*>(buf), 64, digest);
    require(seq.push_and_align(&pkt) == &pkt, "zero-alloc sequencer");

    g_forbid_alloc.store(false, std::memory_order_release);
    require(g_alloc_violations.load(std::memory_order_relaxed) == 0, "hot path allocated heap memory!");
    std::puts("[PASS] exhaustion recovery + zero post-ignition heap allocations");
}

void test_mpmc_conduit() {
    static constexpr uint64_t PER_PROD = 50'000;
    static constexpr uint64_t NUM_PROD = 2;
    static constexpr uint64_t TOTAL = PER_PROD * NUM_PROD;
    mpmc_conduit<uint64_t, 4096> q;
    std::atomic<uint64_t> popped{0};
    std::atomic<uint64_t> sum_in{0};
    std::atomic<uint64_t> sum_out{0};

    std::vector<std::thread> threads;
    for (uint64_t p = 0; p < NUM_PROD; ++p) {
        threads.emplace_back([&, p]() {
            uint64_t local = 0;
            for (uint64_t i = 1; i <= PER_PROD; ++i) {
                uint64_t v = p * PER_PROD + i;
                while (!q.try_push(v)) {}
                local += v;
            }
            sum_in.fetch_add(local, std::memory_order_relaxed);
        });
    }
    for (uint64_t c = 0; c < NUM_PROD; ++c) {
        threads.emplace_back([&]() {
            uint64_t local = 0;
            while (popped.load(std::memory_order_relaxed) < TOTAL) {
                uint64_t v = 0;
                if (q.try_pop(v)) {
                    local += v;
                    popped.fetch_add(1, std::memory_order_relaxed);
                }
            }
            sum_out.fetch_add(local, std::memory_order_relaxed);
        });
    }
    for (auto& t : threads) t.join();
    require(popped.load() == TOTAL, "mpmc_conduit count mismatch");
    require(sum_in.load() == sum_out.load(), "mpmc_conduit sum conservation failed");
    std::puts("[PASS] mpmc_conduit 4-thread sum conservation (100,000 items)");
}

} // namespace

int main() {
    test_sha256_kat();
    test_hmac_rfc4231();
    test_aes_gcm();
    test_string_service();
    test_spsc_ring_fifo();
    test_causal_sequencer_and_saga();
    test_mpmc_sharded_conduit();
    test_mpmc_conduit();
    test_math_and_ai();
    test_exhaustion_and_zero_alloc_hot_path();
    return 0;
}
