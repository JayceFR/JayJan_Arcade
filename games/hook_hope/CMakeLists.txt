# HOOK & HOPE: one-button fishing. A library: the arcade runs it.
#   game.cpp       the rules: fish, hooks, weights
#   view.cpp       the drawing
#   hook_hope.cpp  connects phones, rules, drawing and sounds
add_library(hook_hope STATIC hook_hope.cpp game.cpp view.cpp)
target_include_directories(hook_hope PUBLIC ${PROJECT_SOURCE_DIR}/games)  # "hook_hope/hook_hope.hpp"
target_link_libraries(hook_hope PUBLIC arcade_common PRIVATE audio arcade_warnings)

# Checks for the rules. No window, no phones: just run it.
add_executable(hook_hope_tests tests.cpp game.cpp)
target_link_libraries(hook_hope_tests PRIVATE arcade_common arcade_warnings)
