# =============================================================================
# Top-level CMake file. CMake reads this first.
#
# CMake does NOT compile anything itself. It *generates* build files for a real
# build tool (we use Ninja), which then calls the compiler (g++).
#
#   cmake --preset debug        -> "configure": read CMakeLists, download deps,
#                                   generate build/debug/build.ninja
#   cmake --build --preset debug -> "build": run ninja, compile + link
#
# Presets (debug/release/asan/tsan) live in CMakePresets.json.
# =============================================================================
cmake_minimum_required(VERSION 3.24)

project(JayJanArcade
    VERSION 0.1.0
    LANGUAGES C CXX)   # C is needed because raylib is written in C

# --- Language settings ------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)          # -std=c++20, not -std=gnu++20

# Writes build/<preset>/compile_commands.json so editors (clangd, VS Code)
# understand your include paths.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# --- Sanitizers (optional, set by the asan/tsan presets) --------------------
# ThreadSanitizer is your best friend for concurrency bugs: it reports data
# races at runtime. Added before dependencies so everything is instrumented.
set(ARCADE_SANITIZER "" CACHE STRING "Sanitizer to enable: address,undefined | thread | empty")
if(ARCADE_SANITIZER)
    message(STATUS "Sanitizer enabled: ${ARCADE_SANITIZER}")
    add_compile_options(-fsanitize=${ARCADE_SANITIZER} -fno-omit-frame-pointer)
    add_link_options(-fsanitize=${ARCADE_SANITIZER})
endif()

# --- Third-party libraries (raylib, asio) -----------------------------------
include(cmake/Dependencies.cmake)

# --- Shared warning flags ---------------------------------------------------
# An INTERFACE library compiles nothing; it just carries settings. Any target
# that links to it gets these flags. We only apply it to OUR code, not deps.
add_library(arcade_warnings INTERFACE)
target_compile_options(arcade_warnings INTERFACE -Wall -Wextra -Wpedantic -Wshadow)

# --- Our code ---------------------------------------------------------------
add_subdirectory(net)                # static library: networking
add_subdirectory(audio)              # music and sound effects, made by code
add_subdirectory(games/common)       # characters, screen, lobby: shared by the games
add_subdirectory(games/button_demo)  # executable: first test "game"
add_subdirectory(games/red_light)    # Red Light / Green Light
add_subdirectory(games/crater)       # Crater: tanks on destructible ground
add_subdirectory(games/bamboom)      # BAMBOOM: bomb tag with rolling pandas
add_subdirectory(games/light_fingers)  # LIGHT FINGERS: thieves in a museum
add_subdirectory(games/hook_hope)    # HOOK & HOPE: one-button fishing
add_subdirectory(games/arcade)       # executable: lobby, voting, and all the games
add_subdirectory(experiments)        # scratch programs: one per .cpp file
