# LIGHT FINGERS: thieves in a museum at night. A library: the arcade runs it.
#   museum.cpp         the map: walls, lines of sight, finding the way
#   game.cpp           the rules: thieves, loot, guards
#   view.cpp           the drawing: puts room and papers together
#   room.cpp           the building in 3D and its light
#   papers.cpp         the paper people and things
#   puppets.hpp        the players' heads and bodies as text
#   light_fingers.cpp  connects phones, rules, drawing and sounds
add_library(light_fingers STATIC light_fingers.cpp game.cpp museum.cpp view.cpp room.cpp papers.cpp)
target_include_directories(light_fingers PUBLIC ${PROJECT_SOURCE_DIR}/games)  # "light_fingers/light_fingers.hpp"
target_link_libraries(light_fingers PUBLIC arcade_common PRIVATE audio arcade_warnings)

# Checks for the map and the rules. No window, no phones: just run it.
add_executable(light_fingers_tests tests.cpp game.cpp museum.cpp)
target_link_libraries(light_fingers_tests PRIVATE arcade_common arcade_warnings)
