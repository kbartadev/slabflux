# SLABFLUX Storage Technology Map: Index

**Why it exists:** Traditional synchronous disk logging, heap-allocated serialization, and unvalidated write-ahead logs introduce blocking I/O stalls and risk torn-record corruption on crash recovery. The `storage` subsystem provides zero-copy, sector-aligned persistence, deterministic log replay, and crash-safe tail validation without disturbing the hot-path compute pipeline.

**How it fits into SlabFlux:** Write-path components (`durable_sink`, `durable_sink_base`) reserve pre-allocated slots directly inside memory-mapped or `io_uring`-backed journals (`slabflux::io::durable_journal` or custom `JournalType`). On recovery or deterministic replay, `durable_source` runs on a dedicated I/O thread to stream persisted `core::POD` events into a `DomainType` and `TargetConduit`, while `journal_tail_validator` strips any incomplete trailing frames prior to replay.

## 1. Asynchronous Persistence
- [Blueprint: Storage](./blueprint_storage.md) — Architectural role, API quick-reference, and integration constraints for `durable_sink`, `durable_source`, and `journal_tail_validator`.
- [Foundation: Storage](./foundation_storage.md) — Hardware and theoretical basis for zero-copy WAL slot reservation, cache-line-strided replay, and torn-tail recovery.

## 2. Components & Additional References
- [Durable Journal Docs](./durable_journal.md) — Append-only, `mmap`-backed (`MAP_SHARED | MAP_POPULATE`) write-ahead log (`slabflux::io::durable_journal`) with 512-byte sector strides and cache-line-isolated watermarks.
- [Durable Sink Docs](./durable_sink.md) — Asynchronous, kernel-bypass persistence terminal (`durable_sink_base`, `durable_sink`) wrapping `durable_journal` or `io_uring` `SQPOLL` queues.
- [Storage Docs](./storage.md) — Consolidated reference covering `durable_journal`, `durable_sink`, `durable_source`, and `journal_tail_validator` layouts and invariants.

## Source-Aligned Header Docs
- [Durable Source Docs](./durable_source.md) — Blocking 64-byte-strided `::pread` replay reader (`durable_source.hpp`) streaming `core::POD` events into a `DomainType` and `TargetConduit`.
- [Durable Storage Docs](./durable_storage.md) — Alternative sequential `OS_READ` replay reader (`durable_storage.hpp`) with an `O_DIRECT` all-zero padding block guard.
- [Journal Tail Validator Docs](./journal_tail_validator.md) — Crash-recovery prefix scanner (`k_journal_magic_sf = 0x4653`) and POSIX `::ftruncate` torn-tail cleaner.
