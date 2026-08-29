cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

# Dock + hotkeys need the frontend API; camera I/O needs Qt (incl. Network for
# HTTP Digest). The template's helpers create the plugin-support target from
# src/plugin-support.{c.in,h} automatically -- we must NOT duplicate it here.
option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

if(ENABLE_FRONTEND_API)
  find_package(obs-frontend-api REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
endif()

if(ENABLE_QT)
  find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Widgets Qt6::Network)

  # On the Windows obs-deps prebuilt Qt6, Qt6::Core's interface include dirs did
  # not reach the compile line and Qt6Core_INCLUDE_DIRS is empty (Qt6 is
  # target-based), leaving <QString>/<QObject>/<QWidget> unresolved. Derive the
  # Qt include root from Qt6_DIR (.../lib/cmake/Qt6) and add the module dirs.
  get_filename_component(_qt_root "${Qt6_DIR}/../../.." ABSOLUTE)
  get_target_property(_qt_core_inc Qt6::Core INTERFACE_INCLUDE_DIRECTORIES)
  set(_probe1 "${_qt_root}/include/QtCore/qstring.h")
  set(_probe2 "${_qt_root}/include/QtCore/QtCore")
  if(EXISTS "${_probe1}")
    set(_diag_found "YES at ${_qt_root}/include")
  else()
    set(_diag_found "NO")
  endif()
  message(
    FATAL_ERROR
    "PTZTRACK DIAG | Qt6_DIR=${Qt6_DIR} | _qt_root=${_qt_root} | "
    "qstring.h found=${_diag_found} | Qt6::Core.INTERFACE_INCLUDE_DIRECTORIES=${_qt_core_inc}"
  )
  target_include_directories(
    ${CMAKE_PROJECT_NAME} SYSTEM PRIVATE
    "${_qt_root}/include"
    "${_qt_root}/include/QtCore"
    "${_qt_root}/include/QtGui"
    "${_qt_root}/include/QtWidgets"
    "${_qt_root}/include/QtNetwork"
  )
  target_compile_options(
    ${CMAKE_PROJECT_NAME}
    PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )
  set_target_properties(
    ${CMAKE_PROJECT_NAME}
    PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
  )
endif()

target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src/plugin-main.cpp
    src/tracking-client.cpp
    src/tracking-client.hpp
    src/tracking-camera.cpp
    src/tracking-camera.hpp
    src/tracking-protocol.hpp
    src/camera-panel.cpp
    src/camera-panel.hpp
    src/tracking-dock.cpp
    src/tracking-dock.hpp
    src/config.cpp
    src/config.hpp
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_SOURCE_DIR}/src")

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
