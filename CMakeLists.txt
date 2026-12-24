cmake_minimum_required(VERSION 3.20)
project(stringBoard VERSION 1.0.0 LANGUAGES CXX RC)

if(NOT WIN32)
    message(FATAL_ERROR "stringBoard is Windows-only (Direct2D + DirectWrite).")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(stringBoard WIN32
    src/main.cpp
    src/app.cpp
    src/board.cpp
    src/board_file.cpp
    src/board_view.cpp
    src/canvas.cpp
    src/file_dialog.cpp
    src/inspector.cpp
    src/json.cpp
    src/paint.cpp
    src/photos.cpp
    src/popup.cpp
    src/screenshot.cpp
    src/settings.cpp
    src/sounds.cpp
    src/str.cpp
    src/app.rc)

target_compile_definitions(stringBoard PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(stringBoard PRIVATE d2d1 dwrite windowscodecs comctl32 shell32 shlwapi ole32 xaudio2)

if(MSVC)
    target_compile_options(stringBoard PRIVATE /W4 /permissive- /utf-8)
    # app.rc brings its own manifest (DPI awareness, modern edit boxes)
    target_link_options(stringBoard PRIVATE /MANIFEST:NO)
endif()
