# tests/net/CMakeLists.txt
file(GLOB NET_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

set(DPDK_NET_TESTS
    "api_traffic_test"
    "public_api_security_test"
    "public_api_traffic_test"
    "quic_engine_test"
    "tcp_chaotic_flow_test"
    "tcp_flow_test"
    "tls_engine_test"
)

set(GTEST_NET_SOURCES "")
foreach(NET_FILE ${NET_SOURCES})
    get_filename_component(NET_NAME ${NET_FILE} NAME_WE)
    if(NOT SLABFLUX_HAS_DPDK AND NET_NAME IN_LIST DPDK_NET_TESTS)
        continue()
    endif()

    if(NET_NAME STREQUAL "verify_net_exploits")
        add_executable(${NET_NAME} ${NET_FILE})
        target_link_libraries(${NET_NAME} PRIVATE slabflux)
        target_compile_features(${NET_NAME} PRIVATE cxx_std_20)
        add_test(NAME ${NET_NAME} COMMAND ${NET_NAME})
        set_property(TARGET ${NET_NAME} PROPERTY FOLDER "Tests/Net/Individual")
        continue()
    endif()

    list(APPEND GTEST_NET_SOURCES "${NET_FILE}")
    add_executable(${NET_NAME} ${NET_FILE})
    target_link_libraries(${NET_NAME} PRIVATE slabflux GTest::gtest GTest::gtest_main GTest::gmock)
    target_compile_features(${NET_NAME} PRIVATE cxx_std_20)
    gtest_discover_tests(${NET_NAME} DISCOVERY_TIMEOUT 30)
    set_property(TARGET ${NET_NAME} PROPERTY FOLDER "Tests/Net/Individual")
endforeach()

# 2. CREATE UNIFIED TARGET
if(GTEST_NET_SOURCES)
    set(NET_UNIFIED all_net)
    add_executable(${NET_UNIFIED} ${GTEST_NET_SOURCES})
    target_link_libraries(${NET_UNIFIED} PRIVATE slabflux GTest::gtest GTest::gtest_main GTest::gmock)
    target_compile_features(${NET_UNIFIED} PRIVATE cxx_std_20)
    gtest_discover_tests(${NET_UNIFIED} DISCOVERY_TIMEOUT 60)
    set_property(TARGET ${NET_UNIFIED} PROPERTY FOLDER "Tests/Net")
endif()
