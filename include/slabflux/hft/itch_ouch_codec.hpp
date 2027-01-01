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
 * @file itch_ouch_codec.hpp
 * @brief Zero-copy bounds-checked ITCH 5.0 decoder and OUCH 4.2 encoder/decoder.
 * @details Big-endian wire layout via core::endian with zero dynamic allocation.
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

#include "slabflux/core/endian.hpp"
#include "slabflux/core/hot_path_alignment.hpp"
#include "slabflux/hft/limit_order_book.hpp"

namespace slabflux::hft {

    enum class itch_msg_type : char {
        UNKNOWN        = 0,
        ADD_ORDER      = 'A',
        ORDER_EXECUTED = 'E',
        ORDER_CANCEL   = 'X',
        ORDER_DELETE   = 'D'
    };

    struct itch_event {
        itch_msg_type type{itch_msg_type::UNKNOWN};
        side_t        side{side_t::BUY};
        uint64_t      order_ref{0};
        uint32_t      shares{0};
        uint32_t      price{0};
        char          stock[8]{};
    };

    struct ouch_enter_order {
        char     token[14]{};
        side_t   side{side_t::BUY};
        uint32_t shares{0};
        char     stock[8]{};
        uint32_t price{0};
        uint32_t tif{0};
    };

    namespace detail {
        SLAB_FORCE_INLINE uint32_t read_be32(const uint8_t* p) noexcept {
            uint32_t v = 0;
            std::memcpy(&v, p, 4);
            return core::endian::network_to_host32(v);
        }
        SLAB_FORCE_INLINE uint64_t read_be64(const uint8_t* p) noexcept {
            uint64_t v = 0;
            std::memcpy(&v, p, 8);
            return core::endian::network_to_host64(v);
        }
        SLAB_FORCE_INLINE void write_be32(uint8_t* p, uint32_t v) noexcept {
            uint32_t n = core::endian::host_to_network32(v);
            std::memcpy(p, &n, 4);
        }
    } // namespace detail

    /**
     * @brief Bounds-checked zero-copy ITCH 5.0 decoder.
     * Supports 'A' (36 B), 'E' (31 B), 'X' (23 B), and 'D' (19 B).
     */
    [[nodiscard]] SLAB_FORCE_INLINE bool decode_itch(std::span<const uint8_t> msg, itch_event& out) noexcept {
        if (SL_EXPECT_FALSE(msg.empty())) return false;
        out = {};
        const char type = static_cast<char>(msg[0]);
        switch (type) {
            case 'A': // Add Order (no MPID attribution) - 36 bytes
                if (SL_EXPECT_FALSE(msg.size() < 36)) return false;
                if (SL_EXPECT_FALSE(msg[19] != 'B' && msg[19] != 'S')) return false;
                out.type = itch_msg_type::ADD_ORDER;
                out.order_ref = detail::read_be64(msg.data() + 11);
                out.side = (msg[19] == 'B') ? side_t::BUY : side_t::SELL;
                out.shares = detail::read_be32(msg.data() + 20);
                std::memcpy(out.stock, msg.data() + 24, 8);
                out.price = detail::read_be32(msg.data() + 32);
                return true;

            case 'E': // Order Executed - 31 bytes
                if (SL_EXPECT_FALSE(msg.size() < 31)) return false;
                out.type = itch_msg_type::ORDER_EXECUTED;
                out.order_ref = detail::read_be64(msg.data() + 11);
                out.shares = detail::read_be32(msg.data() + 19);
                return true;

            case 'X': // Order Cancel - 23 bytes
                if (SL_EXPECT_FALSE(msg.size() < 23)) return false;
                out.type = itch_msg_type::ORDER_CANCEL;
                out.order_ref = detail::read_be64(msg.data() + 11);
                out.shares = detail::read_be32(msg.data() + 19);
                return true;

            case 'D': // Order Delete - 19 bytes
                if (SL_EXPECT_FALSE(msg.size() < 19)) return false;
                out.type = itch_msg_type::ORDER_DELETE;
                out.order_ref = detail::read_be64(msg.data() + 11);
                return true;

            default:
                return false;
        }
    }

    /**
     * @brief Encodes an OUCH 4.2 Enter Order ('O') message into a 49-byte caller buffer.
     * @return Number of bytes written (49), or 0 if buffer is too small.
     */
    [[nodiscard]] SLAB_FORCE_INLINE std::size_t encode_ouch_enter(
        const ouch_enter_order& ord, std::span<uint8_t> out) noexcept {
        if (SL_EXPECT_FALSE(out.size() < 49)) return 0;
        std::memset(out.data(), ' ', 49);
        out[0] = static_cast<uint8_t>('O');
        std::memcpy(out.data() + 1, ord.token, 14);
        out[15] = static_cast<uint8_t>((ord.side == side_t::BUY) ? 'B' : 'S');
        detail::write_be32(out.data() + 16, ord.shares);
        std::memcpy(out.data() + 20, ord.stock, 8);
        detail::write_be32(out.data() + 28, ord.price);
        detail::write_be32(out.data() + 32, ord.tif);
        // Bytes 36..48: Firm/Display/Capacity/ISO/MinQty/CrossType/CustomerType (zero/default-filled)
        std::memset(out.data() + 36, 0, 13);
        return 49;
    }

    /**
     * @brief Encodes an OUCH 4.2 Cancel Order ('X') message into a 19-byte caller buffer.
     */
    [[nodiscard]] SLAB_FORCE_INLINE std::size_t encode_ouch_cancel(
        const char token[14], uint32_t new_shares, std::span<uint8_t> out) noexcept {
        if (SL_EXPECT_FALSE(out.size() < 19)) return 0;
        out[0] = static_cast<uint8_t>('X');
        std::memcpy(out.data() + 1, token, 14);
        detail::write_be32(out.data() + 15, new_shares);
        return 19;
    }

} // namespace slabflux::hft
