// =====================================================================
//  engine.cpp - game logic of one round (scoring, autopilot, deadlock
//  handling, undo, history for replay). No drawing code in here.
// =====================================================================
#include "engine.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

// ---------------- scoring rules (one place, easy to explain) ----------
constexpr int PTS_SAFE_APPROVE   = +10;
constexpr int PTS_UNSAFE_DENY    = +5;
constexpr int PTS_SAFE_DENY      = -5;
constexpr int PTS_UNSAFE_APPROVE = -20;
constexpr int PTS_STARVE_PER_SEC = -1;
constexpr double STARVE_AFTER    = 8.0;    // seconds a SAFE request may wait
constexpr double DENY_COOLDOWN   = 2.5;    // a denied request comes back after
constexpr double DEADLOCK_GRACE  = 2.5;    // seconds the red screen is shown

const char* modeName(Mode m) {
    switch (m) {
        case Mode::TUTORIAL:   return "TUTORIAL";
        case Mode::ADMIN:      return "ADMINISTRATOR";
        case Mode::DETECTIVE:  return "DETECTIVE";
        case Mode::PREVENTION: return "PREVENTION";
        case Mode::BENCHMARK:  return "BENCHMARK";
        case Mode::PROCESS:    return "PROCESS MODE";
    }
    return "?";
}
const char* policyName(Policy p) {
    switch (p) {
        case Policy::HUMAN:  return "YOU";
        case Policy::GREEDY: return "GREEDY autopilot";
        case Policy::BANKER: return "BANKER'S autopilot";
    }
    return "?";
}

// Global speed multiplier from the DD_SPEED environment variable
static double envSpeed() {
    const char* s = std::getenv("DD_SPEED");
    double v = s ? std::atof(s) : 1.0;
    return (v >= 0.25 && v <= 4.0) ? v : 1.0;
}

static bool contains(const std::vector<int>& v, int x) {
    return std::find(v.begin(), v.end(), x) != v.end();
}

static bool learningMode(Mode m) { return m == Mode::TUTORIAL || m == Mode::PROCESS; }

Engine::Engine() {}
Engine::~Engine() { if (running_) finish(); }

// =====================================================================
bool Engine::start(const RoundSpec& spec, int* score, std::string* err) {
    if (running_) finish();
    spec_ = spec;
    spec_.cfg.speed *= envSpeed();
    score_ = score ? score : &dummyScore_;
    running_ = true;
    over_ = aborted_ = deadlockEnd_ = timeLimitEnd_ = completed_ = false;
    finished_ = false;
    hints_ = spec.hints;
    selId_ = -1;
    manualSel_ = false;
    fb_.clear();
    fbUntil_ = 0;
    pauseStart_ = pausedTotal_ = 0;
    deadlockSince_ = 0;
    utilSum_ = 0;
    utilSamples_ = 0;
    unsafeApprovals_ = recoveries_ = undos_ = 0;
    for (bool& b : starving_) b = false;
    lastState_ = 0;
    deadlockReport_.clear();
    history_.clear();
    lastGrant_ = LastGrant{};
    result_ = RoundResult{};
    threadCount_ = 0;

    const LevelConfig& cfg = spec_.cfg;
    bool proc = (spec_.mode == Mode::PROCESS);
    if (proc) {
        if (!rm_.setupShared(err)) { running_ = false; return false; }
    } else {
        rm_.setupLocal();
    }
    rm_.reset(cfg.n, cfg.total, APP_NAMES, cfg.jobs);

    unsigned seeds[MAXAPPS];
    for (int i = 0; i < MAXAPPS; ++i) seeds[i] = cfg.seed * 7919u + (unsigned)i * 104729u + 13u;
    bool allAtOnce = (spec_.mode == Mode::PREVENTION);

    if (proc) {
        if (!procs_.start(&rm_, cfg.n, seeds, cfg.speed, allAtOnce, err)) {
            rm_.teardown();
            running_ = false;
            return false;
        }
    } else {
        for (int i = 0; i < cfg.n; ++i) {
            params_[i] = AppParams{};
            params_[i].rm = &rm_;
            params_[i].id = i;
            params_[i].seed = seeds[i];
            params_[i].speed = cfg.speed;
            params_[i].allAtOnce = allAtOnce;
            startAppThread(&threads_[i], &params_[i], i == 0 /* critical */, nullptr);
        }
        threadCount_ = cfg.n;
    }
    lastPenalty_ = nowSec();

    rm_.lock();
    char buf[160];
    snprintf(buf, sizeof buf, "Round started: %d applications, resources (%s)", cfg.n,
             vecStr(cfg.total).c_str());
    record("START", buf, -1, Vec{});
    rm_.unlock();
    return true;
}

