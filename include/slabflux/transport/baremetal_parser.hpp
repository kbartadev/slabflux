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
 * ============================================================================*

 *
 *
 * @file baremetal_parser.hpp
 * @brief High-performance DFA-based HTTP Parser.
 */

#pragma once

#include "slabflux/transport/http_frame.hpp"
#include <immintrin.h>
#include <charconv>
#include <string_view>
#include "slabflux/hw/intrinsics.hpp" // For tzcnt_64
#include "slabflux/core/wire_frame_lsn.hpp" // For http_frame if it inherits from event
#include <system_error>
#include "slabflux/core/hot_path_alignment.hpp"

namespace slabflux::transport {

    enum class parser_status {
        OK,
        INCOMPLETE,
        ERROR,
        CHUNK_READY // Zero-copy streaming state
    };

    class baremetal_parser {
    public:
        SLAB_FORCE_INLINE static bool iequals(std::string_view a, std::string_view b) noexcept {
            if (a.size() != b.size()) return false;
            const char* pa = a.data();
            const char* pb = b.data();
            for (size_t i = 0; i < a.size(); ++i) {
                unsigned char ca = pa[i], cb = pb[i];
                if (ca == cb) continue;
                ca |= (static_cast<unsigned int>(ca - 'A') <= 25) ? 0x20 : 0;
                cb |= (static_cast<unsigned int>(cb - 'A') <= 25) ? 0x20 : 0;
                if (ca != cb) return false;
            }
            return true;
        }

        /** @brief SIMD hardware-accelerated delimiter discovery (AVX-512 / AVX2 / SSE2) */
        SLAB_FORCE_INLINE static size_t find_delimiter(const char* ptr, size_t len, char del) noexcept {
            size_t pos = 0;
#if defined(__AVX512F__) && defined(__AVX512BW__)
            const __m512i v_del512 = _mm512_set1_epi8(del);
            while (pos + 64 <= len) {
                __mmask64 mask = _mm512_cmpeq_epi8_mask(_mm512_loadu_si512(ptr + pos), v_del512);
                if (mask) return pos + __builtin_ctzll(mask);
                pos += 64;
            }
            if (len - pos >= 32) {
                __mmask32 mask = _mm256_cmpeq_epi8_mask(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(ptr + pos)), _mm512_castsi512_si256(v_del512));
                if (mask) return pos + __builtin_ctz(mask);
                pos += 32;
            }
            if (len - pos >= 16) {
                __mmask16 mask = _mm_cmpeq_epi8_mask(_mm_loadu_si128(reinterpret_cast<const __m128i*>(ptr + pos)), _mm512_castsi512_si128(v_del512));
                if (mask) return pos + __builtin_ctz(mask);
                pos += 16;
            }
#elif defined(__AVX2__)
            const __m256i v_del256 = _mm256_set1_epi8(del);
            while (pos + 32 <= len) {
                uint32_t mask = static_cast<uint32_t>(_mm256_movemask_epi8(
                    _mm256_cmpeq_epi8(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(ptr + pos)), v_del256)));
                if (mask) return pos + __builtin_ctz(mask);
                pos += 32;
            }
            if (len - pos >= 16) {
                uint32_t mask = static_cast<uint32_t>(_mm_movemask_epi8(
                    _mm_cmpeq_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(ptr + pos)), _mm256_castsi256_si128(v_del256))));
                if (mask) return pos + __builtin_ctz(mask);
                pos += 16;
            }
#elif defined(__SSE2__)
            const __m128i v_del128 = _mm_set1_epi8(del);
            while (pos + 16 <= len) {
                uint32_t mask = static_cast<uint32_t>(_mm_movemask_epi8(
                    _mm_cmpeq_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(ptr + pos)), v_del128)));
                if (mask) return pos + __builtin_ctz(mask);
                pos += 16;
            }
