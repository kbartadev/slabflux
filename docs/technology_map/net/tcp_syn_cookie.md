# SlabFlux Net: TCP SYN Cookie ([`slabflux/net/tcp_syn_cookie.hpp`](../../../include/slabflux/net/tcp_syn_cookie.hpp))

## 1. Architectural Overview
Standard TCP stacks allocate half-open connection state (SYN queue entries or TCBs) upon receiving every `SYN` packet, allowing SYN flood attacks to exhaust memory and contend connection tables, while software-only hash functions or mutex-guarded replay tables add latency jitter and cross-core contention on high-rate ingress paths. Within `slabflux::net`, `tcp_syn_cookie` provides stateless, cryptographically secure, hardware-accelerated TCP SYN cookie generation and validation (RFC 4987) for both IPv4 and IPv6 connections.

Using Intel AES-NI intrinsics (`_mm_aesenc_si128`, `_mm_aesenclast_si128`) in CBC-MAC mode, it defends against SYN flood attacks on the TCP ingress path by cryptographically authenticating returning `ACK` handshakes before any `tcp_transmission_control_block` is allocated. Key material (`rk[11]`) is seeded once during `engine::ignite()` via `seed_keys()` with `acquire`/`release` synchronization on `is_seeded`, while hot-path `generate`/`validate` operations remain lock-free and `noexcept`, backed by atomic arrays (`mac_registry`, `replay_cache`) and `global_temporal_registry` with `memory_order_relaxed`.

## 2. Data Structures, Memory Layout & Alignment
### `struct cookie_status`
- `bool is_valid` — True if the SYN-ACK/ACK cookie passed temporal, cryptographic, registry, and replay checks.
- `uint16_t mss` — Decoded Maximum Segment Size from `mss_table`.

### `struct tcp_syn_cookie`
- `static inline __m128i rk[11]` — 11 AES-128 round keys.
- `static inline std::atomic<bool> is_seeded{false}` — Initialization guard.
- `static inline std::atomic<uint32_t> replay_cache[4096]` — 4096-entry O(1) spatial hash cache storing seen 24-bit MACs.
- `static inline std::atomic<uint64_t> mac_registry[65536]` — 64K-entry registry storing full 64-bit MACs to prevent 24-bit truncation collisions.
- `static inline std::atomic<uint32_t> global_temporal_registry{0}` — Monotonic floor for `get_time_counter()`.
- `static constexpr uint16_t mss_table[8] = {64, 256, 512, 536, 1024, 1440, 1460, 8960}` — 3-bit encoded MSS lookup table.

## 3. Algorithms, Concurrency & Invariants
- **Key Seeding (`seed_keys`):**
  - Fast-paths out if `is_seeded.load(std::memory_order_acquire)` is true.
  - Reads `sizeof(rk)` bytes from `/dev/urandom`. If that fails, falls back to `_rdrand64_step` (with a 1000-retry guard per 64-bit half), and if RdRand stalls, falls back to `__rdtsc() ^ reinterpret_cast<uintptr_t>(&r1/r2)`.
  - Publishes keys via `is_seeded.store(true, std::memory_order_release)`.
- **Monotonic Time Counter (`get_time_counter`):**
  - Reads `CLOCK_MONOTONIC_COARSE`, shifts `tv_sec >> 6` (64-second ticks), and clamps against `global_temporal_registry` (`memory_order_relaxed`) to guarantee monotonicity.
- **AES-128 CBC-MAC:**
  - **IPv4 (`compute_mac`):** 2-block CBC-MAC over `(src_ip, dst_ip, (src_port << 16) | dst_port, client_isn)` folded into `(t, 0, 0, 0)`.
  - **IPv6 (`compute_mac_ipv6`):** 3-block CBC-MAC over `src_ip[0..1]`, folded into `dst_ip[0..1]`, folded into `(t, client_isn, (src_port << 16) | dst_port, 0)`.
  - Returns the lower 64 bits via `_mm_extract_epi64(..., 0)`.
- **RFC 4987 Cookie Encoding (`generate` / `generate_ipv6`):**
  - Masks `t &= 0x1F` (5-bit timestamp mod 32), selects the largest `mss_table[i] <= client_mss` (3-bit `mss_idx`), and takes the bottom 24 bits of `full_mac`.
  - Stores `full_mac` in `mac_registry[reg_idx]` (`reg_idx = (src_ip ^ src_port ^ client_isn) & 0xFFFF` for IPv4; `src_ip[0] ^ src_ip[1] ^ src_port ^ client_isn` for IPv6).
  - Returns `client_isn + (((t & 0x1F) << 27) | ((mss_idx & 0x7) << 24) | (mac & 0x00FFFFFF))`.
- **Validation (`validate` / `validate_ipv6`):**
  1. Unpacks `cookie = server_isn - client_isn` into `t_rx`, `mss_idx`, `mac_rx`.
  2. Rejects if `((t_local - t_rx) & 0x1F) >= 2` (cookie older than ~2 time periods).
  3. Recomputes `full_mac` with `original_t = (t_local - diff) & 0x1F` and verifies `mac_rx == (full_mac & 0x00FFFFFF)`.
  4. Verifies `mac_registry[reg_idx].load(std::memory_order_relaxed) == full_mac`.
  5. Checks and updates `replay_cache[mac_rx & 4095]` to reject replayed cookies.

## 4. Public API & Signatures
- `static void seed_keys() noexcept` — Seeds the 11 AES-128 round keys (must be called during `engine::ignite()`).
- `static inline uint32_t get_time_counter() noexcept` — Returns monotonic 64-second tick counter.
- `static inline uint64_t compute_mac(uint32_t src_ip, uint16_t src_port, uint32_t dst_ip, uint16_t dst_port, uint32_t client_isn, uint32_t t) noexcept`
- `static inline uint32_t generate(uint32_t src_ip, uint16_t src_port, uint32_t dst_ip, uint16_t dst_port, uint32_t client_isn, uint16_t client_mss, uint64_t current_time_ms = 0) noexcept`
- `static inline cookie_status validate(uint32_t src_ip, uint16_t src_port, uint32_t dst_ip, uint16_t dst_port, uint32_t server_isn, uint32_t client_isn, uint64_t current_time_ms = 0) noexcept`
- `static inline uint64_t compute_mac_ipv6(const uint64_t src_ip[2], uint16_t src_port, const uint64_t dst_ip[2], uint16_t dst_port, uint32_t client_isn, uint32_t t) noexcept`
- `static inline uint32_t generate_ipv6(const uint64_t src_ip[2], uint16_t src_port, const uint64_t dst_ip[2], uint16_t dst_port, uint32_t client_isn, uint16_t client_mss, uint64_t current_time_ms = 0) noexcept`
- `static inline cookie_status validate_ipv6(const uint64_t src_ip[2], uint16_t src_port, const uint64_t dst_ip[2], uint16_t dst_port, uint32_t server_isn, uint32_t client_isn, uint64_t current_time_ms = 0) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
