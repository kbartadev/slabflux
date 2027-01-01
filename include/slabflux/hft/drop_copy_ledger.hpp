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
 * @file drop_copy_ledger.hpp
 * @brief Zero-allocation immutable Drop-Copy / Regulatory Audit Ring (MiFID II / CAT style).
 * @details Fixed 64-byte cache-aligned audit records with monotonic sequence numbers,
 * caller-supplied hardware/monotonic timestamps, risk decision codes, and FNV-1a integrity tags.
 */

#pragma once

#include <array>
#include <cstdint>
#include <cstring>

#include "slabflux/core/hot_path_alignment.hpp"
#include "slabflux/hft/limit_order_book.hpp"
#include "slabflux/hft/pre_trade_risk.hpp"

namespace slabflux::hft {

    struct alignas(64) audit_record {
        uint64_t seq_num{0};
        uint64_t timestamp_ns{0};
        uint64_t order_id{0};
        int64_t  price{0};
        uint32_t qty{0};
        side_t   side{side_t::BUY};
        risk_reject_reason risk_code{risk_reject_reason::ACCEPTED};
        uint16_t flags{0};
        char     symbol[8]{};
        uint32_t integrity_hash{0};
        uint32_t reserved{0};
        uint64_t pad{0};
    };
    static_assert(sizeof(audit_record) == 64, "audit_record must fit in a single 64B cache line");

    [[nodiscard]] SLAB_FORCE_INLINE uint32_t compute_audit_hash(const audit_record& rec) noexcept {
        // Hash first 48 bytes (all payload fields before integrity_hash).
        const auto* p = reinterpret_cast<const uint8_t*>(&rec);
        uint32_t h = 2166136261u;
        for (std::size_t i = 0; i < 48; ++i) {
            h ^= p[i];
            h *= 16777619u;
        }
        return h;
    }

    /**
     * @brief Fixed-capacity immutable circular audit ledger for drop-copy & post-trade replay.
     */
    template <std::size_t Capacity = 4096>
    class alignas(64) drop_copy_ledger {
        static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of 2");
        static constexpr std::size_t MASK = Capacity - 1;

        std::array<audit_record, Capacity> ring_{};
        uint64_t next_seq_{1};

    public:
        drop_copy_ledger() noexcept = default;

        SLAB_FORCE_INLINE uint64_t record(
            uint64_t timestamp_ns,
            uint64_t order_id,
            const char symbol[8],
            side_t side,
            int64_t price,
            uint32_t qty,
            risk_reject_reason risk_code,
            uint16_t flags = 0) noexcept {

            const uint64_t seq = next_seq_++;
            audit_record& slot = ring_[seq & MASK];
            slot = {};
            slot.seq_num = seq;
            slot.timestamp_ns = timestamp_ns;
            slot.order_id = order_id;
            slot.price = price;
            slot.qty = qty;
            slot.side = side;
            slot.risk_code = risk_code;
            slot.flags = flags;
            if (symbol) std::memcpy(slot.symbol, symbol, 8);
            slot.integrity_hash = compute_audit_hash(slot);
            return seq;
        }

        [[nodiscard]] SLAB_FORCE_INLINE const audit_record* get(uint64_t seq) const noexcept {
            if (seq == 0 || seq >= next_seq_) return nullptr;
            if (next_seq_ - seq > Capacity) return nullptr;
            return &ring_[seq & MASK];
        }

        [[nodiscard]] SLAB_FORCE_INLINE bool verify_record(uint64_t seq) const noexcept {
            const audit_record* r = get(seq);
            if (!r) return false;
            return r->seq_num == seq && r->integrity_hash == compute_audit_hash(*r);
        }

        [[nodiscard]] SLAB_FORCE_INLINE uint64_t count() const noexcept {
            return next_seq_ - 1;
        }
    };

} // namespace slabflux::hft