#endif
            for (; pos < len; ++pos) {
                if (ptr[pos] == del) return pos;
            }
            return std::string_view::npos;
        }

        /** @brief Combined SIMD delimiter (':' or '\n') discovery + RFC token-char [33..126] validation */
        SLAB_FORCE_INLINE static size_t find_header_key_end(const char* ptr, size_t len, size_t start_pos, char& out_c, bool& out_invalid) noexcept {
            out_invalid = false;
            size_t pos = start_pos;
#if defined(__AVX2__)
            const __m256i v_colon = _mm256_set1_epi8(':');
            const __m256i v_lf    = _mm256_set1_epi8('\n');
            const __m256i v_min   = _mm256_set1_epi8(33);
            const __m256i v_max   = _mm256_set1_epi8(126);
            while (pos + 32 <= len) {
                __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(ptr + pos));
                uint32_t dmask = static_cast<uint32_t>(_mm256_movemask_epi8(
                    _mm256_or_si256(_mm256_cmpeq_epi8(v, v_colon), _mm256_cmpeq_epi8(v, v_lf))));
                uint32_t bmask = static_cast<uint32_t>(_mm256_movemask_epi8(
                    _mm256_or_si256(_mm256_cmpgt_epi8(v_min, v), _mm256_cmpgt_epi8(v, v_max))));
                if (dmask) {
                    int idx = __builtin_ctz(dmask);
                    uint32_t before = (idx == 0) ? 0u : ((1u << idx) - 1u);
                    if (SL_EXPECT_FALSE(bmask & before)) { out_invalid = true; return std::string_view::npos; }
                    out_c = ptr[pos + idx];
                    return pos + idx;
                }
                if (SL_EXPECT_FALSE(bmask)) { out_invalid = true; return std::string_view::npos; }
                pos += 32;
            }
            if (len - pos >= 16) {
                __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(ptr + pos));
                uint32_t dmask = static_cast<uint32_t>(_mm_movemask_epi8(
                    _mm_or_si128(_mm_cmpeq_epi8(v, _mm256_castsi256_si128(v_colon)), _mm_cmpeq_epi8(v, _mm256_castsi256_si128(v_lf)))));
                uint32_t bmask = static_cast<uint32_t>(_mm_movemask_epi8(
                    _mm_or_si128(_mm_cmpgt_epi8(_mm256_castsi256_si128(v_min), v), _mm_cmpgt_epi8(v, _mm256_castsi256_si128(v_max)))));
                if (dmask) {
                    int idx = __builtin_ctz(dmask);
                    uint32_t before = (1u << idx) - 1u;
                    if (SL_EXPECT_FALSE(bmask & before)) { out_invalid = true; return std::string_view::npos; }
                    out_c = ptr[pos + idx];
                    return pos + idx;
                }
                if (SL_EXPECT_FALSE(bmask)) { out_invalid = true; return std::string_view::npos; }
                pos += 16;
            }
