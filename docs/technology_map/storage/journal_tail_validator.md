# SlabFlux Storage: Journal Tail Validator (`slabflux/storage/journal_tail_validator.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::storage`: Scans a durable log for contiguous valid frames.

- Validates frames stored at a fixed stride (e.g. O_DIRECT 512-byte sectors).
- Truncates a WAL file to the last contiguous valid frame boundary.

## 2. Declared Symbols
- `buffer(...)`
