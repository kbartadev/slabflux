# Blueprint: fixed_string.hpp

**Header:** [`include/slabflux/core/fixed_string.hpp`](../../../include/slabflux/core/fixed_string.hpp)

## 1. Architectural Role
`fixed_string.hpp` provides a compile-time-bounded, inline character buffer in `namespace slabflux::core`. It replaces heap-allocated `std::string` and SSO heuristics with a fixed-size `char[Capacity + 1]` array and explicit `uint32_t` length so payloads remain trivially copyable and allocation-free.

## 2. Core Components & API Quick-Reference
- **`template <uint32_t Capacity> struct fixed_string`** (`namespace slabflux::core`):
  - `static_assert(Capacity > 0, "Capacity must be greater than 0");`
  - Public members: `char data_[Capacity + 1];`, `uint32_t length_{0};`
  - Constructors & assignment:
    - `constexpr fixed_string() noexcept`
    - `template <std::size_t N> constexpr fixed_string(const char (&str)[N]) noexcept` — Copies up to `Capacity` characters and null-terminates.
    - `explicit constexpr fixed_string(std::string_view sv) noexcept`
    - `fixed_string& operator=(std::string_view sv) noexcept`
  - Mutators & accessors:
    - `SLAB_FORCE_INLINE constexpr void assign(std::string_view sv) noexcept` — Clamps length to `Capacity`, copies via `std::copy_n`, and writes `'\0'` at `data_[length_]`.
    - `constexpr void clear() noexcept`
    - `[[nodiscard]] constexpr std::string_view view() const noexcept`
    - `[[nodiscard]] constexpr const char* c_str() const noexcept`
    - `[[nodiscard]] constexpr uint32_t size() const noexcept`
    - `[[nodiscard]] constexpr bool empty() const noexcept`
    - `constexpr bool operator==(std::string_view sv) const noexcept`
    - `friend std::ostream& operator<<(std::ostream& os, const fixed_string& fs)`

## 3. Integration & Constraints
- **Truncation & Null-Termination**: Inputs longer than `Capacity` are silently truncated to `Capacity`; `data_[length_]` is always `'\0'` for safe `c_str()` use.
- **`constexpr` & Zero-Allocation**: All constructors, `assign`, `clear`, and observers are `constexpr` and `noexcept` with no dynamic memory allocation.
- **Header & Sibling Docs**:
  - [`include/slabflux/core/fixed_string.hpp`](../../../include/slabflux/core/fixed_string.hpp)
  - Sibling docs: [fixed_string.md](fixed_string.md), [foundation_fixed_string.md](foundation_fixed_string.md)
