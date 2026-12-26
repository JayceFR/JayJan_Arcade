# Red Light / Green Light. A library: the arcade runs it.
#   game.cpp       the rules (no drawing, no networking)
#   view.cpp       the drawing (reads the game, never changes it)
#   red_light.cpp  connects phones <-> game <-> view
add_library(red_light STATIC red_light.cpp game.cpp view.cpp)
target_include_directories(red_light PUBLIC ${PROJECT_SOURCE_DIR}/games)  # "red_light/red_light.hpp"
target_link_libraries(red_light PUBLIC arcade_common PRIVATE audio arcade_warnings)

# Checks for the rules. No window, no phones: just run it.
add_executable(red_light_tests tests.cpp game.cpp)
target_link_libraries(red_light_tests PRIVATE arcade_common arcade_warnings)
