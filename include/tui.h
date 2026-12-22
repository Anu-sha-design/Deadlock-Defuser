// =====================================================================
//  tui.h - terminal (ncurses) screens
// =====================================================================
#pragma once
#include "engine.h"
#include "rag.h"

// game modes (tui_game.cpp)
void runTutorial();
void runAdministrator();
void runDetective();
void runPrevention();
void runBenchmark();
void runProcessMode();
void showHelp();

// Banker's Solver (tui_solver.cpp)
void runSolver();

// Replay of a finished round (tui_replay.cpp)
void runReplay(const RoundResult& r, const std::string& title);

// ASCII Resource Allocation Graph inside a rectangle (tui_rag.cpp)
void drawRagAscii(const RagModel& m, int top, int left, int height, int width);
