cmake_minimum_required(VERSION 3.22)
project(blightgen VERSION 0.1.0 LANGUAGES CXX)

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

add_executable(blightgen src/main.cpp)
# SYSTEM: -Werror does not apply to third-party headers.
target_include_directories(blightgen SYSTEM PRIVATE third_party)

enable_testing()
add_executable(smoke_test tests/smoke_test.cpp)
add_test(NAME smoke_version COMMAND smoke_test $<TARGET_FILE:blightgen> version)
add_test(NAME smoke_usage COMMAND smoke_test $<TARGET_FILE:blightgen> usage)

add_executable(rng_test tests/rng_test.cpp)
target_include_directories(rng_test PRIVATE src)
add_test(NAME rng COMMAND rng_test)
