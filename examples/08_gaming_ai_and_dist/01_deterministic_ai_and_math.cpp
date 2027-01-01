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
 * @file 01_deterministic_ai_and_math.cpp
 * @brief Deterministic AI activation/inference policies, fixed-point math, and LSN-seeded RNG
 *        for reproducible robotics, game AI, and real-time inference loops.
 */

#include <cstdint>
#include <cstdio>

#include "slabflux/ai/deterministic_ai_core.hpp"
#include "slabflux/compute/reproducible_random.hpp"
#include "slabflux/math/fixed_math.hpp"

int main() {
    using fixed_t = slabflux::math::fixed_topology_synthesis<16>; // Q16.16 fixed point

    // 1. Deterministic fixed-point math (bit-identical across CPUs, no x87/FPU drift)
    const int64_t a = fixed_t::from_double(1.5);
    const int64_t b = fixed_t::from_double(2.25);
    const int64_t sum = a + b;
    std::printf("Fixed-point Q16.16: 1.5 + 2.25 = %.2f\n", fixed_t::to_double(sum));

    // 2. Deterministic AI activation policies (fast float sigmoid + fixed-point ReLU)
    const float sig = slabflux::ai::fast_inference_policy::sigmoid(0.5f);
    const int32_t relu_neg = slabflux::ai::fixed_point_policy<16>::activate(-42);
    const int32_t relu_pos = slabflux::ai::fixed_point_policy<16>::activate(42);
    std::printf("AI policies: sigmoid(0.5)=%.4f relu(-42)=%d relu(42)=%d\n", sig, relu_neg, relu_pos);

    // 3. Reproducible RNG seeded strictly by logical sequence number (identical replays)
    slabflux::compute::deterministic_rng rng1(1337ULL);
    slabflux::compute::deterministic_rng rng2(1337ULL);
    const uint64_t r1 = rng1.next();
    const uint64_t r2 = rng2.next();
    std::printf("Deterministic RNG replay match=%s (val=%llu)\n",
                (r1 == r2) ? "YES" : "NO",
                static_cast<unsigned long long>(r1));

    return (r1 == r2 && relu_neg == 0 && relu_pos == 42) ? 0 : 1;
}
