// =====================================================================
//  solver.cpp - Banker's Algorithm, explained step by step
// =====================================================================
#include "solver.h"

std::string vecS(const IVec& v) {
    std::string s = "(";
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) s += ' ';
        s += std::to_string(v[i]);
    }
    return s + ")";
}

static bool le(const IVec& a, const IVec& b) {
    for (size_t i = 0; i < a.size(); ++i) if (a[i] > b[i]) return false;
    return true;
}
static IVec plus(const IVec& a, const IVec& b) {
    IVec r(a.size());
    for (size_t i = 0; i < a.size(); ++i) r[i] = a[i] + b[i];
    return r;
}
static IVec minus(const IVec& a, const IVec& b) {
    IVec r(a.size());
    for (size_t i = 0; i < a.size(); ++i) r[i] = a[i] - b[i];
    return r;
}
static std::string P(int i) { return "P" + std::to_string(i); }

static SolverStep mk(StepKind k, const std::string& text, int proc = -1) {
    SolverStep s;
    s.kind = k;
    s.text = text;
    s.proc = proc;
    return s;
}

void SolverInput::resize(int newN, int newM) {
    if (newN < 1) newN = 1;
    if (newN > SOLVER_MAX_P) newN = SOLVER_MAX_P;
    if (newM < 1) newM = 1;
    if (newM > SOLVER_MAX_R) newM = SOLVER_MAX_R;
    alloc.resize(newN);
    max.resize(newN);
    for (auto& r : alloc) r.resize(newM, 0);
    for (auto& r : max) r.resize(newM, 0);
    avail.resize(newM, 0);
    request.resize(newM, 0);
    n = newN;
    m = newM;
    if (reqProc >= n) reqProc = n - 1;
}

SolverInput SolverInput::textbook() {
    SolverInput in;
    in.n = 5;
    in.m = 3;
    in.alloc = {{0, 1, 0}, {2, 0, 0}, {3, 0, 2}, {2, 1, 1}, {0, 0, 2}};
    in.max   = {{7, 5, 3}, {3, 2, 2}, {9, 0, 2}, {2, 2, 2}, {4, 3, 3}};
    in.avail = {3, 3, 2};
    in.request = {1, 0, 2};
    in.reqProc = 1;
    in.hasRequest = false;
    return in;
}

