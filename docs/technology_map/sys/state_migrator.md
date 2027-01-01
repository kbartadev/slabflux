# SlabFlux Sys: State Migrator ([`slabflux/sys/state_migrator.hpp`](../../../include/slabflux/sys/state_migrator.hpp))

## 1. Architectural Overview
Namespace: `slabflux::sys`

Upgrading stateful services via intermediate serialization formats (such as JSON or Protobuf) or hand-written per-version conversion code introduces allocation overhead, parsing latency, and maintenance burden when in-memory struct layouts evolve across software releases.

`state_migrator` provides schema-driven binary state continuity across software versions for "Live-Upgrade" and state-handover paths. Rather than requiring serialized intermediate formats, `state_migrator::migrate()` performs direct binary projection by copying matching fields from an old in-memory state buffer to a new memory layout using field descriptors (`name`, `offset`, `size`) from `slabflux::sys::schema`. Callers should pre-initialize `new_state` for any fields absent in `old_s` and ensure non-overlapping buffers before invoking `migrate()`.

## 2. Data Structures, Memory Layout & Alignment
`state_migrator` is a stateless utility class with a single static method (`migrate`). It defines no instance fields or alignment attributes.

## 3. Algorithms, Concurrency & Invariants
- **Field-by-Field Layout Projection**:
  - Iterates over every field descriptor `new_field` returned by `new_s.get_fields()`.
  - Looks up a field with the same `new_field.name` in `old_s` via `old_s.find_field(new_field.name)`.
  - When a matching field exists in `old_s`, performs `std::memcpy` of `new_field.size` bytes from `static_cast<const char*>(old_state) + old_field->offset` to `static_cast<char*>(new_state) + new_field.offset`.
- **Edge Cases & Preconditions**:
  - Fields present only in `new_s` (not found in `old_s`) are left untouched in `new_state`; callers are responsible for pre-initializing `new_state` (e.g., zero-initialization or defaults) prior to calling `migrate`.
  - Fields present only in `old_s` are ignored.
  - Assumes `old_state` and `new_state` are non-overlapping buffers large enough for their respective schemas, and that matching field names share compatible binary sizes (`new_field.size` bytes readable at `old_field->offset`).

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {

class state_migrator {
public:
    static void migrate(const void* old_state, void* new_state,
                        const schema& old_s,
                        const schema& new_s);
};

} // namespace slabflux::sys
```
- **`static void migrate(const void* old_state, void* new_state, const schema& old_s, const schema& new_s)`**: Copies each field in `new_s` that has a matching name in `old_s` from `old_state` to `new_state` using their respective byte offsets and `new_field.size`.

## 5. Internal Dependencies
- [`slabflux/sys/schema.hpp`](../../../include/slabflux/sys/schema.hpp) — provides `schema` (`get_fields()`, `find_field()`).