#endif
            for (; pos < len; ++pos) {
                char c = ptr[pos];
                if (c == ':' || c == '\n') {
                    out_c = c;
                    return pos;
                }
                if (SL_EXPECT_FALSE(static_cast<unsigned char>(c - 33) > 93)) {
                    out_invalid = true;
                    return std::string_view::npos;
                }
            }
            return std::string_view::npos;
        }

        SLAB_FORCE_INLINE static size_t find_two_chars(const char* ptr, size_t len, size_t start_pos, char c1, char c2, char& out_c) noexcept {
            for (size_t i = start_pos; i < len; ++i) {
                char c = ptr[i];
                if (c == c1 || c == c2) {
                    out_c = c;
                    return i;
                }
            }
            return std::string_view::npos;
        }

        [[nodiscard]] static parser_status parse(std::string_view buffer, http_frame& frame) noexcept {
            if (buffer.empty()) return parser_status::INCOMPLETE;

            // Absolute Rebase Check: If the buffer size is smaller than our previous
            // consumption, the caller is reusing the frame for a new request/stream.
            if (SL_EXPECT_FALSE(frame.total_bytes_consumed > buffer.size())) {
                frame.reset();
            }

            static const void* const dispatch[] = {
                &&L_METHOD, &&L_URI, &&L_VERSION, &&L_HEADER_KEY, &&L_HEADER_VAL,
                &&L_BODY, &&L_CHUNK_SIZE, &&L_CHUNK_DATA, &&L_TRAILER, &&L_DONE
            };

            size_t pos = frame.total_bytes_consumed;
            size_t token_start = pos - frame.consumed_in_state;

            if (SL_EXPECT_TRUE(frame.internal_state == parser_state::METHOD && pos == 0)) {
                frame.method = {}; frame.uri = {}; frame.version = {}; frame.body = {};
                frame.header_count = 0; frame.has_content_length = false;
                frame.content_length = 0; frame.is_chunked = false; 
                frame.accumulated_body_size = 0;
                goto L_METHOD;
            }

            goto *dispatch[(uint8_t)frame.internal_state];

L_METHOD:
            {
#if defined(__AVX512F__) && defined(__AVX512BW__)
                // Fused AVX-512 fast path: parse METHOD + URI + HTTP/1.1\r\n from a single 64-byte load.
                if (SL_EXPECT_TRUE(pos == 0 && buffer.size() >= 64 && buffer[0] != '\r' && buffer[0] != '\n')) {
                    const __m512i v0 = _mm512_loadu_si512(buffer.data());
                    uint64_t sp = _mm512_cmpeq_epi8_mask(v0, _mm512_set1_epi8(' '));
                    if (SL_EXPECT_TRUE(sp != 0)) {
                        int sp1 = __builtin_ctzll(sp);
                        uint64_t sp2_mask = sp & (sp - 1ull);
                        if (SL_EXPECT_TRUE(sp2_mask != 0 && sp1 <= static_cast<int>(http_frame::MAX_METHOD_SIZE))) {
                            int sp2 = __builtin_ctzll(sp2_mask);
                            size_t vpos = static_cast<size_t>(sp2) + 1;
                            if (SL_EXPECT_TRUE(vpos + 10 <= buffer.size())) {
                                uint64_t v8 = 0;
                                __builtin_memcpy(&v8, buffer.data() + vpos, 8);
                                if (SL_EXPECT_TRUE(v8 == 0x312E312F50545448ULL && buffer[vpos + 8] == '\r' && buffer[vpos + 9] == '\n')) {
                                    frame.method  = buffer.substr(0, static_cast<size_t>(sp1));
                                    frame.uri     = buffer.substr(static_cast<size_t>(sp1) + 1, static_cast<size_t>(sp2 - sp1 - 1));
                                    frame.version = buffer.substr(vpos, 8);
                                    pos = vpos + 10;
                                    token_start = pos;
                                    goto L_HEADER_KEY;
                                }
                            }
                        }
                    }
                }
#endif
#if defined(__AVX2__)
                // Fused AVX2 fast path: parse METHOD + URI + HTTP/1.1\r\n from a single 32-byte load.
                if (SL_EXPECT_TRUE(pos == 0 && buffer.size() >= 32 && buffer[0] != '\r' && buffer[0] != '\n')) {
                    const __m256i v0 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(buffer.data()));
                    uint32_t sp = static_cast<uint32_t>(_mm256_movemask_epi8(_mm256_cmpeq_epi8(v0, _mm256_set1_epi8(' '))));
                    if (SL_EXPECT_TRUE(sp != 0)) {
                        int sp1 = __builtin_ctz(sp);
                        uint32_t sp2_mask = sp & (sp - 1u);
                        if (SL_EXPECT_TRUE(sp2_mask != 0 && sp1 <= static_cast<int>(http_frame::MAX_METHOD_SIZE))) {
                            int sp2 = __builtin_ctz(sp2_mask);
                            size_t vpos = static_cast<size_t>(sp2) + 1;
                            if (SL_EXPECT_TRUE(vpos + 10 <= buffer.size())) {
                                uint64_t v8 = 0;
                                __builtin_memcpy(&v8, buffer.data() + vpos, 8);
                                if (SL_EXPECT_TRUE(v8 == 0x312E312F50545448ULL && buffer[vpos + 8] == '\r' && buffer[vpos + 9] == '\n')) {
                                    frame.method  = buffer.substr(0, static_cast<size_t>(sp1));
                                    frame.uri     = buffer.substr(static_cast<size_t>(sp1) + 1, static_cast<size_t>(sp2 - sp1 - 1));
                                    frame.version = buffer.substr(vpos, 8);
                                    pos = vpos + 10;
                                    token_start = pos;
                                    goto L_HEADER_KEY;
                                }
                            }
                        }
                    }
                }
#endif
                while (pos < buffer.size() && (buffer[pos] == '\r' || buffer[pos] == '\n')) {
                    pos++;
                }
                token_start = pos;
                if (SL_EXPECT_FALSE(pos == buffer.size())) { frame.internal_state = parser_state::METHOD; goto L_INCOMPLETE; }
                size_t d = find_delimiter(buffer.data() + pos, buffer.size() - pos, ' ');
                if (SL_EXPECT_FALSE(d == std::string_view::npos)) { 
                    pos = buffer.size(); 
                    if (SL_EXPECT_FALSE(pos - token_start > http_frame::MAX_METHOD_SIZE)) return parser_status::ERROR;
                    frame.internal_state = parser_state::METHOD;
                    goto L_INCOMPLETE; 
                }
                pos += d;
                frame.method = buffer.substr(token_start, pos - token_start);
                if (SL_EXPECT_FALSE(frame.method.size() > http_frame::MAX_METHOD_SIZE)) return parser_status::ERROR;
                token_start = ++pos;
            }

