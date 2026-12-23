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

add_library(exile3_lib STATIC
    src/ne_resources.cpp
    src/world_data.cpp
    src/specials.cpp
    src/assets.cpp
    src/engine_core.cpp
    src/engine_world.cpp
    src/engine_talk.cpp
    src/engine_specials.cpp
    src/engine_outdoor.cpp
    src/engine_combat.cpp
    src/engine_monster_spells.cpp
    src/engine_monster_ai.cpp
    src/engine_pc_melee.cpp
    src/engine_pc_spells.cpp
    src/engine_pc_target_spells.cpp
    src/engine_pc_square_spells.cpp
    src/engine_objects.cpp
    src/engine_render.cpp
)

target_include_directories(exile3_lib PUBLIC src)
target_link_libraries(exile3_lib PUBLIC
    PkgConfig::SDL2
    PkgConfig::SDL2_TTF
    PkgConfig::SDL2_MIXER
)
target_compile_options(exile3_lib PRIVATE -Wall -Wextra -Wpedantic)

add_executable(exile3 src/main.cpp)
target_link_libraries(exile3 PRIVATE exile3_lib)
target_compile_options(exile3 PRIVATE -Wall -Wextra -Wpedantic)

enable_testing()
add_executable(test_exile3 tests/test_exile3.cpp)
target_link_libraries(test_exile3 PRIVATE exile3_lib)
target_compile_options(test_exile3 PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME exile3_suite COMMAND test_exile3 ${CMAKE_SOURCE_DIR}/EXILE3)
set_tests_properties(exile3_suite PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
