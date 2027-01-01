# Foundation: Asymmetric Dispersion Queue ([`slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp))

## 1. Theoretical & Hardware Foundation
Multi-Producer Single-Consumer (MPSC) queues can exploit the asymmetry between multiple concurrent writers and a single exclusive reader:

- **Zero-CAS Consumer Path**: Because only one consumer thread ever drains the queue and producers only transition a slot from `nullptr` to a non-null `T*`, the consumer does not need an atomic Read-Modify-Write (`LOCK CMPXCHG`) instruction to claim an item. A `load(std::memory_order_acquire)` followed by `store(nullptr, std::memory_order_release)` suffices, avoiding Read-For-Ownership (RFO) bus lock overhead on the consumer side.
- **Spatial Dispersion to Mitigate False Sharing**: Central head/tail indices create cache-line bouncing across producer cores. Organizing slots into cache-line-aligned rows (`alignas(CACHE_LINE_SIZE)`) and hashing each producer thread's ID to a starting row disperses concurrent `compare_exchange_strong` attempts across physically distinct cache lines.
- **Wait-Free Bounded Push Without CAS-Retry Loops**: If a `compare_exchange_strong` fails because a slot is already occupied, the producer does not spin on the same slot. Instead, it immediately advances to the next column (and wraps to the next row if a row is saturated), guaranteeing bounded completion in at most `ROWS * COLS` steps.
- **Branchless Index Wrap-Around**: Column index wrap-around uses conditional subtraction (`if (col >= COLS) col -= COLS`) rather than integer modulo division (`%`), avoiding `DIV` instruction latency.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::asymmetric_dispersion_queue<T, CapacityRows = 256>`:
    - `COLS = CACHE_LINE_SIZE / sizeof(std::atomic<T*>)`, `ROWS = CapacityRows`.
    - `struct alignas(CACHE_LINE_SIZE) cache_row`: holds `std::atomic<T*> slots[COLS]` initialized to `nullptr` (`std::memory_order_relaxed`); `cache_row matrix_[ROWS]` isolates rows onto separate cache lines.
    - `producer_seed()`: hashes `std::this_thread::get_id()` with bit-mixing shifts (`>> 12`, `<< 25`, `>> 27`).
    - Non-atomic consumer cursors `c_row_`, `c_col_` (safe under the single-consumer invariant).
    - `push(T* payload)`: uses `thread_local` `p_row` (`producer_seed() % ROWS`) and `p_col`; scans `ROWS * COLS` slots with `compare_exchange_strong(expected_empty, payload, std::memory_order_release, std::memory_order_relaxed)`. Returns `false` if all slots are full.
    - `pop()`: scans `ROWS * COLS` slots from `(c_row_, c_col_)` using `load(std::memory_order_acquire)` and, on non-null `item`, clears the slot via `store(nullptr, std::memory_order_release)`. Returns `nullptr` if empty.

## 3. References
1. **Vyukov, D.** (2012). *Intrusive MPSC node-based queue*. 1024cores.net.
2. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*.
