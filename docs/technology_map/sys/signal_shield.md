# SlabFlux Sys: Signal Shield ([`slabflux/sys/signal_shield.hpp`](../../../include/slabflux/sys/signal_shield.hpp))

## Background & Purpose
- **Why It Exists:** Standard OS threads inherit a signal mask that allows asynchronous POSIX signals (such as `SIGALRM` or `SIGUSR1`) to interrupt execution at arbitrary instructions, forcing kernel-to-user context switches, cache pollution, and tail-latency spikes. Conversely, masking synchronous hardware fault signals (`SIGSEGV`, `SIGABRT`, etc.) causes undefined behavior or infinite hardware spin-deadlocks on faults.
- **What It Is For & Where It Fits:** `signal_shield::block_all_on_current_thread()` blocks all asynchronous signals on the calling thread via `pthread_sigmask(SIG_BLOCK, ...)` while explicitly preserving `SIGSEGV`, `SIGILL`, `SIGFPE`, `SIGBUS`, and `SIGABRT`. It is invoked during deterministic thread ignition by `slabflux::sys::sovereign_thread` (and included in platform setup such as `platform/fabric.hpp`). Call it once at the start of any latency-sensitive worker thread's lifetime.

## 1. Architectural Overview
The `signal_shield` class in namespace `slabflux::sys` provides per-thread POSIX signal isolation for deterministic compute threads. Asynchronous OS signals delivered to a hot-path thread can interrupt execution, trigger non-deterministic context switches, and corrupt latency bounds.

`signal_shield::block_all_on_current_thread()` is intended to be invoked at the start of a worker thread's lifetime to mask all asynchronous signals while preserving synchronous hardware fault and abort signals.

## 2. Data Structures, Memory Layout & Alignment
`signal_shield` is a stateless utility class with no member fields. It operates solely on a stack-allocated `sigset_t` structure.

## 3. Algorithms, Concurrency & Invariants
`block_all_on_current_thread()` performs the following steps:

1. Initializes `sigset_t set` with all signals enabled via `sigfillset(&set)`.
2. Explicitly removes synchronous hardware trap and abort signals via `sigdelset(&set, ...)`:
   - `SIGSEGV` (segmentation fault)
   - `SIGILL` (illegal instruction)
   - `SIGFPE` (floating-point exception)
   - `SIGBUS` (bus error)
   - `SIGABRT` (abort, required for `assert` and test frameworks such as GoogleTest)
   Masking synchronous hardware traps causes undefined behavior or infinite hardware spin-deadlocks on memory/instruction faults.
3. Applies the signal mask to the calling thread only using `pthread_sigmask(SIG_BLOCK, &set, nullptr)`.

Because `pthread_sigmask` modifies only the calling thread's signal mask, this operation is inherently thread-safe.

## 4. Public API & Signatures
- `static void signal_shield::block_all_on_current_thread() noexcept`: Blocks all signals except `SIGSEGV`, `SIGILL`, `SIGFPE`, `SIGBUS`, and `SIGABRT` on the calling thread.
