# SlabFlux HFT: Limit Order Book ([`slabflux/hft/limit_order_book.hpp`](../../../include/slabflux/hft/limit_order_book.hpp))

## 1. Architectural Overview
Namespace: `slabflux::hft`

Naive limit order books built on `std::map`, `std::unordered_map`, or pointer-linked node pools suffer from per-order heap allocations, tree rotations, and scattered memory accesses that cause L1/L2 cache misses and unpredictable latency spikes during market bursts.

`limit_order_book` is a fixed-capacity, zero-allocation L2/L3 order book in `slabflux::hft` backed by a power-of-two open-addressing `order_entry` hash table, flat `bids_`/`asks_` `price_level` arrays, and cached `best_bid_idx_`/`best_ask_idx_` indices. Upstream market-data decoders (such as `itch_ouch_codec.hpp`) drive `add_order`, `execute_order`, `cancel_order`, and `delete_order`, while downstream pricing, risk, and strategy logic query `bbo()` and `is_crossed()` in $O(1)$.

- **Execution & Memory Contract:** Zero heap allocation, `noexcept` on all operations, compile-time bounded storage (`MaxOrders`, `MaxLevels`), `alignas(64)`.
- **Concurrency Model:** Single-writer / single-threaded ownership (no internal locks or atomics); serialize access to a single strategy or market-data core.
- **Worst-Case Complexity:** `bbo()`, `order_count()`, and `is_crossed()` are $O(1)$. `add_order()`, `execute_order()`, `cancel_order()`, and `delete_order()` perform linear-probe hash lookup ($O(1)$ expected, bounded by `MaxOrders`) and linear price-level scan ($O(\text{MaxLevels})$) when creating a new level or recomputing the BBO after the best level empties. Repeated insert/delete cycles accumulate tombstones in `orders_` until `clear()` is called.

## 2. Data Structures, Memory Layout & Alignment

### `enum class side_t : uint8_t`
- `BUY = 0`
- `SELL = 1`

### `struct top_of_book`
| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `best_bid_price` | `int64_t` | `0` | Highest active bid price |
| `best_bid_qty` | `uint32_t` | `0` | Aggregate quantity at best bid |
| `best_ask_price` | `int64_t` | `0` | Lowest active ask price |
| `best_ask_qty` | `uint32_t` | `0` | Aggregate quantity at best ask |
| `has_bid` | `bool` | `false` | True if at least one active bid level exists |
| `has_ask` | `bool` | `false` | True if at least one active ask level exists |

### `template <std::size_t MaxOrders = 4096, std::size_t MaxLevels = 1024> class alignas(64) limit_order_book`
- **Compile-time constraints**:
  - `(MaxOrders & (MaxOrders - 1)) == 0` (must be a power of 2)
  - `MaxOrders >= 16`
  - `MaxLevels >= 4`
- **Alignment**: `alignas(64)`.
- **Internal types & storage**:
  - `order_entry`: `{ uint64_t order_id, int64_t price, uint32_t qty, side_t side, uint8_t state, uint16_t pad }`. `state` is one of `SLOT_EMPTY (0)`, `SLOT_OCCUPIED (1)`, or `SLOT_TOMBSTONE (2)`.
  - `price_level`: `{ int64_t price, uint64_t total_qty, uint32_t order_count, bool active }`.
  - `std::array<order_entry, MaxOrders> orders_{}`: Open-addressing hash table indexed by `order_id`.
  - `std::array<price_level, MaxLevels> bids_{}`, `asks_{}`: Flat arrays of active price levels per side.
  - `live_orders_`, `tombstones_`, `best_bid_idx_`, `best_ask_idx_` (initialized to `INVALID_IDX = std::numeric_limits<uint32_t>::max()`).

## 3. Algorithms & Invariants
- **Order-ID Hashing & Open Addressing**:
  - `hash_id(id)` applies a MurmurHash3-style 64-bit finalizer (`id ^= id >> 33; id *= 0xff51afd7ed558ccdULL; id ^= id >> 33;`) masked with `ORDER_MASK = MaxOrders - 1`.
  - Linear probing resolves collisions. `find_insert_slot(id)` rejects duplicate live `order_id`s and reuses the first `SLOT_TOMBSTONE` encountered along the probe chain when inserting.
- **Order Validation (`add_order`)**: Rejects `qty == 0`, `price <= 0`, `live_orders_ >= MaxOrders`, duplicate `order_id`, or full price-level array (`MaxLevels` exhausted).
- **Execution, Cancel & Delete**:
  - `execute_order(order_id, exec_qty)` clamps `filled = min(exec_qty, o.qty)` and decrements both `o.qty` and the corresponding `price_level::total_qty`. If `o.qty` reaches `0`, the order slot transitions to `SLOT_TOMBSTONE`, `live_orders_` is decremented, and `order_count` on the level is decremented.
  - `cancel_order(order_id, cancel_qty)` delegates directly to `execute_order(order_id, cancel_qty)`.
  - `delete_order(order_id)` removes the full remaining `o.qty`, decrements `order_count`, and tombstones the slot.
- **Top-of-Book Maintenance**:
  - Adding a new price level updates `best_bid_idx_` (if `price > best`) or `best_ask_idx_` (if `price < best`) in $O(1)$.
  - Removing the last order/quantity from the current best bid or best ask level triggers `recompute_best_bid()` or `recompute_best_ask()`, scanning `MaxLevels` to find the next extreme price.
  - `bbo()` reads `bids_[best_bid_idx_]` and `asks_[best_ask_idx_]` directly in $O(1)$.
  - `is_crossed()` returns `true` when both sides are present and `best_bid >= best_ask`.

## 4. Public API & Signatures

```cpp
namespace slabflux::hft {

    enum class side_t : uint8_t { BUY = 0, SELL = 1 };
    struct top_of_book { /* ... */ };

    template <std::size_t MaxOrders = 4096, std::size_t MaxLevels = 1024>
    class alignas(64) limit_order_book {
    public:
        limit_order_book() noexcept = default;

        SLAB_FORCE_INLINE void clear() noexcept;

        [[nodiscard]] bool add_order(uint64_t order_id, side_t side, int64_t price, uint32_t qty) noexcept;
        [[nodiscard]] bool execute_order(uint64_t order_id, uint32_t exec_qty) noexcept;
        [[nodiscard]] bool cancel_order(uint64_t order_id, uint32_t cancel_qty) noexcept;
        [[nodiscard]] bool delete_order(uint64_t order_id) noexcept;

        [[nodiscard]] SLAB_FORCE_INLINE top_of_book bbo() const noexcept;
        [[nodiscard]] SLAB_FORCE_INLINE std::size_t order_count() const noexcept;
        [[nodiscard]] SLAB_FORCE_INLINE bool is_crossed() const noexcept;
    };

}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — `SLAB_FORCE_INLINE`
