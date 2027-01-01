# SlabFlux Security: Client SPKI Whitelist ([`slabflux/security/client_spki_whitelist.hpp`](../../../include/slabflux/security/client_spki_whitelist.hpp))

## 1. Architectural Overview
Namespace: `slabflux::security`

Standard mutual-TLS client authentication relies on dynamic X.509 certificate-chain parsing, ASN.1 decoding, or `std::unordered_set` / `std::map` lookups, which trigger heap allocations, pointer chasing, and cache misses during the TLS handshake—introducing tail-latency spikes during connection admission in deterministic low-latency systems.

`client_spki_whitelist` replaces dynamic PKI trust-store lookups with a zero-allocation, static-storage Subject Public Key Info (SPKI) allowlist in `slabflux::security` storing up to 512 cache-line-aligned binary keys or hashes (`MAX_KEY_LEN = 64`). Populated during node startup/ignition via `authorize()` and queried during the TLS handshake by `tls_handshake_machine` via `is_authorized()`, it performs a linear scan over contiguous `.bss` memory to maximize hardware sequential prefetching without heap allocations or hash-table pointer chasing.

- **Execution & Memory Model:** Backed by a fixed static array `entries_[512]` of 64-byte cache-line-aligned `whitelist_entry` structs (~32 KiB total in `.bss`) and an atomic `entry_count_`. All methods are `static` and `noexcept`.
- **Concurrency Model:** `authorize()` claims slots atomically via `entry_count_.fetch_add(1, std::memory_order_relaxed)` (intended for startup/ignition registration), while `is_authorized()` loads `entry_count_` with `std::memory_order_acquire`.

## 2. Data Structures, Memory Layout & Alignment

### `class client_spki_whitelist`
- **Compile-Time Constants:**
  - `static constexpr size_t MAX_WHITELIST_ENTRIES = 512;`
  - `static constexpr size_t MAX_KEY_LEN = 64;` (supports SHA-512 digests or large ECDSA keys)
- **Nested `struct alignas(64) whitelist_entry`:**
  - `uint8_t raw_key[MAX_KEY_LEN]` — Binary SPKI key/hash bytes (64 bytes).
  - `uint32_t len` — Valid byte length of `raw_key`.
  - `bool active` — Activation flag set upon registration.
- **Static Storage:**
  - `static inline whitelist_entry entries_[MAX_WHITELIST_ENTRIES]{};`
  - `static inline std::atomic<uint32_t> entry_count_{0};`

## 3. Algorithms, Concurrency & Invariants
- **Registration (`authorize`):**
  1. Atomically reserves an index: `uint32_t idx = entry_count_.fetch_add(1, std::memory_order_relaxed);`.
  2. Bounds check: If `idx >= MAX_WHITELIST_ENTRIES` (`[[unlikely]]` via `SL_EXPECT_FALSE`), returns silently without writing.
  3. Clamps length to `std::min(spki_binary.size(), MAX_KEY_LEN)`, copies bytes into `entries_[idx].raw_key` via `std::memcpy`, and sets `entries_[idx].active = true`.
  - *Concurrency note:* `entry_count_` is incremented with `memory_order_relaxed` before `entries_[idx]` is populated; `authorize()` is intended to complete during single-threaded ignition before concurrent `is_authorized()` calls begin.
- **Verification (`is_authorized`):**
  1. Reads `current_count = entry_count_.load(std::memory_order_acquire)`.
  2. Linearly scans `i = 0 .. current_count - 1` (leveraging hardware sequential prefetching over contiguous 64-byte-aligned entries).
  3. Checks `entry.len == spki_binary.size() && std::memcmp(entry.raw_key, spki_binary.data(), entry.len) == 0`, returning `true` on the first match or `false` if none match.

## 4. Public API & Signatures

### `class client_spki_whitelist`
- `static void authorize(std::string_view spki_binary) noexcept` — Registers a binary SPKI key/hash (up to `MAX_KEY_LEN` = 64 bytes) into the static whitelist.
- `SLAB_HOT static bool is_authorized(std::string_view spki_binary) noexcept` — Scans registered entries and returns `true` if `spki_binary` matches an authorized entry.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
