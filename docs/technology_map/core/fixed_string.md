# SlabFlux Core: Fixed String ([`fixed_string.hpp`](../../../include/slabflux/core/fixed_string.hpp))

## 1. Architectural Overview
`std::string` falls back to heap allocation once strings exceed its Small String Optimization (SSO) capacity, introduces pointer indirection and SSO branch checks, and is not trivially copyable—breaking flat serialization in lock-free conduits, shared-memory frames, and persistent journals. `slabflux::core::fixed_string<Capacity>` is a compile-time bounded, `constexpr`, trivially copyable, null-terminated string in the `slabflux::core` namespace that stores its payload completely inline. By fixing its maximum character capacity as a non-type template parameter (`Capacity`), it eliminates heap allocations, dynamic indirection, and SSO branching, providing the deterministic memory layout required for identifiers, addresses, and metadata fields inside POD event structs, lock-free rings, and persistent streams.

## 2. Data Structures, Memory Layout & Alignment
- **`template <uint32_t Capacity> struct fixed_string`**:
  - `static_assert(Capacity > 0, "Capacity must be greater than 0");`
  - `char data_[Capacity + 1]`: In-place null-terminated character buffer with space for up to `Capacity` characters plus the trailing `'\0'`.
  - `uint32_t length_{0}`: Current string length in bytes (`0 <= length_ <= Capacity`).

## 3. Algorithms, Concurrency & Invariants
- **Bounded Construction & Assignment**:
  - Default constructor zero-initializes `data_` and sets `length_ = 0`.
  - Literal constructor `fixed_string(const char (&str)[N])` computes `source_len = N - 1`, clamps it to `Capacity`, copies `length_` bytes via `std::copy_n`, and writes `data_[length_] = '\0'`.
  - `assign(std::string_view sv)` clamps `sv.length()` to `Capacity` using `std::min(static_cast<size_t>(Capacity), sv.length())`, copies `length_` bytes via `std::copy_n`, and guarantees null-termination at `data_[length_] = '\0'`.
- **Reset (`clear`)**: Sets `length_ = 0` and `data_[0] = '\0'` in O(1) without clearing the remaining buffer.
- **Noexcept & Constexpr**: All constructors, mutators (`assign`, `clear`, `operator=`), and accessors (`view`, `c_str`, `size`, `empty`, `operator==`) are `constexpr` and `noexcept` (except `operator<<` which writes to `std::ostream`).

## 4. Public API & Signatures
- `constexpr fixed_string() noexcept`
- `template <std::size_t N> constexpr fixed_string(const char (&str)[N]) noexcept`
- `explicit constexpr fixed_string(std::string_view sv) noexcept`
- `fixed_string& operator=(std::string_view sv) noexcept`
- `SLAB_FORCE_INLINE constexpr void assign(std::string_view sv) noexcept`
- `constexpr void clear() noexcept`
- `[[nodiscard]] constexpr std::string_view view() const noexcept`
- `[[nodiscard]] constexpr const char* c_str() const noexcept`
- `[[nodiscard]] constexpr uint32_t size() const noexcept`
- `[[nodiscard]] constexpr bool empty() const noexcept`
- `constexpr bool operator==(std::string_view sv) const noexcept`
- `friend std::ostream& operator<<(std::ostream& os, const fixed_string& fs)`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
