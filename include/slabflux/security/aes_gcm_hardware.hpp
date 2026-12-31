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
 * ============================================================================* @file aes_gcm_hardware.hpp
 * @brief Zero-Allocation Hardware AES-GCM (TLS 1.3 Data Path).
 * @details Bypasses OpenSSL overhead by executing raw AES-NI and CLMUL 
 * intrinsics directly on the L1 cache.
 */

#pragma once
#include <cstdint>
#include <cstddef>
#include <immintrin.h>
#include <cstring>
#include <wmmintrin.h> // For _mm_clmulepi64_si128
#include "slabflux/core/hot_path_alignment.hpp"
#include "slabflux/core/endian.hpp"

namespace slabflux::security {

    struct alignas(64) tls_session_keys {
        __m128i client_write_key[11]; // AES-128 Key Schedule
        __m128i server_write_key[11];
        uint8_t client_write_iv[12];
        uint8_t server_write_iv[12];
        uint64_t client_seq{0};
        uint64_t server_seq{0};
        bool active{false};
    };

    struct aes_gcm_hardware {
        
        /**
         * @brief Hardware AES-128 Key Schedule Generation.
         * @details Utilizes AES-NI `_mm_aeskeygenassist_si128` to synthesize the 11 round keys 
         * directly inline, replacing slow software S-Box lookups.
         */
        SLAB_FORCE_INLINE static __m128i key_expansion_step(__m128i key, __m128i keygened) noexcept {
            keygened = _mm_shuffle_epi32(keygened, _MM_SHUFFLE(3, 3, 3, 3));
            key = _mm_xor_si128(key, _mm_slli_si128(key, 4));
            key = _mm_xor_si128(key, _mm_slli_si128(key, 4));
            key = _mm_xor_si128(key, _mm_slli_si128(key, 4));
            return _mm_xor_si128(key, keygened);
        }

        static SLAB_HOT void expand_key(const uint8_t raw_key[16], __m128i round_keys[11]) noexcept {
            __m128i key = _mm_loadu_si128(reinterpret_cast<const __m128i*>(raw_key));
            round_keys[0]  = key;
            round_keys[1]  = key = key_expansion_step(key, _mm_aeskeygenassist_si128(key, 0x01));
            round_keys[2]  = key = key_expansion_step(key, _mm_aeskeygenassist_si128(key, 0x02));
            round_keys[3]  = key = key_expansion_step(key, _mm_aeskeygenassist_si128(key, 0x04));
            round_keys[4]  = key = key_expansion_step(key, _mm_aeskeygenassist_si128(key, 0x08));
            round_keys[5]  = key = key_expansion_step(key, _mm_aeskeygenassist_si128(key, 0x10));
            round_keys[6]  = key = key_expansion_step(key, _mm_aeskeygenassist_si128(key, 0x20));
            round_keys[7]  = key = key_expansion_step(key, _mm_aeskeygenassist_si128(key, 0x40));
            round_keys[8]  = key = key_expansion_step(key, _mm_aeskeygenassist_si128(key, 0x80));
            round_keys[9]  = key = key_expansion_step(key, _mm_aeskeygenassist_si128(key, 0x1B));
            round_keys[10] = key = key_expansion_step(key, _mm_aeskeygenassist_si128(key, 0x36));
        }

        SLAB_FORCE_INLINE static __m128i ghash_reduce(__m128i tmp3, __m128i tmp4, __m128i tmp6) noexcept {
            // Exact Intel Algorithm 1 bit-reflected GF(2^128) reduction mod (x^128 + x^7 + x^2 + x + 1).
            tmp3 = _mm_xor_si128(tmp3, _mm_slli_si128(tmp4, 8));
            tmp6 = _mm_xor_si128(tmp6, _mm_srli_si128(tmp4, 8));

            // 1-bit left shift across 256-bit product [tmp6 : tmp3]
            __m128i tmp7 = _mm_srli_epi32(tmp3, 31);
            __m128i tmp8 = _mm_srli_epi32(tmp6, 31);
            tmp3 = _mm_slli_epi32(tmp3, 1);
            tmp6 = _mm_slli_epi32(tmp6, 1);
            __m128i tmp9 = _mm_srli_si128(tmp7, 12);
            tmp8 = _mm_slli_si128(tmp8, 4);
            tmp7 = _mm_slli_si128(tmp7, 4);
            tmp3 = _mm_or_si128(tmp3, tmp7);
            tmp6 = _mm_or_si128(tmp6, tmp8);
            tmp6 = _mm_or_si128(tmp6, tmp9);

            // First reduction stage
            tmp7 = _mm_slli_epi32(tmp3, 31);
            tmp8 = _mm_slli_epi32(tmp3, 30);
            tmp9 = _mm_slli_epi32(tmp3, 25);
            tmp7 = _mm_xor_si128(tmp7, tmp8);
            tmp7 = _mm_xor_si128(tmp7, tmp9);
            tmp8 = _mm_srli_si128(tmp7, 4);
            tmp7 = _mm_slli_si128(tmp7, 12);
            tmp3 = _mm_xor_si128(tmp3, tmp7);

            // Second reduction stage
            __m128i tmp2 = _mm_srli_epi32(tmp3, 1);
            __m128i t4   = _mm_srli_epi32(tmp3, 2);
            __m128i t5   = _mm_srli_epi32(tmp3, 7);
            tmp2 = _mm_xor_si128(tmp2, t4);
            tmp2 = _mm_xor_si128(tmp2, t5);
            tmp2 = _mm_xor_si128(tmp2, tmp8);
            tmp3 = _mm_xor_si128(tmp3, tmp2);
            return _mm_xor_si128(tmp6, tmp3);
        }

        /**
         * @brief Fast Galois Hash Reduction.
         * @details Computes a * b mod (x^128 + x^7 + x^2 + x + 1) natively using CLMUL.
         */
        SLAB_FORCE_INLINE static __m128i ghash_mul(__m128i a, __m128i b) noexcept {
            __m128i tmp3 = _mm_clmulepi64_si128(a, b, 0x00);
            __m128i tmp4 = _mm_xor_si128(_mm_clmulepi64_si128(a, b, 0x10), _mm_clmulepi64_si128(a, b, 0x01));
            __m128i tmp6 = _mm_clmulepi64_si128(a, b, 0x11);
            return ghash_reduce(tmp3, tmp4, tmp6);
        }

        /**
         * @brief Precomputed AES-128 round keys + GHASH powers H^1..H^32 (matches OpenSSL key-schedule caching).
         *        Eliminates per-call H derivation and enables 512B double-wave stitched AVX-512 GHASH.
         */
        struct alignas(64) key_table {
            __m128i round_keys[11];
            __m128i h_pow[8];   // H^1 .. H^8
            __m128i h_pow16[8]; // H^9 .. H^16
#if defined(__VAES__) && defined(__VPCLMULQDQ__) && defined(__AVX512F__) && defined(__AVX512VL__)
            __m512i v_h[8];     // [0..3] = H^32..H^17, [4..7] = H^16..H^1
#endif
        };

        static SLAB_HOT void init_key_table_from_round_keys(const __m128i rk[11], key_table& kt) noexcept {
            for (int r = 0; r < 11; ++r) kt.round_keys[r] = rk[r];
            __m128i H = _mm_xor_si128(_mm_setzero_si128(), rk[0]);
            for (int i = 1; i < 10; ++i) H = _mm_aesenc_si128(H, rk[i]);
            H = _mm_aesenclast_si128(H, rk[10]);
            const __m128i bswap_mask = _mm_setr_epi8(15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0);
            H = _mm_shuffle_epi8(H, bswap_mask);

            kt.h_pow[0] = H;
            for (int i = 1; i < 8; ++i) kt.h_pow[i] = ghash_mul(kt.h_pow[i - 1], H);
            const __m128i h8 = kt.h_pow[7];
            for (int i = 0; i < 8; ++i) kt.h_pow16[i] = ghash_mul(kt.h_pow[i], h8);

#if defined(__VAES__) && defined(__VPCLMULQDQ__) && defined(__AVX512F__) && defined(__AVX512VL__)
            __m128i h[32];
            for (int i = 0; i < 8; ++i) h[i] = kt.h_pow[i];
            for (int i = 0; i < 8; ++i) h[8 + i] = kt.h_pow16[i];
            const __m128i h16 = h[15];
            for (int i = 0; i < 16; ++i) h[16 + i] = ghash_mul(h[i], h16);
            auto pack = [](const __m128i* p) noexcept -> __m512i {
                return _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(p[3]), p[2], 1), p[1], 2), p[0], 3);
            };
            kt.v_h[0] = pack(&h[28]); // H^32..H^29
            kt.v_h[1] = pack(&h[24]); // H^28..H^25
            kt.v_h[2] = pack(&h[20]); // H^24..H^21
            kt.v_h[3] = pack(&h[16]); // H^20..H^17
            kt.v_h[4] = pack(&h[12]); // H^16..H^13
            kt.v_h[5] = pack(&h[8]);  // H^12..H^9
            kt.v_h[6] = pack(&h[4]);  // H^8..H^5
            kt.v_h[7] = pack(&h[0]);  // H^4..H^1
#endif
        }

        static SLAB_HOT void init_key_table(const uint8_t raw_key[16], key_table& kt) noexcept {
            alignas(16) __m128i rk[11];
            expand_key(raw_key, rk);
            init_key_table_from_round_keys(rk, kt);
        }

        /**
         * @brief 8-way aggregated GHASH step: computes
         *        ((((...(s^c0)*H ^ c1)*H ...) ^ c7)*H)
         *        with a single Galois reduction per 128 bytes.
         *        Uses AVX-512 VPCLMULQDQ (2 ZMM vectors) when available.
         */
        SLAB_FORCE_INLINE static __m128i ghash_8blocks(
            __m128i s,
            const __m128i c[8],
            const __m128i h_pow[8]
        ) noexcept {
#if defined(__VPCLMULQDQ__) && defined(__AVX512F__) && defined(__AVX512VL__)
            const __m512i v_c0 = _mm512_inserti64x2(
                                    _mm512_inserti64x2(
                                        _mm512_inserti64x2(_mm512_castsi128_si512(_mm_xor_si128(s, c[0])), c[1], 1),
                                        c[2], 2),
                                    c[3], 3);
            const __m512i v_c1 = _mm512_inserti64x2(
                                    _mm512_inserti64x2(
                                        _mm512_inserti64x2(_mm512_castsi128_si512(c[4]), c[5], 1),
                                        c[6], 2),
                                    c[7], 3);
            const __m512i v_h0 = _mm512_inserti64x2(
                                    _mm512_inserti64x2(
                                        _mm512_inserti64x2(_mm512_castsi128_si512(h_pow[7]), h_pow[6], 1),
                                        h_pow[5], 2),
                                    h_pow[4], 3);
            const __m512i v_h1 = _mm512_inserti64x2(
                                    _mm512_inserti64x2(
                                        _mm512_inserti64x2(_mm512_castsi128_si512(h_pow[3]), h_pow[2], 1),
                                        h_pow[1], 2),
                                    h_pow[0], 3);

            __m512i lo512  = _mm512_xor_si512(_mm512_clmulepi64_epi128(v_c0, v_h0, 0x00),
                                              _mm512_clmulepi64_epi128(v_c1, v_h1, 0x00));
            __m512i mid512 = _mm512_xor_si512(
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(v_c0, v_h0, 0x10),
                                                 _mm512_clmulepi64_epi128(v_c0, v_h0, 0x01)),
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(v_c1, v_h1, 0x10),
                                                 _mm512_clmulepi64_epi128(v_c1, v_h1, 0x01)));
            __m512i hi512  = _mm512_xor_si512(_mm512_clmulepi64_epi128(v_c0, v_h0, 0x11),
                                              _mm512_clmulepi64_epi128(v_c1, v_h1, 0x11));

            auto xor_reduce_512 = [](__m512i v) noexcept -> __m128i {
                __m256i lo256 = _mm256_xor_si256(_mm512_castsi512_si256(v), _mm512_extracti64x4_epi64(v, 1));
                return _mm_xor_si128(_mm256_castsi256_si128(lo256), _mm256_extracti128_si256(lo256, 1));
            };

            return ghash_reduce(xor_reduce_512(lo512), xor_reduce_512(mid512), xor_reduce_512(hi512));