// =====================================================================
void Engine::setFeedback(const std::string& t, Tone tone, double secs) {
    fb_ = t;
    fbTone_ = tone;
    fbUntil_ = nowSec() + secs;
}

double Engine::elapsedReal() const {
    if (!rm_.s) return 0;
    double now = rm_.s->pause ? pauseStart_ : nowSec();
    return now - rm_.s->startTime - pausedTotal_;
}

std::vector<int> Engine::visiblePendingL(double now) const {
    std::vector<int> ids;
    for (int i = 0; i < rm_.s->n; ++i) {
        const AppSlot& a = rm_.s->apps[i];
        if (a.hasReq && a.state != AppState::DONE && now >= a.cooldownUntil) ids.push_back(i);
    }
    // requests that can be decided first (oldest first), "must wait" ones last
    std::sort(ids.begin(), ids.end(), [this](int x, int y) {
        bool wx = rm_.previewL(x) == Verdict::INSUFFICIENT;
        bool wy = rm_.previewL(y) == Verdict::INSUFFICIENT;
        if (wx != wy) return !wx;
        return rm_.s->apps[x].reqSince < rm_.s->apps[y].reqSince;
    });
    return ids;
}

int Engine::stateCodeL() const {
    if (!rm_.deadlockedL().empty()) return 2;
    return isSafe(rm_.snapshotL()) ? 0 : 1;
}

// Snapshot the whole system into the history (lock held)
void Engine::record(const std::string& action, const std::string& text, int app, const Vec& req) {
    HistoryEntry h;
    h.t = elapsedReal();
    h.action = action;
    h.text = text;
    h.app = app;
    h.req = req;
    h.n = rm_.s->n;
    h.total = rm_.s->total;
    h.available = rm_.s->available;
    for (int i = 0; i < rm_.s->n; ++i) {
        const AppSlot& a = rm_.s->apps[i];
        h.alloc[i] = a.alloc;
        h.max[i] = a.max;
        h.hasReq[i] = a.hasReq;
        h.request[i] = a.hasReq ? a.req : Vec{};
        h.done[i] = (a.state == AppState::DONE);
    }
    BankerState b = rm_.snapshotL();
    bool safe = isSafe(b, &h.seq);
    h.dead = rm_.deadlockedL();
    h.state = !h.dead.empty() ? 2 : (safe ? 0 : 1);
    h.score = *score_;
    history_.push_back(h);
    lastState_ = h.state;
}

std::vector<std::string> Engine::deadlockReportL() const {
    std::vector<std::string> out;
    auto dead = rm_.deadlockedL();
    for (int id : dead) {
        const AppSlot& a = rm_.s->apps[id];
        std::string waitsFor;
        for (int j = 0; j < NRES; ++j) {
            if (a.req[j] > rm_.s->available[j]) {
                std::string holders;
                for (int k : dead)
                    if (k != id && rm_.s->apps[k].alloc[j] > 0)
                        holders += (holders.empty() ? "P" : ",P") + std::to_string(k);
                if (!waitsFor.empty()) waitsFor += "; ";
                waitsFor += std::string(RES_NAMES[j]) + " held by " + (holders.empty() ? "others" : holders);
            }
        }
        char buf[220];
        snprintf(buf, sizeof buf, "P%d %-11s holds (%s)  wants (%s)  -> waits for %s", id, a.name,
                 vecStr(a.alloc).c_str(), vecStr(a.req).c_str(), waitsFor.c_str());
        out.push_back(buf);
    }
    return out;
}

