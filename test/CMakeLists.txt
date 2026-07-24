cmake_minimum_required(VERSION 3.20)
project(telemetry-tests CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.15.2
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()
include(GoogleTest)

set(TELEMETRY_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../firmware/common/telemetry)

add_executable(telemetry_tests
    telemetry_packet_test.cpp
    ${TELEMETRY_DIR}/telemetry_packet.cpp
)
target_include_directories(telemetry_tests PRIVATE ${TELEMETRY_DIR})
target_link_libraries(telemetry_tests PRIVATE gtest_main)

gtest_discover_tests(telemetry_tests)
