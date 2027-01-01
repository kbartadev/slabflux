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
 * @file limit_order_book.hpp
 * @brief Zero-allocation fixed-capacity L2/L3 Limit Order Book.
 * @details Preallocated open-addressing order-ID index and flat price-level
 * arrays. Strict O(1) top-of-book access, add, execute, cancel, and delete
 * with zero dynamic allocation after construction.
 */

#pragma once

#include <array>
#include <cstdint>
#include <limits>

#include "slabflux/core/hot_path_alignment.hpp"

namespace slabflux::hft {

    enum class side_t : uint8_t {
        BUY  = 0,
        SELL = 1
    };

    struct top_of_book {
        int64_t  best_bid_price{0};
        uint32_t best_bid_qty{0};
        int64_t  best_ask_price{0};
        uint32_t best_ask_qty{0};
        bool     has_bid{false};
        bool     has_ask{false};
    };

    /**
     * @brief Fixed-capacity L2/L3 Limit Order Book with zero heap allocation.
     * @tparam MaxOrders Power-of-two upper bound on concurrent live orders.
     * @tparam MaxLevels Upper bound on distinct active price levels per side.
     */
    template <std::size_t MaxOrders = 4096, std::size_t MaxLevels = 1024>
    class alignas(64) limit_order_book {
        static_assert((MaxOrders & (MaxOrders - 1)) == 0, "MaxOrders must be a power of 2");
        static_assert(MaxOrders >= 16, "MaxOrders must be >= 16");
        static_assert(MaxLevels >= 4, "MaxLevels must be >= 4");

        static constexpr std::size_t ORDER_MASK = MaxOrders - 1;
        static constexpr uint32_t INVALID_IDX = std::numeric_limits<uint32_t>::max();
        static constexpr uint8_t SLOT_EMPTY     = 0;
        static constexpr uint8_t SLOT_OCCUPIED  = 1;
        static constexpr uint8_t SLOT_TOMBSTONE = 2;

        struct order_entry {
            uint64_t order_id{0};
            int64_t  price{0};
            uint32_t qty{0};
            side_t   side{side_t::BUY};
            uint8_t  state{SLOT_EMPTY};
            uint16_t pad{0};
        };

        struct price_level {
            int64_t  price{0};
            uint64_t total_qty{0};
            uint32_t order_count{0};
            bool     active{false};
        };

        std::array<order_entry, MaxOrders> orders_{};
        std::array<price_level, MaxLevels> bids_{};
        std::array<price_level, MaxLevels> asks_{};
        std::size_t live_orders_{0};
        std::size_t tombstones_{0};
        uint32_t best_bid_idx_{INVALID_IDX};
        uint32_t best_ask_idx_{INVALID_IDX};

        static SLAB_FORCE_INLINE std::size_t hash_id(uint64_t id) noexcept {
            id ^= id >> 33;
            id *= 0xff51afd7ed558ccdULL;
            id ^= id >> 33;
            return static_cast<std::size_t>(id) & ORDER_MASK;
        }

        [[nodiscard]] std::size_t find_order_slot(uint64_t id) const noexcept {
            std::size_t idx = hash_id(id);
            for (std::size_t probe = 0; probe < MaxOrders; ++probe) {
                const auto& e = orders_[idx];
                if (e.state == SLOT_EMPTY) return MaxOrders;
                if (e.state == SLOT_OCCUPIED && e.order_id == id) return idx;
                idx = (idx + 1) & ORDER_MASK;
            }
            return MaxOrders;
        }

        [[nodiscard]] std::size_t find_insert_slot(uint64_t id) const noexcept {
            std::size_t idx = hash_id(id);
            std::size_t first_tomb = MaxOrders;
            for (std::size_t probe = 0; probe < MaxOrders; ++probe) {
                const auto& e = orders_[idx];
                if (e.state == SLOT_OCCUPIED && e.order_id == id) return MaxOrders; // duplicate ID
                if (e.state == SLOT_TOMBSTONE && first_tomb == MaxOrders) first_tomb = idx;
                if (e.state == SLOT_EMPTY) return (first_tomb != MaxOrders) ? first_tomb : idx;
                idx = (idx + 1) & ORDER_MASK;
            }
            return first_tomb;
        }

        void recompute_best_bid() noexcept {
            best_bid_idx_ = INVALID_IDX;
            int64_t best_px = std::numeric_limits<int64_t>::min();
            for (uint32_t i = 0; i < MaxLevels; ++i) {
                if (bids_[i].active && bids_[i].price > best_px) {
                    best_px = bids_[i].price;
                    best_bid_idx_ = i;
                }
            }
        }

        void recompute_best_ask() noexcept {
            best_ask_idx_ = INVALID_IDX;
            int64_t best_px = std::numeric_limits<int64_t>::max();
            for (uint32_t i = 0; i < MaxLevels; ++i) {
                if (asks_[i].active && asks_[i].price < best_px) {
                    best_px = asks_[i].price;
                    best_ask_idx_ = i;
                }
            }
        }