// =====================================================================
//  Player actions
// =====================================================================
void Engine::approve() {
    if (!running_ || over_ || rm_.s->pause || spec_.policy != Policy::HUMAN) return;
    rm_.lock();
    if (!rm_.deadlockedL().empty() || selId_ < 0 || !rm_.s->apps[selId_].hasReq) { rm_.unlock(); return; }
    int id = selId_;
    AppSlot& a = rm_.s->apps[id];
    Vec req = a.req;
    Verdict v = rm_.previewL(id);
    char buf[220];
    if (v == Verdict::INSUFFICIENT || v == Verdict::EXCEEDS_NEED) {
        snprintf(buf, sizeof buf, "Cannot approve P%d: it asks for more than is free. "
                 "The application must WAIT until resources are released.", id);
        setFeedback(buf, Tone::INFO);
        rm_.unlock();
        return;
    }
    rm_.grantL(id);
    int delta;
    if (v == Verdict::SAFE) {
        delta = PTS_SAFE_APPROVE;
        snprintf(buf, sizeof buf, "+%d  Good call! P%d approved and the system is still SAFE.", delta, id);
        setFeedback(buf, Tone::GOOD);
    } else {
        delta = PTS_UNSAFE_APPROVE;
        unsafeApprovals_++;
        snprintf(buf, sizeof buf, "%d  Risky! P%d approved -> UNSAFE. No safe sequence now: "
                 "deadlock may follow.", delta, id);
        setFeedback(buf, Tone::WARN);
    }
    *score_ += delta;
    lastGrant_ = LastGrant{true, id, req, delta, a.grants, v == Verdict::UNSAFE};
    snprintf(buf, sizeof buf, "You APPROVED P%d %s (%s) -> %s", id, a.name, vecStr(req).c_str(),
             v == Verdict::SAFE ? "still SAFE" : "UNSAFE!");
    record("APPROVE", buf, id, req);
    manualSel_ = false;
    rm_.unlock();
}

void Engine::deny() {
    if (!running_ || over_ || rm_.s->pause || spec_.policy != Policy::HUMAN) return;
    rm_.lock();
    if (!rm_.deadlockedL().empty() || selId_ < 0 || !rm_.s->apps[selId_].hasReq) { rm_.unlock(); return; }
    int id = selId_;
    AppSlot& a = rm_.s->apps[id];
    Verdict v = rm_.previewL(id);
    char buf[220];
    if (!a.denyScored) {
        if (v == Verdict::UNSAFE) {
            *score_ += PTS_UNSAFE_DENY;
            snprintf(buf, sizeof buf, "+%d  Correct! Granting P%d would have made the state UNSAFE.",
                     PTS_UNSAFE_DENY, id);
            setFeedback(buf, Tone::GOOD);
        } else if (v == Verdict::SAFE) {
            *score_ += PTS_SAFE_DENY;
            snprintf(buf, sizeof buf, "%d  Too careful: P%d's request was SAFE. Over-caution starves "
                     "applications.", PTS_SAFE_DENY, id);
            setFeedback(buf, Tone::ALT);
        } else {
            snprintf(buf, sizeof buf, "P%d keeps waiting: there were not enough free resources anyway.", id);
            setFeedback(buf, Tone::INFO);
        }
        a.denyScored = true;
    } else {
        snprintf(buf, sizeof buf, "P%d denied again - it stays blocked on its semaphore.", id);
        setFeedback(buf, Tone::INFO);
    }
    Vec req = a.req;
    rm_.denyL(id, DENY_COOLDOWN / spec_.cfg.speed);
    snprintf(buf, sizeof buf, "You DENIED P%d %s (%s) - request was %s", id, a.name,
             vecStr(req).c_str(), verdictName(v));
    record("DENY", buf, id, req);
    manualSel_ = false;
    rm_.unlock();
}

