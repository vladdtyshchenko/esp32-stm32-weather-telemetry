add_library(telemetry STATIC
    telemetry_packet.cpp
)

target_include_directories(telemetry PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_features(telemetry PUBLIC cxx_std_17)