#else
            const __m128i x0 = _mm_xor_si128(s, c[0]);
            __m128i lo  = _mm_clmulepi64_si128(x0, h_pow[7], 0x00);
            __m128i mid = _mm_xor_si128(_mm_clmulepi64_si128(x0, h_pow[7], 0x10),
                                        _mm_clmulepi64_si128(x0, h_pow[7], 0x01));
            __m128i hi  = _mm_clmulepi64_si128(x0, h_pow[7], 0x11);

            #pragma GCC unroll 7
            for (int i = 1; i < 8; ++i) {
                const __m128i h = h_pow[7 - i];
                lo  = _mm_xor_si128(lo,  _mm_clmulepi64_si128(c[i], h, 0x00));
                mid = _mm_xor_si128(mid, _mm_xor_si128(_mm_clmulepi64_si128(c[i], h, 0x10),
                                                       _mm_clmulepi64_si128(c[i], h, 0x01)));
                hi  = _mm_xor_si128(hi,  _mm_clmulepi64_si128(c[i], h, 0x11));
            }
            return ghash_reduce(lo, mid, hi);
#endif
        }

        /**
         * @brief 8-way interleaved AES-128 block encryption for CTR mode.
         *        Uses AVX-512 VAES (2 ZMM registers) when available.
         */
        SLAB_FORCE_INLINE static void aes128_ctr_8blocks(
            __m128i& counter,
            const __m128i* round_keys,
            __m128i out_ks[8]
        ) noexcept {
            const __m128i one = _mm_set_epi32(0, 0, 0, 1 << 24);
#if defined(__VAES__) && defined(__AVX512F__) && defined(__AVX512VL__)
            const __m128i c1 = _mm_add_epi32(counter, one);
            const __m128i c2 = _mm_add_epi32(c1, one);
            const __m128i c3 = _mm_add_epi32(c2, one);
            const __m128i c4 = _mm_add_epi32(c3, one);
            const __m128i c5 = _mm_add_epi32(c4, one);
            const __m128i c6 = _mm_add_epi32(c5, one);
            const __m128i c7 = _mm_add_epi32(c6, one);
            counter = _mm_add_epi32(c7, one);

            const __m512i rk0 = _mm512_broadcast_i64x2(round_keys[0]);
            __m512i b0 = _mm512_xor_si512(
                _mm512_inserti64x2(
                    _mm512_inserti64x2(
                        _mm512_inserti64x2(_mm512_castsi128_si512(c1), c2, 1),
                        c3, 2),
                    c4, 3),
                rk0);
            __m512i b1 = _mm512_xor_si512(
                _mm512_inserti64x2(
                    _mm512_inserti64x2(
                        _mm512_inserti64x2(_mm512_castsi128_si512(c5), c6, 1),
                        c7, 2),
                    counter, 3),
                rk0);

            for (int r = 1; r < 10; ++r) {
                const __m512i rk = _mm512_broadcast_i64x2(round_keys[r]);
                b0 = _mm512_aesenc_epi128(b0, rk);
                b1 = _mm512_aesenc_epi128(b1, rk);
            }
            const __m512i rk10 = _mm512_broadcast_i64x2(round_keys[10]);
            b0 = _mm512_aesenclast_epi128(b0, rk10);
            b1 = _mm512_aesenclast_epi128(b1, rk10);

            _mm512_storeu_si512(reinterpret_cast<__m512i*>(out_ks),     b0);
            _mm512_storeu_si512(reinterpret_cast<__m512i*>(out_ks + 4), b1);
#else
            __m128i b[8];
            #pragma GCC unroll 8
            for (int i = 0; i < 8; ++i) {
                counter = _mm_add_epi32(counter, one);
                b[i] = _mm_xor_si128(counter, round_keys[0]);
            }
            for (int r = 1; r < 10; ++r) {
                const __m128i rk = round_keys[r];
                #pragma GCC unroll 8
                for (int i = 0; i < 8; ++i) {
                    b[i] = _mm_aesenc_si128(b[i], rk);
                }
            }
            const __m128i rk10 = round_keys[10];
            #pragma GCC unroll 8
            for (int i = 0; i < 8; ++i) {
                out_ks[i] = _mm_aesenclast_si128(b[i], rk10);
            }
#endif
        }

        /**
         * @brief In-Place Decryption and Authentication (RFC 8446).
         * @details Decrypts the ciphertext over itself to avoid allocating plaintext buffers.
         * @return Length of the authenticated plaintext, or 0 if the GHASH tag is forged.
         */
        SLAB_HOT static size_t decrypt_in_place(
            const __m128i* round_keys,
            const uint8_t* iv,
            uint64_t sequence_number,
            char* in_out_buffer,
            size_t length
        ) noexcept {
            if (SL_EXPECT_FALSE(length < 16)) return 0; // Missing Auth Tag
            
            const size_t ciphertext_len = length - 16;
            
            // 1. Construct the TLS 1.3 Per-Record Nonce (IV XOR Sequence Number)
            alignas(16) uint8_t nonce[16] = {0};
            __builtin_memcpy(nonce, iv, 12);
            uint64_t net_seq = core::endian::network_to_host64(sequence_number);
            uint64_t nonce_tail = 0;
            __builtin_memcpy(&nonce_tail, nonce + 4, 8);
            nonce_tail ^= net_seq;
            __builtin_memcpy(nonce + 4, &nonce_tail, 8);
            nonce[15] = 1; // Counter block initialization

            __m128i counter = _mm_load_si128(reinterpret_cast<const __m128i*>(nonce));
            
            // Generate GHASH subkey (H = E_K(0))
            __m128i H = _mm_setzero_si128();
            H = _mm_xor_si128(H, round_keys[0]);
            for (int i = 1; i < 10; ++i) H = _mm_aesenc_si128(H, round_keys[i]);
            H = _mm_aesenclast_si128(H, round_keys[10]);

            const __m128i bswap_mask = _mm_setr_epi8(15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0);
            H = _mm_shuffle_epi8(H, bswap_mask);

            // Generate initial E(K, J0) for final tag masking
            __m128i e_j0 = _mm_xor_si128(counter, round_keys[0]);
            for (int i = 1; i < 10; ++i) e_j0 = _mm_aesenc_si128(e_j0, round_keys[i]);
            e_j0 = _mm_aesenclast_si128(e_j0, round_keys[10]);

            __m128i ghash_state = _mm_setzero_si128();

            // TLS 1.3 Outer Record Header AAD (Type 23, Version 0x0303, Total Length)
            alignas(16) uint8_t aad_block[16] = {0};
            aad_block[0] = 23; 
            aad_block[1] = 3;  
            aad_block[2] = 3;  
            aad_block[3] = static_cast<uint8_t>(length >> 8);
            aad_block[4] = static_cast<uint8_t>(length & 0xFF);

            __m128i aad_v = _mm_load_si128(reinterpret_cast<const __m128i*>(aad_block));
            aad_v = _mm_shuffle_epi8(aad_v, bswap_mask);
            ghash_state = _mm_xor_si128(ghash_state, aad_v);
            ghash_state = ghash_mul(ghash_state, H);

            // 2. Hardware AES-CTR Decryption Pipeline & GHASH Verification
            size_t offset = 0;
            const __m128i one = _mm_set_epi32(0, 0, 0, 1<<24); // Big-endian 1

            if (ciphertext_len >= 128) {
                __m128i h_pow[8];
                h_pow[0] = H;
                for (int i = 1; i < 8; ++i) h_pow[i] = ghash_mul(h_pow[i - 1], H);

#if defined(__VAES__) && defined(__VPCLMULQDQ__) && defined(__AVX512F__) && defined(__AVX512VL__)
                const __m512i bswap512 = _mm512_broadcast_i64x2(bswap_mask);
                const __m512i v_h0 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(h_pow[7]), h_pow[6], 1), h_pow[5], 2), h_pow[4], 3);
                const __m512i v_h1 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(h_pow[3]), h_pow[2], 1), h_pow[1], 2), h_pow[0], 3);
                const __m512i v_state_mask = _mm512_castsi128_si512(ghash_state);

                __m512i rk512[11];
                for (int r = 0; r < 11; ++r) rk512[r] = _mm512_broadcast_i64x2(round_keys[r]);

                const __m128i c1 = _mm_add_epi32(counter, one);
                const __m128i c2 = _mm_add_epi32(c1, one);
                const __m128i c3 = _mm_add_epi32(c2, one);
                const __m128i c4 = _mm_add_epi32(c3, one);
                const __m128i c5 = _mm_add_epi32(c4, one);
                const __m128i c6 = _mm_add_epi32(c5, one);
                const __m128i c7 = _mm_add_epi32(c6, one);
                const __m128i c8 = _mm_add_epi32(c7, one);
                __m512i ctr0 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(c1), c2, 1), c3, 2), c4, 3);
                __m512i ctr1 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(c5), c6, 1), c7, 2), c8, 3);
                const __m512i inc8 = _mm512_broadcast_i64x2(_mm_set_epi32(0, 0, 0, 8 << 24));
                const __m512i inc16 = _mm512_broadcast_i64x2(_mm_set_epi32(0, 0, 0, 16 << 24));
                auto xr = [](__m512i v) noexcept -> __m128i {
                    __m256i l = _mm256_xor_si256(_mm512_castsi512_si256(v), _mm512_extracti64x4_epi64(v, 1));
                    return _mm_xor_si128(_mm256_castsi256_si128(l), _mm256_extracti128_si256(l, 1));
                };

                if (offset + 256 <= ciphertext_len) {
                    __m128i h_pow16[8];
                    const __m128i h8 = h_pow[7];
                    for (int i = 0; i < 8; ++i) h_pow16[i] = ghash_mul(h_pow[i], h8);
                    const __m512i v_h2 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                        _mm512_castsi128_si512(h_pow16[7]), h_pow16[6], 1), h_pow16[5], 2), h_pow16[4], 3);
                    const __m512i v_h3 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                        _mm512_castsi128_si512(h_pow16[3]), h_pow16[2], 1), h_pow16[1], 2), h_pow16[0], 3);
                    __m512i ctr2 = _mm512_add_epi32(ctr0, inc8);
                    __m512i ctr3 = _mm512_add_epi32(ctr1, inc8);

                    while (offset + 256 <= ciphertext_len) {
                        __m512i b0 = _mm512_xor_si512(ctr0, rk512[0]);
                        __m512i b1 = _mm512_xor_si512(ctr1, rk512[0]);
                        __m512i b2 = _mm512_xor_si512(ctr2, rk512[0]);
                        __m512i b3 = _mm512_xor_si512(ctr3, rk512[0]);
                        __m512i cb0 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset));
                        __m512i cb1 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 64));
                        __m512i cb2 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 128));
                        __m512i cb3 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 192));

                        #pragma GCC unroll 9
                        for (int r = 1; r < 10; ++r) {
                            b0 = _mm512_aesenc_epi128(b0, rk512[r]);
                            b1 = _mm512_aesenc_epi128(b1, rk512[r]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[r]);
                            b3 = _mm512_aesenc_epi128(b3, rk512[r]);
                        }
                        b0 = _mm512_aesenclast_epi128(b0, rk512[10]);
                        b1 = _mm512_aesenclast_epi128(b1, rk512[10]);
                        b2 = _mm512_aesenclast_epi128(b2, rk512[10]);
                        b3 = _mm512_aesenclast_epi128(b3, rk512[10]);

                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset),       _mm512_xor_si512(cb0, b0));
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 64),  _mm512_xor_si512(cb1, b1));
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 128), _mm512_xor_si512(cb2, b2));
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 192), _mm512_xor_si512(cb3, b3));

                        __m512i vc0 = _mm512_xor_si512(_mm512_shuffle_epi8(cb0, bswap512), _mm512_castsi128_si512(ghash_state));
                        __m512i vc1 = _mm512_shuffle_epi8(cb1, bswap512);
                        __m512i vc2 = _mm512_shuffle_epi8(cb2, bswap512);
                        __m512i vc3 = _mm512_shuffle_epi8(cb3, bswap512);

                        __m512i lo512 = _mm512_xor_si512(
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h2, 0x00), _mm512_clmulepi64_epi128(vc1, v_h3, 0x00)),
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc2, v_h0, 0x00), _mm512_clmulepi64_epi128(vc3, v_h1, 0x00)));
                        __m512i mid512 = _mm512_xor_si512(
                            _mm512_xor_si512(
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h2, 0x10), _mm512_clmulepi64_epi128(vc0, v_h2, 0x01)),
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(vc1, v_h3, 0x10), _mm512_clmulepi64_epi128(vc1, v_h3, 0x01))),
                            _mm512_xor_si512(
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(vc2, v_h0, 0x10), _mm512_clmulepi64_epi128(vc2, v_h0, 0x01)),
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(vc3, v_h1, 0x10), _mm512_clmulepi64_epi128(vc3, v_h1, 0x01))));
                        __m512i hi512 = _mm512_xor_si512(
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h2, 0x11), _mm512_clmulepi64_epi128(vc1, v_h3, 0x11)),
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc2, v_h0, 0x11), _mm512_clmulepi64_epi128(vc3, v_h1, 0x11)));

                        ghash_state = ghash_reduce(xr(lo512), xr(mid512), xr(hi512));

                        ctr0 = _mm512_add_epi32(ctr0, inc16);
                        ctr1 = _mm512_add_epi32(ctr1, inc16);
                        ctr2 = _mm512_add_epi32(ctr2, inc16);
                        ctr3 = _mm512_add_epi32(ctr3, inc16);
                        offset += 256;
                    }
                }

                while (offset + 128 <= ciphertext_len) {
                    __m512i b0 = _mm512_xor_si512(ctr0, rk512[0]);
                    __m512i b1 = _mm512_xor_si512(ctr1, rk512[0]);
                    __m512i cb0 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset));
                    __m512i cb1 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 64));

                    #pragma GCC unroll 9
                    for (int r = 1; r < 10; ++r) {
                        b0 = _mm512_aesenc_epi128(b0, rk512[r]);
                        b1 = _mm512_aesenc_epi128(b1, rk512[r]);
                    }
                    b0 = _mm512_aesenclast_epi128(b0, rk512[10]);
                    b1 = _mm512_aesenclast_epi128(b1, rk512[10]);

                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset),      _mm512_xor_si512(cb0, b0));
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 64), _mm512_xor_si512(cb1, b1));

                    __m512i v_c0 = _mm512_xor_si512(_mm512_shuffle_epi8(cb0, bswap512), _mm512_castsi128_si512(ghash_state));
                    __m512i v_c1 = _mm512_shuffle_epi8(cb1, bswap512);

                    __m512i lo512  = _mm512_xor_si512(_mm512_clmulepi64_epi128(v_c0, v_h0, 0x00),
                                                      _mm512_clmulepi64_epi128(v_c1, v_h1, 0x00));
                    __m512i mid512 = _mm512_xor_si512(
                        _mm512_xor_si512(_mm512_clmulepi64_epi128(v_c0, v_h0, 0x10),
                                         _mm512_clmulepi64_epi128(v_c0, v_h0, 0x01)),
                        _mm512_xor_si512(_mm512_clmulepi64_epi128(v_c1, v_h1, 0x10),
                                         _mm512_clmulepi64_epi128(v_c1, v_h1, 0x01)));
                    __m512i hi512  = _mm512_xor_si512(_mm512_clmulepi64_epi128(v_c0, v_h0, 0x11),
                                                      _mm512_clmulepi64_epi128(v_c1, v_h1, 0x11));

                    auto xr = [](__m512i v) noexcept -> __m128i {
                        __m256i l = _mm256_xor_si256(_mm512_castsi512_si256(v), _mm512_extracti64x4_epi64(v, 1));
                        return _mm_xor_si128(_mm256_castsi256_si128(l), _mm256_extracti128_si256(l, 1));
                    };
                    ghash_state = ghash_reduce(xr(lo512), xr(mid512), xr(hi512));

                    ctr0 = _mm512_add_epi32(ctr0, inc8);
                    ctr1 = _mm512_add_epi32(ctr1, inc8);
                    offset += 128;
                }
                counter = _mm_sub_epi32(_mm512_extracti64x2_epi64(ctr1, 3), _mm_set_epi32(0, 0, 0, 8 << 24));
