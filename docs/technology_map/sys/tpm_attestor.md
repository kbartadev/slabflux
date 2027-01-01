# SlabFlux Sys: TPM Attestor ([`tpm_attestor.hpp`](../../../include/slabflux/sys/tpm_attestor.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Institutional and regulated deployments often require cryptographic proof from hardware silicon that a specific host is running an unmodified binary, but standard C++ / OS TPM stacks (such as TSS2/ESYS libraries) introduce heavy third-party runtime dependencies, dynamic linking overhead, and allocator usage unsuitable for minimal deterministic binaries.
- **What It Is For & Where It Fits:** `slabflux::sys::tpm_attestor` provides a stateless, zero-dependency POSIX file-descriptor interface directly to the Linux TPM 2.0 resource manager (`/dev/tpmrm0`) for device probing (`is_supported()`) and raw TPM 2.0 command execution (`get_identity_quote()`). It serves the `slabflux::sys` layer for measured-boot verification, cluster remote attestation, and `durable_journal` LSN anchoring.

## 1. Architectural Overview
- **Namespace**: `slabflux::sys`
- **Role in SlabFlux**: Hardware identity attestation and measured-environment verification for institutional deployments where regulatory compliance (e.g., SEC/FINRA) requires cryptographic proof that the exact, unmodified binary executed on trusted silicon.
- **Execution & Memory Model**: `tpm_attestor` provides stateless, zero-dependency static methods that communicate directly with the Linux TPM 2.0 resource manager character device (`/dev/tpmrm0`) via POSIX file descriptors (`::access`, `::open`, `::write`, `::read`, `::close`). By writing raw TPM 2.0 binary command streams directly to the kernel device node, it bypasses external TSS2/ESYS libraries and eliminates third-party runtime dependencies. `is_supported()` is `noexcept` and performs no allocations; `get_identity_quote()` allocates a single `std::vector<uint8_t>` for the response buffer.
- **Concurrency Model**: Stateless and thread-safe at the C++ class level; concurrent calls open independent file descriptors to `/dev/tpmrm0` (mediated by the Linux kernel TPM resource manager).

### Architectural Context
In production deployments, TPM 2.0 attestation supports:
- **Measured Boot & Cryptographic Proof**: Querying Platform Configuration Registers (PCRs) and requesting hardware-signed hashes of the `slabflux` executable, shared libraries, and static configuration using a non-extractable silicon-bound private key.
- **Remote Attestation**: Broadcasting the signed payload to the cluster orchestration node to verify node integrity before releasing decryption keys for trading credentials or model weights.
- **Journal Anchoring**: Periodically anchoring hardware-signed markers into the `durable_journal` Logical Sequence Number (LSN) chain for post-mortem auditability.

## 2. Data Structures, Memory Layout & Alignment
`tpm_attestor` is a stateless utility class containing no non-static data members (`sizeof(tpm_attestor) == 1`).

Inside `get_identity_quote()`:
- `tpm_cmd`: A 12-byte stack-allocated `const uint8_t[12]` command buffer:
  - Bytes `0..1`: `0x80, 0x01` (`TPM2_ST_NO_SESSIONS`)
  - Bytes `2..5`: `0x00, 0x00, 0x00, 0x0C` (Command size: 12 bytes, big-endian)
  - Bytes `6..9`: `0x00, 0x00, 0x01, 0x7B` (`TPM2_CC_GetRandom` command code; currently used as a placeholder for `TPM2_CC_Quote`)
  - Bytes `10..11`: `0x00, 0x20` (Requested byte count: 32 bytes)
- `response`: A `std::vector<uint8_t>` pre-sized to 64 zero-initialized bytes for reading the raw TPM response frame.

## 3. Algorithms, Concurrency & Invariants
- **Device Availability Check (`is_supported`)**: Calls `::access("/dev/tpmrm0", R_OK | W_OK) == 0` to verify read/write permissions on the TPM 2.0 resource manager device.
- **Command Execution (`get_identity_quote`)**:
  1. Opens `/dev/tpmrm0` with `O_RDWR | O_CLOEXEC`. Returns `{}` if `fd < 0`.
  2. Writes the 12-byte `tpm_cmd` frame. If `::write` does not write all `sizeof(tpm_cmd)` bytes, closes `fd` and returns `{}`.
  3. Reads up to 64 bytes into `response` and closes `fd` immediately.
  4. **Response Framing**: Checks `n > 10` (the 10-byte TPM 2.0 response header). If valid, erases the leading 10-byte header (`response.erase(response.begin(), response.begin() + 10)`), resizes the vector to `n - 10`, and returns the payload. Otherwise returns `{}`.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {
    class tpm_attestor {
    public:
        [[nodiscard]] static inline bool is_supported() noexcept;
        static std::vector<uint8_t> get_identity_quote();
    };
}
```
- `is_supported()`: Returns `true` if `/dev/tpmrm0` is accessible for both reading and writing; `noexcept`.
- `get_identity_quote()`: Executes the raw TPM 2.0 command stream against `/dev/tpmrm0` and returns the header-stripped response bytes, or an empty `std::vector<uint8_t>` on device open, write, or short-read failure.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
