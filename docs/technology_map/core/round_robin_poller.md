# SlabFlux Core: Round-Robin Poller ([`round_robin_poller.hpp`](../../../include/slabflux/bridge/round_robin_poller.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Polling multiple upstream queues using blocking OS demultiplexers (`epoll`, `select`) introduces syscall and kernel-scheduling overhead, while naive priority-ordered polling starves lower-indexed sources when an earlier source stays saturated. Using virtual-dispatch interfaces for heterogeneous conduits adds indirect-call overhead, and sharing a mutable poll cursor on the same cache line as the input table causes Read-For-Ownership (RFO) false-sharing stalls.
- **What It Is For & Where It Fits:** `slabflux::bridge::round_robin_poller<T, NumInputs>` is a non-blocking, fair-share fan-in multiplexer in `slabflux::bridge`. It type-erases heterogeneous upstream conduits (exposing `try_pop(T*&)`) into fixed function-pointer slots and rotates a cache-line-isolated cursor (`next_`) across `NumInputs` without division or copying `T`. Engineers use it on single-consumer hot paths that must drain multiple upstream conduits fairly without starvation.

## 1. Architectural Overview
`slabflux::bridge::round_robin_poller<T, NumInputs>` is a fair-share Fan-In multiplexer in `slabflux::bridge`. It aggregates up to `NumInputs` upstream conduits into a single consumer stream while preventing source starvation.

Rather than using blocking OS demultiplexers (`epoll`, `select`), the poller type-erases heterogeneous conduit types into lightweight function-pointer slots and polls them in a rotating round-robin order, transferring raw `T*` payload pointers without copying.

## 2. Data Structures, Memory Layout & Alignment
```cpp
template <typename T, std::size_t NumInputs>
class alignas(64) round_robin_poller {
    struct slot {
        void* conduit_ptr;
        bool (*pop_fn)(void*, T*&);
    };

    slot inputs_[NumInputs]{};
    alignas(64) std::size_t next_{0};
};
```

- **Class Alignment (`alignas(64)`)**: Aligns the poller instance to a 64-byte cache-line boundary.
- **`slot`**: 16-byte type-erased binding containing:
  - `conduit_ptr`: Opaque pointer to the bound conduit instance.
  - `pop_fn`: Stateless function pointer invoking `static_cast<Conduit*>(c)->try_pop(out)`.
- **`inputs_[NumInputs]`**: Fixed-size array of `slot` entries, zero-initialized by default (`conduit_ptr = nullptr`, `pop_fn = nullptr`).
- **`next_` (`alignas(64)`)**: Cache-line-isolated cursor tracking the starting index for the next `poll()` scan, preventing Read-For-Ownership (RFO) false-sharing stalls with the `inputs_` table.

## 3. Algorithms, Concurrency & Invariants
### Fair-Share Rotation & Starvation Prevention
- `poll()` starts scanning at `idx = next_` and evaluates at most `NumInputs` slots in a flat loop (`SLAB_FLAT_PATH`).
- For each slot, it checks `inputs_[idx].pop_fn && inputs_[idx].pop_fn(inputs_[idx].conduit_ptr, raw_ptr)`.
- On the first successful pop (`[[likely]]`), `next_` is advanced to `(idx + 1 == NumInputs) ? 0 : idx + 1` and `raw_ptr` is returned immediately.
- If a slot is unbound (`pop_fn == nullptr`) or empty, `idx` wraps conditionally via `(idx + 1 == NumInputs) ? 0 : idx + 1` without integer division.
- If all `NumInputs` slots are empty or unbound, `poll()` returns `nullptr` and leaves `next_` unchanged, ensuring the next call resumes from the same position.

### Concurrency & Ownership
- **Single-Consumer Assumption**: `next_` is a non-atomic `std::size_t`; `poll()` is designed to be called by a single consumer thread. Thread safety of each upstream conduit depends on the bound `Conduit` type's `try_pop(T*&)` implementation (e.g., SPSC or MPMC).
- **Ownership**: Strictly transfers raw `T*` pointers from conduits to the caller; the poller never allocates, owns, or dereferences `T`.
- **Bounds Safety**: `bind_track` silently ignores `index >= NumInputs`.

## 4. Public API & Signatures
```cpp
namespace slabflux::bridge {
    template <typename T, std::size_t NumInputs>
    class alignas(64) round_robin_poller {
    public:
        round_robin_poller() = default;

        template <typename Conduit>
        void bind_track(std::size_t index, Conduit& conduit) noexcept;

        [[nodiscard]] SLAB_HOT T* poll() noexcept;
    };
}
```

- `bind_track(index, conduit)`: Statically binds `conduit` to slot `index` (if `index < NumInputs`), generating a type-erased trampoline to `Conduit::try_pop(T*&)`. Marked `noexcept`.
- `poll()`: Annotated `[[nodiscard]] SLAB_HOT` and `noexcept`. Performs at most one full rotation across `NumInputs` slots and returns the next available `T*`, or `nullptr` if all bound inputs are empty.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
