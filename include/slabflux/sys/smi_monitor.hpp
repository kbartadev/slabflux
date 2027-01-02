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
 */

#pragma once

#include <cstdint>
#include <fcntl.h>
#include <unistd.h>
#include <sched.h>
#include <cstdio>
#include <x86intrin.h>
#include <cpuid.h>
#ifdef __linux__
#include <linux/perf_event.h>
#include <sys/syscall.h>
#endif
#include "slabflux/core/hot_path_alignment.hpp"

namespace slabflux::sys {

/**
 * @brief Hardware SMI monitor.
 * @details Interfaces with Intel MSR_SMI_COUNT (0x34) or AMD Zen PMU LsSmiRx
 * (raw event 0x2B) to detect System Management Interrupts.
 */
class smi_monitor {
    enum class backend : uint8_t { none, intel_msr, amd_pmu };

    int fd_{ -1 };
    backend backend_{ backend::none };
    mutable uint64_t cached_smi_{ 0 };
    mutable uint64_t last_check_tsc_{ 0 };
    static constexpr uint64_t SMI_POLL_INTERVAL_CYCLES = 3'000'000ULL; // ~1ms at 3GHz

public:
    smi_monitor() noexcept {
        // Open once at ignition to eliminate syscall tax in the compute loop.
        // Assumes the thread is already pinned to its sovereign core.
        unsigned int eax = 0, ebx = 0, ecx = 0, edx = 0;
        __get_cpuid(0, &eax, &ebx, &ecx, &edx);

        const int cpu = ::sched_getcpu();
        if (cpu < 0) return;

        // Intel ("GenuineIntel"): read architectural MSR_SMI_COUNT (0x34)
        if (ebx == 0x756e6547 && ecx == 0x6c65746e && edx == 0x49656e69) {
            char path[32];
            ::snprintf(path, sizeof(path), "/dev/cpu/%d/msr", cpu);
            int fd = ::open(path, O_RDONLY | O_CLOEXEC);
            if (fd != -1) {
                uint64_t probe = 0;
                if (::pread(fd, &probe, sizeof(probe), 0x34) == sizeof(probe)) {
                    fd_ = fd;
                    backend_ = backend::intel_msr;
                    cached_smi_ = probe;
                } else {
                    ::close(fd);
                }
            }
        }
#ifdef __linux__
        // AMD ("AuthenticAMD"): Zen Family 17h/19h/1Ah Core::X86::Pmc::Core::LsSmiRx (0x2B)
        else if (ebx == 0x68747541 && edx == 0x69746e65 && ecx == 0x444d4163) {
            perf_event_attr pe{};
            pe.type = PERF_TYPE_RAW;
            pe.size = sizeof(pe);
            pe.config = 0x2B; // LsSmiRx: Retired System Management Interrupts
            pe.disabled = 0;
            pe.exclude_kernel = 0;
            pe.exclude_hv = 0;
            long fd = ::syscall(SYS_perf_event_open, &pe, -1, cpu, -1, PERF_FLAG_FD_CLOEXEC);
            if (fd >= 0) {
                fd_ = static_cast<int>(fd);
                backend_ = backend::amd_pmu;
            }
        }
#endif
    }

    ~smi_monitor() noexcept {
        if (fd_ != -1) ::close(fd_);
    }

    /** @brief Returns true if a hardware SMI counter interface is available. */
    [[nodiscard]] inline bool is_supported() const noexcept {
        return fd_ != -1 && backend_ != backend::none;
    }

    /** @brief Reads the hardware SMI counter (Intel MSR 0x34 or AMD PMU LsSmiRx 0x2B). */
    SLAB_FORCE_INLINE uint64_t get_smi_count() const noexcept {
        if (SL_EXPECT_FALSE(fd_ == -1)) return 0;

        uint64_t now = __rdtsc();
        if (SL_EXPECT_TRUE(now - last_check_tsc_ < SMI_POLL_INTERVAL_CYCLES)) {
            return cached_smi_;
        }
        last_check_tsc_ = now;

        uint64_t val = 0;
        if (backend_ == backend::intel_msr) {
            if (SL_EXPECT_TRUE(::pread(fd_, &val, sizeof(val), 0x34) == sizeof(val))) {
                cached_smi_ = val;
            }
        } else if (backend_ == backend::amd_pmu) {
            if (SL_EXPECT_TRUE(::read(fd_, &val, sizeof(val)) == sizeof(val))) {
                cached_smi_ = val;
            }
        }
        return cached_smi_;
    }
};

} // namespace slabflux::sys
