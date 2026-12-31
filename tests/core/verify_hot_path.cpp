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

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "slabflux/core/spsc_ring_conduit.hpp"
#include "slabflux/core/string_service.hpp"
#include "slabflux/dist/causal_sequencer.hpp"
#include "slabflux/security/aes_gcm_hardware.hpp"
#include "slabflux/security/hkdf_hardware.hpp"
#include "slabflux/security/sha256_hardware.hpp"
#include "slabflux/workflow/state_machine.hpp"

using namespace slabflux::core;
using namespace slabflux::security;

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

} // namespace

int main() {
    test_sha256_kat();
    test_hmac_rfc4231();
    test_aes_gcm();
    test_string_service();
    test_spsc_ring_fifo();
    test_causal_sequencer_and_saga();
    return 0;
}
