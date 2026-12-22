// =====================================================================
//  banker.h - Banker's Algorithm (avoidance) + Detection Algorithm
//  Pure functions: no threads, no locks. Easy to unit-test.
// =====================================================================
#pragma once
#include "common.h"

// Snapshot of the system as the Banker sees it
struct BankerState {
    int n = 0;                              // number of processes/threads
    Vec available{};                        // free instances of each resource
    std::array<Vec, MAXAPPS> max{};         // maximum claim of each thread
    std::array<Vec, MAXAPPS> alloc{};       // currently allocated
    std::array<bool, MAXAPPS> done{};       // thread has left the system

    Vec need(int i) const { return sub(max[i], alloc[i]); }
};

enum class Verdict {
    SAFE,           // granting keeps the system in a safe state
    UNSAFE,         // granting leads to an unsafe state (deadlock POSSIBLE)
    INSUFFICIENT,   // not enough free resources right now -> must wait
    EXCEEDS_NEED    // request is larger than the declared maximum claim
};

const char* verdictName(Verdict v);

// Safety algorithm. Returns true if a safe sequence exists.
// If seq != nullptr the safe sequence (or the partial one) is written there.
bool isSafe(const BankerState& s, std::vector<int>* seq = nullptr);

// Resource-request algorithm: what happens if thread i gets `req`?
Verdict evaluateRequest(const BankerState& s, int i, const Vec& req,
                        std::vector<int>* seqAfter = nullptr);

// Deadlock DETECTION algorithm (uses current requests, not max claims).
// Returns the list of deadlocked thread ids (empty = no deadlock).
std::vector<int> detectDeadlock(int n, const Vec& available,
                                const std::array<Vec, MAXAPPS>& alloc,
                                const std::array<Vec, MAXAPPS>& request,
                                const std::array<bool, MAXAPPS>& done);

// Recovery helper: cheapest set of victims (fewest resources lost) whose
// termination removes the deadlock. Brute force (n <= 5, so max 32 subsets).
std::vector<int> optimalVictims(int n, const Vec& available,
                                const std::array<Vec, MAXAPPS>& alloc,
                                const std::array<Vec, MAXAPPS>& request,
                                const std::array<bool, MAXAPPS>& done,
                                int* bestCost = nullptr);
