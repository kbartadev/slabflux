/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * ============================================================================
 * SLABFLUX SOFTWARE ENGINE
 * Copyright (c) 2026 Kristóf Barta (https://github.com/kbartadev)
 * ============================================================================
 * SOURCE-AVAILABLE CODEBASE
 *
 * This source file is distributed under the conditions of the SLABFLUX 
 * SOURCE-AVAILABLE AND ECOSYSTEM LICENSE (the "License").
 *
 * ----------------------------------------------------------------------------
 * CRITICAL WARNING
 * ----------------------------------------------------------------------------
 * This module may execute outside standard OS mediation layers. Incorrect 
 * integration, misconfiguration, or unsafe deployment can result in:
 *
 *   • irreversible data corruption
 *   • kernel instability or panics
 *   • NIC or PCIe bus desynchronization
 *   • undefined hardware state transitions
 *   • permanent loss of system integrity
 *
 * Use only in controlled environments with full understanding of the 
 * architectural constraints and hardware implications.
 *
 * ----------------------------------------------------------------------------
 * USAGE GUIDELINES
 * ----------------------------------------------------------------------------
 * Execution, integration, and deployment by developers is permitted strictly 
 * subject to the conditional grants and structural limitations defined within 
 * the License. Please refer to the License for full terms regarding corporate 
 * deployment and replication.
 *
 * ----------------------------------------------------------------------------
 * LIMITATION OF LIABILITY
 * ----------------------------------------------------------------------------
 * TO THE MAXIMUM EXTENT PERMITTED BY LAW, IN NO EVENT SHALL THE AUTHOR OR 
 * COPYRIGHT HOLDER BE LIABLE FOR ANY CLAIM, DAMAGES, OR OTHER LIABILITY, 
 * WHETHER IN AN ACTION OF CONTRACT, TORT, OR OTHERWISE, ARISING FROM, OUT OF, 
 * OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * ----------------------------------------------------------------------------
 * DISCLAIMER OF WARRANTY
 * ----------------------------------------------------------------------------
 * THIS SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR 
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, 
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 *
 * See accompanying LICENSE and NOTICE files for the integrated terms of use.
 * ============================================================================*
 * @file 02_cluster_causal_mesh_and_wal.cpp
 * @brief Cluster causal replication router (Hybrid Logical Clock) paired with
 *        zero-copy lock-free peer conduit and durable WAL layout check.
 */

#include <cstdint>
#include <cstdio>

#include "slabflux/cluster/causal_mesh.hpp"
#include "slabflux/core/pool.hpp"
#include "slabflux/core/spsc_ring_conduit.hpp"
#include "slabflux/io/durable_journal.hpp"

struct alignas(16) TelemetryFrame {
    uint64_t causal_ts{0};
    uint16_t origin_node_id{0};
    uint16_t payload_size{0};
    uint32_t _pad{0};
    uint64_t metric_value{0};
};

static_assert(slabflux::cluster::CausalEventPayload<TelemetryFrame>);

int main() {
    using PeerPipe = slabflux::core::spsc_ring_conduit<TelemetryFrame*, 64>;
    PeerPipe peer_tx;

    slabflux::cluster::causal_mesh_router<PeerPipe, 4> router;
    router.bind_peer(0, peer_tx);

    slabflux::core::pool<TelemetryFrame, 64> pool;
    auto ev = pool.make();
    if (!ev) return 1;
    ev->metric_value = 9001ULL;

    router.replicate(ev, 0);

    TelemetryFrame* rx = nullptr;
    const bool ok = peer_tx.try_pop(rx) && rx != nullptr && rx->metric_value == 9001ULL && rx->causal_ts != 0;
    std::printf("Cluster causal replication ok=%s ts=0x%llx metric=%llu wal_block=%zuB\n",
                ok ? "YES" : "NO",
                ok ? static_cast<unsigned long long>(rx->causal_ts) : 0ULL,
                ok ? static_cast<unsigned long long>(rx->metric_value) : 0ULL,
                sizeof(slabflux::io::journal_stream_layout<TelemetryFrame>));
    if (rx) pool.release(rx);
    return ok ? 0 : 1;
}
