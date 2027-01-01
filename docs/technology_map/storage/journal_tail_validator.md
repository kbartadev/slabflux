# SlabFlux Storage: Journal Tail Validator ([`slabflux/storage/journal_tail_validator.hpp`](../../../include/slabflux/storage/journal_tail_validator.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** After an unclean shutdown or process crash, a sequential Write-Ahead Log (WAL) file can end with a torn or partially written trailing record. Naive replay readers either fail on incomplete trailing bytes, misinterpret uninitialized data as valid frames, or incur unaligned-load undefined behavior and strict-aliasing violations when casting raw byte offsets directly to struct pointers.
- **What It Is For & Where It Fits:** `journal_tail_validator.hpp` provides `noexcept`, allocation-free prefix scanning (`valid_journal_prefix_bytes` and `valid_journal_strided_prefix_bytes`) and POSIX file truncation (`truncate_journal_tail`) in `slabflux::storage`. It runs during single-threaded startup recovery—before `durable_source` replay or concurrent WAL writers attach—to locate the exact byte boundary of the last valid `k_journal_magic_sf` (`'SF'`) frame and discard any incomplete tail.

## 1. Architectural Overview
Namespace: `slabflux::storage`

`journal_tail_validator.hpp` provides crash-recovery prefix validation and tail truncation for sequential Write-Ahead Log (WAL) files. During replay after an unclean shutdown, a WAL file may contain a torn or partially written trailing record. The validator scans contiguous frames from the start of a memory buffer or file, identifies the exact byte boundary of the last valid frame via a 16-bit magic header, and optionally truncates the underlying file on POSIX systems (`!defined(_WIN32)`) so only complete, valid records are replayed.

All validation functions are `noexcept` and operate on raw byte buffers without dynamic allocation during scanning; `truncate_journal_tail` allocates a temporary `std::vector<uint8_t>` to read the file contents on POSIX platforms.

## 2. Data Structures, Memory Layout & Alignment
- **Constants**:
  - `static constexpr uint16_t k_journal_magic_sf = 0x4653;` (`'SF'` in little-endian byte order): Expected 2-byte magic value at offset `0` of every valid `Frame`.
- **Compile-Time Constraints (`static_assert`)**:
  - `valid_journal_prefix_bytes<Frame>`: `static_assert(sizeof(Frame) > 4, "Frame must carry magic at offset 0");`
  - `valid_journal_strided_prefix_bytes<Frame, Stride>`: `static_assert(Stride >= sizeof(Frame), "Stride must fit a frame");`
- **Frame Alignment & Aliasing**:
  - Magic bytes are extracted via `std::memcpy(&magic, data + offset, sizeof(magic))` rather than pointer casting, avoiding strict-aliasing violations and unaligned load UB regardless of `Frame` alignment or `Stride`.

## 3. Algorithms, Concurrency & Invariants
- **Contiguous Prefix Scan (`valid_journal_prefix_bytes`)**:
  - Iterates `offset` from `0` in increments of `sizeof(Frame)` while `offset + sizeof(Frame) <= file_size`.
  - Reads the leading `uint16_t` magic at `data + offset` via `std::memcpy`.
  - Stops immediately at the first record where `magic != k_journal_magic_sf` or when fewer than `sizeof(Frame)` bytes remain.
  - Returns `offset`, representing the exact byte length of the valid contiguous prefix.
- **Strided Prefix Scan (`valid_journal_strided_prefix_bytes`)**:
  - Supports fixed-stride storage layouts (e.g., `O_DIRECT` 512-byte sector-aligned records) where `Stride >= sizeof(Frame)`.
  - Checks `offset + sizeof(Frame) <= file_size` and verifies `magic == k_journal_magic_sf` at each stride boundary, advancing `offset += Stride`.
  - Stops at the first magic mismatch or incomplete trailing frame and returns `offset`.
- **POSIX Tail Truncation (`truncate_journal_tail`, `#if not defined(_WIN32)`)**:
  - Opens `path` with `O_RDWR`, queries file size via `lseek(fd, 0, SEEK_END)`, rewinds with `lseek(fd, 0, SEEK_SET)`, and reads the file into a `std::vector<uint8_t>`.
  - Computes `valid = valid_journal_prefix_bytes<Frame>(buffer.data(), static_cast<size_t>(bytes_read))`.
  - Truncates the file to `valid` bytes via `::ftruncate(fd, static_cast<off_t>(valid))`, closes `fd`, and returns `valid`.
  - **Failure Handling**: Returns `0` and closes `fd` (if opened) on any `open`, `lseek`, `read`, or `ftruncate` failure, or if `file_size <= 0`.
- **Concurrency**: Stateless, single-threaded recovery utilities intended to run before concurrent WAL writers or readers attach.

## 4. Public API & Signatures
```cpp
namespace slabflux::storage {

static constexpr uint16_t k_journal_magic_sf = 0x4653;  // 'SF'

template<typename Frame>
[[nodiscard]] size_t valid_journal_prefix_bytes(const uint8_t* data, size_t file_size) noexcept;

template<typename Frame, size_t Stride>
[[nodiscard]] size_t valid_journal_strided_prefix_bytes(const uint8_t* data,
                                                        size_t file_size) noexcept;

#if not defined(_WIN32)
template<typename Frame>
[[nodiscard]] size_t truncate_journal_tail(const char* path) noexcept;
#endif

} // namespace slabflux::storage
```
- **`valid_journal_prefix_bytes`**:
  - *Parameters*: `data` (pointer to WAL byte buffer), `file_size` (buffer length in bytes).
  - *Returns*: Byte offset after the last contiguous valid `Frame` (`noexcept`).
- **`valid_journal_strided_prefix_bytes`**:
  - *Parameters*: `data` (pointer to strided WAL buffer), `file_size` (buffer length in bytes).
  - *Returns*: Byte offset after the last contiguous valid `Frame` at `Stride` intervals (`noexcept`).
- **`truncate_journal_tail`** (non-Windows only):
  - *Parameters*: `path` (null-terminated filesystem path to the WAL file).
  - *Returns*: Number of valid bytes retained after `ftruncate`, or `0` on I/O failure or empty file (`noexcept`).

## 5. Internal Dependencies
None (uses only C++ standard headers `<cstddef>`, `<cstdint>`, `<cstring>`, `<vector>`, and POSIX `<fcntl.h>`, `<unistd.h>` on non-Windows platforms).
