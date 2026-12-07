cmake_minimum_required(VERSION 3.16)
project(remotecanvas_sim C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ArduinoJson and M5GFX (for its QR encoder) are taken from the Arduino libraries folder,
# the same copies the firmware is built with
if(WIN32)
  set(_default_libs "$ENV{USERPROFILE}/Documents/Arduino/libraries")
else()
  set(_default_libs "$ENV{HOME}/Arduino/libraries")
endif()
set(ARDUINO_LIBRARIES "${_default_libs}" CACHE PATH "Arduino libraries folder (with ArduinoJson and M5GFX)")

foreach(_file ArduinoJson/src/ArduinoJson.h M5GFX/src/lgfx/utility/lgfx_qrcode.c)
  if(NOT EXISTS "${ARDUINO_LIBRARIES}/${_file}")
    message(FATAL_ERROR "${ARDUINO_LIBRARIES}/${_file} not found: install ArduinoJson and M5Unified (with M5GFX) "
                        "in the Arduino IDE or pass -DARDUINO_LIBRARIES=<your libraries folder>")
  endif()
endforeach()

set(SKETCH_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../RemoteCanvas)

# The real protocol and screens of the sketch; the .ino itself (WiFi, server) is not needed
add_executable(remotecanvas_sim
  main.cpp
  ${SKETCH_DIR}/CanvasProtocol.cpp
  ${SKETCH_DIR}/StatusScreen.cpp
  ${ARDUINO_LIBRARIES}/M5GFX/src/lgfx/utility/lgfx_qrcode.c)

target_include_directories(remotecanvas_sim PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/fake
  ${SKETCH_DIR}
  ${ARDUINO_LIBRARIES}/ArduinoJson/src
  ${ARDUINO_LIBRARIES}/M5GFX/src/lgfx)

if(MSVC)
  target_compile_options(remotecanvas_sim PRIVATE /W3 /wd4244 /wd4305 /wd4267 /D_CRT_SECURE_NO_WARNINGS /utf-8)
else()
  target_compile_options(remotecanvas_sim PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>)
endif()