bool Engine::undo() {
    if (!running_ || over_ || rm_.s->pause || !learningMode(spec_.mode)) return false;
    rm_.lock();
    if (!lastGrant_.valid) {
        setFeedback("Nothing to undo: approve something first.", Tone::INFO);
        rm_.unlock();
        return false;
    }
    int id = lastGrant_.id;
    AppSlot& a = rm_.s->apps[id];
    char buf[220];
    if (a.grants != lastGrant_.grantsAfter || !rm_.undoGrantL(id, lastGrant_.req)) {
        snprintf(buf, sizeof buf, "Too late to undo: P%d has already moved on.", id);
        setFeedback(buf, Tone::INFO);
        lastGrant_.valid = false;
        rm_.unlock();
        return false;
    }
    *score_ -= lastGrant_.scoreDelta;
    if (lastGrant_.wasUnsafe) unsafeApprovals_--;
    undos_++;
    snprintf(buf, sizeof buf, "UNDO: P%d gave back (%s) and waits again (resource preemption).",
             id, vecStr(lastGrant_.req).c_str());
    setFeedback(buf, Tone::GOOD);
    record("UNDO", buf, id, lastGrant_.req);
    lastGrant_.valid = false;
    selId_ = id;
    manualSel_ = true;
    rm_.unlock();
    return true;
}

void Engine::kill(int id) {
    if (!running_ || over_ || !learningMode(spec_.mode)) return;
    rm_.lock();
    auto dead = rm_.deadlockedL();
    char buf[220];
    if (id < 0 || id >= rm_.s->n) { rm_.unlock(); return; }
    if (!contains(dead, id)) {
        snprintf(buf, sizeof buf, "P%d is not part of the deadlock - choose one of the RED applications.", id);
        setFeedback(buf, Tone::WARN);
        rm_.unlock();
        return;
    }
    int lost = sum(rm_.s->apps[id].alloc);
    if (spec_.mode == Mode::PROCESS) {
        rm_.unlock();
        procs_.killAndRespawn(&rm_, id);       // real SIGKILL + waitpid + new fork
        rm_.lock();
        snprintf(buf, sizeof buf, "RECOVERY: P%d's process got SIGKILL, %d instances returned, "
                 "a new process replaces it.", id, lost);
    } else {
        rm_.killL(id);
        snprintf(buf, sizeof buf, "RECOVERY: P%d terminated, %d resource instances returned. "
                 "It rolls back and restarts its job.", id, lost);
    }
    recoveries_++;
    lastGrant_.valid = false;
    setFeedback(buf, Tone::GOOD, 8);
    record("KILL", buf, id, Vec{});
    rm_.unlock();
}

void Engine::select(int dir) {
    if (!running_) return;
    rm_.lock();
    auto p = visiblePendingL(nowSec());
    if (!p.empty()) {
        int k = (int)(std::find(p.begin(), p.end(), selId_) - p.begin());
        if (k >= (int)p.size()) k = 0;
        k = (k + (dir < 0 ? (int)p.size() - 1 : 1)) % (int)p.size();
        selId_ = p[k];
        manualSel_ = true;
    }
    rm_.unlock();
}

void Engine::selectApp(int id) {
    if (!running_) return;
    rm_.lock();
    auto p = visiblePendingL(nowSec());
    if (contains(p, id)) { selId_ = id; manualSel_ = true; }
    rm_.unlock();
}

void Engine::togglePause() {
    if (!running_ || over_) return;
    if (!rm_.s->pause) {
        pauseStart_ = nowSec();
        rm_.s->pause = 1;
    } else {
        double d = nowSec() - pauseStart_;
        pausedTotal_ += d;
        rm_.lock();                            // shift the timers by the pause
        for (int i = 0; i < rm_.s->n; ++i) {
            rm_.s->apps[i].reqSince += d;
            if (rm_.s->apps[i].cooldownUntil > 0) rm_.s->apps[i].cooldownUntil += d;
        }
        rm_.unlock();
        rm_.s->pause = 0;
    }
}

void Engine::toggleHints() {
    if (spec_.mode == Mode::TUTORIAL || spec_.mode == Mode::PREVENTION || spec_.mode == Mode::PROCESS)
        hints_ = !hints_;
}

void Engine::quit() {
    if (!running_) return;
    aborted_ = true;
    over_ = true;
}

