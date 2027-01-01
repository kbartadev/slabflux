# SlabFlux Sys: TLS Accelerator ([`slabflux/sys/tls_accelerator.hpp`](../../../include/slabflux/sys/tls_accelerator.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Performing TLS record encryption in user space (e.g., via OpenSSL `SSL_write`) requires extra buffer copies, user-space cipher execution, and memory-management overhead on the hot I/O path. Additionally, passing key structures into kernel `setsockopt` calls from unpinned stack memory risks page-fault latency spikes and leaves sensitive key material resident in stack frames.
- **What It Is For & Where It Fits:** `tls_accelerator` offloads `TLS 1.2 AES-GCM-256` transmit encryption directly to Linux Kernel TLS (`kTLS`) and NIC hardware via `TCP_ULP` (`"tls"`) and `SOL_TLS` (`TLS_TX`). It pins (`::mlock`) and flushes (`_mm_clwb` + `_mm_sfence`) the staging `tls12_crypto_info_aes_gcm_256` descriptor before installation and scrubs it with `::explicit_bzero` afterward. Network transport code calls `attach_aes_gcm_crypto(fd, tx)` immediately after the TLS handshake completes to enable zero-copy encrypted `send()`/`sendfile()` paths.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`tls_accelerator` provides a Kernel TLS (`kTLS`) offload interface for zero-copy encrypted TCP transport. It elevates a connected TCP socket to the `"tls"` Upper Layer Protocol (ULP) and installs an `AES-GCM-256` transmit context (`TLS_TX`) directly into the kernel/NIC offload path, eliminating user-space encryption jitter.

To prevent microsecond latency spikes from kernel page faults during `setsockopt`, the staging key-material struct is pinned into physical RAM (`::mlock`) and flushed to the memory controller (`_mm_clwb` + `_mm_sfence`), then scrubbed from user-space with `::explicit_bzero`.

## 2. Data Structures, Memory Layout & Alignment

### `class tls_accelerator`
Stateless utility class containing `crypto_context` and static offload methods.

### `struct tls_accelerator::crypto_context`
User-space staging descriptor for `TLS 1.2 AES-GCM-256` transmit keys:

| Field | Type | Size | Description |
| :--- | :--- | :--- | :--- |
| `key` | `uint8_t[32]` | 32 bytes | 256-bit AES encryption key. |
| `iv` | `uint8_t[12]` | 12 bytes | Initialization vector. |
| `salt` | `uint8_t[4]` | 4 bytes | 4-byte GCM salt. |
| `rec_seq` | `uint64_t` | 8 bytes | 64-bit TLS record sequence number. |

## 3. Algorithms, Concurrency & Invariants
- **kTLS Hardware Offload Attachment (`attach_aes_gcm_crypto(int fd, const crypto_context& tx)`)**:
  1. **ULP Elevation**: Calls `::setsockopt(fd, IPPROTO_TCP, TCP_ULP, "tls", sizeof("tls"))`. Returns `false` immediately if the kernel refuses ULP `"tls"` elevation.
  2. **Context Marshaling**: Zero-initializes `struct tls12_crypto_info_aes_gcm_256 info{}`, sets `info.info.version = TLS_1_2_VERSION` and `info.info.cipher_type = TLS_CIPHER_AES_GCM_256`, and copies `tx.key`, `tx.iv`, `tx.salt`, and `tx.rec_seq` into `info`.
  3. **Pre-Faulting & Cache-Line Writeback**: Calls `::mlock(&info, sizeof(info))` to lock the stack struct in physical RAM, issues `_mm_clwb(&info)` to write back the cache line, and executes `_mm_sfence()` to order the store before the syscall.
  4. **TX Key Installation**: Calls `::setsockopt(fd, SOL_TLS, TLS_TX, &info, sizeof(info))` and captures `success = (ret == 0)`.
  5. **Key Scrubbing**: Unconditionally calls `::explicit_bzero(&info, sizeof(info))` before returning `success` to prevent keying material from lingering in stack memory or core dumps.
- **Support Probe (`is_supported()`)**:
  - Currently returns `true` unconditionally.
- **Edge Cases & Concurrency**:
  - `attach_aes_gcm_crypto` is `noexcept` and uses only stack-local state (`info`), making it safe to call concurrently across distinct socket file descriptors `fd`.
  - Note: `::mlock(&info, sizeof(info))` locks the underlying page(s) containing the stack frame without a corresponding `::munlock`; callers should account for `RLIMIT_MEMLOCK` if invoking repeatedly across many threads/stacks.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {

class tls_accelerator {
public:
    struct crypto_context {
        uint8_t key[32];
        uint8_t iv[12];
        uint8_t salt[4];
        uint64_t rec_seq;
    };

    static bool attach_aes_gcm_crypto(int fd, const crypto_context& tx) noexcept;
    static bool is_supported() noexcept;
};

} // namespace slabflux::sys
```
- **`static bool attach_aes_gcm_crypto(int fd, const crypto_context& tx) noexcept`**: Elevates `fd` to `"tls"` ULP, pre-faults/flushes a `tls12_crypto_info_aes_gcm_256` structure, binds `TLS_TX`, scrubs `info` with `::explicit_bzero`, and returns `true` on `setsockopt` success.
- **`static bool is_supported() noexcept`**: Returns `true`.
