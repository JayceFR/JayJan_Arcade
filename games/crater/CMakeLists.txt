# Crater: tanks on destructible ground.
#   terrain.cpp  the ground: a grid of cells, and the map generator
#   tank.cpp     driving on any surface, falling, landing
#   battle.cpp   the rules: aiming, rockets, explosions
#   view.cpp     the drawing
#   main.cpp     connects phones, rules and drawing
add_executable(crater main.cpp battle.cpp terrain.cpp tank.cpp view.cpp)
target_link_libraries(crater PRIVATE net raylib arcade_warnings)
target_compile_definitions(crater PRIVATE
    ARCADE_WEB_ROOT="${PROJECT_SOURCE_DIR}/web")

# Checks for the terrain and the tanks. No window, no phones: just run it.
add_executable(crater_tests tests.cpp battle.cpp terrain.cpp tank.cpp)
target_link_libraries(crater_tests PRIVATE net arcade_warnings)
