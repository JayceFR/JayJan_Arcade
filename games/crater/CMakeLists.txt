# Crater: tanks on destructible ground. A library: the arcade runs it.
#   terrain.cpp  the ground: a grid of cells, and the map generator
#   tank.cpp     driving on any surface, falling, landing
#   battle.cpp   the rules: aiming, rockets, explosions
#   view.cpp     the drawing
#   crater.cpp   connects phones, rules and drawing
add_library(crater STATIC crater.cpp battle.cpp terrain.cpp tank.cpp view.cpp)
target_include_directories(crater PUBLIC ${PROJECT_SOURCE_DIR}/games)  # "crater/crater.hpp"
target_link_libraries(crater PUBLIC arcade_common PRIVATE audio arcade_warnings)

# Checks for the terrain, the tanks and the rules. No window, no phones: just run it.
add_executable(crater_tests tests.cpp battle.cpp terrain.cpp tank.cpp)
target_link_libraries(crater_tests PRIVATE arcade_common arcade_warnings)
