cmake_minimum_required(VERSION 3.20)
project(whistle_dictate LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(PkgConfig REQUIRED)
pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse-simple)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)
pkg_check_modules(LAYER_SHELL REQUIRED IMPORTED_TARGET gtk4-layer-shell-0)

add_executable(whistle-dictate
    src/main.cpp
    src/config.cpp
    src/cactus_engine.cpp
    src/audio_capture.cpp
    src/typer.cpp
    src/overlay.cpp
    src/daemon.cpp
)

target_include_directories(whistle-dictate PRIVATE src)

target_compile_options(whistle-dictate PRIVATE
    -O2
    -Wall
    -Wextra
    -Wpedantic
)

target_link_libraries(whistle-dictate PRIVATE
    PkgConfig::LAYER_SHELL
    PkgConfig::GTK4
    PkgConfig::PULSE
    dl
    pthread
)

add_executable(whistle_tests
    tests/test_main.cpp
    src/config.cpp
    src/cactus_engine.cpp
)

target_include_directories(whistle_tests PRIVATE src)

target_compile_options(whistle_tests PRIVATE
    -O2
    -Wall
    -Wextra
    -Wpedantic
)

target_link_libraries(whistle_tests PRIVATE
    dl
    pthread
)
