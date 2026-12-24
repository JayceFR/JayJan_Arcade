# Shared by the arcade and all its games: who the players are, the lobby on their
# phones, the screen everything is drawn on, and what a game looks like to the arcade.
add_library(arcade_common STATIC look.cpp lobby.cpp screen.cpp)
target_include_directories(arcade_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(arcade_common PUBLIC net raylib PRIVATE arcade_warnings)