SolverResult solveBankers(const SolverInput& in) {
    SolverResult r;
    const int n = in.n, m = in.m;
    auto fail = [&](const std::string& e) {
        r.ok = false;
        r.error = e;
        r.steps.push_back(mk(StepKind::ERROR, "Input error: " + e));
        r.summary = "Input error: " + e;
        return r;
    };

    // ---------------- validation ----------------
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < m; ++j) {
            if (in.alloc[i][j] < 0 || in.max[i][j] < 0) return fail("negative value for " + P(i));
            if (in.alloc[i][j] > in.max[i][j])
                return fail(P(i) + ": Allocation is larger than Max in column " + std::to_string(j + 1));
        }

    r.alloc = in.alloc;
    r.need.assign(n, IVec(m));

    // ---------------- Available ----------------
    if (in.givenTotal) {
        IVec used(m, 0);
        for (int i = 0; i < n; ++i) used = plus(used, in.alloc[i]);
        r.avail = minus(in.avail, used);
        for (int j = 0; j < m; ++j)
            if (r.avail[j] < 0) return fail("Total is smaller than the sum of Allocation in column " + std::to_string(j + 1));
        r.steps.push_back(mk(StepKind::INFO, "Available = Total - sum(Allocation) = " + vecS(in.avail) +
                           " - " + vecS(used) + " = " + vecS(r.avail)));
    } else {
        r.avail = in.avail;
        r.steps.push_back(mk(StepKind::INFO, "Available = " + vecS(r.avail) + "  (given)"));
    }

    // ---------------- Need matrix ----------------
    r.steps.push_back(mk(StepKind::INFO, "STEP 1: Need = Max - Allocation  (what each process may still ask for)"));
    for (int i = 0; i < n; ++i) {
        r.need[i] = minus(in.max[i], in.alloc[i]);
        SolverStep s = mk(StepKind::NEED, P(i) + ": Need = " + vecS(in.max[i]) + " - " + vecS(in.alloc[i]) +
                     " = " + vecS(r.need[i]), i);
        r.steps.push_back(s);
    }

    // ---------------- optional request ----------------
    if (in.hasRequest) {
        r.requestChecked = true;
        int p = in.reqProc;
        const IVec& q = in.request;
        r.steps.push_back(mk(StepKind::INFO, "STEP 2: Resource-request algorithm for " + P(p) +
                           " asking " + vecS(q), p));
        if (!le(q, r.need[p])) {
            r.steps.push_back(mk(StepKind::REQUEST_FAIL, "Request " + vecS(q) + " <= Need " + vecS(r.need[p]) +
                               " ?  NO -> ERROR: " + P(p) + " asks for more than its maximum claim", p));
            r.summary = "Request NOT valid: it exceeds " + P(p) + "'s maximum claim.";
            return r;
        }
        r.steps.push_back(mk(StepKind::REQUEST_OK, "Request " + vecS(q) + " <= Need " + vecS(r.need[p]) + " ?  YES", p));
        if (!le(q, r.avail)) {
            r.steps.push_back(mk(StepKind::REQUEST_FAIL, "Request " + vecS(q) + " <= Available " + vecS(r.avail) +
                               " ?  NO -> " + P(p) + " must WAIT (not enough free resources)", p));
            r.summary = "Request cannot be granted now: " + P(p) + " must wait.";
            return r;
        }
        r.steps.push_back(mk(StepKind::REQUEST_OK, "Request " + vecS(q) + " <= Available " + vecS(r.avail) + " ?  YES", p));
        r.avail = minus(r.avail, q);
        r.alloc[p] = plus(r.alloc[p], q);
        r.need[p] = minus(r.need[p], q);
        r.steps.push_back(mk(StepKind::INFO, "Pretend to allocate: Available = " + vecS(r.avail) + ", Allocation[" +
                           P(p) + "] = " + vecS(r.alloc[p]) + ", Need[" + P(p) + "] = " + vecS(r.need[p]), p));
    }

    // ---------------- safety algorithm ----------------
    IVec work = r.avail;
    std::vector<bool> finish(n, false);
    IVec seq;
    SolverStep init = mk(StepKind::INFO, std::string(in.hasRequest ? "STEP 3" : "STEP 2") +
                    ": Safety algorithm.  Work = Available = " + vecS(work) + ",  Finish = all false");
    init.work = work;
    init.finish = finish;
    r.steps.push_back(init);

    bool progress = true;
    int pass = 0;
    while (progress) {
        progress = false;
        ++pass;
        for (int i = 0; i < n; ++i) {
            if (finish[i]) continue;
            SolverStep s;
            s.proc = i;
            if (le(r.need[i], work)) {
                IVec before = work;
                work = plus(work, r.alloc[i]);
                finish[i] = true;
                seq.push_back(i);
                progress = true;
                s.kind = StepKind::CHECK_OK;
                s.text = "Pass " + std::to_string(pass) + " | " + P(i) + ": Need " + vecS(r.need[i]) +
                         " <= Work " + vecS(before) + "  YES -> " + P(i) + " finishes, Work = " +
                         vecS(before) + " + " + vecS(r.alloc[i]) + " = " + vecS(work);
            } else {
                s.kind = StepKind::CHECK_FAIL;
                s.text = "Pass " + std::to_string(pass) + " | " + P(i) + ": Need " + vecS(r.need[i]) +
                         " <= Work " + vecS(work) + "  NO  -> " + P(i) + " must wait";
            }
            s.work = work;
            s.finish = finish;
            s.seq = seq;
            r.steps.push_back(s);
        }
        bool all = true;
        for (bool f : finish) all = all && f;
        if (all) break;
    }

    r.seq = seq;
    r.safe = (int)seq.size() == n;
    std::string seqStr;
    for (size_t k = 0; k < seq.size(); ++k) seqStr += (k ? ", " : "") + P(seq[k]);

    SolverStep fin;
    fin.work = work;
    fin.finish = finish;
    fin.seq = seq;
    if (r.safe) {
        fin.kind = StepKind::RESULT_SAFE;
        fin.text = "RESULT: SAFE state. Safe sequence < " + seqStr + " >";
        if (in.hasRequest) fin.text += "  ->  the request CAN be granted";
    } else {
        std::string stuck;
        for (int i = 0; i < n; ++i) if (!finish[i]) stuck += (stuck.empty() ? "" : ", ") + P(i);
        fin.kind = StepKind::RESULT_UNSAFE;
        fin.text = "RESULT: UNSAFE state. " + stuck + " can never be sure to finish";
        if (in.hasRequest) fin.text += "  ->  the request must NOT be granted";
    }
    r.steps.push_back(fin);
    r.requestGranted = in.hasRequest && r.safe;
    r.summary = fin.text;
    return r;
}
