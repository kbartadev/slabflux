/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * @file security_crypto_bench.cpp
 * @brief Benchmarks for hardware-accelerated SHA-256 (SHA-NI) and AES-128-GCM (AES-NI/CLMUL).
 */

#include <benchmark/benchmark.h>
#include <cstdint>
#include <cstring>
#include <vector>

#include "slabflux/security/sha256_hardware.hpp"
#include "slabflux/security/aes_gcm_hardware.hpp"

using namespace slabflux::security;

static void BM_SHA256_Hardware(benchmark::State& state) {
    const size_t len = static_cast<size_t>(state.range(0));
    std::vector<uint8_t> data(len, 0x5A);
    uint8_t digest[32];

    for (auto _ : state) {
        sha256_state s;
        s.update(data.data(), data.size());
        s.finalize(digest);
        benchmark::DoNotOptimize(digest);
        benchmark::ClobberMemory();
    }
    state.SetBytesProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(len));
}
BENCHMARK(BM_SHA256_Hardware)->Arg(64)->Arg(1024)->Arg(16384)->UseRealTime();

static void BM_AES128_KeyExpand(benchmark::State& state) {
    alignas(16) const uint8_t raw_key[16] = {
        0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
        0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c
    };
    alignas(16) __m128i round_keys[11];

    for (auto _ : state) {
        aes_gcm_hardware::expand_key(raw_key, round_keys);
        benchmark::DoNotOptimize(round_keys);
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_AES128_KeyExpand)->UseRealTime();

static void BM_AES128_GCM_Encrypt(benchmark::State& state) {
    const size_t len = static_cast<size_t>(state.range(0));
    alignas(16) const uint8_t raw_key[16] = {
        0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
        0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c
    };
    alignas(16) __m128i round_keys[11];
    aes_gcm_hardware::expand_key(raw_key, round_keys);

    const uint8_t iv[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    std::vector<char> buf(len + 16, 'X');
    uint64_t seq = 1;

    for (auto _ : state) {
        aes_gcm_hardware::encrypt_in_place(round_keys, iv, seq++, buf.data(), len);
        benchmark::DoNotOptimize(buf.data());
        benchmark::ClobberMemory();
    }
    state.SetBytesProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(len));
}
BENCHMARK(BM_AES128_GCM_Encrypt)->Arg(64)->Arg(1024)->Arg(16384)->UseRealTime();

static void BM_AES128_GCM_EncryptDecryptRoundTrip(benchmark::State& state) {
    const size_t len = static_cast<size_t>(state.range(0));
    alignas(16) const uint8_t raw_key[16] = {
        0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
        0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c
    };
    alignas(16) __m128i round_keys[11];
    aes_gcm_hardware::expand_key(raw_key, round_keys);

    const uint8_t iv[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    std::vector<char> buf(len + 16, 'A');
    uint64_t seq = 1;

    for (auto _ : state) {
        aes_gcm_hardware::encrypt_in_place(round_keys, iv, seq, buf.data(), len);
        size_t pt_len = aes_gcm_hardware::decrypt_in_place(round_keys, iv, seq, buf.data(), len + 16);
        if (pt_len != len) {
            state.SkipWithError("AES-GCM round-trip authentication failed!");
            break;
        }
        ++seq;
        benchmark::DoNotOptimize(pt_len);
        benchmark::ClobberMemory();
    }
    state.SetBytesProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(len));
}
BENCHMARK(BM_AES128_GCM_EncryptDecryptRoundTrip)->Arg(64)->Arg(1024)->Arg(16384)->UseRealTime();

static void BM_AES128_GCM_KeyTable_Encrypt(benchmark::State& state) {
    const size_t len = static_cast<size_t>(state.range(0));
    alignas(16) const uint8_t raw_key[16] = {
        0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
        0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c
    };
    aes_gcm_hardware::key_table kt;
    aes_gcm_hardware::init_key_table(raw_key, kt);

    const uint8_t iv[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    std::vector<char> buf(len + 16, 'X');
    uint64_t seq = 1;

    for (auto _ : state) {
        aes_gcm_hardware::encrypt_in_place(kt, iv, seq++, buf.data(), len);
        benchmark::DoNotOptimize(buf.data());
        benchmark::ClobberMemory();
    }
    state.SetBytesProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(len));
}
BENCHMARK(BM_AES128_GCM_KeyTable_Encrypt)->Arg(64)->Arg(1024)->Arg(16384)->UseRealTime();

static void BM_AES128_GCM_KeyTable_EncryptDecryptRoundTrip(benchmark::State& state) {
    const size_t len = static_cast<size_t>(state.range(0));
    alignas(16) const uint8_t raw_key[16] = {
        0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
        0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c
    };
    aes_gcm_hardware::key_table kt;
    aes_gcm_hardware::init_key_table(raw_key, kt);

    const uint8_t iv[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    std::vector<char> buf(len + 16, 'A');
    uint64_t seq = 1;

    for (auto _ : state) {
        aes_gcm_hardware::encrypt_in_place(kt, iv, seq, buf.data(), len);
        size_t pt_len = aes_gcm_hardware::decrypt_in_place(kt, iv, seq, buf.data(), len + 16);
        if (pt_len != len) {
            state.SkipWithError("AES-GCM key_table round-trip authentication failed!");
            break;
        }
        ++seq;
        benchmark::DoNotOptimize(pt_len);
        benchmark::ClobberMemory();
    }
    state.SetBytesProcessed(static_cast<int64_t>(state.iterations()) * static_cast<int64_t>(len));
}
BENCHMARK(BM_AES128_GCM_KeyTable_EncryptDecryptRoundTrip)->Arg(64)->Arg(1024)->Arg(16384)->UseRealTime();

BENCHMARK_MAIN();
