# Foundation: fixed_string.hpp

**Header:** [`include/slabflux/core/fixed_string.hpp`](../../../include/slabflux/core/fixed_string.hpp)

## 1. Theoretical & Hardware Foundation

`fixed_string.hpp` provides a compile-time-bounded inline string without heap allocation or Small String Optimization (SSO) branching:

- **Fixed Inline Layout**: Storing `char data_[Capacity + 1]` and `uint32_t length_` directly inside the struct eliminates dynamic allocation (`malloc`/`new`) and avoids the runtime branch/bit-masking required by SSO `std::string` implementations to distinguish inline vs. heap buffers.
- **Deterministic Truncation & Null-Termination**: `assign(std::string_view)` clamps input length to `Capacity` via `std::min`, copies bytes with `std::copy_n`, and unconditionally writes `data_[length_] = '\0'` so `c_str()` is always safe.
- **Compile-Time Evaluation**: All constructors, accessors (`view()`, `c_str()`, `size()`, `empty()`), `assign()`, `clear()`, and `operator==(std::string_view)` are `constexpr` and `noexcept`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/fixed_string.hpp`](../../../include/slabflux/core/fixed_string.hpp)
- **Dependencies:** `slabflux/core/hot_path_alignment.hpp`, `<cstdint>`, `<cstring>`, `<string_view>`, `<algorithm>`, `<ostream>`
- **Verified Symbols:**
  - `slabflux::core::fixed_string<uint32_t Capacity>` (`static_assert(Capacity > 0)`):
    - Members: `char data_[Capacity + 1]`, `uint32_t length_{0}`
    - Methods: `fixed_string()`, `fixed_string(const char (&)[N])`, `fixed_string(std::string_view)`, `operator=(std::string_view)`, `assign(std::string_view)`, `clear()`, `view()`, `c_str()`, `size()`, `empty()`, `operator==(std::string_view)`, `operator<<`.

## 3. References

1. Alexandrescu, Andrei. "fbstring: A highly optimized string class", Facebook Engineering, 2012.
