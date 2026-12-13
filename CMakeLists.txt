cmake_minimum_required(VERSION 3.22)
project(blightgen VERSION 0.2.0 LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BLIGHT_SANITIZE "Build with ASan and UBSan" OFF)

add_compile_options(-Wall -Wextra -Werror -ffp-contract=off)
if(BLIGHT_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
  add_link_options(-fsanitize=address,undefined)
endif()

add_library(blight_core STATIC src/core/image.cpp src/core/json.cpp src/graph/graph.cpp
            src/graph/registry.cpp src/noise/noise.cpp src/ops/ops.cpp src/ops/patterns.cpp src/ops/terrain.cpp)
target_include_directories(blight_core PUBLIC src)
target_include_directories(blight_core SYSTEM PRIVATE third_party)

add_executable(blightgen src/main.cpp)
# SYSTEM: -Werror does not apply to third-party headers.
target_include_directories(blightgen SYSTEM PRIVATE third_party)
target_link_libraries(blightgen PRIVATE blight_core)

find_package(SDL2 REQUIRED)
# Link libGL.so.1. Many PCs do not have libOpenGL.so.0.
set(OpenGL_GL_PREFERENCE LEGACY)
find_package(OpenGL REQUIRED)
# Game logic without SDL and OpenGL, so that the test needs no display.
add_library(blight_game STATIC src/game/world.cpp)
target_include_directories(blight_game PUBLIC src)
add_executable(blightfall src/game/main.cpp src/game/hud.cpp src/game/render.cpp
               src/game/textures.cpp)
target_link_libraries(blightfall PRIVATE blight_core blight_game SDL2::SDL2 OpenGL::GL)

enable_testing()
add_executable(smoke_test tests/smoke_test.cpp)
add_test(NAME smoke_version COMMAND smoke_test $<TARGET_FILE:blightgen> version)
add_test(NAME smoke_usage COMMAND smoke_test $<TARGET_FILE:blightgen> usage)
add_test(NAME smoke_render COMMAND smoke_test $<TARGET_FILE:blightgen> render)

add_executable(rng_test tests/rng_test.cpp)
target_include_directories(rng_test PRIVATE src)
add_test(NAME rng COMMAND rng_test)

add_executable(image_test tests/image_test.cpp)
target_link_libraries(image_test PRIVATE blight_core)
add_test(NAME image COMMAND image_test ${CMAKE_CURRENT_BINARY_DIR})

add_executable(json_test tests/json_test.cpp)
target_link_libraries(json_test PRIVATE blight_core)
add_test(NAME json COMMAND json_test)

add_executable(noise_test tests/noise_test.cpp)
target_link_libraries(noise_test PRIVATE blight_core)
add_test(NAME noise COMMAND noise_test)

add_executable(ops_test tests/ops_test.cpp)
target_link_libraries(ops_test PRIVATE blight_core)
add_test(NAME ops COMMAND ops_test)

add_executable(terrain_test tests/terrain_test.cpp)
target_link_libraries(terrain_test PRIVATE blight_core)
add_test(NAME terrain COMMAND terrain_test)

add_executable(graph_test tests/graph_test.cpp)
target_link_libraries(graph_test PRIVATE blight_core)
add_test(NAME graph COMMAND graph_test)

add_executable(registry_test tests/registry_test.cpp)
target_link_libraries(registry_test PRIVATE blight_core)
add_test(NAME registry COMMAND registry_test)

add_executable(recipe_test tests/recipe_test.cpp)
target_link_libraries(recipe_test PRIVATE blight_core)
add_test(NAME recipe COMMAND recipe_test ${CMAKE_CURRENT_SOURCE_DIR}/recipes)

add_test(NAME golden COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/golden.sh $<TARGET_FILE:blightgen>)

add_executable(world_test tests/world_test.cpp)
target_link_libraries(world_test PRIVATE blight_game)
add_test(NAME world COMMAND world_test)

# CI has no display. An SDL error must give a message and exit code 1.
add_test(NAME game_error COMMAND sh -c
         [[out=$(SDL_VIDEODRIVER=none "$1" 2>&1); [ $? -eq 1 ] && echo "$out" | grep "cannot start SDL: ."]]
         sh $<TARGET_FILE:blightfall> WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME game_scene COMMAND sh -c
         [[out=$(SDL_VIDEODRIVER=none "$1" --screenshot unused.png nope 2>&1); [ $? -eq 1 ] && echo "$out" | grep "unknown scene"]]
         sh $<TARGET_FILE:blightfall>)
add_test(NAME game_recipe COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/game_recipe.sh
         $<TARGET_FILE:blightfall> ${CMAKE_CURRENT_SOURCE_DIR}/recipes)
