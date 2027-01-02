cmake_minimum_required(VERSION 3.20)

project(slabflux
    VERSION 1.0.0
    DESCRIPTION "SLABFLUX"
    LANGUAGES CXX
)

# -------------------------------------------------------------
# Global configuration
# -------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SLABFLUX_ENABLE_META_COMPILER "Enable Meta Compiler generation" ON)

if(NOT SLABFLUX_ENABLE_META_COMPILER)
    add_compile_definitions(SLABFLUX_SKIP_META_COMPILER)
    message(STATUS "SlabFlux Meta Compiler: DISABLED (Using pure SFINAE duck-typing fallback)")
else()
    message(STATUS "SlabFlux Meta Compiler: ENABLED")
endif()

# -------------------------------------------------------------
# Header-only SLABFLUX library
# -------------------------------------------------------------
add_library(slabflux INTERFACE)

target_include_directories(slabflux INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

# -------------------------------------------------------------
# Metadata Compiler
# -------------------------------------------------------------
if(SLABFLUX_ENABLE_META_COMPILER)
add_executable(slabflux_meta src/compiler/meta_compiler.cpp)
add_executable(slabflux::meta ALIAS slabflux_meta)
target_compile_features(slabflux_meta PRIVATE cxx_std_20)

# -------------------------------------------------------------
# Metadata Compiler Validation
# -------------------------------------------------------------
add_executable(meta_compiler_test src/compiler/meta_compiler_test.cpp)
target_link_libraries(meta_compiler_test PRIVATE GTest::gtest_main GTest::gtest)
add_test(NAME MetaCompilerValidation COMMAND meta_compiler_test)
endif()

# -------------------------------------------------------------
# METADATA Generation Function for Downstream Users
# -------------------------------------------------------------
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/slabflux_meta.cmake")
    include(cmake/slabflux_meta.cmake)
endif()

if(NOT SLABFLUX_ENABLE_META_COMPILER OR NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/slabflux_meta.cmake")
    # Override the meta generation macro to generate a harmless dummy header.
    # This ensures perfect compatibility with OFF mode by preventing missing header errors.
    function(slabflux_generate_meta TARGET_NAME OUTPUT_HEADER)
        set(GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/slabflux_generated")
        set(GEN_FILE "${GEN_DIR}/${OUTPUT_HEADER}")
        file(MAKE_DIRECTORY "${GEN_DIR}")
        file(WRITE "${GEN_FILE}" "/* SLABFLUX FALLBACK META DUMMY */\n#pragma once\n")
        target_include_directories(${TARGET_NAME} PRIVATE "${GEN_DIR}")
    endfunction()
endif()

if(WIN32)
    # On Windows we remove the networking and Linux‑specific examples
    list(REMOVE_ITEM PROJECT_SOURCES
        "src/io/io_uring_ingress.cpp"
    )
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    find_package(PkgConfig REQUIRED)

    # Enforce global static lookup within pkg-config evaluation contexts
    set(PKG_CONFIG_USE_CMAKE_PREFIX_PATH ON)

    pkg_check_modules(LIBBPF REQUIRED libbpf)
    pkg_check_modules(LIBXDP REQUIRED libxdp)
    pkg_check_modules(LIBELF REQUIRED libelf)
    pkg_check_modules(LIBDW REQUIRED libdw)

    # 1. Search for internal elfutils components (libasm/libdwelf)
    # These often contain the 'eu_' symbols needed by libelf.a
    pkg_check_modules(LIBASM libasm)
    pkg_check_modules(LIBDWELF libdwelf)

    # 2. Transitive compression dependencies required by modern libelf/libdw static archives
    pkg_check_modules(LIBZSTD REQUIRED libzstd)
    pkg_check_modules(LIBBZ2 REQUIRED bzip2)
    pkg_check_modules(LIBLZMA REQUIRED liblzma) # For elf compression
    pkg_check_modules(LIBZ REQUIRED zlib)

    # 1. Probe for optional DPDK using PkgConfig
    pkg_check_modules(DPDK libdpdk)
    set(SLABFLUX_HAS_DPDK OFF)

    if(DPDK_FOUND)
        set(SLABFLUX_HAS_DPDK ON)
        set(DPDK_RESOLVED_LIBS ${DPDK_LINK_LIBRARIES})
        message(STATUS "SlabFlux DPDK: ENABLED (via pkg-config libdpdk)")
    else()
        # Fallback probe for Debian/Ubuntu installations without pkg-config discovery
        find_path(_SF_DPDK_INC rte_eal.h
            PATHS /usr/include /usr/local/include
            PATH_SUFFIXES dpdk x86_64-linux-gnu/dpdk aarch64-linux-gnu/dpdk
        )
        find_library(_SF_RTE_EAL rte_eal)
        if(_SF_DPDK_INC AND _SF_RTE_EAL)
            set(SLABFLUX_HAS_DPDK ON)
            set(DPDK_INCLUDE_DIRS "${_SF_DPDK_INC}")
            set(DPDK_RESOLVED_LIBS "${_SF_RTE_EAL}")
            foreach(_rte_lib rte_ethdev rte_mbuf rte_mempool rte_ring)
                find_library(_SF_${_rte_lib} ${_rte_lib})
                if(_SF_${_rte_lib})
                    list(APPEND DPDK_RESOLVED_LIBS "${_SF_${_rte_lib}}")
                endif()
            endforeach()
            message(STATUS "SlabFlux DPDK: ENABLED (via library probe)")
        else()
            set(DPDK_INCLUDE_DIRS "")
            set(DPDK_RESOLVED_LIBS "")
            message(STATUS "SlabFlux DPDK: NOT FOUND (building without DPDK; install libdpdk-dev to enable DPDK targets)")
        endif()
    endif()

    # 3. Bind discovered include paths to interface boundary
    target_include_directories(slabflux SYSTEM INTERFACE
        ${LIBBPF_INCLUDE_DIRS}
        ${LIBXDP_INCLUDE_DIRS}
        ${LIBELF_INCLUDE_DIRS}
        ${LIBASM_INCLUDE_DIRS}
        ${LIBDWELF_INCLUDE_DIRS}
        ${LIBDW_INCLUDE_DIRS}
        ${LIBZSTD_INCLUDE_DIRS}
        ${LIBBZ2_INCLUDE_DIRS}
        ${LIBLZMA_INCLUDE_DIRS}
        ${LIBZ_INCLUDE_DIRS}
        ${DPDK_INCLUDE_DIRS}
    )

    # 4. Synthesize all performance primitives for user-space networking
    target_link_libraries(slabflux INTERFACE
        "-Wl,--start-group"
        ${LIBXDP_LIBRARIES}
        ${LIBBPF_LIBRARIES}
        ${LIBDW_LIBRARIES}
        ${LIBELF_LIBRARIES}
        ${LIBASM_LIBRARIES}
        ${LIBDWELF_LIBRARIES}
        uring
        ${LIBZSTD_LIBRARIES}
        ${LIBBZ2_LIBRARIES}
        ${LIBLZMA_LIBRARIES}
        ${LIBZ_LIBRARIES}
        ${DPDK_RESOLVED_LIBS}
        numa
        "-Wl,--end-group"
        rt
        pthread
        dl
    )

    target_compile_definitions(slabflux INTERFACE SLABFLUX_USE_IO_URING)

    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        target_compile_options(slabflux INTERFACE -march=native -O3)
    endif()
endif()

# -------------------------------------------------------------
# System Runners
# -------------------------------------------------------------
add_executable(ai_system_runner src/ai_system_runner.cpp)
target_link_libraries(ai_system_runner PRIVATE slabflux)

# -------------------------------------------------------------
# Examples
# -------------------------------------------------------------
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/examples/CMakeLists.txt")
    add_subdirectory(examples)
endif()

# -------------------------------------------------------------
# Tests
# -------------------------------------------------------------
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    enable_testing()
    add_subdirectory(tests)
endif()

# -------------------------------------------------------------
# MSVC Native CPU Optimization
# -------------------------------------------------------------
if (MSVC)
    if (CMAKE_BUILD_TYPE STREQUAL "Release")
        add_compile_options(
            /O2         # Full optimization
            /GL         # Whole Program Optimization (LTO)
            /arch:AVX2  # Modern SIMD
            /fp:fast    # Fast floating point
        )
        add_link_options(/LTCG)  # Link-time code generation
    endif()
endif()

# The Hermetic Seal
# Enforces static linking for absolute sovereignty over the runtime.

# set(CMAKE_EXE_LINKER_FLAGS "-static-libgcc -static-libstdc++ -static")

# Force all internal dependencies to be static
# set(BUILD_SHARED_LIBS OFF)

# Embedding configuration into the binary (X-Macro or Resource Embedding)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/server_cert.der" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/client_cert.der")
    add_custom_command(
        OUTPUT server_cert.o client_cert.o
        COMMAND objcopy -I binary -O elf64-x86-64 -B i386 server_cert.der server_cert.o
        COMMAND objcopy -I binary -O elf64-x86-64 -B i386 client_cert.der client_cert.o
        DEPENDS server_cert.der client_cert.der
    )
endif()
# Note: Bind the generated objects to your target (e.g., target_sources(slabflux PRIVATE server_cert.o client_cert.o))

# Final Flags
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fno-stack-protector -fno-plt")

# -------------------------------------------------------------
# Benchmarks
# -------------------------------------------------------------
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/CMakeLists.txt")
    enable_testing()
    add_subdirectory(benchmarks)
endif()

# -------------------------------------------------------------
# Installation
# -------------------------------------------------------------
if(SLABFLUX_ENABLE_META_COMPILER)
    install(TARGETS slabflux_meta
        RUNTIME DESTINATION bin
    )
endif()

install(TARGETS slabflux
    EXPORT slabfluxTargets
    INCLUDES DESTINATION include
)

install(DIRECTORY include/ DESTINATION include)

install(EXPORT slabfluxTargets
    FILE slabflux_targets.cmake
    NAMESPACE slabflux::
    DESTINATION lib/cmake/slabflux
)

include(CMakePackageConfigHelpers)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/slabflux_config_version.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/slabflux_config.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/slabflux_config.cmake"
    INSTALL_DESTINATION lib/cmake/slabflux
)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/slabflux_config.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/slabflux_config_version.cmake"
    DESTINATION lib/cmake/slabflux
)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/slabflux_meta.cmake")
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/cmake/slabflux_meta.cmake"
        DESTINATION lib/cmake/slabflux
    )