#else
                while (offset + 128 <= ciphertext_len) {
                    __m128i ks[8];
                    aes128_ctr_8blocks(counter, round_keys, ks);

                    __m128i c_swapped[8];
                    #pragma GCC unroll 8
                    for (int i = 0; i < 8; ++i) {
                        __m128i cb = _mm_loadu_si128(reinterpret_cast<const __m128i*>(in_out_buffer + offset + i * 16));
                        c_swapped[i] = _mm_shuffle_epi8(cb, bswap_mask);
                        __m128i pb = _mm_xor_si128(cb, ks[i]);
                        _mm_storeu_si128(reinterpret_cast<__m128i*>(in_out_buffer + offset + i * 16), pb);
                    }
                    ghash_state = ghash_8blocks(ghash_state, c_swapped, h_pow);
                    offset += 128;
                }
#endif
            }

            while (offset < ciphertext_len) {
                counter = _mm_add_epi32(counter, one); // Increment CTR
                
                __m128i block = _mm_xor_si128(counter, round_keys[0]);
                for (int i = 1; i < 10; ++i) block = _mm_aesenc_si128(block, round_keys[i]);
                block = _mm_aesenclast_si128(block, round_keys[10]);
                
                size_t chunk = (ciphertext_len - offset >= 16) ? 16 : (ciphertext_len - offset);
                alignas(16) uint8_t temp_cipher[16] = {0};
                __builtin_memcpy(temp_cipher, in_out_buffer + offset, chunk);

                __m128i cipher_block = _mm_load_si128(reinterpret_cast<const __m128i*>(temp_cipher));
                
                // GHASH Accumulation
                __m128i cb_swapped = _mm_shuffle_epi8(cipher_block, bswap_mask);
                ghash_state = _mm_xor_si128(ghash_state, cb_swapped);
                ghash_state = ghash_mul(ghash_state, H);

                // Decrypt and write back
                __m128i plain_block = _mm_xor_si128(cipher_block, block);
                __builtin_memcpy(in_out_buffer + offset, reinterpret_cast<const char*>(&plain_block), chunk);
                
                offset += chunk;
            }

            // 3. Finalize GHASH (Append lengths block)
            alignas(16) uint64_t len_block[2];
            len_block[0] = core::endian::host_to_network64(5 * 8); 
            len_block[1] = core::endian::host_to_network64(ciphertext_len * 8); 

            __m128i len_v = _mm_load_si128(reinterpret_cast<const __m128i*>(len_block));
            len_v = _mm_shuffle_epi8(len_v, bswap_mask);
            ghash_state = _mm_xor_si128(ghash_state, len_v);
            ghash_state = ghash_mul(ghash_state, H);

            ghash_state = _mm_shuffle_epi8(ghash_state, bswap_mask);
            __m128i expected_tag = _mm_xor_si128(ghash_state, e_j0);

            // 4. Constant-Time Authentication
            __m128i actual_tag = _mm_loadu_si128(reinterpret_cast<const __m128i*>(in_out_buffer + ciphertext_len));
            __m128i diff = _mm_xor_si128(expected_tag, actual_tag);

            if (SL_EXPECT_FALSE(!_mm_testz_si128(diff, diff))) {
                return 0; // Cryptographic Forgery Detected!
            }

            return ciphertext_len;
        }

        /**
         * @brief In-Place Encryption and Authentication (RFC 8446).
         * @details Encrypts the plaintext over itself and appends the 16-byte GHASH tag,
         * executing directly against the TCP egress ring buffer.
         */
        SLAB_HOT static void encrypt_in_place(
            const __m128i* round_keys,
            const uint8_t* iv,
            uint64_t sequence_number,
            char* in_out_buffer,
            size_t plaintext_length
        ) noexcept {
            // 1. Construct the TLS 1.3 Per-Record Nonce (IV XOR Sequence Number)
            alignas(16) uint8_t nonce[16] = {0};
            __builtin_memcpy(nonce, iv, 12);
            uint64_t net_seq = core::endian::network_to_host64(sequence_number);
            uint64_t nonce_tail = 0;
            __builtin_memcpy(&nonce_tail, nonce + 4, 8);
            nonce_tail ^= net_seq;
            __builtin_memcpy(nonce + 4, &nonce_tail, 8);
            nonce[15] = 1; // Counter block initialization

            __m128i counter = _mm_load_si128(reinterpret_cast<const __m128i*>(nonce));

            // Generate GHASH Subkey (H)
            __m128i H = _mm_setzero_si128();
            H = _mm_xor_si128(H, round_keys[0]);
            for (int i = 1; i < 10; ++i) H = _mm_aesenc_si128(H, round_keys[i]);
            H = _mm_aesenclast_si128(H, round_keys[10]);
            
            const __m128i bswap_mask = _mm_setr_epi8(15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0);
            H = _mm_shuffle_epi8(H, bswap_mask);

            // Generate initial E(K, J0) for final tag masking
            __m128i e_j0 = _mm_xor_si128(counter, round_keys[0]);
            for (int i = 1; i < 10; ++i) e_j0 = _mm_aesenc_si128(e_j0, round_keys[i]);
            e_j0 = _mm_aesenclast_si128(e_j0, round_keys[10]);

            __m128i ghash_state = _mm_setzero_si128();

            // TLS 1.3 Outer Record Header AAD (Type 23, Version 0x0303, Total Length)
            alignas(16) uint8_t aad_block[16] = {0};
            aad_block[0] = 23; 
            aad_block[1] = 3;  
            aad_block[2] = 3;  
            uint16_t record_len = static_cast<uint16_t>(plaintext_length + 16);
            aad_block[3] = static_cast<uint8_t>(record_len >> 8);
            aad_block[4] = static_cast<uint8_t>(record_len & 0xFF);

            __m128i aad_v = _mm_load_si128(reinterpret_cast<const __m128i*>(aad_block));
            aad_v = _mm_shuffle_epi8(aad_v, bswap_mask);
            ghash_state = _mm_xor_si128(ghash_state, aad_v);
            ghash_state = ghash_mul(ghash_state, H);

            // 2. Hardware AES-CTR Encryption Pipeline & GHASH Accumulation
            size_t offset = 0;
            const __m128i one = _mm_set_epi32(0, 0, 0, 1<<24); // Big-endian 1

            if (plaintext_length >= 128) {
                __m128i h_pow[8];
                h_pow[0] = H;
                for (int i = 1; i < 8; ++i) h_pow[i] = ghash_mul(h_pow[i - 1], H);

#if defined(__VAES__) && defined(__VPCLMULQDQ__) && defined(__AVX512F__) && defined(__AVX512VL__)
                const __m512i bswap512 = _mm512_broadcast_i64x2(bswap_mask);
                const __m512i v_h0 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(h_pow[7]), h_pow[6], 1), h_pow[5], 2), h_pow[4], 3);
                const __m512i v_h1 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(h_pow[3]), h_pow[2], 1), h_pow[1], 2), h_pow[0], 3);

                __m512i rk512[11];
                for (int r = 0; r < 11; ++r) rk512[r] = _mm512_broadcast_i64x2(round_keys[r]);

                const __m128i c1 = _mm_add_epi32(counter, one);
                const __m128i c2 = _mm_add_epi32(c1, one);
                const __m128i c3 = _mm_add_epi32(c2, one);
                const __m128i c4 = _mm_add_epi32(c3, one);
                const __m128i c5 = _mm_add_epi32(c4, one);
                const __m128i c6 = _mm_add_epi32(c5, one);
                const __m128i c7 = _mm_add_epi32(c6, one);
                const __m128i c8 = _mm_add_epi32(c7, one);
                __m512i ctr0 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(c1), c2, 1), c3, 2), c4, 3);
                __m512i ctr1 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(c5), c6, 1), c7, 2), c8, 3);
                const __m512i inc8 = _mm512_broadcast_i64x2(_mm_set_epi32(0, 0, 0, 8 << 24));
                const __m512i inc16 = _mm512_broadcast_i64x2(_mm_set_epi32(0, 0, 0, 16 << 24));
                auto xr = [](__m512i v) noexcept -> __m128i {
                    __m256i l = _mm256_xor_si256(_mm512_castsi512_si256(v), _mm512_extracti64x4_epi64(v, 1));
                    return _mm_xor_si128(_mm256_castsi256_si128(l), _mm256_extracti128_si256(l, 1));
                };

                if (offset + 256 <= plaintext_length) {
                    __m128i h_pow16[8];
                    const __m128i h8 = h_pow[7];
                    for (int i = 0; i < 8; ++i) h_pow16[i] = ghash_mul(h_pow[i], h8);
                    const __m512i v_h2 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                        _mm512_castsi128_si512(h_pow16[7]), h_pow16[6], 1), h_pow16[5], 2), h_pow16[4], 3);
                    const __m512i v_h3 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                        _mm512_castsi128_si512(h_pow16[3]), h_pow16[2], 1), h_pow16[1], 2), h_pow16[0], 3);
                    __m512i ctr2 = _mm512_add_epi32(ctr0, inc8);
                    __m512i ctr3 = _mm512_add_epi32(ctr1, inc8);

                    while (offset + 256 <= plaintext_length) {
                        __m512i b0 = _mm512_xor_si512(ctr0, rk512[0]);
                        __m512i b1 = _mm512_xor_si512(ctr1, rk512[0]);
                        __m512i b2 = _mm512_xor_si512(ctr2, rk512[0]);
                        __m512i b3 = _mm512_xor_si512(ctr3, rk512[0]);
                        __m512i pb0 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset));
                        __m512i pb1 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 64));
                        __m512i pb2 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 128));
                        __m512i pb3 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 192));

                        #pragma GCC unroll 9
                        for (int r = 1; r < 10; ++r) {
                            b0 = _mm512_aesenc_epi128(b0, rk512[r]);
                            b1 = _mm512_aesenc_epi128(b1, rk512[r]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[r]);
                            b3 = _mm512_aesenc_epi128(b3, rk512[r]);
                        }
                        b0 = _mm512_aesenclast_epi128(b0, rk512[10]);
                        b1 = _mm512_aesenclast_epi128(b1, rk512[10]);
                        b2 = _mm512_aesenclast_epi128(b2, rk512[10]);
                        b3 = _mm512_aesenclast_epi128(b3, rk512[10]);

                        __m512i cb0 = _mm512_xor_si512(pb0, b0);
                        __m512i cb1 = _mm512_xor_si512(pb1, b1);
                        __m512i cb2 = _mm512_xor_si512(pb2, b2);
                        __m512i cb3 = _mm512_xor_si512(pb3, b3);
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset),       cb0);
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 64),  cb1);
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 128), cb2);
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 192), cb3);

                        __m512i vc0 = _mm512_xor_si512(_mm512_shuffle_epi8(cb0, bswap512), _mm512_castsi128_si512(ghash_state));
                        __m512i vc1 = _mm512_shuffle_epi8(cb1, bswap512);
                        __m512i vc2 = _mm512_shuffle_epi8(cb2, bswap512);
                        __m512i vc3 = _mm512_shuffle_epi8(cb3, bswap512);

                        __m512i lo512 = _mm512_xor_si512(
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h2, 0x00), _mm512_clmulepi64_epi128(vc1, v_h3, 0x00)),
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc2, v_h0, 0x00), _mm512_clmulepi64_epi128(vc3, v_h1, 0x00)));
                        __m512i mid512 = _mm512_xor_si512(
                            _mm512_xor_si512(
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h2, 0x10), _mm512_clmulepi64_epi128(vc0, v_h2, 0x01)),
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(vc1, v_h3, 0x10), _mm512_clmulepi64_epi128(vc1, v_h3, 0x01))),
                            _mm512_xor_si512(
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(vc2, v_h0, 0x10), _mm512_clmulepi64_epi128(vc2, v_h0, 0x01)),
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(vc3, v_h1, 0x10), _mm512_clmulepi64_epi128(vc3, v_h1, 0x01))));
                        __m512i hi512 = _mm512_xor_si512(
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h2, 0x11), _mm512_clmulepi64_epi128(vc1, v_h3, 0x11)),
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc2, v_h0, 0x11), _mm512_clmulepi64_epi128(vc3, v_h1, 0x11)));

                        ghash_state = ghash_reduce(xr(lo512), xr(mid512), xr(hi512));

                        ctr0 = _mm512_add_epi32(ctr0, inc16);
                        ctr1 = _mm512_add_epi32(ctr1, inc16);
                        ctr2 = _mm512_add_epi32(ctr2, inc16);
                        ctr3 = _mm512_add_epi32(ctr3, inc16);
                        offset += 256;
                    }
                }

                while (offset + 128 <= plaintext_length) {
                    __m512i b0 = _mm512_xor_si512(ctr0, rk512[0]);
                    __m512i b1 = _mm512_xor_si512(ctr1, rk512[0]);
                    __m512i pb0 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset));
                    __m512i pb1 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 64));

                    #pragma GCC unroll 9
                    for (int r = 1; r < 10; ++r) {
                        b0 = _mm512_aesenc_epi128(b0, rk512[r]);
                        b1 = _mm512_aesenc_epi128(b1, rk512[r]);
                    }
                    b0 = _mm512_aesenclast_epi128(b0, rk512[10]);
                    b1 = _mm512_aesenclast_epi128(b1, rk512[10]);

                    __m512i cb0 = _mm512_xor_si512(pb0, b0);
                    __m512i cb1 = _mm512_xor_si512(pb1, b1);
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset),      cb0);
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 64), cb1);

                    __m512i v_c0 = _mm512_xor_si512(_mm512_shuffle_epi8(cb0, bswap512), _mm512_castsi128_si512(ghash_state));
                    __m512i v_c1 = _mm512_shuffle_epi8(cb1, bswap512);

                    __m512i lo512  = _mm512_xor_si512(_mm512_clmulepi64_epi128(v_c0, v_h0, 0x00),
                                                      _mm512_clmulepi64_epi128(v_c1, v_h1, 0x00));
                    __m512i mid512 = _mm512_xor_si512(
                        _mm512_xor_si512(_mm512_clmulepi64_epi128(v_c0, v_h0, 0x10),
                                         _mm512_clmulepi64_epi128(v_c0, v_h0, 0x01)),
                        _mm512_xor_si512(_mm512_clmulepi64_epi128(v_c1, v_h1, 0x10),
                                         _mm512_clmulepi64_epi128(v_c1, v_h1, 0x01)));
                    __m512i hi512  = _mm512_xor_si512(_mm512_clmulepi64_epi128(v_c0, v_h0, 0x11),
                                                      _mm512_clmulepi64_epi128(v_c1, v_h1, 0x11));

                    auto xr = [](__m512i v) noexcept -> __m128i {
                        __m256i l = _mm256_xor_si256(_mm512_castsi512_si256(v), _mm512_extracti64x4_epi64(v, 1));
                        return _mm_xor_si128(_mm256_castsi256_si128(l), _mm256_extracti128_si256(l, 1));
                    };
                    ghash_state = ghash_reduce(xr(lo512), xr(mid512), xr(hi512));

                    ctr0 = _mm512_add_epi32(ctr0, inc8);
                    ctr1 = _mm512_add_epi32(ctr1, inc8);
                    offset += 128;
                }
                counter = _mm_sub_epi32(_mm512_extracti64x2_epi64(ctr1, 3), _mm_set_epi32(0, 0, 0, 8 << 24));
