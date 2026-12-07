cmake_minimum_required(VERSION 3.22)
project(TicTacToe LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# set(CMAKE_PREFIX_PATH "C:/Qt/6.12.0/mingw_64")


# Модули Qt пользовательского приложения.
find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
qt_standard_project_setup()

include(CTest)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
include(FetchContent)
if(BUILD_TESTING)
  # Подключение Google Test через скачивание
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
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG        v3.11.3
  GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(json)

# Добавляем наши модули
add_subdirectory(core)
add_subdirectory(session)
add_subdirectory(gui)
if(BUILD_TESTING)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  add_subdirectory(tests)
endif()