L_URI:
            {
                size_t d = find_delimiter(buffer.data() + pos, buffer.size() - pos, ' ');
                if (SL_EXPECT_FALSE(d == std::string_view::npos)) { 
                    pos = buffer.size(); 
                    if (SL_EXPECT_FALSE(pos - token_start > http_frame::MAX_URI_SIZE)) return parser_status::ERROR;
                    frame.internal_state = parser_state::URI;
                    goto L_INCOMPLETE; 
                }
                pos += d;
                frame.uri = buffer.substr(token_start, pos - token_start);
                if (SL_EXPECT_FALSE(frame.uri.size() > http_frame::MAX_URI_SIZE)) return parser_status::ERROR;
                token_start = ++pos;
            }

L_VERSION:
            {
                if (SL_EXPECT_TRUE(pos + 10 <= buffer.size())) {
                    uint64_t v8 = 0;
                    __builtin_memcpy(&v8, buffer.data() + pos, 8);
                    if (SL_EXPECT_TRUE(v8 == 0x312E312F50545448ULL && buffer[pos + 8] == '\r' && buffer[pos + 9] == '\n')) {
                        frame.version = buffer.substr(pos, 8);
                        pos += 10; token_start = pos;
                        goto L_HEADER_KEY;
                    }
                }
                size_t d = find_delimiter(buffer.data() + pos, buffer.size() - pos, '\r');
                if (d == std::string_view::npos) { 
                    pos = buffer.size(); 
                    if (SL_EXPECT_FALSE(pos - token_start > 32)) return parser_status::ERROR;
                    frame.internal_state = parser_state::VERSION;
                    goto L_INCOMPLETE; 
                }
                pos += d;
                if (SL_EXPECT_FALSE(pos + 1 >= buffer.size())) { frame.internal_state = parser_state::VERSION; goto L_INCOMPLETE; }
                if (SL_EXPECT_FALSE(buffer[pos + 1] != '\n')) return parser_status::ERROR;
                frame.version = buffer.substr(token_start, pos - token_start);
                if (SL_EXPECT_FALSE(frame.version != "HTTP/1.1")) return parser_status::ERROR;
                pos += 2; token_start = pos;
            }

