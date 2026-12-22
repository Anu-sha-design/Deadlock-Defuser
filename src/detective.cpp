// =====================================================================
//  detective.cpp - random deadlocked snapshots, trace, victim scoring
// =====================================================================
#include "detective.h"
#include <cstdio>
#include <cstdlib>

static int rr(unsigned* s, int lo, int hi) { return lo + (int)(rand_r(s) % (unsigned)(hi - lo + 1)); }

Puzzle makePuzzle(int n, unsigned* seed) {
    Puzzle p;
    p.n = n;
    for (int tries = 0; tries < 20000; ++tries) {
        p.alloc = {};
        p.req = {};
        for (int j = 0; j < NRES; ++j) {
            p.total[j] = rr(seed, 3, 7);
            int freeLeft = 0;
            for (int u = 0; u < p.total[j]; ++u) {
                if (rr(seed, 1, 100) <= 85) p.alloc[rr(seed, 0, n - 1)][j]++;
                else freeLeft++;
            }
            p.available[j] = freeLeft;
        }
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < NRES; ++j)
                if (rr(seed, 1, 100) <= 45) p.req[i][j] = rr(seed, 1, 2);
        p.dead = detectDeadlock(n, p.available, p.alloc, p.req, p.done);
        // interesting cases only: a real deadlock, but not everybody in it
        if ((int)p.dead.size() >= 2 && (int)p.dead.size() < n) return p;
    }
    return p;
}

std::vector<std::string> detectionTrace(const Puzzle& p) {
    std::vector<std::string> out;
    char buf[200];
    Vec work = p.available;
    std::array<bool, MAXAPPS> fin{};
    snprintf(buf, sizeof buf, "Work = Available = (%s)", vecStr(work).c_str());
    out.push_back(buf);
    for (int i = 0; i < p.n; ++i) {
        if (isZero(p.alloc[i])) {
            fin[i] = true;
            snprintf(buf, sizeof buf, "P%d holds nothing -> Finish = true (cannot be in a cycle)", i);
            out.push_back(buf);
        }
    }
    bool prog = true;
    while (prog) {
        prog = false;
        for (int i = 0; i < p.n; ++i) {
            if (!fin[i] && lessEq(p.req[i], work)) {
                work = add(work, p.alloc[i]);
                fin[i] = true;
                prog = true;
                snprintf(buf, sizeof buf, "P%d: Request (%s) <= Work -> finishes, Work += (%s) = (%s)",
                         i, vecStr(p.req[i]).c_str(), vecStr(p.alloc[i]).c_str(), vecStr(work).c_str());
                out.push_back(buf);
            }
        }
    }
    for (int i = 0; i < p.n; ++i) {
        if (!fin[i]) {
            snprintf(buf, sizeof buf, "P%d: Request (%s) > Work (%s) -> STUCK = DEADLOCKED",
                     i, vecStr(p.req[i]).c_str(), vecStr(work).c_str());
            out.push_back(buf);
        }
    }
    return out;
}

VictimEval evaluateVictims(const Puzzle& p, const std::array<bool, MAXAPPS>& victims) {
    VictimEval e;
    Vec avail = p.available;
    auto a = p.alloc;
    auto r = p.req;
    auto d = p.done;
    for (int i = 0; i < p.n; ++i) {
        if (victims[i]) {
            avail = add(avail, a[i]);
            e.cost += sum(a[i]);
            a[i] = Vec{};
            r[i] = Vec{};
            d[i] = true;
        }
    }
    e.solved = detectDeadlock(p.n, avail, a, r, d).empty();
    e.optimal = optimalVictims(p.n, p.available, p.alloc, p.req, p.done, &e.best);
    return e;
}
