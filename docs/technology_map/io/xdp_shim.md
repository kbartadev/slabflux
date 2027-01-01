# SlabFlux IO: XDP Shim ([`slabflux/io/xdp_shim.hpp`](../../../include/slabflux/io/xdp_shim.hpp))

## 1. Architectural Overview
Programming `AF_XDP` directly against `<bpf/xsk.h>`, `<bpf/bpf.h>`, and `<linux/if_xdp.h>` requires verbose C configuration structs, manual ring-index macro plumbing, and raw `sendto` or `bpf_map_update_elem` calls that are error-prone and inconsistent across drivers.

The `slabflux::io::xdp_shim` namespace provides a thin, zero-allocation, `noexcept` `inline` C++ abstraction layer over `libbpf` and `AF_XDP` primitives (`umem_params`, `socket_params`, fill/completion/RX/TX ring operations, socket kicks, and BPF `XSKMAP` updates). Composed of stateless free functions operating on caller-owned `xsk_umem`, `xsk_socket`, `xsk_ring_prod`, and `xsk_ring_cons` structures, it eliminates boilerplate configuration and standardizes ring producer/consumer operations directly beneath SlabFlux's kernel-bypass XDP engines (`af_xdp_ingress`, `uring_ingress_xdp`, `uring_egress_xdp`, `uring_duplex_xdp`). Use this shim whenever building or maintaining `AF_XDP` datapaths in SlabFlux.

## 2. Data Structures, Memory Layout & Alignment

### `umem_params` Struct
```cpp
struct umem_params {
    uint32_t fill_size;
    uint32_t comp_size;
    uint32_t frame_size;
    uint32_t headroom;
    uint32_t flags;
};
```
Mapped to `struct xsk_umem_config` inside `umem_create()` (with `frame_headroom = p.headroom`).

### `socket_params` Struct
```cpp
struct socket_params {
    uint32_t rx_size;
    uint32_t tx_size;
    uint32_t xdp_flags;
    uint32_t bind_flags;
};
```
Mapped to `struct xsk_socket_config` inside `socket_create()` (with `libbpf_flags = 0` and `bind_flags = static_cast<__u16>(p.bind_flags)`).

## 3. Algorithms, Concurrency & Invariants
- **UMEM & Socket Lifecycle:** `umem_create()` and `socket_create()` delegate directly to `::xsk_umem__create()` and `::xsk_socket__create()`, returning their `int` status codes (`< 0` on failure). `socket_delete()` and `umem_delete()` wrap `::xsk_socket__delete()` and `::xsk_umem__delete()`.
- **Ring Producer/Consumer Primitives:** `fill_reserve`, `fill_addr`, `fill_submit`, `fill_needs_wakeup`, `tx_desc`, `comp_addr`, `rx_peek`, `rx_desc`, and `rx_release` wrap the corresponding `xsk_ring_prod__*` and `xsk_ring_cons__*` inline helpers.
- **Socket Kick:** `socket_kick()` triggers kernel TX/RX processing via `::sendto(xsk_socket__fd(xsk), NULL, 0, MSG_DONTWAIT, NULL, 0)`.
- **BPF XSKMAP Coordination:** `map_update()` updates a BPF `XSKMAP` entry using `uint32_t` key/value casts via `::bpf_map_update_elem(map_fd, &k_u32, &v_u32, BPF_ANY)`.

## 4. Public API & Signatures
- `struct umem_params`
- `struct socket_params`
- `inline int umem_create(xsk_umem** umem, void* addr, uint64_t size, xsk_ring_prod* fill, xsk_ring_cons* comp, const umem_params& p) noexcept`
- `inline int socket_create(xsk_socket** xsk, const char* ifname, uint32_t queue_id, xsk_umem* umem, xsk_ring_cons* rx, xsk_ring_prod* tx, const socket_params& p) noexcept`
- `inline void socket_delete(xsk_socket* xsk) noexcept`
- `inline void umem_delete(xsk_umem* umem) noexcept`
- `inline uint32_t fill_reserve(xsk_ring_prod* r, uint32_t n, uint32_t* idx) noexcept`
- `inline __u64* fill_addr(xsk_ring_prod* r, uint32_t idx) noexcept`
- `inline const __u64* comp_addr(xsk_ring_cons* r, uint32_t idx) noexcept`
- `inline xdp_desc* tx_desc(xsk_ring_prod* r, uint32_t idx) noexcept`
- `inline void socket_kick(xsk_socket* xsk) noexcept`
- `inline void fill_submit(xsk_ring_prod* r, uint32_t n) noexcept`
- `inline int fill_needs_wakeup(xsk_ring_prod* r) noexcept`
- `inline int socket_fd(xsk_socket* xsk) noexcept`
- `inline uint32_t rx_peek(xsk_ring_cons* r, uint32_t n, uint32_t* idx) noexcept`
- `inline const xdp_desc* rx_desc(xsk_ring_cons* r, uint32_t idx) noexcept`
- `inline void rx_release(xsk_ring_cons* r, uint32_t n) noexcept`
- `inline int map_update(int map_fd, uint32_t key, int sock_fd) noexcept`