L_HEADER_KEY:
            while (pos < buffer.size()) {
                if (buffer[pos] == '\r') {
                    if (SL_EXPECT_FALSE(pos + 1 >= buffer.size())) { frame.internal_state = parser_state::HEADER_KEY; goto L_INCOMPLETE; }
                    if (SL_EXPECT_FALSE(buffer[pos + 1] != '\n')) return parser_status::ERROR;
                    pos += 2;
                    token_start = pos;
                    if (SL_EXPECT_FALSE(frame.is_chunked)) goto L_CHUNK_SIZE;
                    if (SL_EXPECT_FALSE(frame.content_length > 0)) goto L_BODY;
                    goto L_DONE;
                } else if (SL_EXPECT_FALSE(buffer[pos] == '\n')) {
                    pos += 1;
                    token_start = pos;
                    if (SL_EXPECT_FALSE(frame.is_chunked)) goto L_CHUNK_SIZE;
                    if (SL_EXPECT_FALSE(frame.content_length > 0)) goto L_BODY;
                    goto L_DONE;
                }

#if defined(__AVX512F__) && defined(__AVX512BW__)
                // Fused AVX-512 multi-header window drain: parse all complete headers inside a single 64B load.
                if (SL_EXPECT_TRUE(pos == token_start && buffer.size() - pos >= 64)) {
                    const __m512i v = _mm512_loadu_si512(buffer.data() + pos);
                    uint64_t cmask = _mm512_cmpeq_epi8_mask(v, _mm512_set1_epi8(':'));
                    uint64_t nmask = _mm512_cmpeq_epi8_mask(v, _mm512_set1_epi8('\n'));
                    uint64_t bmask = _mm512_cmpgt_epi8_mask(_mm512_set1_epi8(33), v) |
                                     _mm512_cmpgt_epi8_mask(v, _mm512_set1_epi8(126));
                    size_t drained = 0;
                    int rem = 64;
                    while (cmask && nmask) {
                        int ci = __builtin_ctzll(cmask);
                        int ni = __builtin_ctzll(nmask);
                        if (SL_EXPECT_FALSE(ci <= 0 || ci >= ni)) break;
                        uint64_t before_c = (1ull << ci) - 1ull;
                        if (SL_EXPECT_FALSE(bmask & before_c)) {
                            if (buffer[pos] == '\r' || buffer[pos] == '\n') break;
                            return parser_status::ERROR;
                        }
                        if (SL_EXPECT_FALSE(frame.header_count >= http_frame::MAX_HEADERS)) return parser_status::ERROR;
                        const char* key_ptr = buffer.data() + pos;
                        const size_t key_len = static_cast<size_t>(ci);
                        const char* vs = buffer.data() + pos + static_cast<size_t>(ci) + 1;
                        size_t vl = static_cast<size_t>(ni - ci - 1);
                        if (SL_EXPECT_TRUE(vl > 0 && vs[vl - 1] == '\r')) --vl;
                        while (vl > 0 && (vs[0] == ' ' || vs[0] == '\t')) { ++vs; --vl; }
                        while (vl > 0 && (vs[vl - 1] == ' ' || vs[vl - 1] == '\t')) { --vl; }
                        std::string_view key(key_ptr, key_len);
                        std::string_view val(vs, vl);
                        frame.headers[frame.header_count].key = key;
                        frame.headers[frame.header_count].value = val;
                        if (SL_EXPECT_FALSE(key_len == 14 && iequals(key, "Content-Length"))) {
                            if (SL_EXPECT_FALSE(frame.has_content_length || frame.is_chunked)) return parser_status::ERROR;
                            auto [p, ec] = std::from_chars(val.data(), val.data() + val.size(), frame.content_length);
                            if (SL_EXPECT_FALSE(ec != std::errc{} || p != val.data() + val.size() || frame.content_length > http_frame::MAX_BODY_SIZE)) return parser_status::ERROR;
                            frame.has_content_length = true;
                        } else if (SL_EXPECT_FALSE(key_len == 17 && iequals(key, "Transfer-Encoding"))) {
                            if (SL_EXPECT_TRUE(iequals(val, "chunked"))) {
                                if (SL_EXPECT_FALSE(frame.has_content_length || frame.is_chunked)) return parser_status::ERROR;
                                frame.is_chunked = true;
                            } else {
                                return parser_status::ERROR;
                            }
                        }
                        frame.header_count++;
                        const int step = ni + 1;
                        pos += static_cast<size_t>(step);
                        token_start = pos;
                        ++drained;
                        rem -= step;
                        if (rem <= 0) break;
                        cmask >>= step;
                        nmask >>= step;
                        bmask >>= step;
                        if (buffer[pos] == '\r' || buffer[pos] == '\n') break;
                    }
                    if (SL_EXPECT_TRUE(drained > 0)) continue;
                }
#endif
#if defined(__AVX2__)
                // Fused AVX2 header-line fast path: find ':', '\n', and validate key [33..126] in 1 load.
                if (SL_EXPECT_TRUE(pos == token_start && buffer.size() - pos >= 32)) {
                    const __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(buffer.data() + pos));
                    uint32_t cmask = static_cast<uint32_t>(_mm256_movemask_epi8(_mm256_cmpeq_epi8(v, _mm256_set1_epi8(':'))));
                    uint32_t nmask = static_cast<uint32_t>(_mm256_movemask_epi8(_mm256_cmpeq_epi8(v, _mm256_set1_epi8('\n'))));
                    if (SL_EXPECT_TRUE(cmask && nmask)) {
                        int ci = __builtin_ctz(cmask);
                        int ni = __builtin_ctz(nmask);
                        if (SL_EXPECT_TRUE(ci > 0 && ci < ni)) {
                            uint32_t bmask = static_cast<uint32_t>(_mm256_movemask_epi8(
                                _mm256_or_si256(_mm256_cmpgt_epi8(_mm256_set1_epi8(33), v),
                                                _mm256_cmpgt_epi8(v, _mm256_set1_epi8(126)))));
                            uint32_t before_c = (1u << ci) - 1u;
                            if (SL_EXPECT_FALSE(bmask & before_c)) return parser_status::ERROR;
                            if (SL_EXPECT_FALSE(frame.header_count >= http_frame::MAX_HEADERS)) return parser_status::ERROR;
                            const char* key_ptr = buffer.data() + pos;
                            const size_t key_len = static_cast<size_t>(ci);
                            const char* vs = buffer.data() + pos + static_cast<size_t>(ci) + 1;
                            size_t vl = static_cast<size_t>(ni - ci - 1);
                            if (SL_EXPECT_TRUE(vl > 0 && vs[vl - 1] == '\r')) --vl;
                            while (vl > 0 && (vs[0] == ' ' || vs[0] == '\t')) { ++vs; --vl; }
                            while (vl > 0 && (vs[vl - 1] == ' ' || vs[vl - 1] == '\t')) { --vl; }
                            std::string_view key(key_ptr, key_len);
                            std::string_view val(vs, vl);
                            frame.headers[frame.header_count].key = key;
                            frame.headers[frame.header_count].value = val;
                            if (SL_EXPECT_FALSE(key_len == 14 && iequals(key, "Content-Length"))) {
                                if (SL_EXPECT_FALSE(frame.has_content_length || frame.is_chunked)) return parser_status::ERROR;
                                auto [p, ec] = std::from_chars(val.data(), val.data() + val.size(), frame.content_length);
                                if (SL_EXPECT_FALSE(ec != std::errc{} || p != val.data() + val.size() || frame.content_length > http_frame::MAX_BODY_SIZE)) return parser_status::ERROR;
                                frame.has_content_length = true;
                            } else if (SL_EXPECT_FALSE(key_len == 17 && iequals(key, "Transfer-Encoding"))) {
                                if (SL_EXPECT_TRUE(iequals(val, "chunked"))) {
                                    if (SL_EXPECT_FALSE(frame.has_content_length || frame.is_chunked)) return parser_status::ERROR;
                                    frame.is_chunked = true;
                                } else {
                                    return parser_status::ERROR;
                                }
                            }
                            frame.header_count++;
                            pos += static_cast<size_t>(ni) + 1;
                            token_start = pos;
                            continue;
                        }
                    }
                }
