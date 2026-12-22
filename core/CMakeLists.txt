cmake_minimum_required(VERSION 3.16)

project(PixelPopCore
    VERSION 0.1.0
    DESCRIPTION "PixelPop emulation core"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PIXELPOP_BUILD_TESTS "Build the unit tests" ${PROJECT_IS_TOP_LEVEL})
option(PIXELPOP_BUILD_TOOLS "Build developer tools (CPU conformance runner)" ${PROJECT_IS_TOP_LEVEL})

# Platform-independent core: no dependencies, no I/O. Frontends link this.
add_library(pixelpop_core STATIC
    src/cpu/mos6502.cpp
    src/nes/apu.cpp
    src/nes/cartridge.cpp
    src/nes/console.cpp
    src/nes/mapper.cpp
    src/nes/palette.cpp
    src/nes/ppu.cpp
    src/save/save_limits.cpp
)
add_library(pixelpop::core ALIAS pixelpop_core)
# Installed name matches the alias: pixelpop::core.
set_target_properties(pixelpop_core PROPERTIES EXPORT_NAME core)

target_include_directories(pixelpop_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(pixelpop_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

install(TARGETS pixelpop_core
    EXPORT PixelPopCoreTargets
    ARCHIVE DESTINATION lib
)
install(DIRECTORY include/ DESTINATION include)
install(EXPORT PixelPopCoreTargets
    FILE PixelPopCoreTargets.cmake
    NAMESPACE pixelpop::
    DESTINATION lib/cmake/PixelPopCore
)

include(CMakePackageConfigHelpers)
configure_package_config_file(
    cmake/PixelPopCoreConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/PixelPopCoreConfig.cmake
    INSTALL_DESTINATION lib/cmake/PixelPopCore
)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/PixelPopCoreConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/PixelPopCoreConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/PixelPopCoreConfigVersion.cmake
    DESTINATION lib/cmake/PixelPopCore
)

if(PIXELPOP_BUILD_TESTS)
    enable_testing()
    add_executable(pixelpop_core_tests
        tests/main.cpp
        tests/mos6502_tests.cpp
        tests/nes_apu_tests.cpp
        tests/nes_mapper_tests.cpp
        tests/save_limits_tests.cpp
    )
    target_link_libraries(pixelpop_core_tests PRIVATE pixelpop::core)
    add_test(NAME core_unit_tests COMMAND pixelpop_core_tests)
endif()

if(PIXELPOP_BUILD_TOOLS)
    add_executable(pixelpop-klaus6502 tools/klaus6502_runner.cpp)
    target_link_libraries(pixelpop-klaus6502 PRIVATE pixelpop::core)

    add_executable(pixelpop-nes-runner tools/nes_runner.cpp)
    target_link_libraries(pixelpop-nes-runner PRIVATE pixelpop::core)
endif()

# Optional SDL2 frontend. The core itself has no dependencies; this target is
# only built when SDL2 is installed.
if(PIXELPOP_BUILD_TOOLS)
    find_package(SDL2 QUIET)
    if(SDL2_FOUND)
        add_executable(pixelpop-nes-sdl tools/nes_sdl.cpp)
        target_link_libraries(pixelpop-nes-sdl PRIVATE pixelpop::core SDL2::SDL2)
    else()
        message(STATUS "SDL2 not found: pixelpop-nes-sdl is not built")
    endif()
endif()