// =====================================================================
//  One tick of game logic
// =====================================================================
void Engine::update() {
    if (!running_ || over_) return;
    if (spec_.mode == Mode::PROCESS) procs_.poll(&rm_);
    if (rm_.s->pause) return;

    double now = nowSec();
    rm_.lock();

    // denied requests come back after their cool-down
    for (int i = 0; i < rm_.s->n; ++i) {
        AppSlot& a = rm_.s->apps[i];
        if (a.state == AppState::DENIED && now >= a.cooldownUntil) a.state = AppState::WAITING;
    }
    auto pending = visiblePendingL(now);

    // ---- autopilot (Benchmark) ----
    if (spec_.policy != Policy::HUMAN && rm_.deadlockedL().empty()) {
        for (int id : pending) {
            Verdict v = rm_.previewL(id);
            bool grant = (spec_.policy == Policy::GREEDY && (v == Verdict::SAFE || v == Verdict::UNSAFE)) ||
                         (spec_.policy == Policy::BANKER && v == Verdict::SAFE);
            if (!grant) continue;
            if (v == Verdict::UNSAFE) unsafeApprovals_++;
            Vec req = rm_.s->apps[id].req;
            rm_.grantL(id);
            char buf[200];
            snprintf(buf, sizeof buf, "%s approved P%d (%s) -> %s", policyName(spec_.policy), id,
                     vecStr(req).c_str(), v == Verdict::SAFE ? "SAFE" : "UNSAFE");
            record("AUTO", buf, id, req);
        }
        pending = visiblePendingL(now);
    }

    // ---- keep the selection on something useful ----
    if (!contains(pending, selId_)) {
        selId_ = pending.empty() ? -1 : pending[0];
        manualSel_ = false;
    } else if (!manualSel_ && rm_.previewL(selId_) == Verdict::INSUFFICIENT &&
               rm_.previewL(pending[0]) != Verdict::INSUFFICIENT) {
        selId_ = pending[0];
    }

    // ---- starvation penalty (over-caution) ----
    for (bool& b : starving_) b = false;
    bool penalties = spec_.policy == Policy::HUMAN &&
                     (spec_.mode == Mode::ADMIN || spec_.mode == Mode::PREVENTION);
    if (penalties) {
        for (int id : pending) {
            const AppSlot& a = rm_.s->apps[id];
            double since = std::max(a.reqSince, a.cooldownUntil);
            if (now - since > STARVE_AFTER / spec_.cfg.speed && rm_.previewL(id) == Verdict::SAFE)
                starving_[id] = true;
        }
        if (now - lastPenalty_ >= 1.0) {
            lastPenalty_ = now;
            for (int i = 0; i < rm_.s->n; ++i) if (starving_[i]) *score_ += PTS_STARVE_PER_SEC;
        }
    }

    // ---- statistics ----
    int used = sum(rm_.s->total) - sum(rm_.s->available);
    utilSum_ += sum(rm_.s->total) ? (double)used / sum(rm_.s->total) : 0;
    utilSamples_++;

    // ---- state changes (for feedback and replay) ----
    int state = stateCodeL();
    if (state == 2 && deadlockSince_ == 0) {
        deadlockSince_ = now;
        deadlockReport_ = deadlockReportL();
        auto dead = rm_.deadlockedL();
        std::string ids;
        for (int d : dead) ids += " P" + std::to_string(d);
        rm_.logL("DEADLOCK DETECTED: circular wait among%s", ids.c_str());
        if (learningMode(spec_.mode))
            setFeedback("Deadlock! Pick a victim to terminate (recovery). "
                        "Tip: the cheapest victim holds the fewest resources.", Tone::BAD, 3600);
    }
    if (state != lastState_) {
        int prev = lastState_;
        std::string text;
        if (state == 2) {
            text = "DEADLOCK formed: circular wait among";
            for (int d : rm_.deadlockedL()) text += " P" + std::to_string(d);
        } else if (prev == 2) {
            text = "Deadlock resolved - the system is running again";
            setFeedback("Deadlock resolved by recovery - the system is running again.", Tone::GOOD);
        } else if (state == 0) {
            text = "Back to SAFE: released resources restored a safe sequence";
            setFeedback("Lucky! The system is SAFE again: an UNSAFE state does not always end "
                        "in deadlock.", Tone::GOOD);
        } else {
            text = "System became UNSAFE";
        }
        record("STATE", text, -1, Vec{});
    }
    if (state != 2) deadlockSince_ = 0;

    bool allDone = true;
    for (int i = 0; i < rm_.s->n; ++i) if (rm_.s->apps[i].state != AppState::DONE) allDone = false;
    rm_.unlock();

    // ---- end conditions ----
    if (allDone && (spec_.mode != Mode::PROCESS || procs_.allReaped())) {
        completed_ = true;
        over_ = true;
    } else if (state == 2 && !learningMode(spec_.mode) && now - deadlockSince_ > DEADLOCK_GRACE) {
        deadlockEnd_ = true;
        over_ = true;
    } else if (spec_.timeLimit > 0 && elapsedReal() > spec_.timeLimit) {
        timeLimitEnd_ = true;
        over_ = true;
    }
}

