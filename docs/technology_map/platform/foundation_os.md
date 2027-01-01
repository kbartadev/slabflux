# Foundation: OS Platform Abstraction

**Header:** [`include/slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)

## 1. Theoretical & Hardware Foundation
Low-latency systems require direct control over virtual memory mapping, physical page locking, non-blocking socket I/O, and thread synchronization without pulling platform-specific kernel headers into core business logic. A thin inline abstraction layer normalizes OS-level primitives across POSIX/Linux and Windows while preserving zero-overhead direct syscalls or C++20 standard atomic operations:

- **Virtual Memory & HugePages:** Direct `mmap`/`munmap` and `mlock`/`munlock` primitives (and Windows `VirtualAlloc`/`VirtualFree`/`VirtualLock`/`VirtualUnlock` shims) allow deterministic memory reservation, page pre-faulting (`MAP_POPULATE`), and resident locking to prevent page faults on hot paths. Querying host HugePage availability (`/proc/sys/vm/nr_hugepages` on Linux, `GetLargePageMinimum()` on Windows) allows runtime and test harnesses to adapt to environment capabilities.
- **User-Space Synchronization:** C++20 `std::atomic<uint64_t>::wait` and `notify_all` provide portable futex-backed blocking and waking without raw `syscall(SYS_futex, ...)` boilerplate.
- **Network Namespace Isolation:** On Linux, `unshare(CLONE_NEWNET)` isolates the process's network stack from host interference.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
- **Namespace:** `slabflux::os` (plus global Windows POSIX shims under `#if defined(_WIN32) || defined(_WIN64)`)
- **Verified Symbols & Behavior:**
  - **Windows Memory & Bit-Scan Shims:** `mmap`, `munmap`, `mlock`, `munlock`, `getpid`, protection/mapping macros (`PROT_READ`, `PROT_WRITE`, `MAP_PRIVATE`, `MAP_ANONYMOUS`, `MAP_POPULATE`, `MAP_LOCKED`, `MAP_HUGETLB`, `MAP_HUGE_2MB`, `MAP_FAILED`), and MSVC intrinsics mapping `__builtin_ctz` / `__builtin_ctzll` to `_tzcnt_u32` / `_tzcnt_u64`.
  - **Socket Abstraction:** `socket_t`, `socklen_t`, `SLAB_INVALID_SOCKET`, `close_socket(socket_t)`, `set_nonblocking(socket_t)` (`ioctlsocket` with `FIONBIO` on Windows; `fcntl` with `O_NONBLOCK` on POSIX), plus imported standard identifiers (`::socket`, `::bind`, `::listen`, `::getsockname`, `::connect`, `::accept`, `::sockaddr`, `::sockaddr_in`) and `htonl(uint32_t)`.
  - **Synchronization (POSIX):** `futex_wait(std::atomic<uint64_t>*, uint64_t)` calling `addr->wait(val)` and `futex_wake(std::atomic<uint64_t>*)` calling `addr->notify_all()`.
  - **Isolation & HugePages:** `establish_network_isolation()` calling `::unshare(CLONE_NEWNET)` under `#ifdef __linux__`; `has_hugepage_support()` checking `GetLargePageMinimum() > 0` on Windows or reading `/proc/sys/vm/nr_hugepages` on POSIX.

## 3. References
1. **Love, R.** (2010). *Linux Kernel Development*. (Scheduler bypass and CPU isolation).
2. **Kleen, A.** (2007). *A NUMA API for Linux*. Novell.
