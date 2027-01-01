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
 * @file mold_soup_codec.hpp
 * @brief Zero-copy MoldUDP64 (multicast) and SoupBinTCP (session) framing codecs.
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

#include "slabflux/core/endian.hpp"
#include "slabflux/core/hot_path_alignment.hpp"

namespace slabflux::hft {

    namespace frame_detail {
        SLAB_FORCE_INLINE uint16_t rd_be16(const uint8_t* p) noexcept {
            uint16_t v = 0;
            std::memcpy(&v, p, 2);
            return core::endian::network_to_host16(v);
        }
        SLAB_FORCE_INLINE uint64_t rd_be64(const uint8_t* p) noexcept {
            uint64_t v = 0;
            std::memcpy(&v, p, 8);
            return core::endian::network_to_host64(v);
        }
        SLAB_FORCE_INLINE void wr_be16(uint8_t* p, uint16_t v) noexcept {
            uint16_t n = core::endian::host_to_network16(v);
            std::memcpy(p, &n, 2);
        }
    } // namespace frame_detail

    // ------------------------------------------------------------------------
    // MoldUDP64 (20-byte header: 10-byte session + 8-byte seq + 2-byte count)
    // ------------------------------------------------------------------------
    struct moldudp64_header {
        char     session[10]{};
        uint64_t sequence_number{0};
        uint16_t message_count{0}; // 0xFFFF == end-of-session heartbeat
    };

    [[nodiscard]] SLAB_FORCE_INLINE bool decode_moldudp64_header(
        std::span<const uint8_t> pkt, moldudp64_header& out) noexcept {
        if (SL_EXPECT_FALSE(pkt.size() < 20)) return false;
        std::memcpy(out.session, pkt.data(), 10);
        out.sequence_number = frame_detail::rd_be64(pkt.data() + 10);
        out.message_count = frame_detail::rd_be16(pkt.data() + 18);
        return true;
    }

    /**
     * @brief Iterates length-prefixed messages inside a MoldUDP64 packet payload.
     * @tparam Callback Invoked with (std::span<const uint8_t> msg, uint64_t seq).
     * @return Number of valid messages decoded, or 0xFFFF on truncated/corrupt framing.
     */
    template <typename Callback>
    [[nodiscard]] inline uint16_t for_each_moldudp64_message(
        std::span<const uint8_t> pkt, Callback&& cb) noexcept {
        moldudp64_header hdr{};
        if (!decode_moldudp64_header(pkt, hdr)) return 0xFFFFu;
        if (hdr.message_count == 0 || hdr.message_count == 0xFFFFu) return 0;

        std::size_t off = 20;
        for (uint16_t i = 0; i < hdr.message_count; ++i) {
            if (SL_EXPECT_FALSE(off + 2 > pkt.size())) return 0xFFFFu;
            const uint16_t mlen = frame_detail::rd_be16(pkt.data() + off);
            off += 2;
            if (SL_EXPECT_FALSE(off + mlen > pkt.size())) return 0xFFFFu;
            cb(std::span<const uint8_t>(pkt.data() + off, mlen), hdr.sequence_number + i);
            off += mlen;
        }
        return hdr.message_count;
    }

    // ------------------------------------------------------------------------
    // SoupBinTCP (2-byte BE length + 1-byte packet type + payload)
    // ------------------------------------------------------------------------
    struct soup_packet {
        char                      type{0};
        std::span<const uint8_t>  payload{};
        std::size_t               consumed_bytes{0};
    };

    [[nodiscard]] SLAB_FORCE_INLINE bool decode_soupbintcp(
        std::span<const uint8_t> stream, soup_packet& out) noexcept {
        out = {};
        if (SL_EXPECT_FALSE(stream.size() < 3)) return false;
        const uint16_t plen = frame_detail::rd_be16(stream.data());
        if (SL_EXPECT_FALSE(plen < 1)) return false;
        const std::size_t total = 2u + static_cast<std::size_t>(plen);
        if (SL_EXPECT_FALSE(stream.size() < total)) return false;
        out.type = static_cast<char>(stream[2]);
        out.payload = std::span<const uint8_t>(stream.data() + 3, static_cast<std::size_t>(plen - 1));
        out.consumed_bytes = total;
        return true;
    }

    [[nodiscard]] SLAB_FORCE_INLINE std::size_t encode_soupbintcp(
        char type, std::span<const uint8_t> payload, std::span<uint8_t> out) noexcept {
        if (SL_EXPECT_FALSE(payload.size() > 65534u)) return 0;
        const std::size_t total = 3u + payload.size();
        if (SL_EXPECT_FALSE(out.size() < total)) return 0;
        frame_detail::wr_be16(out.data(), static_cast<uint16_t>(1u + payload.size()));
        out[2] = static_cast<uint8_t>(type);
        if (!payload.empty()) std::memcpy(out.data() + 3, payload.data(), payload.size());
        return total;
    }

} // namespace slabflux::hft
