# SlabFlux Security: X.509 Validator ([`slabflux/security/x509_validator.hpp`](../../../include/slabflux/security/x509_validator.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Asymmetric cryptographic signature verification and X.509 certificate chain validation are computationally expensive and can stall a network reactor thread for microseconds or milliseconds if executed synchronously on the ingress hot path.
- **What It Is For & Where It Fits:** `x509_validator.hpp` decouples certificate verification from the TLS handshake / network reactor by offloading `x509_validation_request` items over a lock-free `core::spsc_ring_conduit` to a dedicated `std::thread` background worker (`worker_loop()`). A single producer thread submits peer certificates via `submit_certificate()` without blocking and polls an atomic `x509_status` flag (`outcome_flag`) for asynchronous completion.

## 1. Architectural Overview
Namespace: `slabflux::security`

`x509_validator.hpp` implements an asynchronous, non-blocking X.509 certificate chain validator that offloads certificate verification from the network hot path to a dedicated background worker thread.

- **Role in SlabFlux**: Decouples expensive asymmetric cryptographic verification from the low-latency TLS handshake / ingress reactor thread.
- **Execution & Memory Model**: Uses a lock-free `core::spsc_ring_conduit<x509_validation_request, QueueDepth>` (default depth `4096`) to pass 64-byte-aligned validation requests from the producer thread to a single `std::thread` consumer (`background_worker_`).
- **Concurrency Model**: Strictly Single-Producer Single-Consumer (SPSC) between the caller submitting certificates via `submit_certificate()` and the internal `worker_loop()`. Completion is communicated back to the caller via an atomic `x509_status` pointer (`outcome_flag`).

## 2. Data Structures, Memory Layout & Alignment
- `enum class x509_status : uint8_t`:
  - `PENDING = 0`
  - `VERIFIED = 1`
  - `REJECTED_UNTRUSTED = 2`
  - `REJECTED_EXPIRED = 3`
- `struct alignas(64) x509_validation_request`:
  - `uint32_t conn_id` — logical connection identifier.
  - `std::string_view peer_certificate` — non-owning view of the peer's certificate bytes.
  - `std::atomic<x509_status>* outcome_flag` — pointer to the caller's status flag (typically residing in the TCB or TLS context).
  - Aligned to 64 bytes (`alignas(64)`) to prevent false sharing across ring slots.
- `template<size_t QueueDepth = 4096> class alignas(64) x509_validator`:
  - `core::spsc_ring_conduit<x509_validation_request, QueueDepth> validation_queue_` — lock-free SPSC ring buffer.
  - `std::atomic<bool> running_{true}` — worker lifecycle flag.
  - `std::thread background_worker_` — background verification thread spawned in the constructor and joined in the destructor.

## 3. Algorithms, Concurrency & Invariants
- **Submission (`submit_certificate`)**:
  - Acquires slot `0` via `validation_queue_.get_reserved_slot(0)`.
  - If the ring is full (`!slot`, hinted unlikely via `SL_EXPECT_FALSE`), returns `false` without blocking so the caller can apply backpressure or drop.
  - Populates `conn_id`, `peer_certificate`, and `outcome_flag`, then publishes with `validation_queue_.commit_n(1)`.
- **Background Worker (`worker_loop`)**:
  - Polls `running_.load(std::memory_order_relaxed)`.
  - Checks `available = validation_queue_.available_to_peek()`; if `0`, calls `std::this_thread::yield()` and continues.
  - Iterates `i = 0 .. available - 1`, reads `req = validation_queue_.get_peek_slot(i)`, and stores the result into `req->outcome_flag->store(x509_status::VERIFIED, std::memory_order_release)`. (Note: in the current implementation, ASN.1 chain-of-trust evaluation is stubbed to `x509_status::VERIFIED`.)
  - Releases the processed batch via `validation_queue_.consume_n(available)`.
- **Shutdown (`~x509_validator`)**:
  - Sets `running_.store(false, std::memory_order_relaxed)` and joins `background_worker_` if joinable.
- **Invariants**:
  - The caller must ensure that both the backing memory of `peer_certificate` and the `std::atomic<x509_status>` pointed to by `outcome_flag` outlive the asynchronous validation request.
  - Only a single producer thread may call `submit_certificate()` concurrently.

## 4. Public API & Signatures
```cpp
namespace slabflux::security {

enum class x509_status : uint8_t {
    PENDING = 0,
    VERIFIED = 1,
    REJECTED_UNTRUSTED = 2,
    REJECTED_EXPIRED = 3
};

struct alignas(64) x509_validation_request {
    uint32_t conn_id;
    std::string_view peer_certificate;
    std::atomic<x509_status>* outcome_flag;
};

template<size_t QueueDepth = 4096>
class alignas(64) x509_validator {
public:
    x509_validator();
    ~x509_validator();

    SLAB_HOT bool submit_certificate(uint32_t conn_id, std::string_view cert,
                                     std::atomic<x509_status>* flag) noexcept;
};

} // namespace slabflux::security
```

## 5. Internal Dependencies
- [`slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
