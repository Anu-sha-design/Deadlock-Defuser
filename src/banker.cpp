// =====================================================================
//  banker.cpp - Banker's Algorithm + Deadlock Detection + Recovery
// =====================================================================
#include "banker.h"

const char* verdictName(Verdict v) {
    switch (v) {
        case Verdict::SAFE:         return "SAFE";
        case Verdict::UNSAFE:       return "UNSAFE";
        case Verdict::INSUFFICIENT: return "INSUFFICIENT";
        case Verdict::EXCEEDS_NEED: return "EXCEEDS CLAIM";
    }
    return "?";
}

// ---------------------------------------------------------------------
// Safety algorithm (Dijkstra / Silberschatz):
//   Work = Available, Finish[i] = false
//   find i with Finish[i]==false and Need[i] <= Work
//       Work += Allocation[i]; Finish[i] = true
//   safe  <=>  every Finish[i] becomes true
// ---------------------------------------------------------------------
bool isSafe(const BankerState& s, std::vector<int>* seq) {
    Vec work = s.available;
    std::array<bool, MAXAPPS> finish{};
    for (int i = 0; i < s.n; ++i) finish[i] = s.done[i];
    if (seq) seq->clear();

    bool progress = true;
    while (progress) {
        progress = false;
        for (int i = 0; i < s.n; ++i) {
            if (!finish[i] && lessEq(s.need(i), work)) {
                work = add(work, s.alloc[i]);
                finish[i] = true;
                if (seq) seq->push_back(i);
                progress = true;
            }
        }
    }
    for (int i = 0; i < s.n; ++i) if (!finish[i]) return false;
    return true;
}

// ---------------------------------------------------------------------
// Resource-request algorithm:
//   1. Request <= Need       else error (exceeds claim)
//   2. Request <= Available  else wait  (insufficient)
//   3. Pretend to allocate and run the safety algorithm
// ---------------------------------------------------------------------
Verdict evaluateRequest(const BankerState& s, int i, const Vec& req,
                        std::vector<int>* seqAfter) {
    if (!lessEq(req, s.need(i)))   return Verdict::EXCEEDS_NEED;
    if (!lessEq(req, s.available)) return Verdict::INSUFFICIENT;

    BankerState t = s;                       // pretend allocation
    t.available = sub(t.available, req);
    t.alloc[i]  = add(t.alloc[i], req);
    return isSafe(t, seqAfter) ? Verdict::SAFE : Verdict::UNSAFE;
}

// ---------------------------------------------------------------------
// Detection algorithm (several instances per resource type):
//   Work = Available
//   Finish[i] = true if Allocation[i] == 0 (holds nothing -> can't be
//               part of a circular wait)
//   find i with Finish[i]==false and Request[i] <= Work
//       Work += Allocation[i]; Finish[i] = true
//   every i with Finish[i]==false is DEADLOCKED
// ---------------------------------------------------------------------
std::vector<int> detectDeadlock(int n, const Vec& available,
                                const std::array<Vec, MAXAPPS>& alloc,
                                const std::array<Vec, MAXAPPS>& request,
                                const std::array<bool, MAXAPPS>& done) {
    Vec work = available;
    std::array<bool, MAXAPPS> finish{};
    for (int i = 0; i < n; ++i) finish[i] = done[i] || isZero(alloc[i]);

    bool progress = true;
    while (progress) {
        progress = false;
        for (int i = 0; i < n; ++i) {
            if (!finish[i] && lessEq(request[i], work)) {
                work = add(work, alloc[i]);
                finish[i] = true;
                progress = true;
            }
        }
    }
    std::vector<int> dead;
    for (int i = 0; i < n; ++i) if (!finish[i]) dead.push_back(i);
    return dead;
}

// ---------------------------------------------------------------------
// Recovery: try every subset of the deadlocked threads, terminate them
// (their allocation returns to Available) and keep the cheapest subset
// that leaves no deadlock. Cost = total resource instances lost.
// ---------------------------------------------------------------------
std::vector<int> optimalVictims(int n, const Vec& available,
                                const std::array<Vec, MAXAPPS>& alloc,
                                const std::array<Vec, MAXAPPS>& request,
                                const std::array<bool, MAXAPPS>& done,
                                int* bestCost) {
    std::vector<int> dead = detectDeadlock(n, available, alloc, request, done);
    std::vector<int> best;
    int bestC = 1 << 30;
    if (dead.empty()) { if (bestCost) *bestCost = 0; return best; }

    int k = (int)dead.size();
    for (int mask = 1; mask < (1 << k); ++mask) {
        Vec avail = available;
        auto a = alloc;
        auto r = request;
        auto d = done;
        int cost = 0;
        std::vector<int> victims;
        for (int b = 0; b < k; ++b) {
            if (mask & (1 << b)) {
                int v = dead[b];
                avail = add(avail, a[v]);
                cost += sum(a[v]);
                a[v] = Vec{};
                r[v] = Vec{};
                d[v] = true;
                victims.push_back(v);
            }
        }
        if (detectDeadlock(n, avail, a, r, d).empty()) {
            if (cost < bestC || (cost == bestC && victims.size() < best.size())) {
                bestC = cost;
                best = victims;
            }
        }
    }
    if (bestCost) *bestCost = bestC;
    return best;
}
