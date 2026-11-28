cmake_minimum_required(VERSION 3.20)
project(succinct_ac_b0_b2 VERSION 0.2.0 LANGUAGES CXX)

# Project 2: a trimmed copy of the succinct-ac project that keeps only the
# pointer automaton (B0) and the succinct automaton (B2).

set(CMAKE_CXX_STANDARD 17)          # sdsl-lite v3 requires C++17
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# sdsl-lite v3 is header-only. It is fetched at configure time; pass
# -DFETCHCONTENT_SOURCE_DIR_SDSL_LITE=<dir> to reuse an existing checkout.
include(FetchContent)
FetchContent_Declare(sdsl_lite
  GIT_REPOSITORY https://github.com/xxsds/sdsl-lite.git
  GIT_TAG        v3.0.4
  GIT_SHALLOW    TRUE
  SOURCE_SUBDIR  _no_cmake_)
FetchContent_MakeAvailable(sdsl_lite)

add_library(sac INTERFACE)
target_include_directories(sac INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_include_directories(sac SYSTEM INTERFACE ${sdsl_lite_SOURCE_DIR}/include)
target_compile_options(sac INTERFACE -Wall -Wextra -Wpedantic -march=native)

add_executable(ac_match apps/ac_match.cpp)   # demo: print the matches
target_link_libraries(ac_match PRIVATE sac)

add_executable(ac_bench apps/ac_bench.cpp)   # one CSV row per (backend, dictionary)
target_link_libraries(ac_bench PRIVATE sac)

enable_testing()
add_executable(ac_tests tests/ac_tests.cpp)  # B0 and B2 vs brute force
target_link_libraries(ac_tests PRIVATE sac)
add_test(NAME ac_tests COMMAND ac_tests)
