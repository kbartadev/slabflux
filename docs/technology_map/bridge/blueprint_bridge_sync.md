# Blueprint: bridge_sync.hpp

**Header:** [`include/slabflux/bridge/bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp)

## 1. Architectural Role
`bridge_sync.hpp` provides lock-free SPSC and MPMC data and pointer-ownership bridges (`spsc_data_bridge`, `mpmc_data_bridge`, `spsc_event_bridge`, `mpmc_event_bridge`) backed by a NUMA-local, seqlock-protected `wide_state_slab` for tear-free 1024-float snapshot reads.

## 2. Core Components & API Quick-Reference

### `slabflux::bridge::wide_state_slab`
- `alignas(64)` shared state block:
  - `alignas(64) std::atomic<uint64_t> sequence{0}` (even = unlocked, odd = write in progress).
  - `alignas(64) float positions[1024]` (initialized to `i * 0.001f`).
  - `alignas(64) std::atomic<uint64_t> last_lsn{0}`.

### `slabflux::bridge::bridge_base<ConduitType, InputType, NeedsSFence>`
- **Constructor**: Allocates `wide_state_slab` on the local NUMA node via `core::hardware_topology::allocate_on_local_node(sizeof(wide_state_slab))`.
- **`bool try_read_wide(float* SLAB_RESTRICT out_positions, uint64_t& out_lsn) const noexcept`**:
  - Seqlock reader: rejects odd `sequence`, brackets 64x `_mm512_load_ps` / `_mm512_storeu_ps` copies with `SLAB_COMPILER_BARRIER()` + `_mm_lfence()`, reads `last_lsn`, and validates `s1 == sequence.load(memory_order_acquire)`.
- **`protected SLAB_FORCE_INLINE void publish(const InputType& in, auto& logic, auto& context) noexcept`**:
  - Reserves `lsn = context.reserve_next()`, acquires the seqlock via `compare_exchange_strong` (spinning with exponential `_mm_pause()` for `retries < 32`, then `slabflux::os::futex_wait`), executes `logic.process(in, lsn, shared_state->positions)`, updates `last_lsn`, emits `_mm_sfence()` when `NeedsSFence` is `true`, releases `sequence` (`seq + 2`), and calls `slabflux::os::futex_wake`.

### Concrete Bridge Classes
- **`spsc_data_bridge<T, Size = 1024>`** (`core::spsc_conduit<T, Size>`, `NeedsSFence = true`) & **`mpmc_data_bridge<T, Size = 1024>`** (`core::mpmc_conduit<T, Size>`, `NeedsSFence = false`):
  - `void send(const T& in) noexcept`, `bool try_send(const T& in) noexcept`
  - `void consume(auto& logic, auto& context) noexcept`, `bool consume_one(auto& logic, auto& context) noexcept`
- **`spsc_event_bridge<T, Size = 1024>`** (`core::spsc_conduit<T*, Size>`, `NeedsSFence = true`) & **`mpmc_event_bridge<T, Size = 1024>`** (`core::mpmc_conduit<T*, Size>`, `NeedsSFence = false`):
  - `template <typename Pool> explicit ..._event_bridge(Pool& p)` — Captures `Pool::deleter_fn` and `&p`.
  - `void send(core::scoped_ptr<T>& in) noexcept`, `bool try_send(core::scoped_ptr<T>& in) noexcept` — Releases ownership into the conduit.
  - `void consume(auto& logic, auto& context) noexcept`, `bool consume_one(auto& logic, auto& context) noexcept` — Calls `publish(*raw, logic, context)` then returns `raw` via `deleter_(pool_ctx_, raw)`.

## 3. Integration & Constraints
- **SIMD Requirement**: `try_read_wide` uses AVX-512F `_mm512_load_ps` / `_mm512_storeu_ps` over 1024 floats (`64 * 16`).
- **Pool Contract**: Event bridges require `Pool` to define a static `deleter_fn(void*, void*)`.
- **Header**: [`include/slabflux/bridge/bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp)
- **Related Docs**: [bridge_sync.md](bridge_sync.md), [foundation_bridge_sync.md](foundation_bridge_sync.md), [shared_state_slab.md](shared_state_slab.md)