#else
                while (offset + 128 <= plaintext_length) {
                    __m128i ks[8];
                    aes128_ctr_8blocks(counter, round_keys, ks);

                    __m128i c_swapped[8];
                    #pragma GCC unroll 8
                    for (int i = 0; i < 8; ++i) {
                        __m128i pb = _mm_loadu_si128(reinterpret_cast<const __m128i*>(in_out_buffer + offset + i * 16));
                        __m128i cb = _mm_xor_si128(pb, ks[i]);
                        c_swapped[i] = _mm_shuffle_epi8(cb, bswap_mask);
                        _mm_storeu_si128(reinterpret_cast<__m128i*>(in_out_buffer + offset + i * 16), cb);
                    }
                    ghash_state = ghash_8blocks(ghash_state, c_swapped, h_pow);
                    offset += 128;
                }
#endif
            }

            while (offset < plaintext_length) {
                counter = _mm_add_epi32(counter, one); // Increment CTR
                
                __m128i block = _mm_xor_si128(counter, round_keys[0]);
                for (int i = 1; i < 10; ++i) block = _mm_aesenc_si128(block, round_keys[i]);
                block = _mm_aesenclast_si128(block, round_keys[10]);
                
                size_t chunk = (plaintext_length - offset >= 16) ? 16 : (plaintext_length - offset);
                alignas(16) uint8_t temp_plain[16] = {0};
                __builtin_memcpy(temp_plain, in_out_buffer + offset, chunk);

                __m128i plain_block = _mm_load_si128(reinterpret_cast<const __m128i*>(temp_plain));
                __m128i cipher_block = _mm_xor_si128(plain_block, block);
                
                // Zero remainder out for clean GHASH padding on partial blocks
                if (chunk < 16) {
                    alignas(16) uint8_t temp_cipher[16];
                    _mm_store_si128(reinterpret_cast<__m128i*>(temp_cipher), cipher_block);
                    __builtin_memset(temp_cipher + chunk, 0, 16 - chunk);
                    cipher_block = _mm_load_si128(reinterpret_cast<const __m128i*>(temp_cipher));
                }
                
                // GHASH Accumulation
                __m128i cb_swapped = _mm_shuffle_epi8(cipher_block, bswap_mask);
                ghash_state = _mm_xor_si128(ghash_state, cb_swapped);
                ghash_state = ghash_mul(ghash_state, H);

                // Write ciphertext back safely
                __builtin_memcpy(in_out_buffer + offset, reinterpret_cast<const char*>(&cipher_block), chunk);
                offset += chunk;
            }

            // 3. Finalize GHASH (Append lengths block)
            alignas(16) uint64_t len_block[2];
            len_block[0] = core::endian::host_to_network64(5 * 8); 
            len_block[1] = core::endian::host_to_network64(plaintext_length * 8); 

            __m128i len_v = _mm_load_si128(reinterpret_cast<const __m128i*>(len_block));
            len_v = _mm_shuffle_epi8(len_v, bswap_mask);
            ghash_state = _mm_xor_si128(ghash_state, len_v);
            ghash_state = ghash_mul(ghash_state, H);

            ghash_state = _mm_shuffle_epi8(ghash_state, bswap_mask);
            __m128i tag = _mm_xor_si128(ghash_state, e_j0);

            // 4. GHASH Tag Injection
            _mm_storeu_si128(reinterpret_cast<__m128i*>(in_out_buffer + plaintext_length), tag);
        }

        /**
         * @brief Fast-path In-Place Encryption using precomputed key_table (cached H^1..H^16).
         *        Uses stitched 256B AVX-512 VAES + Karatsuba VPCLMULQDQ to overlap GHASH with AES.
         */
        SLAB_HOT static void encrypt_in_place(
            const key_table& kt,
            const uint8_t* iv,
            uint64_t sequence_number,
            char* in_out_buffer,
            size_t plaintext_length
        ) noexcept {
            const __m128i* round_keys = kt.round_keys;
            const __m128i H = kt.h_pow[0];

            alignas(16) uint8_t nonce[16] = {0};
            __builtin_memcpy(nonce, iv, 12);
            uint64_t net_seq = core::endian::network_to_host64(sequence_number);
            uint64_t nonce_tail = 0;
            __builtin_memcpy(&nonce_tail, nonce + 4, 8);
            nonce_tail ^= net_seq;
            __builtin_memcpy(nonce + 4, &nonce_tail, 8);
            nonce[15] = 1;

            __m128i counter = _mm_load_si128(reinterpret_cast<const __m128i*>(nonce));
            const __m128i bswap_mask = _mm_setr_epi8(15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0);

            __m128i e_j0 = _mm_xor_si128(counter, round_keys[0]);
            for (int i = 1; i < 10; ++i) e_j0 = _mm_aesenc_si128(e_j0, round_keys[i]);
            e_j0 = _mm_aesenclast_si128(e_j0, round_keys[10]);

            alignas(16) uint8_t aad_block[16] = {0};
            aad_block[0] = 23;
            aad_block[1] = 3;
            aad_block[2] = 3;
            uint16_t record_len = static_cast<uint16_t>(plaintext_length + 16);
            aad_block[3] = static_cast<uint8_t>(record_len >> 8);
            aad_block[4] = static_cast<uint8_t>(record_len & 0xFF);

            __m128i ghash_state = _mm_shuffle_epi8(_mm_load_si128(reinterpret_cast<const __m128i*>(aad_block)), bswap_mask);
            ghash_state = ghash_mul(ghash_state, H);

            size_t offset = 0;
            const __m128i one = _mm_set_epi32(0, 0, 0, 1 << 24);

            if (plaintext_length >= 128) {
#if defined(__VAES__) && defined(__VPCLMULQDQ__) && defined(__AVX512F__) && defined(__AVX512VL__)
                const __m512i bswap512 = _mm512_broadcast_i64x2(bswap_mask);
                const __m512i v_h0 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(kt.h_pow[7]), kt.h_pow[6], 1), kt.h_pow[5], 2), kt.h_pow[4], 3);
                const __m512i v_h1 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(kt.h_pow[3]), kt.h_pow[2], 1), kt.h_pow[1], 2), kt.h_pow[0], 3);

                __m512i rk512[11];
                for (int r = 0; r < 11; ++r) rk512[r] = _mm512_broadcast_i64x2(round_keys[r]);

                const __m128i c1 = _mm_add_epi32(counter, one);
                const __m128i c2 = _mm_add_epi32(c1, one);
                const __m128i c3 = _mm_add_epi32(c2, one);
                const __m128i c4 = _mm_add_epi32(c3, one);
                const __m128i c5 = _mm_add_epi32(c4, one);
                const __m128i c6 = _mm_add_epi32(c5, one);
                const __m128i c7 = _mm_add_epi32(c6, one);
                const __m128i c8 = _mm_add_epi32(c7, one);
                __m512i ctr0 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(c1), c2, 1), c3, 2), c4, 3);
                __m512i ctr1 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(c5), c6, 1), c7, 2), c8, 3);
                const __m512i inc8 = _mm512_broadcast_i64x2(_mm_set_epi32(0, 0, 0, 8 << 24));
                const __m512i inc16 = _mm512_broadcast_i64x2(_mm_set_epi32(0, 0, 0, 16 << 24));
                auto xr = [](__m512i v) noexcept -> __m128i {
                    __m256i l = _mm256_xor_si256(_mm512_castsi512_si256(v), _mm512_extracti64x4_epi64(v, 1));
                    return _mm_xor_si128(_mm256_castsi256_si128(l), _mm256_extracti128_si256(l, 1));
                };

                if (offset + 512 <= plaintext_length) {
                    __m512i ctr2 = _mm512_add_epi32(ctr0, inc8);
                    __m512i ctr3 = _mm512_add_epi32(ctr1, inc8);
                    const __m512i h0_w1 = kt.v_h[0], h1_w1 = kt.v_h[1], h2_w1 = kt.v_h[2], h3_w1 = kt.v_h[3];
                    const __m512i h0_w2 = kt.v_h[4], h1_w2 = kt.v_h[5], h2_w2 = kt.v_h[6], h3_w2 = kt.v_h[7];

                    // Prologue: encrypt first 256B block
                    __m512i b0 = _mm512_xor_si512(ctr0, rk512[0]), b1 = _mm512_xor_si512(ctr1, rk512[0]);
                    __m512i b2 = _mm512_xor_si512(ctr2, rk512[0]), b3 = _mm512_xor_si512(ctr3, rk512[0]);
                    __m512i pb0 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset));
                    __m512i pb1 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 64));
                    __m512i pb2 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 128));
                    __m512i pb3 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 192));
                    #pragma GCC unroll 9
                    for (int r = 1; r < 10; ++r) {
                        b0 = _mm512_aesenc_epi128(b0, rk512[r]); b1 = _mm512_aesenc_epi128(b1, rk512[r]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[r]); b3 = _mm512_aesenc_epi128(b3, rk512[r]);
                    }
                    __m512i prev_cb0 = _mm512_xor_si512(pb0, _mm512_aesenclast_epi128(b0, rk512[10]));
                    __m512i prev_cb1 = _mm512_xor_si512(pb1, _mm512_aesenclast_epi128(b1, rk512[10]));
                    __m512i prev_cb2 = _mm512_xor_si512(pb2, _mm512_aesenclast_epi128(b2, rk512[10]));
                    __m512i prev_cb3 = _mm512_xor_si512(pb3, _mm512_aesenclast_epi128(b3, rk512[10]));
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset),       prev_cb0);
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 64),  prev_cb1);
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 128), prev_cb2);
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 192), prev_cb3);
                    ctr0 = _mm512_add_epi32(ctr0, inc16); ctr1 = _mm512_add_epi32(ctr1, inc16);
                    ctr2 = _mm512_add_epi32(ctr2, inc16); ctr3 = _mm512_add_epi32(ctr3, inc16);
                    offset += 256;

                    __m512i lo512 = _mm512_setzero_si512(), mid512 = _mm512_setzero_si512(), hi512 = _mm512_setzero_si512();

                    // Steady-state 512B double-wave stitched loop (1 ghash_reduce per 512B!)
                    while (offset + 512 <= plaintext_length) {
                        // Wave 1: GHASH(prev 256B with H^32..H^17) || AES(curr+0..255)
                        {
                            __m512i vc0 = _mm512_xor_si512(_mm512_shuffle_epi8(prev_cb0, bswap512), _mm512_zextsi128_si512(ghash_state));
                            __m512i vc1 = _mm512_shuffle_epi8(prev_cb1, bswap512);
                            __m512i vc2 = _mm512_shuffle_epi8(prev_cb2, bswap512);
                            __m512i vc3 = _mm512_shuffle_epi8(prev_cb3, bswap512);

                            b0 = _mm512_xor_si512(ctr0, rk512[0]); b1 = _mm512_xor_si512(ctr1, rk512[0]);
                            b2 = _mm512_xor_si512(ctr2, rk512[0]); b3 = _mm512_xor_si512(ctr3, rk512[0]);
                            pb0 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset));
                            pb1 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 64));
                            pb2 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 128));
                            pb3 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 192));

                            b0 = _mm512_aesenc_epi128(b0, rk512[1]); b1 = _mm512_aesenc_epi128(b1, rk512[1]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[1]); b3 = _mm512_aesenc_epi128(b3, rk512[1]);
                            lo512 = _mm512_ternarylogic_epi64(_mm512_clmulepi64_epi128(vc0, h0_w1, 0x00), _mm512_clmulepi64_epi128(vc1, h1_w1, 0x00), _mm512_clmulepi64_epi128(vc2, h2_w1, 0x00), 0x96);
                            lo512 = _mm512_xor_si512(lo512, _mm512_clmulepi64_epi128(vc3, h3_w1, 0x00));

                            b0 = _mm512_aesenc_epi128(b0, rk512[2]); b1 = _mm512_aesenc_epi128(b1, rk512[2]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[2]); b3 = _mm512_aesenc_epi128(b3, rk512[2]);
                            hi512 = _mm512_ternarylogic_epi64(_mm512_clmulepi64_epi128(vc0, h0_w1, 0x11), _mm512_clmulepi64_epi128(vc1, h1_w1, 0x11), _mm512_clmulepi64_epi128(vc2, h2_w1, 0x11), 0x96);
                            hi512 = _mm512_xor_si512(hi512, _mm512_clmulepi64_epi128(vc3, h3_w1, 0x11));

                            b0 = _mm512_aesenc_epi128(b0, rk512[3]); b1 = _mm512_aesenc_epi128(b1, rk512[3]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[3]); b3 = _mm512_aesenc_epi128(b3, rk512[3]);
                            __m512i m0 = _mm512_ternarylogic_epi64(_mm512_clmulepi64_epi128(vc0, h0_w1, 0x10), _mm512_clmulepi64_epi128(vc0, h0_w1, 0x01), _mm512_clmulepi64_epi128(vc1, h1_w1, 0x10), 0x96);
                            b0 = _mm512_aesenc_epi128(b0, rk512[4]); b1 = _mm512_aesenc_epi128(b1, rk512[4]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[4]); b3 = _mm512_aesenc_epi128(b3, rk512[4]);
                            __m512i m1 = _mm512_ternarylogic_epi64(_mm512_clmulepi64_epi128(vc1, h1_w1, 0x01), _mm512_clmulepi64_epi128(vc2, h2_w1, 0x10), _mm512_clmulepi64_epi128(vc2, h2_w1, 0x01), 0x96);
                            b0 = _mm512_aesenc_epi128(b0, rk512[5]); b1 = _mm512_aesenc_epi128(b1, rk512[5]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[5]); b3 = _mm512_aesenc_epi128(b3, rk512[5]);
                            mid512 = _mm512_ternarylogic_epi64(m0, m1, _mm512_xor_si512(_mm512_clmulepi64_epi128(vc3, h3_w1, 0x10), _mm512_clmulepi64_epi128(vc3, h3_w1, 0x01)), 0x96);

                            #pragma GCC unroll 4
                            for (int r = 6; r < 10; ++r) {
                                b0 = _mm512_aesenc_epi128(b0, rk512[r]); b1 = _mm512_aesenc_epi128(b1, rk512[r]);
                                b2 = _mm512_aesenc_epi128(b2, rk512[r]); b3 = _mm512_aesenc_epi128(b3, rk512[r]);
                            }
                            prev_cb0 = _mm512_xor_si512(pb0, _mm512_aesenclast_epi128(b0, rk512[10]));
                            prev_cb1 = _mm512_xor_si512(pb1, _mm512_aesenclast_epi128(b1, rk512[10]));
                            prev_cb2 = _mm512_xor_si512(pb2, _mm512_aesenclast_epi128(b2, rk512[10]));
                            prev_cb3 = _mm512_xor_si512(pb3, _mm512_aesenclast_epi128(b3, rk512[10]));
                            _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset),       prev_cb0);
                            _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 64),  prev_cb1);
                            _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 128), prev_cb2);
                            _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 192), prev_cb3);
                            ctr0 = _mm512_add_epi32(ctr0, inc16); ctr1 = _mm512_add_epi32(ctr1, inc16);
                            ctr2 = _mm512_add_epi32(ctr2, inc16); ctr3 = _mm512_add_epi32(ctr3, inc16);
                            offset += 256;
                        }
                        // Wave 2: GHASH(prev 256B with H^16..H^1) || AES(curr+256..511)
                        {
                            __m512i vc0 = _mm512_shuffle_epi8(prev_cb0, bswap512);
                            __m512i vc1 = _mm512_shuffle_epi8(prev_cb1, bswap512);
                            __m512i vc2 = _mm512_shuffle_epi8(prev_cb2, bswap512);
                            __m512i vc3 = _mm512_shuffle_epi8(prev_cb3, bswap512);

                            b0 = _mm512_xor_si512(ctr0, rk512[0]); b1 = _mm512_xor_si512(ctr1, rk512[0]);
                            b2 = _mm512_xor_si512(ctr2, rk512[0]); b3 = _mm512_xor_si512(ctr3, rk512[0]);
                            pb0 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset));
                            pb1 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 64));
                            pb2 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 128));
                            pb3 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 192));

                            b0 = _mm512_aesenc_epi128(b0, rk512[1]); b1 = _mm512_aesenc_epi128(b1, rk512[1]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[1]); b3 = _mm512_aesenc_epi128(b3, rk512[1]);
                            lo512 = _mm512_ternarylogic_epi64(lo512, _mm512_clmulepi64_epi128(vc0, h0_w2, 0x00), _mm512_clmulepi64_epi128(vc1, h1_w2, 0x00), 0x96);
                            lo512 = _mm512_ternarylogic_epi64(lo512, _mm512_clmulepi64_epi128(vc2, h2_w2, 0x00), _mm512_clmulepi64_epi128(vc3, h3_w2, 0x00), 0x96);

                            b0 = _mm512_aesenc_epi128(b0, rk512[2]); b1 = _mm512_aesenc_epi128(b1, rk512[2]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[2]); b3 = _mm512_aesenc_epi128(b3, rk512[2]);
                            hi512 = _mm512_ternarylogic_epi64(hi512, _mm512_clmulepi64_epi128(vc0, h0_w2, 0x11), _mm512_clmulepi64_epi128(vc1, h1_w2, 0x11), 0x96);
                            hi512 = _mm512_ternarylogic_epi64(hi512, _mm512_clmulepi64_epi128(vc2, h2_w2, 0x11), _mm512_clmulepi64_epi128(vc3, h3_w2, 0x11), 0x96);

                            b0 = _mm512_aesenc_epi128(b0, rk512[3]); b1 = _mm512_aesenc_epi128(b1, rk512[3]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[3]); b3 = _mm512_aesenc_epi128(b3, rk512[3]);
                            mid512 = _mm512_ternarylogic_epi64(mid512, _mm512_clmulepi64_epi128(vc0, h0_w2, 0x10), _mm512_clmulepi64_epi128(vc0, h0_w2, 0x01), 0x96);
                            b0 = _mm512_aesenc_epi128(b0, rk512[4]); b1 = _mm512_aesenc_epi128(b1, rk512[4]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[4]); b3 = _mm512_aesenc_epi128(b3, rk512[4]);
                            mid512 = _mm512_ternarylogic_epi64(mid512, _mm512_clmulepi64_epi128(vc1, h1_w2, 0x10), _mm512_clmulepi64_epi128(vc1, h1_w2, 0x01), 0x96);
                            b0 = _mm512_aesenc_epi128(b0, rk512[5]); b1 = _mm512_aesenc_epi128(b1, rk512[5]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[5]); b3 = _mm512_aesenc_epi128(b3, rk512[5]);
                            mid512 = _mm512_ternarylogic_epi64(mid512, _mm512_clmulepi64_epi128(vc2, h2_w2, 0x10), _mm512_clmulepi64_epi128(vc2, h2_w2, 0x01), 0x96);
                            b0 = _mm512_aesenc_epi128(b0, rk512[6]); b1 = _mm512_aesenc_epi128(b1, rk512[6]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[6]); b3 = _mm512_aesenc_epi128(b3, rk512[6]);
                            mid512 = _mm512_ternarylogic_epi64(mid512, _mm512_clmulepi64_epi128(vc3, h3_w2, 0x10), _mm512_clmulepi64_epi128(vc3, h3_w2, 0x01), 0x96);

                            b0 = _mm512_aesenc_epi128(b0, rk512[7]); b1 = _mm512_aesenc_epi128(b1, rk512[7]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[7]); b3 = _mm512_aesenc_epi128(b3, rk512[7]);
                            ghash_state = ghash_reduce(xr(lo512), xr(mid512), xr(hi512));

                            b0 = _mm512_aesenc_epi128(b0, rk512[8]); b1 = _mm512_aesenc_epi128(b1, rk512[8]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[8]); b3 = _mm512_aesenc_epi128(b3, rk512[8]);
                            b0 = _mm512_aesenc_epi128(b0, rk512[9]); b1 = _mm512_aesenc_epi128(b1, rk512[9]);
                            b2 = _mm512_aesenc_epi128(b2, rk512[9]); b3 = _mm512_aesenc_epi128(b3, rk512[9]);
                            prev_cb0 = _mm512_xor_si512(pb0, _mm512_aesenclast_epi128(b0, rk512[10]));
                            prev_cb1 = _mm512_xor_si512(pb1, _mm512_aesenclast_epi128(b1, rk512[10]));
                            prev_cb2 = _mm512_xor_si512(pb2, _mm512_aesenclast_epi128(b2, rk512[10]));
                            prev_cb3 = _mm512_xor_si512(pb3, _mm512_aesenclast_epi128(b3, rk512[10]));
                            _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset),       prev_cb0);
                            _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 64),  prev_cb1);
                            _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 128), prev_cb2);
                            _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 192), prev_cb3);
                            ctr0 = _mm512_add_epi32(ctr0, inc16); ctr1 = _mm512_add_epi32(ctr1, inc16);
                            ctr2 = _mm512_add_epi32(ctr2, inc16); ctr3 = _mm512_add_epi32(ctr3, inc16);
                            offset += 256;
                        }
                    }

                    // Epilogue: finish GHASH of final buffered 256B block
                    {
                        __m512i vc0 = _mm512_xor_si512(_mm512_shuffle_epi8(prev_cb0, bswap512), _mm512_zextsi128_si512(ghash_state));
                        __m512i vc1 = _mm512_shuffle_epi8(prev_cb1, bswap512);
                        __m512i vc2 = _mm512_shuffle_epi8(prev_cb2, bswap512);
                        __m512i vc3 = _mm512_shuffle_epi8(prev_cb3, bswap512);
                        __m512i l = _mm512_ternarylogic_epi64(_mm512_clmulepi64_epi128(vc0, h0_w2, 0x00), _mm512_clmulepi64_epi128(vc1, h1_w2, 0x00), _mm512_clmulepi64_epi128(vc2, h2_w2, 0x00), 0x96);
                        l = _mm512_xor_si512(l, _mm512_clmulepi64_epi128(vc3, h3_w2, 0x00));
                        __m512i h = _mm512_ternarylogic_epi64(_mm512_clmulepi64_epi128(vc0, h0_w2, 0x11), _mm512_clmulepi64_epi128(vc1, h1_w2, 0x11), _mm512_clmulepi64_epi128(vc2, h2_w2, 0x11), 0x96);
                        h = _mm512_xor_si512(h, _mm512_clmulepi64_epi128(vc3, h3_w2, 0x11));
                        __m512i m = _mm512_ternarylogic_epi64(_mm512_clmulepi64_epi128(vc0, h0_w2, 0x10), _mm512_clmulepi64_epi128(vc0, h0_w2, 0x01), _mm512_clmulepi64_epi128(vc1, h1_w2, 0x10), 0x96);
                        m = _mm512_ternarylogic_epi64(m, _mm512_clmulepi64_epi128(vc1, h1_w2, 0x01), _mm512_clmulepi64_epi128(vc2, h2_w2, 0x10), 0x96);
                        m = _mm512_ternarylogic_epi64(m, _mm512_clmulepi64_epi128(vc2, h2_w2, 0x01), _mm512_xor_si512(_mm512_clmulepi64_epi128(vc3, h3_w2, 0x10), _mm512_clmulepi64_epi128(vc3, h3_w2, 0x01)), 0x96);
                        ghash_state = ghash_reduce(xr(l), xr(m), xr(h));
                    }
                }

                if (offset + 256 <= plaintext_length) {
                    const __m512i v_h2 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                        _mm512_castsi128_si512(kt.h_pow16[7]), kt.h_pow16[6], 1), kt.h_pow16[5], 2), kt.h_pow16[4], 3);
                    const __m512i v_h3 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                        _mm512_castsi128_si512(kt.h_pow16[3]), kt.h_pow16[2], 1), kt.h_pow16[1], 2), kt.h_pow16[0], 3);

                    __m512i ctr2 = _mm512_add_epi32(ctr0, inc8);
                    __m512i ctr3 = _mm512_add_epi32(ctr1, inc8);

                    // Prologue: encrypt first 256B block
                    __m512i b0 = _mm512_xor_si512(ctr0, rk512[0]);
                    __m512i b1 = _mm512_xor_si512(ctr1, rk512[0]);
                    __m512i b2 = _mm512_xor_si512(ctr2, rk512[0]);
                    __m512i b3 = _mm512_xor_si512(ctr3, rk512[0]);
                    __m512i pb0 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset));
                    __m512i pb1 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 64));
                    __m512i pb2 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 128));
                    __m512i pb3 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 192));
                    #pragma GCC unroll 9
                    for (int r = 1; r < 10; ++r) {
                        b0 = _mm512_aesenc_epi128(b0, rk512[r]);
                        b1 = _mm512_aesenc_epi128(b1, rk512[r]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[r]);
                        b3 = _mm512_aesenc_epi128(b3, rk512[r]);
                    }
                    __m512i prev_cb0 = _mm512_xor_si512(pb0, _mm512_aesenclast_epi128(b0, rk512[10]));
                    __m512i prev_cb1 = _mm512_xor_si512(pb1, _mm512_aesenclast_epi128(b1, rk512[10]));
                    __m512i prev_cb2 = _mm512_xor_si512(pb2, _mm512_aesenclast_epi128(b2, rk512[10]));
                    __m512i prev_cb3 = _mm512_xor_si512(pb3, _mm512_aesenclast_epi128(b3, rk512[10]));
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset),       prev_cb0);
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 64),  prev_cb1);
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 128), prev_cb2);
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 192), prev_cb3);
                    ctr0 = _mm512_add_epi32(ctr0, inc16);
                    ctr1 = _mm512_add_epi32(ctr1, inc16);
                    ctr2 = _mm512_add_epi32(ctr2, inc16);
                    ctr3 = _mm512_add_epi32(ctr3, inc16);
                    offset += 256;

                    // Stitched steady-state loop: overlap 4-mul vpternlogd GHASH(prev) with VAES(curr)
                    while (offset + 256 <= plaintext_length) {
                        __m512i vc0 = _mm512_xor_si512(_mm512_shuffle_epi8(prev_cb0, bswap512), _mm512_castsi128_si512(ghash_state));
                        __m512i vc1 = _mm512_shuffle_epi8(prev_cb1, bswap512);
                        __m512i vc2 = _mm512_shuffle_epi8(prev_cb2, bswap512);
                        __m512i vc3 = _mm512_shuffle_epi8(prev_cb3, bswap512);

                        b0 = _mm512_xor_si512(ctr0, rk512[0]);
                        b1 = _mm512_xor_si512(ctr1, rk512[0]);
                        b2 = _mm512_xor_si512(ctr2, rk512[0]);
                        b3 = _mm512_xor_si512(ctr3, rk512[0]);
                        pb0 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset));
                        pb1 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 64));
                        pb2 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 128));
                        pb3 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 192));

                        b0 = _mm512_aesenc_epi128(b0, rk512[1]); b1 = _mm512_aesenc_epi128(b1, rk512[1]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[1]); b3 = _mm512_aesenc_epi128(b3, rk512[1]);
                        __m512i lo512 = _mm512_ternarylogic_epi64(
                            _mm512_clmulepi64_epi128(vc0, v_h2, 0x00),
                            _mm512_clmulepi64_epi128(vc1, v_h3, 0x00),
                            _mm512_clmulepi64_epi128(vc2, v_h0, 0x00), 0x96);
                        lo512 = _mm512_xor_si512(lo512, _mm512_clmulepi64_epi128(vc3, v_h1, 0x00));

                        b0 = _mm512_aesenc_epi128(b0, rk512[2]); b1 = _mm512_aesenc_epi128(b1, rk512[2]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[2]); b3 = _mm512_aesenc_epi128(b3, rk512[2]);
                        __m512i hi512 = _mm512_ternarylogic_epi64(
                            _mm512_clmulepi64_epi128(vc0, v_h2, 0x11),
                            _mm512_clmulepi64_epi128(vc1, v_h3, 0x11),
                            _mm512_clmulepi64_epi128(vc2, v_h0, 0x11), 0x96);
                        hi512 = _mm512_xor_si512(hi512, _mm512_clmulepi64_epi128(vc3, v_h1, 0x11));

                        b0 = _mm512_aesenc_epi128(b0, rk512[3]); b1 = _mm512_aesenc_epi128(b1, rk512[3]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[3]); b3 = _mm512_aesenc_epi128(b3, rk512[3]);
                        __m512i m0 = _mm512_ternarylogic_epi64(
                            _mm512_clmulepi64_epi128(vc0, v_h2, 0x10),
                            _mm512_clmulepi64_epi128(vc0, v_h2, 0x01),
                            _mm512_clmulepi64_epi128(vc1, v_h3, 0x10), 0x96);

                        b0 = _mm512_aesenc_epi128(b0, rk512[4]); b1 = _mm512_aesenc_epi128(b1, rk512[4]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[4]); b3 = _mm512_aesenc_epi128(b3, rk512[4]);
                        __m512i m1 = _mm512_ternarylogic_epi64(
                            _mm512_clmulepi64_epi128(vc1, v_h3, 0x01),
                            _mm512_clmulepi64_epi128(vc2, v_h0, 0x10),
                            _mm512_clmulepi64_epi128(vc2, v_h0, 0x01), 0x96);

                        b0 = _mm512_aesenc_epi128(b0, rk512[5]); b1 = _mm512_aesenc_epi128(b1, rk512[5]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[5]); b3 = _mm512_aesenc_epi128(b3, rk512[5]);
                        __m512i mid512 = _mm512_ternarylogic_epi64(
                            m0, m1,
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc3, v_h1, 0x10), _mm512_clmulepi64_epi128(vc3, v_h1, 0x01)),
                            0x96);

                        b0 = _mm512_aesenc_epi128(b0, rk512[6]); b1 = _mm512_aesenc_epi128(b1, rk512[6]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[6]); b3 = _mm512_aesenc_epi128(b3, rk512[6]);
                        ghash_state = ghash_reduce(xr(lo512), xr(mid512), xr(hi512));

                        b0 = _mm512_aesenc_epi128(b0, rk512[7]); b1 = _mm512_aesenc_epi128(b1, rk512[7]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[7]); b3 = _mm512_aesenc_epi128(b3, rk512[7]);
                        b0 = _mm512_aesenc_epi128(b0, rk512[8]); b1 = _mm512_aesenc_epi128(b1, rk512[8]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[8]); b3 = _mm512_aesenc_epi128(b3, rk512[8]);
                        b0 = _mm512_aesenc_epi128(b0, rk512[9]); b1 = _mm512_aesenc_epi128(b1, rk512[9]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[9]); b3 = _mm512_aesenc_epi128(b3, rk512[9]);

                        prev_cb0 = _mm512_xor_si512(pb0, _mm512_aesenclast_epi128(b0, rk512[10]));
                        prev_cb1 = _mm512_xor_si512(pb1, _mm512_aesenclast_epi128(b1, rk512[10]));
                        prev_cb2 = _mm512_xor_si512(pb2, _mm512_aesenclast_epi128(b2, rk512[10]));
                        prev_cb3 = _mm512_xor_si512(pb3, _mm512_aesenclast_epi128(b3, rk512[10]));
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset),       prev_cb0);
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 64),  prev_cb1);
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 128), prev_cb2);
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 192), prev_cb3);

                        ctr0 = _mm512_add_epi32(ctr0, inc16);
                        ctr1 = _mm512_add_epi32(ctr1, inc16);
                        ctr2 = _mm512_add_epi32(ctr2, inc16);
                        ctr3 = _mm512_add_epi32(ctr3, inc16);
                        offset += 256;
                    }

                    // Epilogue: finish GHASH of final 256B block
                    {
                        __m512i vc0 = _mm512_xor_si512(_mm512_shuffle_epi8(prev_cb0, bswap512), _mm512_castsi128_si512(ghash_state));
                        __m512i vc1 = _mm512_shuffle_epi8(prev_cb1, bswap512);
                        __m512i vc2 = _mm512_shuffle_epi8(prev_cb2, bswap512);
                        __m512i vc3 = _mm512_shuffle_epi8(prev_cb3, bswap512);
                        __m512i lo512 = _mm512_xor_si512(
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h2, 0x00), _mm512_clmulepi64_epi128(vc1, v_h3, 0x00)),
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc2, v_h0, 0x00), _mm512_clmulepi64_epi128(vc3, v_h1, 0x00)));
                        __m512i hi512 = _mm512_xor_si512(
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h2, 0x11), _mm512_clmulepi64_epi128(vc1, v_h3, 0x11)),
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc2, v_h0, 0x11), _mm512_clmulepi64_epi128(vc3, v_h1, 0x11)));
                        __m512i mid512 = _mm512_xor_si512(
                            _mm512_xor_si512(
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h2, 0x10), _mm512_clmulepi64_epi128(vc0, v_h2, 0x01)),
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(vc1, v_h3, 0x10), _mm512_clmulepi64_epi128(vc1, v_h3, 0x01))),
                            _mm512_xor_si512(
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(vc2, v_h0, 0x10), _mm512_clmulepi64_epi128(vc2, v_h0, 0x01)),
                                _mm512_xor_si512(_mm512_clmulepi64_epi128(vc3, v_h1, 0x10), _mm512_clmulepi64_epi128(vc3, v_h1, 0x01))));
                        ghash_state = ghash_reduce(xr(lo512), xr(mid512), xr(hi512));
                    }
                }

                while (offset + 128 <= plaintext_length) {
                    __m512i b0 = _mm512_xor_si512(ctr0, rk512[0]);
                    __m512i b1 = _mm512_xor_si512(ctr1, rk512[0]);
                    __m512i pb0 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset));
                    __m512i pb1 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 64));
                    #pragma GCC unroll 9
                    for (int r = 1; r < 10; ++r) {
                        b0 = _mm512_aesenc_epi128(b0, rk512[r]);
                        b1 = _mm512_aesenc_epi128(b1, rk512[r]);
                    }
                    __m512i cb0 = _mm512_xor_si512(pb0, _mm512_aesenclast_epi128(b0, rk512[10]));
                    __m512i cb1 = _mm512_xor_si512(pb1, _mm512_aesenclast_epi128(b1, rk512[10]));
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset),      cb0);
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 64), cb1);

                    __m512i vc0 = _mm512_xor_si512(_mm512_shuffle_epi8(cb0, bswap512), _mm512_castsi128_si512(ghash_state));
                    __m512i vc1 = _mm512_shuffle_epi8(cb1, bswap512);
                    __m512i lo512 = _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h0, 0x00), _mm512_clmulepi64_epi128(vc1, v_h1, 0x00));
                    __m512i hi512 = _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h0, 0x11), _mm512_clmulepi64_epi128(vc1, v_h1, 0x11));
                    __m512i mid512 = _mm512_xor_si512(
                        _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h0, 0x10), _mm512_clmulepi64_epi128(vc0, v_h0, 0x01)),
                        _mm512_xor_si512(_mm512_clmulepi64_epi128(vc1, v_h1, 0x10), _mm512_clmulepi64_epi128(vc1, v_h1, 0x01)));
                    ghash_state = ghash_reduce(xr(lo512), xr(mid512), xr(hi512));

                    ctr0 = _mm512_add_epi32(ctr0, inc8);
                    ctr1 = _mm512_add_epi32(ctr1, inc8);
                    offset += 128;
                }
                counter = _mm_sub_epi32(_mm512_extracti64x2_epi64(ctr1, 3), _mm_set_epi32(0, 0, 0, 8 << 24));
