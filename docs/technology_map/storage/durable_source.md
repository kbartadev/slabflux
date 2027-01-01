# SlabFlux Storage: Durable Source ([`slabflux/storage/durable_source.hpp`](../../../include/slabflux/storage/durable_source.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Naive log replay readers allocate temporary event objects on the heap, deserialize byte streams into domain structs, and rely on shared file-descriptor cursors that can drift. Those allocations and copies slow down recovery and deterministic replay into lock-free conduits.
- **What It Is For & Where It Fits:** `durable_source.hpp` (`slabflux::storage`) implements a blocking replay reader intended to run on a dedicated I/O thread (`run_replay()`). It allocates uninitialized `core::POD` `Event` slots from `DomainType` (`make_uninitialized<Event>()`), reads fixed 64-byte-strided records (`journal_source_synthesis<Event>::stride`) directly into those slots via `::pread` (or `_read` on Windows), and pushes them into a downstream `TargetConduit` with cooperative `std::this_thread::yield()` backpressure.

## 1. Architectural Overview
Namespace: `slabflux::storage`

`durable_source.hpp` implements the Durable Message Broker Layer (Replay) for `slabflux::storage`: a blocking journal reader running on a dedicated I/O thread that reads persisted `core::POD` events from disk and pushes them into a downstream `TargetConduit` using pre-allocated memory from `DomainType`.

- **Role in SlabFlux**: Replays persisted event logs back into the Core execution pipeline during recovery or deterministic replay.
- **Execution & Memory Model**: Allocates uninitialized `Event` slots from `domain_.template make_uninitialized<Event>()` (zero-deserialization read directly into the target memory) and traverses the log file in 64-byte-aligned strides (`journal_source_synthesis<Event>::stride`).
- **Concurrency Model**: Designed to run `run_replay()` on a dedicated I/O thread, applying cooperative backpressure (`std::this_thread::yield()`) when either `DomainType` memory is exhausted or `TargetConduit` is full. `stop()` sets `is_running_ = false` to terminate the replay loop.

## 2. Data Structures, Memory Layout & Alignment
- `template <typename T> struct journal_source_synthesis`:
  - `static constexpr std::size_t stride = (sizeof(T) + 63) & ~std::size_t(63)` — rounds `sizeof(T)` up to the nearest 64-byte cache-line boundary.
- `template <typename DomainType, typename TargetConduit, core::POD Event> class durable_source`:
  - Compile-time invariant: `static_assert(journal_source_synthesis<Event>::stride >= sizeof(Event), "Structural Breach: Stride underflow")`.
  - `DomainType& domain_` — memory domain providing pre-allocated `Event` handles via `make_uninitialized<Event>()`.
  - `TargetConduit& conduit_` — downstream conduit accepting `conduit_.push(std::move(ev))`.
  - `int fd_{-1}` — file descriptor opened read-only (`OS_O_RDONLY | OS_O_BINARY`).
  - `bool is_running_{false}` — loop control flag.
  - `static constexpr size_t STRIDE = journal_source_synthesis<Event>::stride` — physical file offset increment per record.

## 3. Algorithms, Concurrency & Invariants
- **Initialization & Cleanup**:
  - Constructor opens `filepath` with `OS_OPEN(filepath, OS_O_RDONLY | OS_O_BINARY)`. On failure (`fd_ == -1`), logs to `std::cerr` without throwing.
  - Destructor closes `fd_` via `OS_CLOSE(fd_)` if `fd_ != -1`.
- **Replay Loop (`run_replay`)**:
  - Returns immediately if `fd_ == -1`. Sets `is_running_ = true` and `current_offset = 0`.
  - On each iteration while `is_running_`:
    1. **Gate Priming**: Requests `auto ev = domain_.template make_uninitialized<Event>()`. If null/falsy, yields (`std::this_thread::yield()`) and retries.
    2. **Positioned Read**: Reads `sizeof(Event)` bytes directly into `reinterpret_cast<char*>(ev.get())` using `::pread(fd_, raw_buffer, sizeof(Event), current_offset)` on POSIX (or `_read` on `_WIN32`).
    3. **Dispatch / Termination**:
       - If `bytes_read == sizeof(Event)`: spins with `std::this_thread::yield()` until `conduit_.push(std::move(ev))` succeeds or `is_running_` becomes `false`, then advances `current_offset += STRIDE`.
       - If `bytes_read == 0` (EOF): logs completion to `std::cout` and breaks.
       - Otherwise (partial read or I/O error): logs error to `std::cerr` and breaks.
  - Resets `is_running_ = false` on exit.
- **Invariants**:
  - `Event` must satisfy the `core::POD` concept.
  - On POSIX, `::pread` prevents file-descriptor cursor drift and advances by `STRIDE` (64-byte aligned), which must match the writer's stride for records to align.

## 4. Public API & Signatures
```cpp
namespace slabflux::storage {

template <typename T>
struct journal_source_synthesis {
    static constexpr std::size_t stride = (sizeof(T) + 63) & ~std::size_t(63);
};

template <typename DomainType, typename TargetConduit, core::POD Event>
class durable_source {
public:
    durable_source(DomainType& domain, TargetConduit& conduit, const char* filepath);
    ~durable_source();

    void run_replay() noexcept;
    void stop() noexcept;
};

} // namespace slabflux::storage
```

## 5. Internal Dependencies
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp)
