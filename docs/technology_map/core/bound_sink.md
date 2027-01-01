# SlabFlux Core: Bound Sink ([`slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp))

## 1. Architectural Overview
Naive network-to-pipeline adapters often allocate heap buffers, wrap callbacks in type-erased `std::function` objects, or copy-construct and deserialize messages through dynamic framing layers (e.g., JSON/Protobuf), introducing heap jitter and virtual-call overhead at the ingress boundary.

`slabflux::core::bound_sink` and `slabflux::core::trivial_serializer` provide zero-allocation Layer 7–8 boundary and network adaptation primitives in namespace `slabflux::core` (re-exported via `slabflux/core.hpp`):
- `bound_sink` binds a direct, non-owning reference to a `Pipeline` instance and forwards incoming mutable or `const` `Event` references straight to `pipe_.dispatch(ev)` without intermediate queuing or heap allocation.
- `trivial_serializer` provides zero-copy byte-view encoding and `std::memcpy`-based decoding for trivially copyable POD events at I/O or network boundaries.

## 2. Data Structures, Memory Layout & Alignment

### `bound_sink<Pipeline, Event>`
| Member | Type | Visibility | Description |
| :--- | :--- | :--- | :--- |
| `pipe_` | `Pipeline&` | `private` | Non-owning reference to the target pipeline dispatcher. |

### `trivial_serializer<Event>`
Stateless utility struct with no non-static data members.

### Compile-Time Constraints (`static_assert`)
- `trivial_serializer<Event>` enforces `static_assert(std::is_trivially_copyable_v<Event>, "Event must be POD");`.

## 3. Algorithms, Concurrency & Invariants
- **Forwarding**: `bound_sink::handle` delegates directly to `pipe_.dispatch(ev)` without buffering, queuing, or synchronization. Thread safety depends entirely on `Pipeline::dispatch`.
- **Serialization**:
  - `trivial_serializer::encode(const Event* ev)` reinterprets `ev` as `const uint8_t*` with byte length `sizeof(Event)` (no allocation or copy).
  - `trivial_serializer::decode(const uint8_t* data, Event* out)` copies `sizeof(Event)` bytes from `data` into `out` via `std::memcpy`.
- **Lifetime**: `bound_sink` stores a reference (`Pipeline&`), so the referenced `Pipeline` must outlive the `bound_sink` instance. Neither `encode` nor `decode` performs null-pointer checks.

## 4. Public API & Signatures

```cpp
namespace slabflux::core {
    template<typename Pipeline, typename Event>
    class bound_sink {
    public:
        explicit bound_sink(Pipeline& p);
        void handle(Event& ev);
        void handle(const Event& ev);
    };

    template<typename Event>
    struct trivial_serializer {
        static std::pair<const uint8_t*, std::size_t> encode(const Event* ev);
        static void decode(const uint8_t* data, Event* out);
    };
}
```

- `bound_sink(Pipeline& p)`: Binds the sink to `p`.
- `handle(Event& ev)` / `handle(const Event& ev)`: Dispatches `ev` to `pipe_.dispatch(ev)`.
- `trivial_serializer::encode(const Event* ev)`: Returns `{ reinterpret_cast<const uint8_t*>(ev), sizeof(Event) }`.
- `trivial_serializer::decode(const uint8_t* data, Event* out)`: Copies `sizeof(Event)` bytes from `data` to `out`.

## 5. Internal Dependencies
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
