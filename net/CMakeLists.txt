# The networking module, built as a static library (libnet.a) that any game
# can link against.
add_library(net STATIC
    src/server.cpp
    src/http.cpp
    src/websocket.cpp
    src/protocol.cpp
    src/local_ip.cpp)

# PUBLIC: we need these headers to compile net, AND anyone who links net
# needs them too (because our public headers #include them).
target_include_directories(net PUBLIC include)

target_link_libraries(net
    PUBLIC  asio_standalone     # server.hpp includes <asio.hpp>
    PRIVATE arcade_warnings     # warnings only for net's own .cpp files
            nlohmann_json::nlohmann_json)  # JSON stays private to net
