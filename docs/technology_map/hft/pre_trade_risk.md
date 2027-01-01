# SlabFlux HFT: Pre-Trade Risk Engine ([`slabflux/hft/pre_trade_risk.hpp`](../../../include/slabflux/hft/pre_trade_risk.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** Standard risk-check layers often rely on virtual dispatch, heap-allocated rule chains, mutex-protected limits, or 64-bit integer multiplication for notional checks (`price * qty`) that can silently overflow before comparison. Additionally, placing an atomic kill switch on the same cache line as mutable position or limit fields causes false sharing and cache-line invalidation stalls on every order check.
- **What It Is For & Where It Fits:** Acts as SlabFlux's deterministic, zero-allocation pre-trade risk gate prior to order submission. It sits between strategy/order-entry logic and downstream execution/ledger components (such as [`drop_copy_ledger.hpp`](../../../include/slabflux/hft/drop_copy_ledger.hpp)), consuming `side_t` from [`limit_order_book.hpp`](../../../include/slabflux/hft/limit_order_book.hpp) and updating net position via `on_fill()`. Use `pre_trade_risk` on the order-submission hot path to enforce kill-switch state, price/quantity sanity, fat-finger collars, overflow-safe 128-bit notional caps, and symmetric position limits.

## 1. Architectural Overview
Namespace: `slabflux::hft`

`pre_trade_risk` is a zero-allocation, deterministic pre-trade risk gate. It enforces an atomic kill switch, price and quantity sanity checks, fat-finger price collars, overflow-safe 128-bit maximum notional checks, and signed net position limits prior to order submission.

## 2. Data Structures, Memory Layout & Alignment

### `enum class risk_reject_reason : uint8_t`
| Enumerator | Value | Meaning |
| :--- | :--- | :--- |
| `ACCEPTED` | `0` | Order passed all risk checks |
| `KILL_SWITCH_ACTIVE` | `1` | Atomic kill switch is engaged |
| `INVALID_PRICE` | `2` | `price <= 0` |
| `INVALID_QTY` | `3` | `qty == 0` |
| `MAX_QTY_EXCEEDED` | `4` | `qty > limits_.max_order_qty` |
| `PRICE_COLLAR` | `5` | `price < limits_.min_price \|\| price > limits_.max_price` |
| `MAX_NOTIONAL` | `6` | `price * qty > limits_.max_notional` |
| `MAX_POSITION` | `7` | Projected net position exceeds `[-max_abs_position, +max_abs_position]` |

### `struct risk_limits`
| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `max_order_qty` | `uint32_t` | `10000` | Maximum allowed quantity per order |
| `min_price` | `int64_t` | `1` | Lower bound of fat-finger price collar |
| `max_price` | `int64_t` | `1000000000LL` | Upper bound of fat-finger price collar |
| `max_notional` | `uint64_t` | `100000000000ULL` | Maximum single-order notional (`price * qty`) |
| `max_abs_position` | `int64_t` | `50000` | Symmetric absolute net position limit |

### `class alignas(64) pre_trade_risk`
- **Alignment**: `alignas(64)` on the class, plus `alignas(64)` on `std::atomic<bool> kill_switch_{false}` to isolate the atomic kill switch on its own cache line and prevent false sharing with `limits_` and `net_position_`.
- **State**:
  - `risk_limits limits_{}`
  - `alignas(64) std::atomic<bool> kill_switch_{false}`
  - `int64_t net_position_{0}`

## 3. Algorithms & Invariants
- **Kill Switch Concurrency**: `trigger_kill_switch()` and `reset_kill_switch()` use `std::memory_order_release`; `is_killed()` and `check_order()` read `kill_switch_` with `std::memory_order_acquire`.
- **Deterministic Check Order (`check_order`)**: Evaluates checks in fixed short-circuit order using `SL_EXPECT_FALSE` branch hints:
  1. `KILL_SWITCH_ACTIVE`
  2. `INVALID_PRICE` (`price <= 0`)
  3. `INVALID_QTY` (`qty == 0`)
  4. `MAX_QTY_EXCEEDED` (`qty > limits_.max_order_qty`)
  5. `PRICE_COLLAR` (`price < limits_.min_price || price > limits_.max_price`)
  6. `MAX_NOTIONAL`: computes `static_cast<__uint128_t>(price) * static_cast<__uint128_t>(qty)` to avoid 64-bit multiplication overflow before comparing against `limits_.max_notional`.
  7. `MAX_POSITION`: computes `projected = net_position_ + (BUY ? +qty : -qty)` and rejects if `projected > limits_.max_abs_position || projected < -limits_.max_abs_position`.
- **Position Tracking (`on_fill`)**: Increments `net_position_` by `qty` for `side_t::BUY` and decrements by `qty` for `side_t::SELL`.

## 4. Public API & Signatures

```cpp
namespace slabflux::hft {

    enum class risk_reject_reason : uint8_t { /* ... */ };
    struct risk_limits { /* ... */ };

    class alignas(64) pre_trade_risk {
    public:
        explicit pre_trade_risk(const risk_limits& limits = {}) noexcept;

        SLAB_FORCE_INLINE void trigger_kill_switch() noexcept;
        SLAB_FORCE_INLINE void reset_kill_switch() noexcept;
        [[nodiscard]] SLAB_FORCE_INLINE bool is_killed() const noexcept;

        SLAB_FORCE_INLINE void on_fill(side_t side, uint32_t qty) noexcept;
        [[nodiscard]] SLAB_FORCE_INLINE int64_t net_position() const noexcept;

        [[nodiscard]] SLAB_FORCE_INLINE risk_reject_reason check_order(
            side_t side, int64_t price, uint32_t qty) const noexcept;
    };

}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — `SLAB_FORCE_INLINE`, `SL_EXPECT_FALSE`
- [`slabflux/hft/limit_order_book.hpp`](../../../include/slabflux/hft/limit_order_book.hpp) — `side_t`
