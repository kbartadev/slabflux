# SlabFlux Sys: Binary Seal ([`binary_seal.hpp`](../../../include/slabflux/sys/binary_seal.hpp), [`symbol_guard.hpp`](../../../include/slabflux/core/symbol_guard.hpp))

## Background & Purpose
- **Why It Exists:** Distributed execution nodes running mismatched or unverified builds can silently corrupt shared state or wire protocols. Standard ELF parsing libraries (`libelf`) or spawning external tools (`readelf`) at startup add heavy dependencies, heap allocations, and startup latency just to confirm binary identity.
- **What It Is For & Where It Fits:** `binary_seal` embeds compile-time build identity (`SLAB_BUILD_ID` and build timestamp) and provides an AVX2-accelerated `mmap` scanner (`verify_signature`) to locate the ELF `"GNU\0"` build-ID footprint without full ELF section-table parsing. It is used during system initialization and distributed identity checks (and included by `slabflux::dist::discovery_beacon` alongside companion startup guards like `symbol_guard`). Use it when verifying executable build identity or reporting node build provenance.

## 1. Architectural Overview
Namespace: `slabflux::sys`

The deterministic integrity of the SlabFlux execution environment depends on verifiable binary identity. `binary_seal` embeds compile-time build metadata (`SLAB_BUILD_ID` and compilation timestamp) into the executable and provides an AVX2-accelerated signature scanner (`verify_signature`) to verify the presence of the ELF GNU Build ID footprint directly from the mapped binary image.

While companion runtime guards (such as `symbol_guard`) handle linkage matrix verification and memory-mapping invariants, `binary_seal` operates as a stateless, header-only identity and signature-discovery utility during system initialization.

## 2. Data Structures, Memory Layout & Alignment
`binary_seal` is a stateless `struct` containing only `static constexpr` metadata and `static` member functions:

- `static constexpr std::string_view build_id = SLAB_BUILD_ID;` — Compile-time build identifier injected via the `SLAB_BUILD_ID` preprocessor macro (defaults to `"DEV_UNSET"` if undefined).
- `static constexpr std::string_view timestamp = __DATE__ " " __TIME__;` — Compile-time build date and time string.

No instance state, dynamic allocation, or cache-line alignment attributes are used.

## 3. Algorithms, Concurrency & Invariants
### AVX2 Metamorphic Signature Discovery
`verify_signature(const char* binary_path)` bypasses standard ELF header parsing (`Elf64_Ehdr` / section tables) and scans the binary as a flat byte array:
1. **Development Bypass**: If `build_id == "DEV_UNSET"`, verification immediately returns `true`.
2. **File Mapping**: Opens `binary_path` with `O_RDONLY | O_CLOEXEC`. If `open` fails, it falls back to `/proc/self/exe`. It queries file size via `fstat`, maps the file read-only with `mmap(..., PROT_READ, MAP_PRIVATE, fd, 0)`, and immediately closes `fd`. Returns `false` if any syscall fails.
3. **SIMD Vector Scan**: Broadcasts `'G'` across a 256-bit AVX2 register (`_mm256_set1_epi8('G')`) and iterates in 32-byte strides (`i + 32 <= st.st_size`):
   - Loads 32 bytes unaligned via `_mm256_loadu_si256`.
   - Compares byte-wise equality against `'G'` (`_mm256_cmpeq_epi8`) and extracts a 32-bit bitmask (`_mm256_movemask_epi8`).
   - Iterates over set bits using `__builtin_ctz(mask)` and clears the lowest set bit with `mask &= mask - 1`.
   - For each `'G'` match where `i + offset + 3 < st.st_size`, checks whether the following three bytes are `'N'`, `'U'`, `'\0'`.
   - On match, unmaps the file (`munmap`) and returns `true`.
4. **Edge Cases**: Trailing bytes beyond the last full 32-byte chunk are not inspected by the vectorized loop. If no `"GNU\0"` sequence is found, `munmap` is called and `false` is returned.

### Concurrency
All members are stateless and read-only (`static constexpr` or local stack/mmap state), making `verify_signature` thread-safe; `print_seal` writes to `std::cout`.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {
    struct binary_seal {
        static constexpr std::string_view build_id = SLAB_BUILD_ID;
        static constexpr std::string_view timestamp = __DATE__ " " __TIME__;

        static bool verify_signature(const char* binary_path);
        static void print_seal();
    };
}
```
- `verify_signature(const char* binary_path)` — Maps `binary_path` (or `/proc/self/exe` on open failure) and scans with AVX2 for the `"GNU\0"` signature. Returns `true` if `build_id == "DEV_UNSET"` or the signature is found; `false` on I/O failure or missing signature.
- `print_seal()` — Prints `build_id` and `timestamp` to `std::cout` prefixed with `[SYSTEM]`.
