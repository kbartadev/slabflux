# Foundation: Zero-Allocation JSON Producer

**Header:** [`include/slabflux/transport/json_producer.hpp`](../../../include/slabflux/transport/json_producer.hpp)

## 1. Theoretical & Hardware Foundation
Building RFC 8259 JSON payloads via DOM trees or `std::string` concatenation introduces heap allocations, pointer chasing, and structural branching. `json_producer` serializes directly into a caller-provided `char* SLAB_RESTRICT` buffer with $O(1)$ per-token overhead:

- **64-Bit Nesting Comma Bitmask**: Instead of heap-allocating a stack of container states, `json_producer` tracks whether a comma is needed at each nesting level using a single `uint64_t comma_mask_` alongside `uint32_t depth_` and `bool needs_comma_`. `push_comma_state` saves `needs_comma_` into bit `depth_` of `comma_mask_` and increments `depth_`; `pop_comma_state` decrements `depth_` and restores `needs_comma_` from `(comma_mask_ & (1ULL << depth_)) != 0`.
- **SIMD-Accelerated String Escaping**: `add_string` delegates delimiter discovery to `json::find_string_delimiter` (from `json_simd_utils.hpp`), which uses AVX-512/AVX2 to locate `"`, `\`, or control characters (`< 32`). Contiguous unescaped spans are copied in bulk via `std::memcpy`, and only matched special characters are escaped (`\"`, `\\`, `\n`, `\r`, `\t`, or `\u00XX`).
- **Fast Numeric Serialization**: `add_number<T>` formats integers and floating-point values directly into `buffer_` via `std::to_chars`, with a `std::snprintf("%g", ...)` fallback only when `std::to_chars` fails for floating-point types on older standard library toolchains.

## 2. Grounding in Codebase
- [`include/slabflux/transport/json_producer.hpp`](../../../include/slabflux/transport/json_producer.hpp):
  - `class json_producer`:
    - State: `char* SLAB_RESTRICT buffer_`, `capacity_`, `cursor_`, `uint64_t comma_mask_`, `uint32_t depth_`, `bool needs_comma_`.
    - Helpers: `ensure_capacity`, `comma_check`, `push_comma_state`, `pop_comma_state`.
    - Public API: `reset`, `bytes_written`, `view`, `begin_object`, `end_object`, `begin_array`, `end_array`, `add_key`, `add_string`, `add_number<T>`, `add_bool`, `add_null`.
- [`include/slabflux/transport/json_simd_utils.hpp`](../../../include/slabflux/transport/json_simd_utils.hpp):
  - `json::find_string_delimiter`: SIMD string-delimiter scanner used by `add_string`.

## 3. References
1. **Acton, M.** (2014). *Data-Oriented Design and C++*. CppCon. (Flat memory layouts vs. pointer-chasing DOM trees).
2. **Bray, T.** (2017). *RFC 8259: The JavaScript Object Notation (JSON) Data Interchange Format*. IETF.
