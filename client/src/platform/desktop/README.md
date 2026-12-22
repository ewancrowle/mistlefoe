# Desktop

macOS is `platform_macos.mm`. Windows is not implemented. The shader profile for Direct3D 11 is set up
in `client/cmake/shaders.cmake` but has not been compiled.

To add Windows:

1. Create `platform_windows.cpp` here and implement `Platform` and `Socket` from `platform/platform.h`:
   a window and its `HWND`, keyboard, text and mouse into `Input`, a text WebSocket
   (`WinHttpWebSocket*`), a settings file in `%APPDATA%`, and `serverUrl()`.
2. Give it a `main` that creates `Game`, then per frame calls `Game::frame(dt, input)` and
   `input.endFrame()`. Call `bgfx::renderFrame()` once before `Game::init()`.
3. Add a branch for it next to the `mistlefoe` executable in `CMakeLists.txt`.

Audio needs nothing: miniaudio picks WASAPI by itself.
