# Red Light / Green Light.
#   game.cpp  the rules (no drawing, no networking)
#   view.cpp  the drawing (reads the game, never changes it)
#   main.cpp  connects phones <-> game <-> view
add_executable(red_light main.cpp game.cpp view.cpp)

target_link_libraries(red_light PRIVATE net raylib arcade_warnings)

target_compile_definitions(red_light PRIVATE
    ARCADE_WEB_ROOT="${PROJECT_SOURCE_DIR}/web")
