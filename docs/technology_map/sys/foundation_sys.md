# Foundation: System ABI

## 1. Theoretical & Hardware Foundation
The `sys` subsystem provides low-level system ABI primitives, compile-time structural layout verification, persistent diagnostic ledgers, and binary identity checks:

- **Deterministic Control-Plane Commands**: `admin_interface.hpp` defines a flat, POD-compatible command envelope (`admin_cmd_type` + `uint64_t payload`) so non-deterministic platform/control planes can issue deterministic state transitions (e.g., snapshots, failover to passive mode, checkpointing, drift policy updates) without dynamic dispatch or string parsing.
- **Compile-Time False-Sharing Prevention**: On cache-coherent SMP systems, placing producer-owned and consumer-owned fields within the same 64-byte cache line causes cache-line ping-ponging (Modified/Invalid transitions across cores). `SLAB_ENFORCE_ISOLATION` enforces a minimum 64-byte `offsetof` separation at compile time via `static_assert`.
- **Zero-Copy Persistent Audit Ledger**: `audit_ledger.hpp` combines cache-line-aligned 128-byte records (`audit_entry`), `_mm_clwb` + `_mm_sfence` persistent-memory flushes (`ledger_append_allocator`), and `mmap`-backed AVX-512 gather scans (`_mm512_i64gather_epi64`, `_mm512_cmpge_epu64_mask`, `std::countr_zero`) for rapid LSN lookup.
- **SIMD Binary Signature Discovery**: `binary_seal.hpp` embeds compile-time build metadata (`SLAB_BUILD_ID`, `__DATE__ " " __TIME__`) and verifies the presence of a GNU Build ID note (`"GNU\0"`) by memory-mapping the executable (`PROT_READ`, `MAP_PRIVATE`) and scanning 32 bytes per iteration with AVX2 (`_mm256_cmpeq_epi8` + `_mm256_movemask_epi8` + `__builtin_ctz`), avoiding full ELF header/section-table parsing.

## 2. Grounding in Codebase
- [`include/slabflux/sys/admin_interface.hpp`](../../../include/slabflux/sys/admin_interface.hpp):
  - `enum class admin_cmd_type : uint32_t`: Control-plane opcodes (`TAKE_SNAPSHOT` through `REPLICATE_STATE`).
  - `struct admin_command`: `{ admin_cmd_type type; uint64_t payload; }`.
- [`include/slabflux/sys/alignment_checks.hpp`](../../../include/slabflux/sys/alignment_checks.hpp):
  - `SLAB_ENFORCE_ISOLATION(Type, Member1, Member2)`: `static_assert(offsetof(Type, Member2) - offsetof(Type, Member1) >= 64, ...)`.
- [`include/slabflux/sys/audit_ledger.hpp`](../../../include/slabflux/sys/audit_ledger.hpp):
  - `LedgerEntry` concept, `audit_entry`, `ledger_append_allocator<T>`, and `audit_ledger<EntryType>`.
- [`include/slabflux/sys/binary_seal.hpp`](../../../include/slabflux/sys/binary_seal.hpp):
  - `struct binary_seal`: `build_id`, `timestamp`, `verify_signature(const char* binary_path)`, and `print_seal()`.

## 3. References
1. **Corbet, R., Rubini, A., & Kroah-Hartman, G.** (2005). *Linux Device Drivers* (3rd ed.). O'Reilly. (Memory mapping and kernel/userspace ABI mechanics).
2. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*. (Cache-line false sharing, AVX2/AVX-512 vectorization, and `CLWB`).
