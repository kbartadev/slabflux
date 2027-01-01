# Foundation: os.hpp

**Header:** [`include/slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)

## 1. Architectural Overview
Low-level systems primitives—such as virtual memory mapping (`mmap`/`VirtualAlloc`), page locking (`mlock`/`VirtualLock`), non-blocking socket configuration, futex wait/wake, and HugePage detection—differ across POSIX/Linux and Windows APIs, while standard `htonl` macros can collide with namespaced helpers. Scattering `#ifdef` platform branches across core modules complicates maintenance and risks inconsistent behavior.

`os.hpp` (`slabflux::os`, with POSIX memory-management and `getpid` compatibility shims placed in the global namespace on Windows) is a header-only cross-platform OS abstraction layer that unifies POSIX/Linux and Windows (`_WIN32` / `_WIN64`) primitives for virtual memory mapping, page locking, non-blocking sockets, futex synchronization (`futex_wait`/`futex_wake`), network namespace isolation (`establish_network_isolation`), and HugePage detection (`has_hugepage_support`). Core memory, transport, and platform modules include it whenever they need direct OS syscall access without virtual dispatch or heap allocation; its `inline` wrappers and type aliases delegate directly to OS syscalls (`VirtualAlloc`/`VirtualFree`/`VirtualLock` on Windows; `mmap`/`munmap`/`mlock`/`unshare`/`fcntl` and C++20 `std::atomic<uint64_t>::wait`/`notify_all` on POSIX).

## 2. Data Structures, Memory Layout & Alignment
- **Platform Type Aliases & Macros** (`namespace slabflux::os`):
  - On Windows (`_WIN32` || `_WIN64`): `using socket_t = SOCKET;`, `using socklen_t = int;`, `#define SLAB_INVALID_SOCKET INVALID_SOCKET`.
  - On POSIX: `using socket_t = int;`, `using socklen_t = ::socklen_t;`, `#define SLAB_INVALID_SOCKET (-1)`.
- **Windows POSIX Compatibility Macros** (global scope, unrelated to Linux kernel hex values):
  - Protection flags: `PROT_READ` (`0x1`), `PROT_WRITE` (`0x2`).
  - Mapping flags: `MAP_PRIVATE` (`0x01`), `MAP_ANONYMOUS` (`0x02`), `MAP_POPULATE` (`0x04`), `MAP_LOCKED` (`0x08`), `MAP_HUGETLB` (`0x10`), `MAP_HUGE_2MB` (`0x20`), `MAP_FAILED` (`((void*)-1)`).
- **POSIX HugePage Macro**:
  - Defines `MAP_HUGE_2MB` as `(21 << MAP_HUGE_SHIFT)` if `MAP_HUGE_SHIFT` is defined, otherwise `(21 << 26)`.
- **MSVC Intrinsic Shims** (`#if defined(_MSC_VER)`):
  - Maps `__builtin_ctz(x)` to `(int)_tzcnt_u32(x)` and `__builtin_ctzll(x)` to `(int)_tzcnt_u64(x)`.

## 3. Algorithms, Concurrency & Invariants
- **Memory Mapping & Locking (Windows Shim)**:
  - `mmap(...)` ignores `addr`, `flags`, `fd`, and `offset`, translating `PROT_WRITE` to `PAGE_READWRITE` (otherwise `PAGE_READONLY`) and invoking `VirtualAlloc(NULL, len, MEM_COMMIT | MEM_RESERVE, win_prot)`.
  - `munmap`, `mlock`, and `munlock` wrap `VirtualFree(..., MEM_RELEASE)`, `VirtualLock`, and `VirtualUnlock`, returning `0` on success and `-1` on failure.
- **Futex Synchronization (POSIX)**:
  - `futex_wait(std::atomic<uint64_t>* addr, uint64_t val)` delegates to C++20 `addr->wait(val)`.
  - `futex_wake(std::atomic<uint64_t>* addr)` delegates to C++20 `addr->notify_all()`.
- **Network Isolation**:
  - `establish_network_isolation()` invokes `::unshare(CLONE_NEWNET)` on `__linux__` and returns `0` as a no-op on other POSIX platforms.
- **Byte-Order Macro Bypass**:
  - `#undef htonl` followed by `inline uint32_t htonl(uint32_t hostlong) noexcept` prevents macro expansion conflicts with `slabflux::os::htonl`.
- **HugePage Detection**:
  - On Windows: checks `GetLargePageMinimum() > 0`.
  - On POSIX/Linux: reads `/proc/sys/vm/nr_hugepages` via `std::ifstream` and returns `(f >> count) && (count > 0)`.

## 4. Public API & Signatures
Global scope (Windows only):
- `inline void* mmap(void* addr, size_t len, int prot, int flags, int fd, size_t offset)`
- `inline int munmap(void* addr, size_t len)`
- `inline int mlock(void* addr, size_t len)`
- `inline int munlock(const void* addr, size_t len)`
- `inline int getpid()`

In `namespace slabflux::os`:
- `using socket_t`, `using socklen_t`
- `inline int close_socket(socket_t s)`
- `inline int set_nonblocking(socket_t s)`
- `inline void futex_wait(std::atomic<uint64_t>* addr, uint64_t val) noexcept` (POSIX only)
- `inline void futex_wake(std::atomic<uint64_t>* addr) noexcept` (POSIX only)
- `inline int establish_network_isolation() noexcept` (POSIX only)
- Imported socket symbols: `using ::socket;`, `using ::bind;`, `using ::listen;`, `using ::getsockname;`, `using ::connect;`, `using ::accept;`, `using ::sockaddr;`, `using ::sockaddr_in;`
- `inline uint32_t htonl(uint32_t hostlong) noexcept`
- `inline bool has_hugepage_support() noexcept`

## 5. Bibliography
1. Kerrisk, Michael. "The Linux Programming Interface", No Starch Press, 2010.
2. Microsoft Corporation. "Windows API Index", Microsoft Build Documentation.
