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
 * ============================================================================* @file memory_pinning_failure_test.cpp
 * @brief Verifies graceful degradation when mlock is denied by the OS.
 */

#include <gtest/gtest.h>

#ifndef _WIN32

#include <sys/resource.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cerrno>

#include "slabflux/core/pinned_allocator_spsc.hpp"

TEST(MemoryPinning, SpscAllocatorSurvivesMemlockDenial) {
    // Isolate RLIMIT_MEMLOCK=0 inside a child process so lowering rlim_max
    // never poisons subsequent tests in unified binaries (e.g. all_slabflux).
    pid_t pid = ::fork();
    ASSERT_GE(pid, 0);

    if (pid == 0) {
        if (::geteuid() == 0) {
            // Drop CAP_IPC_LOCK so RLIMIT_MEMLOCK=0 is genuinely enforced.
            (void)::setgid(65534);
            (void)::setuid(65534);
        }
        rlimit deny{};
        deny.rlim_cur = 0;
        deny.rlim_max = 0;
        if (::setrlimit(RLIMIT_MEMLOCK, &deny) != 0) _exit(2);

        slabflux::core::pinned_allocator_spsc<int, 64> allocator;
        int* slot = allocator.make_raw();
        if (slot == nullptr) _exit(3);
        allocator.free(slot);
        _exit(0);
    }

    int status = 0;
    ASSERT_EQ(::waitpid(pid, &status, 0), pid);
    ASSERT_TRUE(WIFEXITED(status));
    EXPECT_EQ(WEXITSTATUS(status), 0);
}

TEST(MemoryPinning, MlockOnAnonymousMappingFailsCleanlyUnderZeroLimit) {
    // Isolate RLIMIT_MEMLOCK=0 (and privilege drop when invoked under sudo)
    // in a child process so mlock denial is always verified without skipping
    // and without mutating parent process limits.
    pid_t pid = ::fork();
    ASSERT_GE(pid, 0);

    if (pid == 0) {
        if (::geteuid() == 0) {
            if (::setgid(65534) != 0 || ::setuid(65534) != 0) _exit(2);
        }

        void* mem = ::mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (mem == MAP_FAILED) _exit(3);

        rlimit deny{};
        deny.rlim_cur = 0;
        deny.rlim_max = 0;
        if (::setrlimit(RLIMIT_MEMLOCK, &deny) != 0) _exit(4);

        const int rc = ::mlock(mem, 4096);
        const int err = errno;
        ::munmap(mem, 4096);

        if (rc == 0) _exit(5);
        if (err != ENOMEM && err != EPERM) _exit(6);
        _exit(0);
    }

    int status = 0;
    ASSERT_EQ(::waitpid(pid, &status, 0), pid);
    ASSERT_TRUE(WIFEXITED(status));
    EXPECT_EQ(WEXITSTATUS(status), 0);
}

#endif  // !_WIN32
