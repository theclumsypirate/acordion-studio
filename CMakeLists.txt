cmake_minimum_required(VERSION 3.16)
project(acordion_qt LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets)
find_package(Threads REQUIRED)
find_path(EGL_INCLUDE_DIR EGL/egl.h)
find_library(EGL_LIBRARY NAMES EGL)
find_library(GL_LIBRARY NAMES GL)
if(NOT EGL_INCLUDE_DIR OR NOT EGL_LIBRARY OR NOT GL_LIBRARY)
  message(FATAL_ERROR "EGL/GL development files not found")
endif()

find_path(PORTAUDIO_INCLUDE_DIR portaudio.h)
find_library(PORTAUDIO_LIBRARY NAMES portaudio)
if(NOT PORTAUDIO_INCLUDE_DIR OR NOT PORTAUDIO_LIBRARY)
  message(FATAL_ERROR "PortAudio development files not found")
endif()

# The fast CLI and OpenCV are tooling for this machine only; the app itself
# needs neither, and an AppImage must not carry them.
option(ACORDION_WITH_CLI "Build the game pad tools: the fast CLI and the capture (needs OpenCV)" ON)
if(ACORDION_WITH_CLI)
  find_package(OpenCV REQUIRED)
  add_subdirectory(src/cli_fast)
endif()

# Where the samples, pictures and maps are found at run time. An installed app
# points at its own folder instead of the build machine's checkout.
set(ACORDION_ASSET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets" CACHE STRING
    "Folder holding the samples, pictures and maps")
set(ACORDION_RES_DIR "${CMAKE_CURRENT_SOURCE_DIR}" CACHE STRING
    "Folder holding the splash screen and the app icon")

add_executable(acordion-qt
  src/main.cpp
  src/audio.cpp
  src/mainwindow.cpp
  src/backgroundeditor.cpp
  src/renderer.cpp
  src/midiplayer.cpp
  src/fluent/fluent.cpp
)
target_include_directories(acordion-qt PRIVATE src ${PORTAUDIO_INCLUDE_DIR})
target_compile_definitions(acordion-qt PRIVATE
  ASSET_DIR="${ACORDION_ASSET_DIR}"
  APP_SPLASH="${ACORDION_RES_DIR}/splash_screen.jpg"
  APP_ICON="${ACORDION_RES_DIR}/icon.jpg")
target_link_libraries(acordion-qt PRIVATE
  Qt6::Core Qt6::Gui Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets
  ${PORTAUDIO_LIBRARY} Threads::Threads
)

if(ACORDION_WITH_CLI)
  # Screenshot capture is a tool for this machine, never part of a release.
  add_executable(acordion-capture
    src/main_capture.cpp
    src/offscreen.cpp
    src/audio.cpp
  )
  target_include_directories(acordion-capture PRIVATE src ${EGL_INCLUDE_DIR} ${PORTAUDIO_INCLUDE_DIR})
  target_compile_definitions(acordion-capture PRIVATE ASSET_DIR="${ACORDION_ASSET_DIR}")
  target_link_libraries(acordion-capture PRIVATE
    Qt6::Core Qt6::Gui ${PORTAUDIO_LIBRARY} ${EGL_LIBRARY} ${GL_LIBRARY} Threads::Threads
  )
endif()