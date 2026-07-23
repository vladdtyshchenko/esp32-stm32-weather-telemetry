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

# Scaffold smoke test proving GoogleTest + CTest wiring works in CI. Real
# coverage of firmware/common/telemetry/ arrives with the "common/telemetry"
# milestone.
add_executable(telemetry_tests
    smoke_test.cpp
)
target_link_libraries(telemetry_tests PRIVATE gtest_main)

gtest_discover_tests(telemetry_tests)
