/**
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
