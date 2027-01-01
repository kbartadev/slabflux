# Blueprint: OS Platform Abstraction

**Header:** [`include/slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)

## 1. Architectural Role
`os.hpp` provides a lightweight cross-platform (Linux/POSIX and Windows) OS abstraction in `slabflux::os` and global POSIX compatibility shims. It unifies memory mapping, socket descriptors, C++20 atomic futex wait/wake primitives, Linux network namespace isolation, and hugepage capability checks.

## 2. Core Components & API Quick-Reference
- **Windows Memory & Process Shims (`#if defined(_WIN32) || defined(_WIN64)`):**
  - Protection/mapping macros: `PROT_READ`, `PROT_WRITE`, `MAP_PRIVATE`, `MAP_ANONYMOUS`, `MAP_POPULATE`, `MAP_LOCKED`, `MAP_HUGETLB`, `MAP_HUGE_2MB`, `MAP_FAILED`.
  - Functions: `mmap` (`VirtualAlloc`), `munmap` (`VirtualFree`), `mlock` (`VirtualLock`), `munlock` (`VirtualUnlock`), `getpid` (`_getpid`).
  - MSVC intrinsics: `__builtin_ctz` (`_tzcnt_u32`), `__builtin_ctzll` (`_tzcnt_u64`).
- **Socket Abstraction (`namespace slabflux::os`):**
  - Types & Constants: `socket_t` (`SOCKET` on Windows, `int` on POSIX), `socklen_t`, `SLAB_INVALID_SOCKET`.
  - Functions: `close_socket(socket_t)`, `set_nonblocking(socket_t)`, real-function `htonl(uint32_t) noexcept` (undefining any macro).
  - Imported POSIX identifiers: `::socket`, `::bind`, `::listen`, `::getsockname`, `::connect`, `::accept`, `::sockaddr`, `::sockaddr_in`.
- **Synchronization & Isolation (`namespace slabflux::os`, non-Windows):**
  - `inline void futex_wait(std::atomic<uint64_t>* addr, uint64_t val) noexcept` — Delegates to `addr->wait(val)`.
  - `inline void futex_wake(std::atomic<uint64_t>* addr) noexcept` — Delegates to `addr->notify_all()`.
  - `inline int establish_network_isolation() noexcept` — Calls `::unshare(CLONE_NEWNET)` on Linux (`0` on other POSIX platforms).
- **Hugepage Detection (`namespace slabflux::os`):**
  - `inline bool has_hugepage_support() noexcept` — Checks `GetLargePageMinimum() > 0` on Windows or reads `/proc/sys/vm/nr_hugepages` `> 0` on Linux/POSIX.

## 3. Integration & Constraints
- **Windows `mmap` Limitations:** The Windows `mmap` shim ignores `addr`, `fd`, `offset`, and `MAP_*` flags (calling `VirtualAlloc(NULL, len, MEM_COMMIT | MEM_RESERVE, win_prot)`).
- **Network Namespace Privileges:** `establish_network_isolation()` requires `CAP_SYS_ADMIN` (or user-namespace privileges) on Linux for `::unshare(CLONE_NEWNET)` to succeed.
- **Related Files:**
  - Header: [`include/slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
  - Sibling & Foundation Docs: [`os.md`](os.md), [`foundation_os.md`](foundation_os.md), [`platform.index.md`](platform.index.md)
