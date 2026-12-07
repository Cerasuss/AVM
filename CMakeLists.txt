cmake_minimum_required(VERSION 3.20)
project(AVM VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)

find_package(Threads REQUIRED)

# Public SDK: stable headers only, no third-party dependencies.
add_library(avm_sdk INTERFACE)
target_include_directories(avm_sdk INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/sdk/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
)

# Platform abstraction layer.
add_library(avm_pal STATIC
    pal/dynlib/dynlib.cpp
    pal/path/path.cpp
    pal/signal/signal.cpp
    pal/sysinfo/sysinfo.cpp
    pal/time/time.cpp
)
target_link_libraries(avm_pal PUBLIC avm_sdk Threads::Threads)
if(NOT WIN32)
    target_link_libraries(avm_pal PUBLIC ${CMAKE_DL_LIBS})
endif()

# Infrastructure services.
add_library(avm_services STATIC
    services/config/config.cpp
    services/logging/async_logger.cpp
)
target_link_libraries(avm_services PUBLIC avm_sdk avm_pal)

# Host runtime.
add_library(avm_runtime STATIC
    runtime/avm_app/avm_app.cpp
    runtime/module_manager/builtin_stubs.cpp
    runtime/module_manager/module_manager.cpp
    runtime/pipeline/pipeline.cpp
)
target_link_libraries(avm_runtime PUBLIC avm_sdk avm_pal avm_services)

add_executable(avm app/main.cpp)
target_link_libraries(avm PRIVATE avm_runtime)

if(MSVC)
    target_compile_options(avm_pal PRIVATE /W4)
    target_compile_options(avm_services PRIVATE /W4)
    target_compile_options(avm_runtime PRIVATE /W4)
    target_compile_options(avm PRIVATE /W4)
    target_compile_definitions(avm_pal PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(avm_services PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(avm_runtime PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(avm PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(avm_pal PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(avm_services PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(avm_runtime PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(avm PRIVATE -Wall -Wextra -Wpedantic)
endif()

enable_testing()
