// =====================================================================
//  detective.h - deadlock DETECTION + RECOVERY puzzles
// =====================================================================
#pragma once
#include <string>
#include <vector>
#include "banker.h"

struct Puzzle {
    int n = 4;
    Vec total{}, available{};
    std::array<Vec, MAXAPPS> alloc{}, req{};
    std::array<bool, MAXAPPS> done{};
    std::vector<int> dead;          // the correct answer
};

struct VictimEval {
    bool solved = false;            // no deadlock after killing the victims
    int cost = 0;                   // resource instances lost
    int best = 0;                   // cost of the optimal choice
    std::vector<int> optimal;
};

Puzzle makePuzzle(int n, unsigned* seed);
std::vector<std::string> detectionTrace(const Puzzle& p);
VictimEval evaluateVictims(const Puzzle& p, const std::array<bool, MAXAPPS>& victims);
