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
 * @file 03_game_tick_telemetry_and_stack_guard.cpp
 * @brief Lockstep game/simulation tick loop using stack pre-faulting (sys::stack_guard),
 *        fixed-point physics (math::fixed_topology_synthesis), and cache-isolated telemetry.
 */

#include <cstdint>
#include <cstdio>

#include "slabflux/math/fixed_math.hpp"
#include "slabflux/supplemental/telemetry.hpp"
#include "slabflux/sys/stack_guard.hpp"

struct PlayerSim {
    int64_t pos_x{0};
    int64_t vel_x{0};

    void on(const int64_t* dt_fixed) noexcept {
        // Q16.16 fixed-point integration (deterministic across every client CPU)
        pos_x += (vel_x * (*dt_fixed)) >> 16;
    }
};

int main() {
    using Q16 = slabflux::math::fixed_topology_synthesis<16>;

    // Pre-fault 64 KiB of stack during startup to avoid runtime page faults
    slabflux::sys::stack_guard::pre_fault_stack(64);

    // Wrap simulation node with cache-isolated wait-free telemetry
    PlayerSim player{};
    player.pos_x = Q16::from_double(0.0);
    player.vel_x = Q16::from_double(10.0); // 10 units/sec
    slabflux::supplemental::telemetry_wrapper<PlayerSim> sim(player);

    const int64_t dt = Q16::from_double(1.0 / 60.0); // 60 Hz lockstep tick
    for (int tick = 0; tick < 60; ++tick) {
        sim.on(&dt);
    }

    const double final_x = Q16::to_double(player.pos_x);
    std::printf("Lockstep 60Hz game physics: 60 ticks @ 10 u/s -> x=%.2f (expected ~10.00)\n", final_x);
    return (final_x > 9.9 && final_x < 10.1) ? 0 : 1;
}
