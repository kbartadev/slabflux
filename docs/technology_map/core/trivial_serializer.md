# SlabFlux Core: Bound Sink & Trivial Serializer

**Header:** [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)  
**Namespace:** `slabflux::core`

## 1. Architectural Overview
`bound_sink.hpp` provides Layer 7–8 ingress/egress boundary adapters for connecting event sources to typed pipelines (`bound_sink`) and for zero-overhead serialization of trivially copyable event structs (`trivial_serializer`). General-purpose serialization frameworks allocate temporary buffers, parse schemas, and copy bytes on the hot path, adding CPU cycles and latency jitter, while coupling event sources directly to concrete pipeline types creates brittle glue code.

`bound_sink` adapts an event source to any typed `Pipeline` exposing `dispatch(ev)` without hard-coding pipeline types, and `trivial_serializer` provides zero-copy `encode()` (returning a direct pointer and `sizeof(Event)`) alongside `memcpy`-based `decode()` for `std::is_trivially_copyable_v` POD structs crossing homogeneous, ABI-identical transports.

## 2. Data Structures & Memory Layout
- **`template<typename Pipeline, typename Event> class bound_sink`**:
  - `Pipeline& pipe_`: Non-owning reference to the target pipeline.
- **`template<typename Event> struct trivial_serializer`**:
  - Stateless utility struct constrained at compile time by `static_assert(std::is_trivially_copyable_v<Event>, "Event must be POD")`.

## 3. Algorithms & Invariants
- **Pipeline Dispatch (`bound_sink::handle`)**: Forwards mutable or `const` `Event` references directly to `pipe_.dispatch(ev)`.
- **Zero-Copy Encoding (`trivial_serializer::encode`)**: Returns a `{ reinterpret_cast<const uint8_t*>(ev), sizeof(Event) }` pair pointing directly to the caller's `Event` object without copying, framing, or byte-swapping.
- **POD Decoding (`trivial_serializer::decode`)**: Copies `sizeof(Event)` bytes from `data` into `out` via `std::memcpy(out, data, sizeof(Event))`.
- **Invariants**:
  - `Event` must satisfy `std::is_trivially_copyable_v<Event>`.
  - `encode` returns a view tied to the lifetime of `ev`; `decode` assumes `data` points to at least `sizeof(Event)` valid bytes and both endpoints share identical ABI layout and endianness.

## 4. Public API & Usage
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

### Example
```cpp
auto [bytes, len] = slabflux::core::trivial_serializer<OrderEvent>::encode(&ev);
OrderEvent decoded;
slabflux::core::trivial_serializer<OrderEvent>::decode(bytes, &decoded);
```

## 5. Headers & Related Docs
- Header: [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)
- Dependencies: [`include/slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
