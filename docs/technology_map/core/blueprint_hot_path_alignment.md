# Blueprint: hot_path_alignment.hpp

**Header:** [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)

## 1. Architectural Role
`hot_path_alignment.hpp` defines compiler/linker placement macros, branch-prediction hints, hardware trap primitives, and core hot-path/cold-path dispatch helpers. It keeps critical execution loops contiguous in the instruction cache (`.text.hot` / `.text.expert.<name>`) while displacing error-handling paths (`SLAB_COLD`) out of the hot I-cache footprint.

## 2. Core Components & API Quick-Reference

### Compiler & Linker Macros
- **Inlining & Section Placement**:
  - `SLAB_FORCE_INLINE` — `__attribute__((flatten, always_inline)) inline` (GCC/Clang) or `__forceinline` (MSVC).
  - `SLAB_HOT` — `SLAB_ATTR_HOT SLAB_FORCE_INLINE` (GCC/Clang) or `__forceinline inline` (MSVC).
  - `SLAB_COLD` — `SLAB_ATTR_COLD SLAB_ATTR_NOINLINE` (GCC/Clang) or `__declspec(noinline)` (MSVC).
  - `SL_SECTION_HOT` — `__attribute__((section(".text.hot")))` (no-op on MSVC; use `SL_START_HOT_REGION` / `SL_END_HOT_REGION` for `.text$hot` pragma).
  - `SLAB_EXPERT_HOT(name)` — `[[gnu::section(".text.expert." #name), gnu::aligned(64), gnu::hot]]` (non-MSVC).
  - `SL_ALIGN` — `alignas(64)` (non-MSVC).
  - `SLAB_RESTRICT` — `__restrict__` (non-MSVC) or `__restrict` (MSVC).
- **Branch Prediction & Loop Control**:
  - `SL_LIKELY(x)`, `SL_UNLIKELY(x)`, `SL_EXPECT_TRUE(x)`, `SL_EXPECT_FALSE(x)` — `__builtin_expect` wrappers on GCC/Clang; pass-through on MSVC.
  - `SLAB_FLAT_PATH` — Clang pragmas (`loop unroll(full)`, `vectorize(disable)`, `interleave(disable)`).
- **System & Hardware Traps**:
  - `SLAB_IOPRIO_RT` — `IOPRIO_PRIO_VALUE(IOPRIO_CLASS_RT, 0)` (non-MSVC).
  - `SLAB_HARDWARE_HALT()` — `__builtin_trap()` (non-MSVC) or `__debugbreak()` (MSVC).

### Concepts & Functions
- **`slabflux::core::POD<T>`**: `std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T>`.
- **`slabflux::core::slab_anchor_assert(T* ptr) noexcept`**: `SLAB_FORCE_INLINE` null-pointer guard that invokes `SLAB_HARDWARE_HALT()` if `ptr == nullptr`.
- **`slabflux::core::critical_path_step(auto& engine, auto& ingress, auto& journal)`**: `SL_SECTION_HOT SLAB_HOT` loop step that polls `ingress.poll_next()` (calling `_mm_pause()` if null), persists 64 bytes via `journal.persist_event(frame, 64, 0)`, dispatches `engine.on_fast_path("DATA", ...)`, and calls `ingress.prefetch_next()`.
- **`slabflux::core::handle_critical_error(const char* msg)`**: `SLAB_COLD` error handler calling `panic_log(msg)` and `std::abort()`.
- **`slabflux::hw::has_hugepage_support() noexcept`**: Checks `/proc/sys/vm/nr_hugepages > 0`.
- **`slabflux::rte::watcher_on_thread_ignition(T&, int) noexcept`**: No-op placeholder telemetry hook.

## 3. Integration & Constraints
- **Hot/Cold separation**: Never call `handle_critical_error` or `panic_log` inline on hot paths without `SLAB_COLD` / `SL_UNLIKELY` gating so `std::cerr` formatting does not pollute the hot I-cache.
- **Related headers**:
  - [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
  - [`include/slabflux/core/physical_layout.hpp`](../../../include/slabflux/core/physical_layout.hpp)
  - [`include/slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