// =====================================================================
View Engine::view() {
    View v;
    if (!rm_.s) return v;
    rm_.lock();
    v.now = nowSec();
    v.n = rm_.s->n;
    v.total = rm_.s->total;
    v.available = rm_.s->available;
    for (int i = 0; i < v.n; ++i) v.apps[i] = rm_.s->apps[i];
    v.log = rm_.logTailL(12);
    v.safe = isSafe(rm_.snapshotL(), &v.seq);
    v.dead = rm_.deadlockedL();
    v.pending = visiblePendingL(v.now);
    for (int id : v.pending) v.verdict[id] = rm_.previewL(id);
    if (lastGrant_.valid && learningMode(spec_.mode)) {
        const AppSlot& a = rm_.s->apps[lastGrant_.id];
        v.canUndo = a.state == AppState::WORKING && !a.hasReq && !a.undone &&
                    lessEq(lastGrant_.req, a.alloc) && a.grants == lastGrant_.grantsAfter;
    }
    rm_.unlock();
    for (int i = 0; i < MAXAPPS; ++i) v.starving[i] = starving_[i];
    v.elapsed = elapsedReal();
    v.paused = rm_.s->pause != 0;
    v.score = *score_;
    v.selId = selId_;
    v.hints = hints_;
    if (v.now < fbUntil_) { v.feedback = fb_; v.tone = fbTone_; }
    v.mode = spec_.mode;
    v.policy = spec_.policy;
    v.level = spec_.level;
    v.speed = spec_.cfg.speed;
    v.unsafeApprovals = unsafeApprovals_;
    v.processMode = spec_.mode == Mode::PROCESS;
    v.canRecover = !v.dead.empty() && learningMode(spec_.mode);
    v.deadlockReport = deadlockReport_;
    return v;
}

// =====================================================================
RoundResult Engine::finish() {
    if (finished_ || !running_) return result_;
    RoundResult r;
    r.duration = elapsedReal() * spec_.cfg.speed;

    // stop every application (threads: join, processes: wait for any)
    if (spec_.mode == Mode::PROCESS) {
        procs_.stopAll(&rm_);
    } else {
        rm_.stopAll();
        for (int i = 0; i < threadCount_; ++i) pthread_join(threads_[i], nullptr);
        threadCount_ = 0;
    }

    rm_.lock();
    double wait = 0;
    int grants = 0;
    for (int i = 0; i < rm_.s->n; ++i) {
        r.jobsDone += rm_.s->apps[i].jobsDone;
        r.jobsTotal += rm_.s->apps[i].jobsTotal;
        wait += rm_.s->apps[i].totalWait;
        grants += rm_.s->apps[i].grants;
    }
    rm_.unlock();

    r.completed = completed_;
    r.deadlock = deadlockEnd_;
    r.aborted = aborted_;
    r.timeLimit = timeLimitEnd_;
    r.avgWait = grants ? wait / grants * spec_.cfg.speed : 0;
    r.utilization = utilSamples_ ? 100.0 * utilSum_ / utilSamples_ : 0;
    r.unsafeApprovals = unsafeApprovals_;
    r.recoveries = recoveries_;
    r.undos = undos_;
    r.deadlockReport = deadlockReport_;
    r.history = history_;
    int prev = 0;
    for (size_t i = 0; i < history_.size(); ++i) {
        const auto& h = history_[i];
        if ((h.action == "APPROVE" || h.action == "AUTO") && h.state >= 1 && prev == 0) {
            r.firstUnsafe = (int)i;
            break;
        }
        prev = h.state;
    }
    rm_.teardown();
    running_ = false;
    finished_ = true;
    over_ = true;
    result_ = r;
    return r;
}
