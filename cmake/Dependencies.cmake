# =============================================================================
# Third-party dependencies, downloaded automatically at configure time.
#
# FetchContent downloads a source archive into build/_deps and (if it has a
# CMakeLists.txt) adds it to our build as if it were part of the project.
# No apt packages or git submodules needed for these.
# =============================================================================
include(FetchContent)

# --- raylib: window, drawing, input, audio ---------------------------------
# raylib's own CMake options, set before it is added:
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)  # X11 only keeps deps small
set(GLFW_BUILD_X11     ON  CACHE BOOL "" FORCE)

FetchContent_Declare(raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(raylib)   # creates the target `raylib`

# --- Asio (standalone, header-only): async sockets -------------------------
# Asio has no CMakeLists.txt, so we just download it and make our own
# INTERFACE target that points at its headers.
FetchContent_Declare(asio
    URL https://github.com/chriskohlhoff/asio/archive/refs/tags/asio-1-30-2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(asio)

find_package(Threads REQUIRED)       # pthreads, needed by asio and std::thread

add_library(asio_standalone INTERFACE)
# SYSTEM = treat as system headers, so our -Wall flags don't spam warnings
# from inside asio.
target_include_directories(asio_standalone SYSTEM INTERFACE
    ${asio_SOURCE_DIR}/asio/include)
target_compile_definitions(asio_standalone INTERFACE
    ASIO_STANDALONE          # don't look for Boost
    ASIO_NO_DEPRECATED)
target_link_libraries(asio_standalone INTERFACE Threads::Threads)

# --- nlohmann/json: JSON for the phone <-> laptop messages ------------------
# Only used inside net/ (protocol.cpp). Games never see JSON.
FetchContent_Declare(json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(json)     # creates the target `nlohmann_json::nlohmann_json`
