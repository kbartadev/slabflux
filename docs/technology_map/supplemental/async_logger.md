# SlabFlux Supplemental: Async Logger ([`async_logger.hpp`](../../../include/slabflux/supplemental/async_logger.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Synchronous logging (`std::cout`, `printf`, or mutex-guarded loggers) forces latency-critical execution threads to perform string formatting, dynamic heap allocations, and blocking I/O syscalls under locks, causing severe tail-latency jitter and thread contention on the hot path.
- **What It Is For & Where It Fits:** `async_logger.hpp` decouples log emission from formatting and output by splitting logging into a `noexcept`, force-inlined hot-path producer (`logger_client`) that stamps and pushes fixed-size `log_event` records from a slab `Domain` into a lock-free `TargetConduit`, and a dedicated background consumer (`async_logger_node`) that resolves registered `message_id` templates and writes to `std::cout`. Use it whenever hot-path nodes need diagnostic logging without blocking or allocating.

## 1. Architectural Overview
Namespace: `slabflux::supplemental`

Standard synchronous logging (`std::cout`, `printf`, or mutex-guarded loggers) introduces blocking I/O syscalls and lock contention on latency-critical execution threads. `async_logger.hpp` decouples log emission from formatting and output by splitting logging into a hot-path producer (`logger_client`) and a background consumer (`async_logger_node`) connected via a lock-free conduit.

- **Producer (`logger_client`)**: Allocates a fixed-size `log_event` from a slab `Domain`, populates a high-resolution timestamp, `message_id`, and up to two `uint64_t` arguments, and pushes the event into `TargetConduit` with `SLAB_FORCE_INLINE` and `noexcept`.
- **Consumer (`async_logger_node`)**: Runs on a dedicated background thread, pops events from `TargetConduit`, resolves the registered format string by `message_id`, substitutes `{}` placeholders with `arg1` and `arg2`, and writes the formatted line to `std::cout`.

## 2. Data Structures, Memory Layout & Alignment
- **`struct log_event`**:
  - `uint64_t timestamp_ns`: High-resolution epoch timestamp in nanoseconds (`std::chrono::high_resolution_clock::now().time_since_epoch().count()`).
  - `uint16_t message_id`: Index into `async_logger_node::format_strings_`.
  - `uint64_t arg1`: First raw 64-bit parameter (e.g., ID, price).
  - `uint64_t arg2`: Second raw 64-bit parameter.
- **`template <typename TargetConduit> class async_logger_node`**:
  - `TargetConduit& conduit_`: Reference to the inbound event conduit.
  - `bool is_running_{false}`: Loop control flag set by `run()` and cleared by `stop()`.
  - `std::vector<std::string> format_strings_`: Registry mapping `uint16_t` message IDs to format templates.
- **`template <typename Domain, typename TargetConduit> class logger_client`**:
  - `Domain& domain_`: Memory domain providing `make<log_event>()`.
  - `TargetConduit& conduit_`: Outbound conduit receiving `log_event` handles.

## 3. Algorithms, Concurrency & Invariants
- **Hot-Path Emission (`logger_client::log`)**:
  - Calls `domain_.template make<log_event>()`. If allocation succeeds (`if (auto ev = ...)`), writes `timestamp_ns`, `message_id`, `arg1`, and `arg2`, then calls `conduit_.push(std::move(ev))`.
  - If the domain pool is exhausted, the log event is silently dropped without blocking or throwing (`noexcept`).
- **Background Drain & Adaptive Backoff (`async_logger_node::run`)**:
  - Sets `is_running_ = true` and `idle_polls = 0`.
  - Polls `conduit_.try_pop(ev)` (`typename TargetConduit::value_type ev`).
  - On hit: resets `idle_polls = 0`; if `ev->message_id < format_strings_.size()`, copies the template string, replaces up to two occurrences of `"{}"` with `std::to_string(ev->arg1)` and `std::to_string(ev->arg2)`, and writes `[LOG <timestamp_ns>] <msg>\n` to `std::cout`.
  - On miss: increments `idle_polls`. For `idle_polls < 1024`, executes `_mm_pause()` for low-latency spinning; thereafter sleeps via `std::this_thread::sleep_for(std::chrono::microseconds(100))` to yield CPU.
- **Registration Invariant**: `register_message` appends to `format_strings_` and returns `static_cast<uint16_t>(format_strings_.size() - 1)`. Messages must be registered before `run()` consumes events referencing their IDs, as `format_strings_` is not mutex-protected.

## 4. Public API & Signatures
```cpp
namespace slabflux::supplemental {

struct log_event {
    uint64_t timestamp_ns;
    uint16_t message_id;
    uint64_t arg1;
    uint64_t arg2;
};

template <typename TargetConduit>
class async_logger_node {
public:
    explicit async_logger_node(TargetConduit& conduit);
    uint16_t register_message(const std::string& format_str);
    void run() noexcept;
    void stop();
};

template <typename Domain, typename TargetConduit>
class logger_client {
public:
    logger_client(Domain& domain, TargetConduit& conduit);
    SLAB_FORCE_INLINE void log(uint16_t message_id, uint64_t arg1 = 0, uint64_t arg2 = 0) noexcept;
};

} // namespace slabflux::supplemental
```
- **`async_logger_node::register_message`**: Registers a format string containing up to two `{}` placeholders and returns its `uint16_t` ID.
- **`async_logger_node::run`**: Enters the `noexcept` drain loop until `stop()` sets `is_running_ = false`.
- **`logger_client::log`**: Force-inlined, `noexcept` hot-path method that allocates a `log_event`, stamps it, and pushes it into `conduit_`.

## 5. Internal Dependencies
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp) (via `#include "../core.hpp"`, providing `SLAB_FORCE_INLINE` and core primitives)