endif()

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/slabflux.pc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/slabflux.pc"
    @ONLY
)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/slabflux.pc"
    DESTINATION share/pkgconfig
)

# -------------------------------------------------------------
# Debian / APT Packaging (CPack DEB)
# -------------------------------------------------------------
set(CPACK_PACKAGE_NAME "libslabflux-dev")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VENDOR "SlabFlux")
set(CPACK_PACKAGE_CONTACT "Kristof Barta <kbartadev@users.noreply.github.com>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Deterministic C++20 header-only low-latency execution substrate")
if(NOT SLABFLUX_ENABLE_META_COMPILER)
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "all")
endif()
set(CPACK_DEBIAN_PACKAGE_SECTION "libdevel")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libnuma-dev")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "g++ (>= 12) | clang (>= 16), cmake (>= 3.20), liburing-dev, libdpdk-dev, libxdp-dev, libbpf-dev")
set(CPACK_DEBIAN_PACKAGE_SUGGESTS "libsodium-dev")
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/kbartadev/slabflux")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_GENERATOR "DEB")
include(CPack)

if(CMAKE_EXPORT_COMPILE_COMMANDS)
    add_custom_command(
        OUTPUT "${CMAKE_SOURCE_DIR}/compile_commands.json"
        COMMAND ${CMAKE_COMMAND} -E create_symlink
                "${CMAKE_BINARY_DIR}/compile_commands.json"
                "${CMAKE_SOURCE_DIR}/compile_commands.json"
    )
    add_custom_target(copy_compile_commands ALL
        DEPENDS "${CMAKE_SOURCE_DIR}/compile_commands.json")
endif()
