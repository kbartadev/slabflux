# Foundation: chaos_engine.hpp

**Header:** [`include/slabflux/supplemental/chaos_engine.hpp`](../../../include/slabflux/supplemental/chaos_engine.hpp)

## Background & Purpose
- **Why It Exists (The Problem):** Distributed replication and ingress pipelines rarely encounter packet drops or payload bit-flips in clean local unit tests, leaving NACK/snapshot recovery paths and checksum/ingress validation untested until production failures occur.
- **What It Is For & Where It Fits:** `chaos_engine.hpp` is a lightweight fault-injection utility (`chaos_engine`) in `slabflux::supplemental` that intercepts outgoing `core::wire_frame_lsn<T>` frames and probabilistically drops them or flips a random payload byte (`^= 0xFF`). Engineers insert it on outbound test paths to verify downstream NACK/snapshot recovery and frame integrity checks under controlled fault rates.

## 1. Architectural Overview
Namespace: `slabflux::supplemental`

`chaos_engine` is a lightweight fault-injection utility for hardening distributed SlabFlux pipelines. It injects non-deterministic packet drops and payload bit-flips into outgoing `core::wire_frame_lsn<T>` frames to exercise NACK/snapshot recovery paths and secure ingress/checksum validation under controlled fault conditions.

## 2. Data Structures, Memory Layout & Alignment
- **`class chaos_engine`**:
  - `std::mt19937 gen_{std::random_device{}()}`: Mersenne Twister PRNG seeded from `std::random_device` at construction.
  - `float drop_probability_ = 0.0f`: Probability threshold in `[0.0f, 1.0f]` for dropping an outgoing frame.
  - `float corruption_probability_ = 0.0f`: Probability threshold in `[0.0f, 1.0f]` for flipping all bits of a random byte in `frame.payload`.

## 3. Algorithms, Concurrency & Invariants
- **`process_outgoing(core::wire_frame_lsn<T>& frame)`**:
  - Draws uniform floats in `[0.0f, 1.0f)` using `std::uniform_real_distribution<float> dist(0.0f, 1.0f)`:
    1. **Packet Loss Simulation**: If `dist(gen_) < drop_probability_`, returns `false` (simulating a frame lost on the wire, triggering NACK or snapshot recovery downstream).
    2. **Bit-Flip Simulation**: If `dist(gen_) < corruption_probability_`, reinterprets `&frame.payload` as `uint8_t*` and XORs `bytes[gen_() % sizeof(T)] ^= 0xFF`, corrupting one byte of the payload before returning `true`.
- **Concurrency**: `std::mt19937` is not thread-safe; each `chaos_engine` instance must be used from a single thread or externally synchronized.

## 4. Public API & Signatures
```cpp
namespace slabflux::supplemental {

class chaos_engine {
public:
    void set_probabilities(float drop, float corrupt);

    template<typename T>
    bool process_outgoing(core::wire_frame_lsn<T>& frame);
};

} // namespace slabflux::supplemental
```
- **`set_probabilities(float drop, float corrupt)`**: Configures `drop_probability_` and `corruption_probability_`.
- **`process_outgoing(core::wire_frame_lsn<T>& frame)`**: Evaluates drop and corruption faults against `frame`; returns `true` if the frame survives (possibly with a corrupted payload byte) or `false` if dropped.

## 5. Internal Dependencies
- [`slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)

## Bibliography
1. Rosenthal, Casey, et al. "Chaos Engineering", O'Reilly Media, 2017.
