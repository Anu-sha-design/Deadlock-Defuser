// =====================================================================
//  solver.h - "Banker's Solver": solves an exam question step by step.
//  Works with any size (up to 10 processes x 6 resource types).
// =====================================================================
#pragma once
#include <string>
#include <vector>

constexpr int SOLVER_MAX_P = 10;
constexpr int SOLVER_MAX_R = 6;

using IVec = std::vector<int>;
using IMat = std::vector<IVec>;

struct SolverInput {
    int n = 5, m = 3;
    IMat alloc, max;          // n x m
    IVec avail;               // m  (or TOTAL instances if givenTotal)
    bool givenTotal = false;  // the question gives total instances, not Available
    bool hasRequest = false;  // also check "can request X of Pi be granted?"
    int reqProc = 1;
    IVec request;             // m

    void resize(int newN, int newM);       // keeps existing values
    static SolverInput textbook();         // Silberschatz example
};

enum class StepKind { INFO, NEED, CHECK_OK, CHECK_FAIL, REQUEST_OK, REQUEST_FAIL,
                      RESULT_SAFE, RESULT_UNSAFE, ERROR };

struct SolverStep {
    StepKind kind = StepKind::INFO;
    std::string text;
    int proc = -1;            // process highlighted in this step
    IVec work;                // Work vector after this step
    std::vector<bool> finish; // Finish[] after this step
    IVec seq;                 // safe sequence so far
};

struct SolverResult {
    bool ok = true;
    std::string error;
    IVec avail;               // Available actually used by the safety check
    IMat alloc, need;         // after the pretend allocation (if any)
    std::vector<SolverStep> steps;
    bool safe = false;
    IVec seq;
    bool requestChecked = false;
    bool requestGranted = false;
    std::string summary;      // one-line answer
};

SolverResult solveBankers(const SolverInput& in);
std::string vecS(const IVec& v);
