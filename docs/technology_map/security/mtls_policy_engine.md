# SlabFlux Security: mTLS Policy Engine ([`slabflux/security/mtls_policy_engine.hpp`](../../../include/slabflux/security/mtls_policy_engine.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Evaluating per-subnet mutual TLS (mTLS) requirements using `std::vector`, hash maps, or mutex-guarded rule tables introduces heap allocations, pointer chasing, and lock contention on the connection-accept hot path.
- **What It Is For & Where It Fits:** Provides a lock-free, fixed-capacity (`MAX_RULES = 128`) static IPv4 subnet policy table (`mtls_policy_engine`) with 16-byte-aligned `subnet_rule` entries. Control-plane startup code (such as `src/ai_system_runner.cpp`) registers mandatory mTLS subnets via `enforce_for_subnet`, and ingress/TLS handshake paths query `is_mtls_required(src_ip)` with zero heap allocation or locking.

## 1. Architectural Overview
Namespace: `slabflux::security`

`mtls_policy_engine` is a static policy engine that manages IPv4 subnet-level rules for enforcing mutual TLS (mTLS) client certificate verification on high-security ingress paths.

- **Role in SlabFlux**: Evaluated on incoming connections/handshakes to determine whether a source IPv4 address falls within a subnet that mandates client certificate authentication.
- **Memory & Concurrency Model**: Stores rules in a fixed-capacity static inline array (`MAX_RULES = 128`) indexed by an atomic counter (`rule_count_`). Avoids heap allocation and locks on the hot read path.

## 2. Data Structures, Memory Layout & Alignment
`class mtls_policy_engine`:
- `struct alignas(16) subnet_rule` (private nested struct):
  - `uint32_t network` — masked IPv4 network address.
  - `uint32_t mask` — IPv4 subnet mask.
  - `bool active` — rule activation flag.
  - Aligned to 16 bytes (`alignas(16)`) for compact, aligned array traversal.
- Static members:
  - `static constexpr size_t MAX_RULES = 128` — maximum number of enforceable subnet rules.
  - `static inline subnet_rule rules_[MAX_RULES]{}` — zero-initialized static rule table.
  - `static inline std::atomic<uint32_t> rule_count_{0}` — number of registered rules.

## 3. Algorithms, Concurrency & Invariants
- **Rule Registration (`enforce_for_subnet`)**:
  - Atomically reserves a slot via `rule_count_.fetch_add(1, std::memory_order_relaxed)`.
  - If `idx >= MAX_RULES` (hinted unlikely via `SL_EXPECT_FALSE`), returns immediately without writing to `rules_`.
  - Writes `{ network_ip, mask, true }` to `rules_[idx]`.
  - Note: Because `fetch_add` increments `rule_count_` with `relaxed` ordering *before* `rules_[idx]` is populated, concurrent readers in `is_mtls_required()` should not race with initialization; rules are intended to be configured during startup/control-plane setup before hot-path traffic, or under external synchronization. Additionally, if `MAX_RULES` is exceeded, `rule_count_` continues to increment past 128, so callers must stay within `MAX_RULES`.
- **Policy Evaluation (`is_mtls_required`)**:
  - Loads `current_count = rule_count_.load(std::memory_order_acquire)`.
  - Linearly scans `i = 0 .. current_count - 1`, checking `(src_ip & rules_[i].mask) == rules_[i].network`.
  - Returns `true` on the first match, `false` otherwise.
  - Marked `SLAB_HOT` and `noexcept`.

## 4. Public API & Signatures
```cpp
namespace slabflux::security {

class mtls_policy_engine {
public:
    static void enforce_for_subnet(uint32_t network_ip, uint32_t mask) noexcept;
    SLAB_HOT static bool is_mtls_required(uint32_t src_ip) noexcept;
};

} // namespace slabflux::security
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
