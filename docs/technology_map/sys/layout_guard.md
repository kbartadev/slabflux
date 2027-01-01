# SlabFlux Sys: Layout Guard ([`slabflux/sys/layout_guard.hpp`](../../../include/slabflux/sys/layout_guard.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Loading binary state snapshots or attaching to shared-memory regions after a struct layout change, compiler ABI shift, or across hosts with differing cache-line sizes or endianness causes silent memory corruption. Runtime schema reflection or self-describing serialization formats add parsing overhead and RTTI dependencies.
- **What It Is For & Where It Fits:** Computes a compile-time 64-bit ABI fingerprint (`signature`) from a type's reflected name, size, alignment, `CACHE_LINE_SIZE`, and endianness, reducing startup compatibility checks to a single integer comparison (`verify()`). Engineers should use it at persistence, snapshot, and shared-memory boundaries whenever raw structs are written to disk or mapped across processes and restarts.

## 1. Architectural Overview
The `layout_guard<T>` template in namespace `slabflux::sys` provides compile-time structural and silicon-bound ABI fingerprinting. It generates a unique 64-bit deterministic signature from a type's full compiler-reflected name, size, alignment, target cache-line size, and host endianness.

This mechanism prevents loading incompatible binary state snapshots or shared-memory structures after code modifications, compiler ABI changes, or across mismatched micro-architectures (e.g., differing `CACHE_LINE_SIZE` or endianness). All hashing is performed at compile time (`consteval`/`constexpr`), incurring zero runtime overhead except for a single 64-bit equality check during verification.

## 2. Data Structures, Memory Layout & Alignment
`layout_guard<T>` is a stateless class template parameterized by `typename T`:

- **Private Compile-Time Members:**
  - `static constexpr const char* type_name`: Extracts the full type signature (namespace, class name, and template arguments) using `__PRETTY_FUNCTION__` under Clang/GCC or `__FUNCSIG__` on other compilers.
  - `static consteval uint64_t fnv1a_64(const char* str) noexcept`: Compile-time FNV-1a 64-bit hash function.
- **Public Compile-Time Constant:**
  - `static constexpr uint64_t signature`: 64-bit ABI fingerprint combining the type hash and hardware layout parameters.

## 3. Algorithms, Concurrency & Invariants
### Compile-Time FNV-1a Hashing
`fnv1a_64` initializes `hash` to the standard FNV-1a 64-bit offset basis `0xcbf29ce484222325ULL` and, for each character in `str`, computes:
1. `hash ^= static_cast<uint64_t>(*str++)`
2. `hash *= 0x100000001b3ULL`

### Signature Composition
`signature` XOR-folds five components into a single `uint64_t`:
1. `fnv1a_64(type_name)`
2. `static_cast<uint64_t>(sizeof(T)) << 32`
3. `static_cast<uint64_t>(alignof(T)) << 16`
4. `static_cast<uint64_t>(slabflux::core::CACHE_LINE_SIZE) << 48`
5. Endianness tag: `0x00000000011771EULL` for `std::endian::little`, otherwise `0x000000000000B16ULL`

### Verification & Error Handling
`verify(uint64_t stored_signature)` compares `stored_signature` against `signature`. On mismatch, it throws `std::runtime_error("Snapshot Incompatibility: Binary layout mismatch!")`. Because `signature` is `constexpr`, `layout_guard` is completely thread-safe and lock-free.

## 4. Public API & Signatures
- `template<typename T> struct layout_guard`
- `static constexpr uint64_t layout_guard<T>::signature`: Compile-time 64-bit structural and micro-architectural fingerprint for `T`.
- `static void layout_guard<T>::verify(uint64_t stored_signature)`: Validates `stored_signature == signature`; throws `std::runtime_error` on mismatch.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
