# SlabFlux Core: Sovereign Core ([`sovereign_core.hpp`](../../../include/slabflux/core/sovereign_core.hpp), [`node_runtime.hpp`](../../../include/slabflux/runtime/node_runtime.hpp))

## 1. Architectural Overview
Standard synchronous POSIX I/O and naive per-operation `io_uring` submission incur repeated system-call transitions, Spectre/Meltdown mitigation overhead, and kernel context-switch jitter on every I/O batch. Furthermore, Linux-specific `io_uring` initialization and teardown logic breaks cross-platform builds if not isolated behind a deterministic lifecycle wrapper.

`slabflux::core::core` serves as the foundational asynchronous I/O lifecycle primitive for the SlabFlux runtime (`node_runtime.hpp`), encapsulating low-level `io_uring` (`IORING_SETUP_SQPOLL`) setup and deterministic RAII teardown (`ignite_async_io()` / `~core()`) via `slabflux::io::uring_shim`. On Linux, it initializes a `struct io_uring` instance configured with `IORING_SETUP_SQPOLL` to enable syscall-free I/O submission via a dedicated kernel submission-queue polling thread; on non-Linux platforms, it provides a no-op fallback state (`io_enabled_ = false`) to preserve cross-platform compilation compatibility.

## 2. Data Structures, Memory Layout & Alignment
`slabflux::core::core` (defined in `namespace slabflux::core`) contains:
- `struct io_uring ring_` *(Linux only, guarded by `#ifdef __linux__`)*: The underlying `liburing` ring structure managing submission and completion queues.
- `bool io_enabled_ = false`: Tracks whether the `io_uring` instance has been successfully initialized and must be torn down on destruction.

## 3. Algorithms, Concurrency & Invariants
- **SQPOLL Initialization**: `ignite_async_io()` initializes `ring_` with a queue depth of `1024`, flags `IORING_SETUP_SQPOLL`, and `sq_idle = 0` (default kernel idle timeout) via `slabflux::io::uring_shim::ring_init(1024, &ring_, IORING_SETUP_SQPOLL, 0)`.
- **Error Handling**: `uring_shim::ring_init` throws on initialization failure; therefore `ignite_async_io()` does not return an error code and only sets `io_enabled_ = true` after `ring_init` succeeds.
- **Deterministic Teardown**: On destruction (`~core()`), if `__linux__` is defined and `io_enabled_` is `true`, `slabflux::io::uring_shim::ring_exit(&ring_)` is invoked to release kernel ring resources. On non-Linux targets, `ignite_async_io()` sets `io_enabled_ = false` and `~core()` performs no action.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    class core {
    public:
        void ignite_async_io();
        ~core();
    };
}
```
- `void ignite_async_io()`: Initializes the `io_uring` instance with `1024` entries and `IORING_SETUP_SQPOLL` on Linux (throws if `uring_shim::ring_init` fails), or sets `io_enabled_ = false` on non-Linux platforms.
- `~core()`: Calls `slabflux::io::uring_shim::ring_exit(&ring_)` on Linux when `io_enabled_` is `true`.

## 5. Internal Dependencies
- [`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp) *(Linux only)*
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
