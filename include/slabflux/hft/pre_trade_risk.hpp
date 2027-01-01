/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 * @file pre_trade_risk.hpp
 * @brief Zero-allocation deterministic Pre-Trade Risk Engine.
 * @details Atomic kill switch, fat-finger price collar, max order size,
 * max notional value (overflow-safe 128-bit check), and net/gross position limits.
 */

#pragma once

#include <atomic>
#include <cstdint>

#include "slabflux/core/hot_path_alignment.hpp"
#include "slabflux/hft/limit_order_book.hpp"

namespace slabflux::hft {

    enum class risk_reject_reason : uint8_t {
        ACCEPTED           = 0,
        KILL_SWITCH_ACTIVE = 1,
        INVALID_PRICE      = 2,
        INVALID_QTY        = 3,
        MAX_QTY_EXCEEDED   = 4,
        PRICE_COLLAR       = 5,
        MAX_NOTIONAL       = 6,
        MAX_POSITION       = 7
    };

    struct risk_limits {
        uint32_t max_order_qty{10000};
        int64_t  min_price{1};
        int64_t  max_price{1000000000LL};
        uint64_t max_notional{100000000000ULL};
        int64_t  max_abs_position{50000};
    };

    class alignas(64) pre_trade_risk {
        risk_limits limits_{};
        alignas(64) std::atomic<bool> kill_switch_{false};
        int64_t net_position_{0};

    public:
        explicit pre_trade_risk(const risk_limits& limits = {}) noexcept
            : limits_(limits) {}

        SLAB_FORCE_INLINE void trigger_kill_switch() noexcept {
            kill_switch_.store(true, std::memory_order_release);
        }

        SLAB_FORCE_INLINE void reset_kill_switch() noexcept {
            kill_switch_.store(false, std::memory_order_release);
        }

        [[nodiscard]] SLAB_FORCE_INLINE bool is_killed() const noexcept {
            return kill_switch_.load(std::memory_order_acquire);
        }

        SLAB_FORCE_INLINE void on_fill(side_t side, uint32_t qty) noexcept {
            net_position_ += (side == side_t::BUY)
                ? static_cast<int64_t>(qty)
                : -static_cast<int64_t>(qty);
        }

        [[nodiscard]] SLAB_FORCE_INLINE int64_t net_position() const noexcept {
            return net_position_;
        }

        [[nodiscard]] SLAB_FORCE_INLINE risk_reject_reason check_order(
            side_t side, int64_t price, uint32_t qty) const noexcept {

            if (SL_EXPECT_FALSE(kill_switch_.load(std::memory_order_acquire))) {
                return risk_reject_reason::KILL_SWITCH_ACTIVE;
            }
            if (SL_EXPECT_FALSE(price <= 0)) {
                return risk_reject_reason::INVALID_PRICE;
            }
            if (SL_EXPECT_FALSE(qty == 0)) {
                return risk_reject_reason::INVALID_QTY;
            }
            if (SL_EXPECT_FALSE(qty > limits_.max_order_qty)) {
                return risk_reject_reason::MAX_QTY_EXCEEDED;
            }
            if (SL_EXPECT_FALSE(price < limits_.min_price || price > limits_.max_price)) {
                return risk_reject_reason::PRICE_COLLAR;
            }
            const __uint128_t notional = static_cast<__uint128_t>(price) * static_cast<__uint128_t>(qty);
            if (SL_EXPECT_FALSE(notional > static_cast<__uint128_t>(limits_.max_notional))) {
                return risk_reject_reason::MAX_NOTIONAL;
            }
            const int64_t projected = net_position_ + ((side == side_t::BUY)
                ? static_cast<int64_t>(qty)
                : -static_cast<int64_t>(qty));
            if (SL_EXPECT_FALSE(projected > limits_.max_abs_position || projected < -limits_.max_abs_position)) {
                return risk_reject_reason::MAX_POSITION;
            }
            return risk_reject_reason::ACCEPTED;
        }
    };

} // namespace slabflux::hft