#endif

                char found_c = 0;
                bool key_invalid = false;
                size_t d = find_header_key_end(buffer.data(), buffer.size(), pos, found_c, key_invalid);
                if (SL_EXPECT_FALSE(key_invalid)) return parser_status::ERROR;

                if (SL_EXPECT_FALSE(d == std::string_view::npos)) {
                    size_t chunk_len = buffer.size() - token_start;
                    if (SL_EXPECT_FALSE(chunk_len > http_frame::MAX_HEADER_FIELD_SIZE)) return parser_status::ERROR;
                    pos = buffer.size();
                    frame.internal_state = parser_state::HEADER_KEY;
                    goto L_INCOMPLETE;
                }

                if (SL_EXPECT_FALSE(found_c == '\n')) {
                    return parser_status::ERROR;
                }

                size_t key_len = d - token_start;
                if (SL_EXPECT_FALSE(key_len == 0 || key_len > http_frame::MAX_HEADER_FIELD_SIZE)) return parser_status::ERROR;
                if (SL_EXPECT_FALSE(frame.header_count >= http_frame::MAX_HEADERS)) return parser_status::ERROR;

                frame.headers[frame.header_count].key = buffer.substr(token_start, key_len);
                pos = d + 1;
                token_start = pos;
                goto L_HEADER_VAL;
            }
            frame.internal_state = parser_state::HEADER_KEY;
            goto L_INCOMPLETE;

