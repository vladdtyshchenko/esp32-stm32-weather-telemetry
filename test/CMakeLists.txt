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

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../firmware/common/telemetry ${CMAKE_CURRENT_BINARY_DIR}/telemetry)

add_executable(telemetry_tests
    telemetry_packet_test.cpp
)
target_link_libraries(telemetry_tests PRIVATE gtest_main telemetry)

gtest_discover_tests(telemetry_tests)

add_executable(brightness_slot_tests
    brightness_slot_test.cpp
    brightness_store_test.cpp
    sd_logger_arbitration_test.cpp
    ../firmware/stm32-hub/app/sd_logger_arbitration.cpp
    backlight_controller_test.cpp
    ../firmware/stm32-hub/app/backlight_controller.cpp
    startup_brightness_test.cpp
    ../firmware/stm32-hub/app/startup_brightness.cpp
    telemetry_snapshot_test.cpp
    ../firmware/stm32-hub/app/telemetry_snapshot.cpp
    ../firmware/stm32-hub/app/brightness_store.cpp
    ../firmware/stm32-hub/app/brightness_slot.cpp
)
target_include_directories(brightness_slot_tests PRIVATE ../firmware/stm32-hub/app)
target_link_libraries(brightness_slot_tests PRIVATE gtest_main telemetry)
gtest_discover_tests(brightness_slot_tests)
