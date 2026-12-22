// =====================================================================
//  test_banker.cpp - checks the algorithms against the textbook
//  examples (Silberschatz, Operating System Concepts, Ch. "Deadlocks")
//  Build & run:  make test
// =====================================================================
#include <cstdio>
#include "banker.h"
#include "solver.h"

static int failures = 0;
#define CHECK(cond, msg) do { \
    if (cond) printf("  [PASS] %s\n", msg); \
    else { printf("  [FAIL] %s\n", msg); ++failures; } } while (0)

int main() {
    printf("== Banker's Algorithm (avoidance) ==\n");
    BankerState s;
    s.n = 5;
    s.available = {3, 3, 2};
    s.alloc[0] = {0, 1, 0}; s.max[0] = {7, 5, 3};
    s.alloc[1] = {2, 0, 0}; s.max[1] = {3, 2, 2};
    s.alloc[2] = {3, 0, 2}; s.max[2] = {9, 0, 2};
    s.alloc[3] = {2, 1, 1}; s.max[3] = {2, 2, 2};
    s.alloc[4] = {0, 0, 2}; s.max[4] = {4, 3, 3};

    std::vector<int> seq;
    CHECK(isSafe(s, &seq), "initial state is SAFE");
    printf("        safe sequence:");
    for (int i : seq) printf(" P%d", i);
    printf("\n");

    CHECK(evaluateRequest(s, 1, {1, 0, 2}) == Verdict::SAFE,
          "P1 requests (1 0 2) -> SAFE, grant");
    s.available = sub(s.available, {1, 0, 2});
    s.alloc[1]  = add(s.alloc[1],  {1, 0, 2});

    CHECK(evaluateRequest(s, 4, {3, 3, 0}) == Verdict::INSUFFICIENT,
          "P4 requests (3 3 0) -> INSUFFICIENT, must wait");
    CHECK(evaluateRequest(s, 0, {0, 2, 0}) == Verdict::UNSAFE,
          "P0 requests (0 2 0) -> UNSAFE, deny");
    CHECK(evaluateRequest(s, 3, {1, 1, 1}) == Verdict::EXCEEDS_NEED,
          "P3 requests (1 1 1) -> exceeds its claim");

    printf("\n== Deadlock Detection ==\n");
    std::array<Vec, MAXAPPS> alloc{}, req{};
    std::array<bool, MAXAPPS> done{};
    alloc[0] = {0, 1, 0}; req[0] = {0, 0, 0};
    alloc[1] = {2, 0, 0}; req[1] = {2, 0, 2};
    alloc[2] = {3, 0, 3}; req[2] = {0, 0, 0};
    alloc[3] = {2, 1, 1}; req[3] = {1, 0, 0};
    alloc[4] = {0, 0, 2}; req[4] = {0, 0, 2};
    Vec avail = {0, 0, 0};

    CHECK(detectDeadlock(5, avail, alloc, req, done).empty(),
          "textbook state -> NO deadlock");

    req[2] = {0, 0, 1};                       // P2 asks for one more C
    auto dead = detectDeadlock(5, avail, alloc, req, done);
    printf("        deadlocked:");
    for (int i : dead) printf(" P%d", i);
    printf("\n");
    CHECK(dead.size() == 4 && dead[0] == 1 && dead[3] == 4,
          "after P2 requests (0 0 1) -> P1 P2 P3 P4 deadlocked");

    int cost = 0;
    auto victims = optimalVictims(5, avail, alloc, req, done, &cost);
    printf("        cheapest victims:");
    for (int v : victims) printf(" P%d", v);
    printf("  (cost %d instances)\n", cost);
    CHECK(!victims.empty(), "recovery finds a victim set");

    printf("\n== Banker's Solver (step by step) ==\n");
    SolverInput in = SolverInput::textbook();
    SolverResult sr = solveBankers(in);
    printf("        %s\n", sr.summary.c_str());
    CHECK(sr.ok && sr.safe && sr.seq.size() == 5, "textbook question -> SAFE with a 5-process sequence");
    in.hasRequest = true; in.reqProc = 1; in.request = {1, 0, 2};
    sr = solveBankers(in);
    CHECK(sr.requestGranted, "solver: P1 requests (1 0 2) -> can be granted");
    in.reqProc = 0; in.request = {0, 2, 0};
    in.avail = {2, 3, 0}; in.alloc[1] = {3, 0, 2};
    sr = solveBankers(in);
    CHECK(sr.requestChecked && !sr.requestGranted && !sr.safe, "solver: P0 requests (0 2 0) after that -> UNSAFE, deny");
    SolverInput t = SolverInput::textbook();
    t.givenTotal = true; t.avail = {10, 5, 7};
    sr = solveBankers(t);
    CHECK(sr.ok && sr.avail == IVec({3, 3, 2}), "solver: Total (10 5 7) -> Available (3 3 2)");
    t.alloc[0][0] = 9;
    sr = solveBankers(t);
    CHECK(!sr.ok, "solver: Allocation > Max is reported as an input error");

    printf("\n%s (%d failure%s)\n", failures ? "SOME TESTS FAILED" : "ALL TESTS PASSED",
           failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
