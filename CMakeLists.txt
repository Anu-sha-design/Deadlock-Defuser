# Optional: open this file in Qt Creator to build both versions.
# (The Makefile does the same: "make" and "make gui".)
cmake_minimum_required(VERSION 3.16)
project(DeadlockDefuser LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Threads REQUIRED)

set(CORE src/banker.cpp src/resource_manager.cpp src/app_thread.cpp src/process_group.cpp
         src/engine.cpp src/rag.cpp src/solver.cpp src/detective.cpp)
add_library(ddcore STATIC ${CORE})
target_include_directories(ddcore PUBLIC include)
set_target_properties(ddcore PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(ddcore PUBLIC Threads::Threads rt)

find_package(Curses)
if(CURSES_FOUND)
  add_executable(deadlock_defuser src/main.cpp src/ui.cpp src/tui_game.cpp src/tui_rag.cpp
                                  src/tui_replay.cpp src/tui_solver.cpp)
  target_link_libraries(deadlock_defuser ddcore ${CURSES_LIBRARIES})
endif()

find_package(Qt6 COMPONENTS Widgets)
if(Qt6_FOUND)
  file(GLOB GUI_SRC gui/*.cpp)
  add_executable(deadlock_defuser_gui ${GUI_SRC})
  target_include_directories(deadlock_defuser_gui PRIVATE gui)
  target_link_libraries(deadlock_defuser_gui ddcore Qt6::Widgets)
endif()

add_executable(test_banker tests/test_banker.cpp src/banker.cpp src/solver.cpp)
target_include_directories(test_banker PRIVATE include)
