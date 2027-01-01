#!/usr/bin/env bash
set -euo pipefail

# SlabFlux B05 Bare-Metal Kernel-Bypass Qualification Helper
# Usage:
#   ./run_b05_baremetal.sh --check          # Safe read-only preflight audit
#   sudo ./run_b05_baremetal.sh --run <pci> # Run DPDK testpmd baseline (dedicated NIC only!)

MODE="${1:---check}"
PCI_ADDR="${2:-}"

echo "=== SlabFlux B05 Bare-Metal Preflight ==="
echo "kernel:     $(uname -r)"
echo "arch:       $(uname -m)"
echo "cpus:       $(nproc) online ($(cat /sys/devices/system/cpu/online 2>/dev/null || echo unknown))"
echo "smt:        $(cat /sys/devices/system/cpu/smt/control 2>/dev/null || echo unknown)"
echo "isolcpus:   $(tr ' ' '\n' < /proc/cmdline | grep '^isolcpus=' || echo none)"
echo "nohz_full:  $(tr ' ' '\n' < /proc/cmdline | grep '^nohz_full=' || echo none)"
echo "hugepages:  $(awk '/HugePages_Total:/ {print $2}' /proc/meminfo) total, $(awk '/HugePages_Free:/ {print $2}' /proc/meminfo) free"
echo "numa_nodes: $(ls -d /sys/devices/system/node/node[0-9]* 2>/dev/null | wc -l)"
echo "dpdk_ver:   $(pkg-config --modversion libdpdk 2>/dev/null || echo missing)"
echo "uring_ver:  $(pkg-config --modversion liburing 2>/dev/null || echo missing)"
echo "euid:       $(id -u) ($(id -un))"

if command -v dpdk-devbind.py >/dev/null 2>&1; then
    echo "--- dpdk-devbind.py --status-dev net ---"
    dpdk-devbind.py --status-dev net || true
else
    echo "dpdk-devbind.py: not installed"
fi

if [[ "${MODE}" == "--check" ]]; then
    echo ""
    echo "[INFO] Read-only check complete. To run wire-to-wire B05 on a dedicated NIC:"
    echo "  1. Reserve hugepages:   echo 1024 | sudo tee /sys/kernel/mm/hugepages/hugepages-2048kB/nr_hugepages"
    echo "  2. Bind spare NIC:      sudo dpdk-devbind.py -b vfio-pci <PCI_ADDR>"
    echo "  3. Run baseline:        sudo $0 --run <PCI_ADDR>"
    exit 0
fi

if [[ "${MODE}" == "--run" ]]; then
    if [[ "$(id -u)" -ne 0 ]]; then
        echo "[ERROR] --run requires root privileges." >&2
        exit 1
    fi
    if [[ -z "${PCI_ADDR}" ]]; then
        echo "[ERROR] Provide a dedicated NIC PCI address (e.g. 0000:05:00.0)." >&2
        exit 1
    fi
    if ! command -v dpdk-testpmd >/dev/null 2>&1; then
        echo "[ERROR] dpdk-testpmd not found (install dpdk package)." >&2
        exit 1
    fi
    echo "[INFO] Starting DPDK testpmd io-forward baseline on ${PCI_ADDR}..."
    exec dpdk-testpmd -l 0-1 -n 4 -a "${PCI_ADDR}" -- \
        --forward-mode=io --nb-cores=1 --rxd=1024 --txd=1024 --burst=32 --stats-period=1
fi

echo "[ERROR] Unknown mode: ${MODE}" >&2
exit 2
