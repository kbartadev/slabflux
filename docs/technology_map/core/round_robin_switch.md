# SlabFlux Core: Round-Robin Switch ([`round_robin_switch.hpp`](../../../include/slabflux/bridge/round_robin_switch.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Distributing work across multiple downstream worker queues with mutexes or shared atomic indices introduces lock contention and cache-line bouncing, while naive modulo-based round-robin dispatch incurs integer division latency and stalls the pipeline if the next target queue is temporarily full.
- **What It Is For & Where It Fits:** `slabflux::bridge::round_robin_switch<T, NumOutputs>` is a deterministic, zero-copy fan-out load balancer in `slabflux::bridge`. It type-erases up to `NumOutputs` downstream conduits (typically `slabflux::core::spsc_conduit` instances exposing `try_push(T*)`) into function-pointer slots and routes `T*` pointers using conditional index wrapping, automatically skipping full or unbound outputs in a single `route()` call. Engineers use it on single-producer dispatch paths to balance pointer traffic across worker conduits without blocking.

## 1. Architectural Overview
`slabflux::bridge::round_robin_switch<T, NumOutputs>` is a deterministic Fan-Out load balancer in `slabflux::bridge`. It distributes raw `T*` payload pointers across up to `NumOutputs` downstream conduits in O(1) amortized time without dereferencing the payload.

By type-erasing heterogeneous output conduits into function-pointer slots and rotating a local cursor, the switch avoids atomic contention and naturally routes around saturated downstream queues.

## 2. Data Structures, Memory Layout & Alignment
```cpp
template <typename T, std::size_t NumOutputs>
class alignas(64) round_robin_switch {
private:
    struct slot {
        void* conduit_ptr;
        bool (*push_fn)(void*, T*);
    };

    slot outputs_[NumOutputs]{};
    alignas(64) std::size_t next_{0};
};
```

- **Class Alignment (`alignas(64)`)**: Aligns the switch instance to a 64-byte cache-line boundary.
- **`slot`**: 16-byte type-erased binding containing:
  - `conduit_ptr`: Opaque pointer to the downstream conduit instance.
  - `push_fn`: Stateless function pointer invoking `static_cast<Conduit*>(c)->try_push(item)`.
- **`outputs_[NumOutputs]`**: Fixed-size array of `slot` entries, zero-initialized by default.
- **`next_` (`alignas(64)`)**: Cache-line-isolated cursor storing the index of the next target conduit, preventing RFO false-sharing stalls with `outputs_`.

## 3. Algorithms, Concurrency & Invariants
### Deterministic Fan-Out & Backpressure Bypass
- `route(T* raw_ptr)` first rejects null pointers (`if (!raw_ptr) return false;`).
- Starting at `idx = next_`, it iterates up to `NumOutputs` times (`SLAB_FLAT_PATH`):
  - If `outputs_[idx].push_fn` is non-null and `outputs_[idx].push_fn(outputs_[idx].conduit_ptr, raw_ptr)` returns `true`, it updates `next_ = (idx + 1 == NumOutputs) ? 0 : idx + 1` and returns `true`.
  - Otherwise (slot unbound or downstream conduit full), it advances `idx` using conditional wrap (`if (++idx == NumOutputs) idx = 0;`) rather than integer modulo division, immediately probing the next output in the same call.
- If all `NumOutputs` slots are saturated or unbound, `route()` returns `false` without blocking or spinning, leaving `next_` unchanged.

### Concurrency & Ownership
- **Single-Producer Assumption**: `next_` is a non-atomic `std::size_t`; `route()` is intended for a single producer thread. Downstream conduits are typically `slabflux::core::spsc_conduit` instances.
- **Zero-Copy**: Operates strictly on `T*` pointers and never dereferences the payload.
- **Bounds Safety**: `bind_track` silently ignores `index >= NumOutputs`.

## 4. Public API & Signatures
```cpp
namespace slabflux::bridge {
    template <typename T, std::size_t NumOutputs>
    class alignas(64) round_robin_switch {
    public:
        template <typename Conduit>
        void bind_track(std::size_t index, Conduit& conduit) noexcept;

        SLAB_HOT bool route(T* raw_ptr) noexcept;
    };
}
```

- `bind_track(index, conduit)`: Statically binds an output conduit at `index` (if `index < NumOutputs`), generating a type-erased trampoline to `Conduit::try_push(T*)`. Marked `noexcept`.
- `route(raw_ptr)`: Annotated `SLAB_HOT` and `noexcept`. Attempts to enqueue `raw_ptr` into the next available output conduit. Returns `true` if queued, or `false` if `raw_ptr == nullptr` or all outputs are full/unbound.

## 5. Internal Dependencies
- [`slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
