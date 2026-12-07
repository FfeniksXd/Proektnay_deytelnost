cmake_minimum_required(VERSION 3.22)
project(TicTacToe LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(TICTACTOE_GUI_ONLY "Build GUI tests without the game session and network implementations" OFF)
include(CTest)

if(TICTACTOE_GUI_ONLY)
  if(NOT BUILD_TESTING)
    message(FATAL_ERROR "TICTACTOE_GUI_ONLY requires BUILD_TESTING")
  endif()
  find_package(Qt6 REQUIRED COMPONENTS Widgets Network Test)
  qt_standard_project_setup()
  add_subdirectory(gui)
  add_subdirectory(tests/gui_session)
  return()
endif()

# Подключение Qt для приложения
find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
qt_standard_project_setup()

include(FetchContent)
if(BUILD_TESTING)
  find_package(Qt6 REQUIRED COMPONENTS Test)

  FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.14.0
  )
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
endif()

# Подключение nlohmann/json (JSON для сетевого протокола)
FetchContent_Declare(
  json
  URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
)
FetchContent_MakeAvailable(json)

# Добавляем наши модули
add_subdirectory(core)
add_subdirectory(session)
add_subdirectory(gui)
if(BUILD_TESTING)
  add_subdirectory(tests)
  add_subdirectory(tests/gui_session)
endif()