        bool add_to_level(side_t side, int64_t price, uint32_t qty) noexcept {
            auto& levels = (side == side_t::BUY) ? bids_ : asks_;
            uint32_t free_idx = INVALID_IDX;
            for (uint32_t i = 0; i < MaxLevels; ++i) {
                if (levels[i].active && levels[i].price == price) {
                    levels[i].total_qty += qty;
                    ++levels[i].order_count;
                    return true;
                }
                if (!levels[i].active && free_idx == INVALID_IDX) free_idx = i;
            }
            if (free_idx == INVALID_IDX) return false;
            levels[free_idx] = {price, qty, 1u, true};
            if (side == side_t::BUY) {
                if (best_bid_idx_ == INVALID_IDX || price > bids_[best_bid_idx_].price) {
                    best_bid_idx_ = free_idx;
                }
            } else {
                if (best_ask_idx_ == INVALID_IDX || price < asks_[best_ask_idx_].price) {
                    best_ask_idx_ = free_idx;
                }
            }
            return true;
        }

        void remove_from_level(side_t side, int64_t price, uint32_t qty, bool closed_order) noexcept {
            auto& levels = (side == side_t::BUY) ? bids_ : asks_;
            for (uint32_t i = 0; i < MaxLevels; ++i) {
                if (levels[i].active && levels[i].price == price) {
                    levels[i].total_qty = (levels[i].total_qty >= qty) ? (levels[i].total_qty - qty) : 0;
                    if (closed_order && levels[i].order_count > 0) --levels[i].order_count;
                    if (levels[i].total_qty == 0 || levels[i].order_count == 0) {
                        levels[i] = {};
                        if (side == side_t::BUY && best_bid_idx_ == i) recompute_best_bid();
                        if (side == side_t::SELL && best_ask_idx_ == i) recompute_best_ask();
                    }
                    return;
                }
            }
        }

    public:
        limit_order_book() noexcept = default;

        SLAB_FORCE_INLINE void clear() noexcept {
            orders_.fill({});
            bids_.fill({});
            asks_.fill({});
            live_orders_ = 0;
            tombstones_ = 0;
            best_bid_idx_ = INVALID_IDX;
            best_ask_idx_ = INVALID_IDX;
        }

        [[nodiscard]] bool add_order(uint64_t order_id, side_t side, int64_t price, uint32_t qty) noexcept {
            if (qty == 0 || price <= 0 || live_orders_ >= MaxOrders) [[unlikely]] return false;
            std::size_t slot = find_insert_slot(order_id);
            if (slot == MaxOrders) [[unlikely]] return false;
            if (!add_to_level(side, price, qty)) [[unlikely]] return false;

            if (orders_[slot].state == SLOT_TOMBSTONE && tombstones_ > 0) --tombstones_;
            orders_[slot] = {order_id, price, qty, side, SLOT_OCCUPIED, 0};
            ++live_orders_;
            return true;
        }

        [[nodiscard]] bool execute_order(uint64_t order_id, uint32_t exec_qty) noexcept {
            if (exec_qty == 0) [[unlikely]] return false;
            std::size_t slot = find_order_slot(order_id);
            if (slot == MaxOrders) [[unlikely]] return false;

            auto& o = orders_[slot];
            uint32_t filled = (exec_qty < o.qty) ? exec_qty : o.qty;
            o.qty -= filled;
            const bool closed = (o.qty == 0);
            remove_from_level(o.side, o.price, filled, closed);
            if (closed) {
                o.state = SLOT_TOMBSTONE;
                ++tombstones_;
                --live_orders_;
            }
            return true;
        }

        [[nodiscard]] bool cancel_order(uint64_t order_id, uint32_t cancel_qty) noexcept {
            return execute_order(order_id, cancel_qty);
        }

        [[nodiscard]] bool delete_order(uint64_t order_id) noexcept {
            std::size_t slot = find_order_slot(order_id);
            if (slot == MaxOrders) [[unlikely]] return false;
            auto& o = orders_[slot];
            remove_from_level(o.side, o.price, o.qty, true);
            o.state = SLOT_TOMBSTONE;
            ++tombstones_;
            --live_orders_;
            return true;
        }

        [[nodiscard]] SLAB_FORCE_INLINE top_of_book bbo() const noexcept {
            top_of_book res{};
            if (best_bid_idx_ != INVALID_IDX) {
                res.has_bid = true;
                res.best_bid_price = bids_[best_bid_idx_].price;
                res.best_bid_qty = static_cast<uint32_t>(bids_[best_bid_idx_].total_qty);
            }
            if (best_ask_idx_ != INVALID_IDX) {
                res.has_ask = true;
                res.best_ask_price = asks_[best_ask_idx_].price;
                res.best_ask_qty = static_cast<uint32_t>(asks_[best_ask_idx_].total_qty);
            }
            return res;
        }

        [[nodiscard]] SLAB_FORCE_INLINE std::size_t order_count() const noexcept { return live_orders_; }
        [[nodiscard]] SLAB_FORCE_INLINE bool is_crossed() const noexcept {
            return best_bid_idx_ != INVALID_IDX && best_ask_idx_ != INVALID_IDX &&
                   bids_[best_bid_idx_].price >= asks_[best_ask_idx_].price;
        }
    };

} // namespace slabflux::hft