#else
                while (offset + 128 <= plaintext_length) {
                    __m128i ks[8];
                    aes128_ctr_8blocks(counter, round_keys, ks);
                    __m128i c_swapped[8];
                    #pragma GCC unroll 8
                    for (int i = 0; i < 8; ++i) {
                        __m128i pb = _mm_loadu_si128(reinterpret_cast<const __m128i*>(in_out_buffer + offset + i * 16));
                        __m128i cb = _mm_xor_si128(pb, ks[i]);
                        c_swapped[i] = _mm_shuffle_epi8(cb, bswap_mask);
                        _mm_storeu_si128(reinterpret_cast<__m128i*>(in_out_buffer + offset + i * 16), cb);
                    }
                    ghash_state = ghash_8blocks(ghash_state, c_swapped, kt.h_pow);
                    offset += 128;
                }
#endif
            }

            while (offset < plaintext_length) {
                counter = _mm_add_epi32(counter, one);
                __m128i block = _mm_xor_si128(counter, round_keys[0]);
                for (int i = 1; i < 10; ++i) block = _mm_aesenc_si128(block, round_keys[i]);
                block = _mm_aesenclast_si128(block, round_keys[10]);

                size_t chunk = (plaintext_length - offset >= 16) ? 16 : (plaintext_length - offset);
                alignas(16) uint8_t temp_plain[16] = {0};
                __builtin_memcpy(temp_plain, in_out_buffer + offset, chunk);
                __m128i cipher_block = _mm_xor_si128(_mm_load_si128(reinterpret_cast<const __m128i*>(temp_plain)), block);

                if (chunk < 16) {
                    alignas(16) uint8_t temp_cipher[16];
                    _mm_store_si128(reinterpret_cast<__m128i*>(temp_cipher), cipher_block);
                    __builtin_memset(temp_cipher + chunk, 0, 16 - chunk);
                    cipher_block = _mm_load_si128(reinterpret_cast<const __m128i*>(temp_cipher));
                }

                ghash_state = ghash_mul(_mm_xor_si128(ghash_state, _mm_shuffle_epi8(cipher_block, bswap_mask)), H);
                __builtin_memcpy(in_out_buffer + offset, reinterpret_cast<const char*>(&cipher_block), chunk);
                offset += chunk;
            }

            alignas(16) uint64_t len_block[2];
            len_block[0] = core::endian::host_to_network64(5 * 8);
            len_block[1] = core::endian::host_to_network64(plaintext_length * 8);
            ghash_state = ghash_mul(_mm_xor_si128(ghash_state, _mm_shuffle_epi8(_mm_load_si128(reinterpret_cast<const __m128i*>(len_block)), bswap_mask)), H);
            ghash_state = _mm_shuffle_epi8(ghash_state, bswap_mask);
            _mm_storeu_si128(reinterpret_cast<__m128i*>(in_out_buffer + plaintext_length), _mm_xor_si128(ghash_state, e_j0));
        }

        /**
         * @brief Fast-path In-Place Decryption using precomputed key_table (cached H^1..H^16).
         */
        SLAB_HOT static size_t decrypt_in_place(
            const key_table& kt,
            const uint8_t* iv,
            uint64_t sequence_number,
            char* in_out_buffer,
            size_t length
        ) noexcept {
            if (SL_EXPECT_FALSE(length < 16)) return 0;
            const size_t ciphertext_len = length - 16;
            const __m128i* round_keys = kt.round_keys;
            const __m128i H = kt.h_pow[0];

            alignas(16) uint8_t nonce[16] = {0};
            __builtin_memcpy(nonce, iv, 12);
            uint64_t net_seq = core::endian::network_to_host64(sequence_number);
            uint64_t nonce_tail = 0;
            __builtin_memcpy(&nonce_tail, nonce + 4, 8);
            nonce_tail ^= net_seq;
            __builtin_memcpy(nonce + 4, &nonce_tail, 8);
            nonce[15] = 1;

            __m128i counter = _mm_load_si128(reinterpret_cast<const __m128i*>(nonce));
            const __m128i bswap_mask = _mm_setr_epi8(15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0);

            __m128i e_j0 = _mm_xor_si128(counter, round_keys[0]);
            for (int i = 1; i < 10; ++i) e_j0 = _mm_aesenc_si128(e_j0, round_keys[i]);
            e_j0 = _mm_aesenclast_si128(e_j0, round_keys[10]);

            alignas(16) uint8_t aad_block[16] = {0};
            aad_block[0] = 23;
            aad_block[1] = 3;
            aad_block[2] = 3;
            aad_block[3] = static_cast<uint8_t>(length >> 8);
            aad_block[4] = static_cast<uint8_t>(length & 0xFF);
            __m128i ghash_state = _mm_shuffle_epi8(_mm_load_si128(reinterpret_cast<const __m128i*>(aad_block)), bswap_mask);
            ghash_state = ghash_mul(ghash_state, H);

            size_t offset = 0;
            const __m128i one = _mm_set_epi32(0, 0, 0, 1 << 24);

            if (ciphertext_len >= 128) {
#if defined(__VAES__) && defined(__VPCLMULQDQ__) && defined(__AVX512F__) && defined(__AVX512VL__)
                const __m512i bswap512 = _mm512_broadcast_i64x2(bswap_mask);
                const __m512i v_h0 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(kt.h_pow[7]), kt.h_pow[6], 1), kt.h_pow[5], 2), kt.h_pow[4], 3);
                const __m512i v_h1 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(kt.h_pow[3]), kt.h_pow[2], 1), kt.h_pow[1], 2), kt.h_pow[0], 3);

                __m512i rk512[11];
                for (int r = 0; r < 11; ++r) rk512[r] = _mm512_broadcast_i64x2(round_keys[r]);

                const __m128i c1 = _mm_add_epi32(counter, one);
                const __m128i c2 = _mm_add_epi32(c1, one);
                const __m128i c3 = _mm_add_epi32(c2, one);
                const __m128i c4 = _mm_add_epi32(c3, one);
                const __m128i c5 = _mm_add_epi32(c4, one);
                const __m128i c6 = _mm_add_epi32(c5, one);
                const __m128i c7 = _mm_add_epi32(c6, one);
                const __m128i c8 = _mm_add_epi32(c7, one);
                __m512i ctr0 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(c1), c2, 1), c3, 2), c4, 3);
                __m512i ctr1 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                    _mm512_castsi128_si512(c5), c6, 1), c7, 2), c8, 3);
                const __m512i inc8 = _mm512_broadcast_i64x2(_mm_set_epi32(0, 0, 0, 8 << 24));
                const __m512i inc16 = _mm512_broadcast_i64x2(_mm_set_epi32(0, 0, 0, 16 << 24));
                auto xr = [](__m512i v) noexcept -> __m128i {
                    __m256i l = _mm256_xor_si256(_mm512_castsi512_si256(v), _mm512_extracti64x4_epi64(v, 1));
                    return _mm_xor_si128(_mm256_castsi256_si128(l), _mm256_extracti128_si256(l, 1));
                };

                if (offset + 256 <= ciphertext_len) {
                    const __m512i v_h2 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                        _mm512_castsi128_si512(kt.h_pow16[7]), kt.h_pow16[6], 1), kt.h_pow16[5], 2), kt.h_pow16[4], 3);
                    const __m512i v_h3 = _mm512_inserti64x2(_mm512_inserti64x2(_mm512_inserti64x2(
                        _mm512_castsi128_si512(kt.h_pow16[3]), kt.h_pow16[2], 1), kt.h_pow16[1], 2), kt.h_pow16[0], 3);
                    __m512i ctr2 = _mm512_add_epi32(ctr0, inc8);
                    __m512i ctr3 = _mm512_add_epi32(ctr1, inc8);

                    while (offset + 256 <= ciphertext_len) {
                        __m512i cb0 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset));
                        __m512i cb1 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 64));
                        __m512i cb2 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 128));
                        __m512i cb3 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 192));

                        __m512i vc0 = _mm512_xor_si512(_mm512_shuffle_epi8(cb0, bswap512), _mm512_castsi128_si512(ghash_state));
                        __m512i vc1 = _mm512_shuffle_epi8(cb1, bswap512);
                        __m512i vc2 = _mm512_shuffle_epi8(cb2, bswap512);
                        __m512i vc3 = _mm512_shuffle_epi8(cb3, bswap512);

                        __m512i b0 = _mm512_xor_si512(ctr0, rk512[0]);
                        __m512i b1 = _mm512_xor_si512(ctr1, rk512[0]);
                        __m512i b2 = _mm512_xor_si512(ctr2, rk512[0]);
                        __m512i b3 = _mm512_xor_si512(ctr3, rk512[0]);

                        b0 = _mm512_aesenc_epi128(b0, rk512[1]); b1 = _mm512_aesenc_epi128(b1, rk512[1]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[1]); b3 = _mm512_aesenc_epi128(b3, rk512[1]);
                        __m512i lo512 = _mm512_ternarylogic_epi64(
                            _mm512_clmulepi64_epi128(vc0, v_h2, 0x00),
                            _mm512_clmulepi64_epi128(vc1, v_h3, 0x00),
                            _mm512_clmulepi64_epi128(vc2, v_h0, 0x00), 0x96);
                        lo512 = _mm512_xor_si512(lo512, _mm512_clmulepi64_epi128(vc3, v_h1, 0x00));

                        b0 = _mm512_aesenc_epi128(b0, rk512[2]); b1 = _mm512_aesenc_epi128(b1, rk512[2]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[2]); b3 = _mm512_aesenc_epi128(b3, rk512[2]);
                        __m512i hi512 = _mm512_ternarylogic_epi64(
                            _mm512_clmulepi64_epi128(vc0, v_h2, 0x11),
                            _mm512_clmulepi64_epi128(vc1, v_h3, 0x11),
                            _mm512_clmulepi64_epi128(vc2, v_h0, 0x11), 0x96);
                        hi512 = _mm512_xor_si512(hi512, _mm512_clmulepi64_epi128(vc3, v_h1, 0x11));

                        b0 = _mm512_aesenc_epi128(b0, rk512[3]); b1 = _mm512_aesenc_epi128(b1, rk512[3]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[3]); b3 = _mm512_aesenc_epi128(b3, rk512[3]);
                        __m512i m0 = _mm512_ternarylogic_epi64(
                            _mm512_clmulepi64_epi128(vc0, v_h2, 0x10),
                            _mm512_clmulepi64_epi128(vc0, v_h2, 0x01),
                            _mm512_clmulepi64_epi128(vc1, v_h3, 0x10), 0x96);

                        b0 = _mm512_aesenc_epi128(b0, rk512[4]); b1 = _mm512_aesenc_epi128(b1, rk512[4]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[4]); b3 = _mm512_aesenc_epi128(b3, rk512[4]);
                        __m512i m1 = _mm512_ternarylogic_epi64(
                            _mm512_clmulepi64_epi128(vc1, v_h3, 0x01),
                            _mm512_clmulepi64_epi128(vc2, v_h0, 0x10),
                            _mm512_clmulepi64_epi128(vc2, v_h0, 0x01), 0x96);

                        b0 = _mm512_aesenc_epi128(b0, rk512[5]); b1 = _mm512_aesenc_epi128(b1, rk512[5]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[5]); b3 = _mm512_aesenc_epi128(b3, rk512[5]);
                        __m512i mid512 = _mm512_ternarylogic_epi64(
                            m0, m1,
                            _mm512_xor_si512(_mm512_clmulepi64_epi128(vc3, v_h1, 0x10), _mm512_clmulepi64_epi128(vc3, v_h1, 0x01)),
                            0x96);

                        b0 = _mm512_aesenc_epi128(b0, rk512[6]); b1 = _mm512_aesenc_epi128(b1, rk512[6]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[6]); b3 = _mm512_aesenc_epi128(b3, rk512[6]);
                        ghash_state = ghash_reduce(xr(lo512), xr(mid512), xr(hi512));

                        b0 = _mm512_aesenc_epi128(b0, rk512[7]); b1 = _mm512_aesenc_epi128(b1, rk512[7]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[7]); b3 = _mm512_aesenc_epi128(b3, rk512[7]);
                        b0 = _mm512_aesenc_epi128(b0, rk512[8]); b1 = _mm512_aesenc_epi128(b1, rk512[8]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[8]); b3 = _mm512_aesenc_epi128(b3, rk512[8]);
                        b0 = _mm512_aesenc_epi128(b0, rk512[9]); b1 = _mm512_aesenc_epi128(b1, rk512[9]);
                        b2 = _mm512_aesenc_epi128(b2, rk512[9]); b3 = _mm512_aesenc_epi128(b3, rk512[9]);

                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset),       _mm512_xor_si512(cb0, _mm512_aesenclast_epi128(b0, rk512[10])));
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 64),  _mm512_xor_si512(cb1, _mm512_aesenclast_epi128(b1, rk512[10])));
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 128), _mm512_xor_si512(cb2, _mm512_aesenclast_epi128(b2, rk512[10])));
                        _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 192), _mm512_xor_si512(cb3, _mm512_aesenclast_epi128(b3, rk512[10])));

                        ctr0 = _mm512_add_epi32(ctr0, inc16);
                        ctr1 = _mm512_add_epi32(ctr1, inc16);
                        ctr2 = _mm512_add_epi32(ctr2, inc16);
                        ctr3 = _mm512_add_epi32(ctr3, inc16);
                        offset += 256;
                    }
                }

                while (offset + 128 <= ciphertext_len) {
                    __m512i cb0 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset));
                    __m512i cb1 = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(in_out_buffer + offset + 64));
                    __m512i b0 = _mm512_xor_si512(ctr0, rk512[0]);
                    __m512i b1 = _mm512_xor_si512(ctr1, rk512[0]);
                    #pragma GCC unroll 9
                    for (int r = 1; r < 10; ++r) {
                        b0 = _mm512_aesenc_epi128(b0, rk512[r]);
                        b1 = _mm512_aesenc_epi128(b1, rk512[r]);
                    }
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset),      _mm512_xor_si512(cb0, _mm512_aesenclast_epi128(b0, rk512[10])));
                    _mm512_storeu_si512(reinterpret_cast<__m512i*>(in_out_buffer + offset + 64), _mm512_xor_si512(cb1, _mm512_aesenclast_epi128(b1, rk512[10])));

                    __m512i vc0 = _mm512_xor_si512(_mm512_shuffle_epi8(cb0, bswap512), _mm512_castsi128_si512(ghash_state));
                    __m512i vc1 = _mm512_shuffle_epi8(cb1, bswap512);
                    __m512i lo512 = _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h0, 0x00), _mm512_clmulepi64_epi128(vc1, v_h1, 0x00));
                    __m512i hi512 = _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h0, 0x11), _mm512_clmulepi64_epi128(vc1, v_h1, 0x11));
                    __m512i mid512 = _mm512_xor_si512(
                        _mm512_xor_si512(_mm512_clmulepi64_epi128(vc0, v_h0, 0x10), _mm512_clmulepi64_epi128(vc0, v_h0, 0x01)),
                        _mm512_xor_si512(_mm512_clmulepi64_epi128(vc1, v_h1, 0x10), _mm512_clmulepi64_epi128(vc1, v_h1, 0x01)));
                    ghash_state = ghash_reduce(xr(lo512), xr(mid512), xr(hi512));

                    ctr0 = _mm512_add_epi32(ctr0, inc8);
                    ctr1 = _mm512_add_epi32(ctr1, inc8);
                    offset += 128;
                }
                counter = _mm_sub_epi32(_mm512_extracti64x2_epi64(ctr1, 3), _mm_set_epi32(0, 0, 0, 8 << 24));