L_HEADER_VAL:
            {
                size_t d = find_delimiter(buffer.data() + pos, buffer.size() - pos, '\n');
                if (SL_EXPECT_FALSE(d == std::string_view::npos)) { 
                    pos = buffer.size(); 
                    if (SL_EXPECT_FALSE(pos - token_start > http_frame::MAX_HEADER_FIELD_SIZE)) return parser_status::ERROR;
                    frame.internal_state = parser_state::HEADER_VAL;
                    goto L_INCOMPLETE; 
                }
                pos += d;
                
                const char* vs = buffer.data() + token_start;
                size_t vl = pos - token_start;
                if (SL_EXPECT_TRUE(vl > 0 && vs[vl - 1] == '\r')) --vl;
                if (SL_EXPECT_FALSE(vl > http_frame::MAX_HEADER_FIELD_SIZE)) return parser_status::ERROR;
                while (vl > 0 && (vs[0] == ' ' || vs[0] == '\t')) { ++vs; --vl; }
                while (vl > 0 && (vs[vl - 1] == ' ' || vs[vl - 1] == '\t')) { --vl; }
                std::string_view val(vs, vl);
                const std::string_view key = frame.headers[frame.header_count].key;
                frame.headers[frame.header_count].value = val;
                if (SL_EXPECT_FALSE(key.size() == 14 && iequals(key, "Content-Length"))) {
                    if (SL_EXPECT_FALSE(frame.has_content_length || frame.is_chunked)) return parser_status::ERROR;
                    auto [p, ec] = std::from_chars(val.data(), val.data() + val.size(), frame.content_length);
                    if (SL_EXPECT_FALSE(ec != std::errc{} || p != val.data() + val.size() || frame.content_length > http_frame::MAX_BODY_SIZE)) return parser_status::ERROR;
                    frame.has_content_length = true;
                } else if (SL_EXPECT_FALSE(key.size() == 17 && iequals(key, "Transfer-Encoding"))) {
                    if (SL_EXPECT_TRUE(iequals(val, "chunked"))) {
                        if (SL_EXPECT_FALSE(frame.has_content_length || frame.is_chunked)) return parser_status::ERROR;
                        frame.is_chunked = true;
                    } else {
                        return parser_status::ERROR;
                    }
                }
                frame.header_count++; pos += 1; token_start = pos;
                goto L_HEADER_KEY;
            }

