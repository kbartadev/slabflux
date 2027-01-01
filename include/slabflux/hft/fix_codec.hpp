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
 * @file fix_codec.hpp
 * @brief Zero-allocation bounds-checked FIX 4.2/4.4 tag=value codec.
 * @details Supports NewOrderSingle ('D'), OrderCancelRequest ('F'),
 * and ExecutionReport ('8') with exact SOH (0x01) framing and tag 10 checksum.
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <string_view>

#include "slabflux/core/hot_path_alignment.hpp"

namespace slabflux::hft {

    static constexpr char FIX_SOH = '\x01';

    struct fix_field {
        uint32_t         tag{0};
        std::string_view value{};
    };

    struct fix_view {
        std::string_view msg_type{};
        std::string_view cl_ord_id{};
        std::string_view symbol{};
        char             side{0};
        uint32_t         order_qty{0};
        int64_t          price_ticks{0}; // raw integer digits parsed from tag 44 (or fixed scale)
        uint32_t         checksum_ok{0};
    };

    /**
     * @brief Computes the standard FIX modulo-256 checksum over bytes before tag 10.
     */
    [[nodiscard]] SLAB_FORCE_INLINE uint8_t fix_checksum(std::span<const uint8_t> bytes) noexcept {
        uint32_t sum = 0;
        for (uint8_t b : bytes) sum += b;
        return static_cast<uint8_t>(sum & 0xFFu);
    }

    namespace fix_detail {
        SLAB_FORCE_INLINE bool parse_u32(std::string_view s, uint32_t& out) noexcept {
            if (s.empty()) return false;
            uint64_t v = 0;
            for (char c : s) {
                if (c < '0' || c > '9') return false;
                v = v * 10u + static_cast<uint64_t>(c - '0');
                if (v > 0xFFFFFFFFULL) return false;
            }
            out = static_cast<uint32_t>(v);
            return true;
        }
        SLAB_FORCE_INLINE bool parse_i64_digits(std::string_view s, int64_t& out) noexcept {
            if (s.empty()) return false;
            int64_t v = 0;
            bool any = false;
            for (char c : s) {
                if (c == '.') continue;
                if (c < '0' || c > '9') return false;
                any = true;
                v = v * 10 + (c - '0');
            }
            if (!any) return false;
            out = v;
            return true;
        }
        SLAB_FORCE_INLINE bool append_sv(uint8_t* dst, std::size_t cap, std::size_t& pos, std::string_view sv) noexcept {
            if (pos + sv.size() > cap) return false;
            std::memcpy(dst + pos, sv.data(), sv.size());
            pos += sv.size();
            return true;
        }
        SLAB_FORCE_INLINE bool append_u32(uint8_t* dst, std::size_t cap, std::size_t& pos, uint32_t v) noexcept {
            char tmp[16];
            int n = std::snprintf(tmp, sizeof(tmp), "%u", v);
            if (n <= 0) return false;
            return append_sv(dst, cap, pos, std::string_view(tmp, static_cast<std::size_t>(n)));
        }
    } // namespace fix_detail

