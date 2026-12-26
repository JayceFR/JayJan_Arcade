# BAMBOOM: bomb tag with rolling pandas. A library: the arcade runs it.
#   arena.cpp    the map: rocks and bamboo, and touching them
#   game.cpp     the rules: rolling, bumping, the bomb, ghosts
#   view.cpp     the drawing
#   bamboom.cpp  connects phones, rules, drawing and sounds
add_library(bamboom STATIC bamboom.cpp game.cpp arena.cpp view.cpp)
target_include_directories(bamboom PUBLIC ${PROJECT_SOURCE_DIR}/games)  # "bamboom/bamboom.hpp"
target_link_libraries(bamboom PUBLIC arcade_common PRIVATE audio arcade_warnings)

# Checks for the map and the rules. No window, no phones: just run it.
add_executable(bamboom_tests tests.cpp game.cpp arena.cpp)
target_link_libraries(bamboom_tests PRIVATE arcade_common arcade_warnings)