L_BODY:
            frame.internal_state = parser_state::BODY;
            if (buffer.size() - pos < frame.content_length) goto L_INCOMPLETE;
            frame.body = buffer.substr(pos, frame.content_length);
            pos += frame.content_length;
            goto L_DONE;

L_CHUNK_SIZE:
            frame.internal_state = parser_state::CHUNK_SIZE;
            {
                size_t d = find_delimiter(buffer.data() + pos, buffer.size() - pos, '\n');
                if (d == std::string_view::npos) { pos = buffer.size(); goto L_INCOMPLETE; }
                pos += d;
                
                std::string_view hex;
                if (pos > token_start && buffer[pos - 1] == '\r') {
                    hex = buffer.substr(token_start, pos - token_start - 1);
                } else {
                    hex = buffer.substr(token_start, pos - token_start);
                }
                if (SL_EXPECT_FALSE(hex.empty())) return parser_status::ERROR;
                
                auto [p, ec] = std::from_chars(hex.data(), hex.data() + hex.size(), frame.content_length, 16);
                if (SL_EXPECT_FALSE(ec != std::errc{} || frame.content_length > http_frame::MAX_BODY_SIZE)) return parser_status::ERROR;
                // Allow chunk extensions (;) but prevent chunk size smuggling
                if (SL_EXPECT_FALSE(p != hex.data() + hex.size() && *p != ';')) return parser_status::ERROR;

                // Guard: Prevent Chunked Accumulation DoS (Determinism Invariant)
                frame.accumulated_body_size += frame.content_length;
                if (SL_EXPECT_FALSE(frame.accumulated_body_size > http_frame::MAX_BODY_SIZE)) return parser_status::ERROR;

                pos += 1; token_start = pos; // Advance over '\n'
                if (frame.content_length == 0) goto L_TRAILER;
                goto L_CHUNK_DATA;
            }

L_CHUNK_DATA:
            frame.internal_state = parser_state::CHUNK_DATA;
            if (buffer.size() - token_start < frame.content_length + 1) goto L_INCOMPLETE;
            
            if (buffer[token_start + frame.content_length] == '\r') {
                if (buffer.size() - token_start < frame.content_length + 2) goto L_INCOMPLETE;
                if (SL_EXPECT_FALSE(buffer[token_start + frame.content_length + 1] != '\n')) return parser_status::ERROR;
                frame.body = buffer.substr(token_start, frame.content_length);
                pos = token_start + frame.content_length + 2; 
            } else if (buffer[token_start + frame.content_length] == '\n') {
                frame.body = buffer.substr(token_start, frame.content_length);
                pos = token_start + frame.content_length + 1;
            } else {
                return parser_status::ERROR;
            }
            token_start = pos;
            
            frame.internal_state = parser_state::CHUNK_SIZE; // Advance state for next entry
            frame.total_bytes_consumed = pos;
            frame.consumed_in_state = 0;
            return parser_status::CHUNK_READY; // Emit chunk natively to prevent string_view overwrite

L_TRAILER:
            frame.internal_state = parser_state::TRAILER;
            if (buffer.size() - pos < 1) goto L_INCOMPLETE;
            if (buffer[pos] == '\r') {
                if (buffer.size() - pos < 2) goto L_INCOMPLETE;
                if (SL_EXPECT_FALSE(buffer[pos+1] != '\n')) return parser_status::ERROR;
                pos += 2;
            } else if (buffer[pos] == '\n') {
                pos += 1;
            } else {
                return parser_status::ERROR;
            }
            goto L_DONE;

L_DONE:
            // Synchronization: Move to METHOD for pipelining support
            // so the next call resumes from the correct state
            frame.internal_state = parser_state::METHOD;
            frame.total_bytes_consumed = pos;
            frame.consumed_in_state = 0;
            return parser_status::OK;

L_INCOMPLETE:
            frame.total_bytes_consumed = pos;
            frame.consumed_in_state = pos - token_start;
            return parser_status::INCOMPLETE;
        }
    };
}