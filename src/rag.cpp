// =====================================================================
//  rag.cpp - builds the Resource Allocation Graph and marks the cycle
// =====================================================================
#include "rag.h"
#include "banker.h"

RagModel buildRag(int n, const std::string* names, const Vec& total, const Vec& available,
                  const std::array<Vec, MAXAPPS>& alloc, const std::array<Vec, MAXAPPS>& req,
                  const std::array<bool, MAXAPPS>& done) {
    RagModel m;
    m.n = n;
    m.total = total;
    m.available = available;
    m.alloc = alloc;
    m.req = req;
    m.done = done;
    for (int i = 0; i < n; ++i) m.names[i] = names ? names[i] : "P" + std::to_string(i);

    std::vector<int> dead = detectDeadlock(n, available, alloc, req, done);
    for (int d : dead) m.dead[d] = true;
    m.deadlock = !dead.empty();

    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < NRES; ++j) {
            if (req[i][j] > 0) {                       // app -> resource
                RagEdge e;
                e.app = i; e.res = j; e.request = true; e.count = req[i][j];
                // blocked on this resource while being deadlocked
                e.hot = m.dead[i] && req[i][j] > available[j];
                m.edges.push_back(e);
            }
            if (alloc[i][j] > 0) {                     // resource -> app
                RagEdge e;
                e.app = i; e.res = j; e.request = false; e.count = alloc[i][j];
                // held by a deadlocked app while another deadlocked app needs it
                if (m.dead[i]) {
                    for (int k : dead)
                        if (k != i && req[k][j] > available[j]) e.hot = true;
                }
                m.edges.push_back(e);
            }
        }
    }
    return m;
}
