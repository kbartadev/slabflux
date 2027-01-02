# SlabFlux Sys: Config Bridge ([`slabflux/sys/config_bridge.hpp`](../../../include/slabflux/sys/config_bridge.hpp))

## 1. Architectural Overview
Namespace: `slabflux::sys`

Guarding live configuration reads on a hot compute thread with `std::mutex` or `std::shared_mutex` introduces lock contention and unpredictable blocking when a control-plane thread reloads parameters, whereas `std::shared_ptr` swaps add atomic reference-count overhead and heap-allocation risk.

`config_bridge<ConfigT>` implements a double-buffered, single-writer / wait-free-reader handoff using `acquire`/`release` atomic index flips (`active_index_`) between an active slot and a staging slot. It bridges the non-deterministic control plane (`update()`) and the deterministic compute thread (`get()`) for zero-lock, zero-allocation live parameter updates.

## 2. Data Structures, Memory Layout & Alignment
### `template<typename ConfigT> class config_bridge`
- `ConfigT buffers_[2];` — Double-buffered configuration storage (active slot and staging/inactive slot).
- `std::atomic<uint32_t> active_index_{0};` — Atomic selector (`0` or `1`) indicating which buffer is currently active for readers.

## 3. Algorithms, Concurrency & Invariants
### Single-Writer / Wait-Free Reader Protocol
- **Reader (`get()`)**: Loads `active_index_` with `std::memory_order_acquire` and returns a `const ConfigT&` to `buffers_[active_index_]`. Wait-free and `noexcept`.
- **Writer (`update(const ConfigT&)`)**:
  1. Computes `uint32_t next_index = 1 - active_index_.load();` (selecting the inactive buffer).
  2. Copies `new_config` into `buffers_[next_index]`.
  3. Atomically publishes the new buffer via `active_index_.store(next_index, std::memory_order_release)`.

### Concurrency Invariants
- The `acquire`/`release` pair on `active_index_` establishes a happens-before relationship ensuring all writes to `buffers_[next_index]` are visible to the reader before it observes the flipped index.
- Designed for a single writer (`update` is not serialized against concurrent writers).
- Readers must finish consuming the returned `const ConfigT&` before two consecutive `update()` calls cycle back and overwrite that slot.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {
    template<typename ConfigT>
    class config_bridge {
    public:
        inline const ConfigT& get() const noexcept;
        void update(const ConfigT& new_config);
    };
}
```
- `get() const noexcept` — Returns a `const ConfigT&` to the currently active configuration buffer using `memory_order_acquire`.
- `update(const ConfigT& new_config)` — Writes `new_config` to the inactive buffer and atomically flips `active_index_` using `memory_order_release`.
