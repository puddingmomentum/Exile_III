cmake_minimum_required(VERSION 3.20)
project(exile3 VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(SDL2_TTF REQUIRED IMPORTED_TARGET SDL2_ttf)
pkg_check_modules(SDL2_MIXER REQUIRED IMPORTED_TARGET SDL2_mixer)

add_executable(exile3
    src/main.cpp
    src/ne_resources.cpp
    src/world_data.cpp
    src/assets.cpp
    src/engine.cpp
)

target_include_directories(exile3 PRIVATE src)
target_link_libraries(exile3 PRIVATE
    PkgConfig::SDL2
    PkgConfig::SDL2_TTF
    PkgConfig::SDL2_MIXER
)

target_compile_options(exile3 PRIVATE
    -Wall -Wextra -Wpedantic
)
