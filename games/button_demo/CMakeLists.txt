# A tiny test "game": one circle per player, lights up while their button is
# held. Used to prove the whole pipeline works (phone -> net -> game -> screen).
add_executable(button_demo main.cpp)

target_link_libraries(button_demo PRIVATE
    net               # our networking library (brings asio + headers with it)
    raylib            # from FetchContent
    arcade_warnings)

# Tell the code where the phone web page lives, as a string macro.
target_compile_definitions(button_demo PRIVATE
    ARCADE_WEB_ROOT="${PROJECT_SOURCE_DIR}/web")