#else
                while (offset + 128 <= ciphertext_len) {
                    __m128i ks[8];
                    aes128_ctr_8blocks(counter, round_keys, ks);
                    __m128i c_swapped[8];
                    #pragma GCC unroll 8
                    for (int i = 0; i < 8; ++i) {
                        __m128i cb = _mm_loadu_si128(reinterpret_cast<const __m128i*>(in_out_buffer + offset + i * 16));
                        c_swapped[i] = _mm_shuffle_epi8(cb, bswap_mask);
                        _mm_storeu_si128(reinterpret_cast<__m128i*>(in_out_buffer + offset + i * 16), _mm_xor_si128(cb, ks[i]));
                    }
                    ghash_state = ghash_8blocks(ghash_state, c_swapped, kt.h_pow);
                    offset += 128;
                }
#endif
            }

            while (offset < ciphertext_len) {
                counter = _mm_add_epi32(counter, one);
                __m128i block = _mm_xor_si128(counter, round_keys[0]);
                for (int i = 1; i < 10; ++i) block = _mm_aesenc_si128(block, round_keys[i]);
                block = _mm_aesenclast_si128(block, round_keys[10]);

                size_t chunk = (ciphertext_len - offset >= 16) ? 16 : (ciphertext_len - offset);
                alignas(16) uint8_t temp_cipher[16] = {0};
                __builtin_memcpy(temp_cipher, in_out_buffer + offset, chunk);
                __m128i cipher_block = _mm_load_si128(reinterpret_cast<const __m128i*>(temp_cipher));

                ghash_state = ghash_mul(_mm_xor_si128(ghash_state, _mm_shuffle_epi8(cipher_block, bswap_mask)), H);
                __m128i plain_block = _mm_xor_si128(cipher_block, block);
                __builtin_memcpy(in_out_buffer + offset, reinterpret_cast<const char*>(&plain_block), chunk);
                offset += chunk;
            }

            alignas(16) uint64_t len_block[2];
            len_block[0] = core::endian::host_to_network64(5 * 8);
            len_block[1] = core::endian::host_to_network64(ciphertext_len * 8);
            ghash_state = ghash_mul(_mm_xor_si128(ghash_state, _mm_shuffle_epi8(_mm_load_si128(reinterpret_cast<const __m128i*>(len_block)), bswap_mask)), H);
            ghash_state = _mm_shuffle_epi8(ghash_state, bswap_mask);
            __m128i expected_tag = _mm_xor_si128(ghash_state, e_j0);
            __m128i actual_tag = _mm_loadu_si128(reinterpret_cast<const __m128i*>(in_out_buffer + ciphertext_len));
            __m128i diff = _mm_xor_si128(expected_tag, actual_tag);
            if (SL_EXPECT_FALSE(!_mm_testz_si128(diff, diff))) return 0;
            return ciphertext_len;
        }
    };

} // namespace slabflux::security