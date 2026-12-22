# =====================================================================
#  Deadlock Defuser - Makefile
#    make          build the terminal version   -> ./deadlock_defuser
#    make gui      build the Qt window version  -> ./deadlock_defuser_gui
#    make run      build and start the terminal version
#    make test     build and run the algorithm unit tests
#    make clean    remove build files
# =====================================================================
CXX      := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -pthread -Iinclude
LDLIBS   := -lncurses -pthread -lrt

CORE := src/banker.cpp src/resource_manager.cpp src/app_thread.cpp \
        src/process_group.cpp src/engine.cpp src/rag.cpp src/solver.cpp src/detective.cpp
TUI  := src/main.cpp src/ui.cpp src/tui_game.cpp src/tui_rag.cpp src/tui_replay.cpp src/tui_solver.cpp
SRC  := $(CORE) $(TUI)
OBJ  := $(SRC:src/%.cpp=build/%.o)
BIN  := deadlock_defuser

all: $(BIN)

$(BIN): $(OBJ)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

build/%.o: src/%.cpp $(wildcard include/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c $< -o $@

# ---------------- Qt GUI (needs: sudo apt install qt6-base-dev) ----------------
QT_CFLAGS := $(shell pkg-config --cflags Qt6Widgets 2>/dev/null)
QT_LIBS   := $(shell pkg-config --libs Qt6Widgets 2>/dev/null)
GUI_SRC   := $(wildcard gui/*.cpp)
GUI_OBJ   := $(GUI_SRC:gui/%.cpp=build/gui/%.o)
CORE_OBJ  := $(CORE:src/%.cpp=build/%.o)
GUI_BIN   := deadlock_defuser_gui

gui: $(GUI_BIN)

$(GUI_BIN): $(CORE_OBJ) $(GUI_OBJ)
	@if [ -z "$(QT_LIBS)" ]; then echo "Qt6 not found: sudo apt install qt6-base-dev"; exit 1; fi
	$(CXX) $(CXXFLAGS) $^ -o $@ $(QT_LIBS) -pthread -lrt

build/gui/%.o: gui/%.cpp $(wildcard gui/*.h) $(wildcard include/*.h)
	@mkdir -p build/gui
	$(CXX) $(CXXFLAGS) -fPIC $(QT_CFLAGS) -Igui -c $< -o $@

run: $(BIN)
	./$(BIN)

test: build/test_banker
	./build/test_banker

build/test_banker: tests/test_banker.cpp src/banker.cpp src/solver.cpp include/banker.h include/solver.h include/common.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/test_banker.cpp src/banker.cpp src/solver.cpp -o $@

clean:
	rm -rf build $(BIN) $(GUI_BIN)

.PHONY: all gui run test clean
