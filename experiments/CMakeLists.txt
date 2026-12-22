# =============================================================================
# Scratch area for trying things out (Asio tutorials, threading tests, ...).
#
# Every .cpp file in this folder becomes its OWN program, named after the file:
#   experiments/timer1.cpp  ->  build/debug/experiments/timer1
#
# To add one: create a new .cpp here, then rebuild. That's it.
# =============================================================================

# Find all .cpp files in this folder.
# CONFIGURE_DEPENDS = re-check the folder on every build, so new files are
# picked up without re-running `cmake --preset` by hand.
file(GLOB experiment_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)

foreach(source IN LISTS experiment_sources)
    # "/path/to/timer1.cpp" -> "timer1"
    get_filename_component(name ${source} NAME_WE)

    add_executable(${name} ${source})

    # Every experiment gets Asio (+ threads) and our warning flags.
    # Want raylib or our net library in an experiment? Add `raylib` or `net` here.
    target_link_libraries(${name} PRIVATE asio_standalone arcade_warnings)
endforeach()
