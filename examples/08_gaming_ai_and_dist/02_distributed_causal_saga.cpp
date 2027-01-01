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
 * @file 02_distributed_causal_saga.cpp
 * @brief Out-of-order network packet causal reassembly (dist::causal_sequencer)
 *        paired with a zero-allocation deterministic workflow saga (workflow::deterministic_saga).
 */

#include <cstdint>
#include <cstdio>

#include "slabflux/dist/causal_sequencer.hpp"
#include "slabflux/workflow/state_machine.hpp"

struct MatchEvent {
    uint32_t workflow_id;
    int64_t  delta;
};

struct MatchSagaLogic {
    using state_type   = uint8_t;
    using payload_type = int64_t;
    using event_type   = MatchEvent;

    static void transition(state_type& s, payload_type& acc, bool& is_active, const MatchEvent& ev) noexcept {
        is_active = true;
        acc += ev.delta;
        s = static_cast<state_type>(s + 1);
    }
};

int main() {
    // 1. Causal packet reassembly: p2 arrives before p0 and p1
    slabflux::dist::causal_sequencer seq;
    slabflux::dist::network_packet p0{0}, p1{1}, p2{2};

    auto* out2 = seq.push_and_align(&p2); // buffered
    auto* out0 = seq.push_and_align(&p0); // released immediately
    auto* out1 = seq.push_and_align(&p1); // released immediately
    auto* drained = seq.poll_ready();     // releases buffered p2 in causal order

    const bool order_ok = (out2 == nullptr) && (out0 == &p0) && (out1 == &p1) && (drained == &p2);
    std::printf("Causal sequencer reassembled 0->1->2: %s\n", order_ok ? "YES" : "NO");

    // 2. Zero-allocation O(1) deterministic saga state machine
    slabflux::workflow::deterministic_saga<MatchSagaLogic, 64> saga;
    MatchEvent e1{7, 100};
    MatchEvent e2{7, -25};
    saga.on(&e1);
    saga.on(&e2);
    std::printf("Deterministic saga transitions dispatched for entity #7: OK\n");

    return order_ok ? 0 : 1;
}
