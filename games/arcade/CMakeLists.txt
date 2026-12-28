# The arcade: one program with the lobby, the voting and all the games.
#   party.cpp  the rules: players, wins, host, votes
#   view.cpp   the drawing
#   splash.cpp the JAYJAN ARCADE logo at the start and after every game
#   qr.cpp     the QR code of the address
#   main.cpp   connects phones, party and the running game
add_executable(arcade main.cpp party.cpp view.cpp splash.cpp qr.cpp)
target_link_libraries(arcade PRIVATE red_light crater bamboom light_fingers hook_hope arcade_common audio arcade_warnings)
target_compile_definitions(arcade PRIVATE
    ARCADE_WEB_ROOT="${PROJECT_SOURCE_DIR}/web")

# Checks for the rules. No window, no phones: just run it.
add_executable(arcade_tests tests.cpp party.cpp qr.cpp)
target_link_libraries(arcade_tests PRIVATE arcade_common arcade_warnings)
