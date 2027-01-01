# SlabFlux Storage: Durable Storage ([`slabflux/storage/durable_storage.hpp`](../../../include/slabflux/storage/durable_storage.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** When replaying `O_DIRECT`-aligned log files, filesystem block-alignment requirements can leave zero-filled padding blocks interspersed with or trailing valid records. A naive sequential reader would either fail deserialization or forward spurious zeroed events into the execution pipeline.
- **What It Is For & Where It Fits:** `durable_storage.hpp` (`slabflux::storage`) provides an alternative `durable_source` template for `O_DIRECT`-padded persistent logs (mutually exclusive with `durable_source.hpp` in the same translation unit). Running `run_replay()` on a dedicated I/O thread, it allocates event slots from `DomainType` (`domain_.make()`), reads fixed-size records sequentially via `OS_READ`, filters out all-zero padding blocks, and forwards valid events into `TargetConduit` via `try_push()`.

## 1. Architectural Overview
Namespace: `slabflux::storage`

`durable_storage.hpp` provides an alternative `durable_source` template in `slabflux::storage` for the Durable Message Broker Layer (Replay). It reads fixed-size `Event` records sequentially from a persistent log file on a dedicated I/O thread, filters out zero-filled `O_DIRECT` filesystem padding blocks, and forwards valid events into a `TargetConduit` via `try_push`.

- **Role in SlabFlux**: Replays persisted event logs back into the Core execution pipeline, supporting `O_DIRECT`-padded files where trailing or alignment blocks may be all zeros.
- **Execution & Memory Model**: Allocates `Event` storage via `domain_.make()`, performs blocking sequential `OS_READ` (`::read` on POSIX, `_read` on Windows) directly into `ev.get()` with zero deserialization, and transfers ownership via `ev.release()` upon successful `conduit_.try_push(ev.get())`.
- **Concurrency Model**: Intended to run `run_replay()` on a dedicated I/O thread, yielding (`std::this_thread::yield()`) on memory pool exhaustion or conduit backpressure.

## 2. Data Structures, Memory Layout & Alignment
- `template <typename DomainType, typename TargetConduit, typename Event> class durable_source`:
  - `DomainType& domain_` — memory domain providing `Event` smart-pointer handles via `domain_.make()`.
  - `TargetConduit& conduit_` — downstream conduit exposing `try_push(Event*)`.
  - `int fd_{-1}` — read-only file descriptor (`OS_O_RDONLY | OS_O_BINARY`).
  - `bool is_running_{false}` — replay loop control flag.

## 3. Algorithms, Concurrency & Invariants
- **Initialization & Cleanup**:
  - Constructor opens `filepath` with `OS_OPEN(filepath, OS_O_RDONLY | OS_O_BINARY)`. On failure (`fd_ == -1`), prints an error to `std::cerr`.
  - Destructor closes `fd_` via `OS_CLOSE(fd_)` if `fd_ != -1`.
- **Replay Loop (`run_replay`)**:
  - Returns immediately if `fd_ == -1`. Sets `is_running_ = true` and `event_size = sizeof(Event)`.
  - On each iteration while `is_running_`:
    1. **Gate Priming**: Calls `auto ev = domain_.make()`. If `!ev`, yields (`std::this_thread::yield()`) and retries.
    2. **Sequential Read**: Calls `OS_READ(fd_, raw_buffer, event_size)`.
    3. **Full-Block Zero-Padding Guard**: When `bytes_read == event_size`, scans `words = event_size / 8` `uint64_t` words in `raw_buffer`. If every scanned word is `0` (`is_all_zero`, hinted `[[unlikely]]`), skips the record as filesystem padding and continues.
    4. **Conduit Push**: Loops while `is_running_`, calling `conduit_.try_push(ev.get())`; on success, calls `ev.release()` and breaks; otherwise yields (`std::this_thread::yield()`).
    5. **EOF / Error Handling**: Breaks on `bytes_read == 0` (EOF) or any other `bytes_read` value (partial/corrupted read).
  - Resets `is_running_ = false` on exit.
- **Invariants**:
  - Because `durable_storage.hpp` and `durable_source.hpp` both define `slabflux::storage::durable_source`, they are mutually exclusive in the same translation unit.
  - The zero-padding check inspects `sizeof(Event) / 8` 64-bit words, assuming `sizeof(Event)` is a multiple of 8 (or trailing `< 8` bytes are covered by alignment).

## 4. Public API & Signatures
```cpp
namespace slabflux::storage {

template <typename DomainType, typename TargetConduit, typename Event>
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
