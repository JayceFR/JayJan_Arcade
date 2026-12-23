Custom Local Multiplayer Arcade. 
Written to have fun. 

## Setup (Ubuntu, once)

```bash
sudo apt install build-essential cmake ninja-build \
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev
```

## Build & run

```bash
cmake --preset debug             # configure (first time downloads raylib + asio)
cmake --build --preset debug     # compile
./build/debug/games/button_demo/button_demo
```

Other presets: `release` (fast), `tsan` (finds data races), `asan` (finds memory bugs).

ThreadSanitizer can crash at startup on newer Ubuntu kernels (memory layout randomisation). Run tsan builds with it turned off:
`setarch $(uname -m) -R ./build/tsan/games/button_demo/button_demo`

Phones must be on the same Wi-Fi. If they can't connect, allow the port: `sudo ufw allow 8080/tcp`.

## Layout

```
net/                  networking library (HTTP + WebSocket server, written by hand)
games/button_demo/    test game: one circle per player
web/                  phone controller page (served to phones)
cmake/                dependency downloads
```

## Roadmap

1. `net/include/net/thread_safe_queue.hpp`: thread-safe queue (SPACE works in demo)
2. `net/src/server.cpp`: TCP accept loop on a background thread
3. HTTP: serve `web/index.html`
4. WebSocket handshake (SHA-1 + base64)
5. WebSocket frames -> `ButtonDown` / `ButtonUp` events
6. First real one-button mini-game
