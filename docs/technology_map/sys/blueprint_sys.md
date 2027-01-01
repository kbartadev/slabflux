# Blueprint: System ABI

## 1. Architectural Role
Provides system-level control commands, compile-time cache-line isolation checks, memory-mapped / PMEM audit logging, and SIMD binary signature verification for `slabflux::sys`. These primitives bridge platform administration, physical memory layout guarantees, and binary provenance checks.

## 2. Core Components & API Quick-Reference

### `admin_cmd_type` & `admin_command`
**Header:** [`admin_interface.hpp`](../../../include/slabflux/sys/admin_interface.hpp)

- `enum class admin_cmd_type : uint32_t`: Control command codes `TAKE_SNAPSHOT` (`0x01`), `RELOAD_CONFIG` (`0x02`), `FORCE_HALT` (`0x03`), `ENTER_PASSIVE` (`0x04`), `RESET_FAULTS` (`0x05`), `CLEAR_PARKING_LOTS` (`0x06`), `UPDATE_PRECISION` (`0x07`), `MANUAL_CHECKPOINT` (`0x08`), `UPDATE_BASELINE` (`0x09`), `UPDATE_CRITICAL_DRIFT` (`0x0A`), `UPDATE_DRIFT_POLICY` (`0x0B`), `TOGGLE_WEIGHTED_SANITIZATION` (`0x0C`), `SET_DIVERGENCE_SNAPSHOT_THRESHOLD` (`0x0D`), `HEALTH_CHECK` (`0x0E`), `EXPORT_METRICS` (`0x0F`), `TOGGLE_DRIFT_SMOOTHING` (`0x10`), `REPLICATE_STATE` (`0x11`).
- `struct admin_command`: `{ admin_cmd_type type; uint64_t payload; }`.

### `SLAB_ENFORCE_ISOLATION`
**Header:** [`alignment_checks.hpp`](../../../include/slabflux/sys/alignment_checks.hpp)

- `SLAB_ENFORCE_ISOLATION(Type, Member1, Member2)`: Expands to `static_assert(offsetof(Type, Member2) - offsetof(Type, Member1) >= 64, ...)` to enforce at least one 64-byte cache line of separation between two members (e.g., SPSC producer head and consumer tail).

### `audit_entry`, `ledger_append_allocator`, & `audit_ledger`
**Header:** [`audit_ledger.hpp`](../../../include/slabflux/sys/audit_ledger.hpp)

- `template <typename T> concept LedgerEntry`: Requires `std::is_trivially_copyable_v<T>` and `e.lsn` convertible to `uint64_t`.
- `struct alignas(slabflux::core::CACHE_LINE_SIZE) audit_entry`: 128-byte record (`uint64_t lsn`, `uint64_t error_code`, `uint64_t health_signature`, `char message[104]`).
- `template <LedgerEntry T> class ledger_append_allocator`:
  - `T* make_raw() noexcept requires core::POD<T>`: Reserves the next slot via `head_ref.fetch_add(1, std::memory_order_relaxed)`.
  - `void commit_to_pmem(T* ptr) noexcept`: Issues `_mm_clwb` across `(sizeof(T) + 63) / 64` cache lines followed by `_mm_sfence()`.
- `template <LedgerEntry EntryType = slabflux::sys::audit_entry> class audit_ledger`:
  - `explicit audit_ledger(const char* path)`: Opens `path` read-only and maps it with `::mmap(..., PROT_READ, MAP_SHARED, ...)`.
  - `[[nodiscard]] const EntryType* next(uint64_t target_lsn) noexcept`: Advances sequentially from `current_idx_` to the first entry with `lsn >= target_lsn`; when `sizeof(EntryType) % 8 == 0`, uses an 8-wide AVX-512 gather (`_mm512_i64gather_epi64` + `_mm512_cmpge_epu64_mask`) with a scalar tail loop.
  - `[[nodiscard]] bool is_valid() const noexcept`

### `binary_seal`
**Header:** [`binary_seal.hpp`](../../../include/slabflux/sys/binary_seal.hpp)

- `struct binary_seal`:
  - `static constexpr std::string_view build_id = SLAB_BUILD_ID;` (defaults to `"DEV_UNSET"` if undefined).
  - `static constexpr std::string_view timestamp = __DATE__ " " __TIME__;`
  - `static bool verify_signature(const char* binary_path)`: Returns `true` immediately when `build_id == "DEV_UNSET"`. Otherwise opens `binary_path` (falling back to `/proc/self/exe`), `mmap`s it `PROT_READ | MAP_PRIVATE`, and uses AVX2 (`_mm256_cmpeq_epi8` + `_mm256_movemask_epi8`) to scan 32 bytes per step for the `"GNU\0"` signature bytes.
  - `static void print_seal()`: Prints `build_id` and `timestamp` to `std::cout`.

## 3. Integration & Constraints
- **ISA & OS Requirements**: `audit_ledger::next` uses AVX-512F (`_mm512_i64gather_epi64`) when `sizeof(EntryType) % 8 == 0`; `ledger_append_allocator::commit_to_pmem` requires `CLWB` (`_mm_clwb`); `binary_seal::verify_signature` requires AVX2 (`_mm256_cmpeq_epi8`). Both `audit_ledger` and `binary_seal` rely on POSIX `open`/`fstat`/`mmap`/`munmap`/`close`.
- **Member Ordering in `SLAB_ENFORCE_ISOLATION`**: `Member2` must be declared after `Member1` in `Type` so `offsetof(Type, Member2) - offsetof(Type, Member1)` is positive.
- **Headers & Sibling Docs**:
  - Headers: [`admin_interface.hpp`](../../../include/slabflux/sys/admin_interface.hpp), [`alignment_checks.hpp`](../../../include/slabflux/sys/alignment_checks.hpp), [`audit_ledger.hpp`](../../../include/slabflux/sys/audit_ledger.hpp), [`binary_seal.hpp`](../../../include/slabflux/sys/binary_seal.hpp)
  - Sibling Docs: [Sys Index](sys.index.md), [Sys Foundation](foundation_sys.md), [Admin Interface](admin_interface.md), [Alignment Checks](alignment_checks.md), [Audit Ledger](audit_ledger.md), [Binary Seal](binary_seal.md)
