cmake_minimum_required(VERSION 3.20)
project(winsyshealth_agent LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(winsyshealth-agent
    src/main.cpp
    src/Telemetry.cpp
)

target_include_directories(winsyshealth-agent PRIVATE include)
target_compile_definitions(winsyshealth-agent PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(winsyshealth-agent PRIVATE /W4 /permissive-)
target_link_libraries(winsyshealth-agent PRIVATE pdh psapi winhttp)
