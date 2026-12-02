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

find_package(OpenCV REQUIRED)

add_subdirectory(src/cli_fast)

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
  ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
  APP_SPLASH="${CMAKE_CURRENT_SOURCE_DIR}/splash_screen.jpg"
  APP_ICON="${CMAKE_CURRENT_SOURCE_DIR}/icon.jpg")
target_link_libraries(acordion-qt PRIVATE
  Qt6::Core Qt6::Gui Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets
  ${PORTAUDIO_LIBRARY} Threads::Threads
)

add_executable(acordion-capture
  src/main_capture.cpp
  src/offscreen.cpp
  src/audio.cpp
)
target_include_directories(acordion-capture PRIVATE src ${EGL_INCLUDE_DIR} ${PORTAUDIO_INCLUDE_DIR})
target_compile_definitions(acordion-capture PRIVATE ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
target_link_libraries(acordion-capture PRIVATE
  Qt6::Core Qt6::Gui ${PORTAUDIO_LIBRARY} ${EGL_LIBRARY} ${GL_LIBRARY} Threads::Threads
)