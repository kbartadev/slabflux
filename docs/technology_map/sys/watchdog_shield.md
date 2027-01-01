# SlabFlux Sys: Watchdog Shield ([`slabflux/sys/watchdog_shield.hpp`](../../../include/slabflux/sys/watchdog_shield.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Petting a Linux hardware watchdog (`/dev/watchdog`) directly from an execution thread requires a `WDIOC_KEEPALIVE` `ioctl()` system call, introducing kernel-transition latency, jitter, and potential blocking onto latency-critical hot paths; conversely, omitting a hardware watchdog leaves a stalled or deadlocked process undetected.
- **What It Is For & Where It Fits:** `slabflux::sys::hardware_watchdog` decouples hot-path liveness signaling from kernel `ioctl()` calls by having hot-path threads perform a wait-free, cache-line-isolated `pet()` (`fetch_add`) while a background thread (`shield_thread_`) polls the counter every 500 ms and pets `/dev/watchdog` only when progress is observed. It sits in `slabflux::sys` to provide hardware deadlock recovery for hot-path execution loops.

## 1. Architectural Overview
- **Namespace**: `slabflux::sys`
- **Role in SlabFlux**: Hardware deadlock protection via an asynchronous, wait-free hardware watchdog.
- **Execution & Memory Model**: `hardware_watchdog` eliminates `ioctl()` system calls from the latency-critical hot path. Hot-path execution threads only increment an isolated cache-line-aligned atomic counter (`pet()`), while a dedicated background `std::thread` (`shield_thread_`) polls the counter every 500 ms and issues `WDIOC_KEEPALIVE` `ioctl()` calls to `/dev/watchdog` only when progress is observed.
- **Concurrency Model**: Single-writer/multi-writer wait-free hot path (`fetch_add` on `hot_path_heartbeat_`) paired with a single background reader thread (`shield_thread_`). Lifecycle state is coordinated via `active_`.

## 2. Data Structures, Memory Layout & Alignment
`class hardware_watchdog` contains the following private members:
- `int fd_{-1}`: File descriptor for `/dev/watchdog` (or `-1` if unavailable/unopened).
- `alignas(64) std::atomic<uint64_t> hot_path_heartbeat_{0}`: Cache-line-isolated (`alignas(64)`) monotonic heartbeat counter incremented by the hot path. Isolation prevents false sharing with `fd_`, `active_`, and `shield_thread_`.
- `std::atomic<bool> active_{false}`: Flag controlling the background `shield_thread_` loop.
- `std::thread shield_thread_`: Background OS thread responsible for polling `hot_path_heartbeat_` and petting the kernel watchdog device.

## 3. Algorithms, Concurrency & Invariants
- **Engagement (`engage(int timeout_seconds)`)**:
  1. Opens `/dev/watchdog` with `O_WRONLY | O_CLOEXEC`.
  2. If `fd_ >= 0`, configures the hardware watchdog timeout via `::ioctl(fd_, WDIOC_SETTIMEOUT, &timeout_seconds)`.
  3. Stores `true` into `active_` with `std::memory_order_release` and spawns `shield_thread_`.
- **Background Keepalive Loop**:
  - Loops while `active_.load(std::memory_order_acquire)` is `true`.
  - Loads `hot_path_heartbeat_` with `std::memory_order_relaxed`.
  - If `current_beat != last_beat`, issues `::ioctl(fd_, WDIOC_KEEPALIVE, 0)` (when `fd_ >= 0`) and updates `last_beat = current_beat`.
  - Sleeps for `500000` microseconds (`::usleep(500000)`).
  - If the hot path stalls (`current_beat == last_beat`), `WDIOC_KEEPALIVE` is withheld, allowing the hardware watchdog timer to expire and trigger system recovery.
- **Hot-Path Petting (`pet()`)**:
  - Executes `hot_path_heartbeat_.fetch_add(1, std::memory_order_relaxed)`.
  - Zero syscalls, zero branches, wait-free, and `noexcept`.
- **Graceful Disarm (`~hardware_watchdog()`)**:
  1. Stores `false` into `active_` with `std::memory_order_release`.
  2. Joins `shield_thread_` if `joinable()`.
  3. If `fd_ >= 0`, writes the Linux watchdog magic close character `"V"` (`::write(fd_, "V", 1)`) before calling `::close(fd_)` to disarm the hardware timer and prevent an unintended reboot on clean shutdown.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {
    class hardware_watchdog {
    public:
        void engage(int timeout_seconds);
        ~hardware_watchdog();
        inline void pet() noexcept;
    };
}
```
- `engage(int timeout_seconds)`: Opens `/dev/watchdog`, sets the timeout via `WDIOC_SETTIMEOUT`, activates the shield, and launches the background polling thread.
- `~hardware_watchdog()`: Signals thread termination, joins `shield_thread_`, writes `"V"` to `/dev/watchdog` (magic close), and closes the file descriptor.
- `pet() noexcept`: Wait-free, branchless hot-path heartbeat increment (`fetch_add(1, std::memory_order_relaxed)`).

## 5. Internal Dependencies
None. (Uses `<sys/ioctl.h>`, `<linux/watchdog.h>`, `<fcntl.h>`, `<unistd.h>`, `<x86intrin.h>`, `<atomic>`, and `<thread>`.)