    /**
     * @brief Zero-copy FIX tag=value parser with strict tag-10 checksum verification.
     */
    [[nodiscard]] inline bool decode_fix(std::string_view msg, fix_view& out) noexcept {
        if (SL_EXPECT_FALSE(msg.size() < 16)) return false;
        out = {};

        std::size_t pos = 0;
        std::size_t trailer_pos = std::string_view::npos;
        uint32_t wire_csum = 0;
        bool saw_csum = false;

        while (pos < msg.size()) {
            const std::size_t eq = msg.find('=', pos);
            if (eq == std::string_view::npos) return false;
            const std::size_t soh = msg.find(FIX_SOH, eq + 1);
            if (soh == std::string_view::npos) return false;

            uint32_t tag = 0;
            if (!fix_detail::parse_u32(msg.substr(pos, eq - pos), tag)) return false;
            std::string_view val = msg.substr(eq + 1, soh - eq - 1);

            switch (tag) {
                case 35: out.msg_type = val; break;
                case 11: out.cl_ord_id = val; break;
                case 55: out.symbol = val; break;
                case 54: out.side = val.empty() ? 0 : val[0]; break;
                case 38:
                    if (!fix_detail::parse_u32(val, out.order_qty)) return false;
                    break;
                case 44:
                    if (!fix_detail::parse_i64_digits(val, out.price_ticks)) return false;
                    break;
                case 10:
                    trailer_pos = pos;
                    if (val.size() != 3 || !fix_detail::parse_u32(val, wire_csum)) return false;
                    saw_csum = true;
                    break;
                default:
                    break;
            }
            pos = soh + 1;
            if (saw_csum) break;
        }

        if (!saw_csum || trailer_pos == std::string_view::npos || out.msg_type.empty()) return false;
        const uint8_t computed = fix_checksum(
            std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(msg.data()), trailer_pos));
        if (computed != wire_csum) return false;
        out.checksum_ok = 1;
        return true;
    }

    /**
     * @brief Encodes a minimal FIX 4.4 NewOrderSingle (35=D) with valid BodyLength(9) and CheckSum(10).
     */
    [[nodiscard]] inline std::size_t encode_fix_new_order_single(
        std::string_view sender, std::string_view target, uint32_t seq_num,
        std::string_view cl_ord_id, std::string_view symbol,
        char side, uint32_t qty, uint32_t price_cents,
        std::span<uint8_t> out) noexcept {

        uint8_t body[256];
        std::size_t blen = 0;
        const std::size_t bcap = sizeof(body);

        if (!fix_detail::append_sv(body, bcap, blen, "35=D\x01" "49=") ||
            !fix_detail::append_sv(body, bcap, blen, sender) ||
            !fix_detail::append_sv(body, bcap, blen, "\x01" "56=") ||
            !fix_detail::append_sv(body, bcap, blen, target) ||
            !fix_detail::append_sv(body, bcap, blen, "\x01" "34=") ||
            !fix_detail::append_u32(body, bcap, blen, seq_num) ||
            !fix_detail::append_sv(body, bcap, blen, "\x01" "11=") ||
            !fix_detail::append_sv(body, bcap, blen, cl_ord_id) ||
            !fix_detail::append_sv(body, bcap, blen, "\x01" "55=") ||
            !fix_detail::append_sv(body, bcap, blen, symbol) ||
            !fix_detail::append_sv(body, bcap, blen, "\x01" "54=") ||
            !fix_detail::append_sv(body, bcap, blen, std::string_view(&side, 1)) ||
            !fix_detail::append_sv(body, bcap, blen, "\x01" "38=") ||
            !fix_detail::append_u32(body, bcap, blen, qty) ||
            !fix_detail::append_sv(body, bcap, blen, "\x01" "44=") ||
            !fix_detail::append_u32(body, bcap, blen, price_cents) ||
            !fix_detail::append_sv(body, bcap, blen, "\x01")) {
            return 0;
        }

        std::size_t pos = 0;
        if (!fix_detail::append_sv(out.data(), out.size(), pos, "8=FIX.4.4\x01" "9=") ||
            !fix_detail::append_u32(out.data(), out.size(), pos, static_cast<uint32_t>(blen)) ||
            !fix_detail::append_sv(out.data(), out.size(), pos, "\x01") ||
            !fix_detail::append_sv(out.data(), out.size(), pos, std::string_view(reinterpret_cast<const char*>(body), blen))) {
            return 0;
        }

        const uint8_t csum = fix_checksum(std::span<const uint8_t>(out.data(), pos));
        char trailer[16];
        int tn = std::snprintf(trailer, sizeof(trailer), "10=%03u\x01", static_cast<unsigned>(csum));
        if (tn <= 0 || !fix_detail::append_sv(out.data(), out.size(), pos, std::string_view(trailer, static_cast<std::size_t>(tn)))) {
            return 0;
        }
        return pos;
    }

} // namespace slabflux::hft
