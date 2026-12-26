# Sound made by code: music and effects.
#   ring_buffer.hpp  game thread -> audio thread, without locks (Exercise 9)
#   songs.cpp        the music, written as text
#   synth.cpp        turns notes into samples
#   audio.cpp        connects the ring buffer, the synth and the sound device
add_library(audio STATIC src/audio.cpp src/songs.cpp src/synth.cpp)
target_include_directories(audio PUBLIC include)
target_link_libraries(audio PRIVATE raylib arcade_warnings)

add_executable(beep beep.cpp)  # Exercise 9, part 2
target_link_libraries(beep PRIVATE audio raylib arcade_warnings)

add_executable(audio_tests tests.cpp)  # the ring buffer
target_link_libraries(audio_tests PRIVATE audio arcade_warnings)

add_executable(synth_tests synth_tests.cpp)  # the songs and sounds
target_link_libraries(synth_tests PRIVATE audio arcade_warnings)
