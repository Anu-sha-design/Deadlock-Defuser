// =====================================================================
//  tui_game.cpp - terminal screens for every game mode
// =====================================================================
#include "tui.h"
#include "detective.h"
#include "ui.h"

#include <ncurses.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

constexpr int PTS_LEVEL_BONUS = +50;

static int toneColor(Tone t) {
    switch (t) {
        case Tone::GOOD: return C_GREEN;
        case Tone::WARN: return C_YELLOW;
        case Tone::BAD:  return C_RED;
        case Tone::INFO: return C_BLUE;
        case Tone::ALT:  return C_MAGENTA;
        default:         return C_NORMAL;
    }
}

static bool contains(const std::vector<int>& v, int x) {
    return std::find(v.begin(), v.end(), x) != v.end();
}

static unsigned freshSeed() {
    return (unsigned)time(nullptr) ^ ((unsigned)nowSec() * 2654435761u);
}

static RagModel ragOfView(const View& v) {
    std::string names[MAXAPPS];
    std::array<Vec, MAXAPPS> alloc{}, req{};
    std::array<bool, MAXAPPS> done{};
    for (int i = 0; i < v.n; ++i) {
        names[i] = v.apps[i].name;
        alloc[i] = v.apps[i].alloc;
        req[i] = v.apps[i].hasReq ? v.apps[i].req : Vec{};
        done[i] = v.apps[i].state == AppState::DONE;
    }
    return buildRag(v.n, names, v.total, v.available, alloc, req, done);
}

// =====================================================================
//  The live simulation screen
// =====================================================================
static void render(const View& v, bool graph) {
    erase();
    fillLine(0, C_TITLE);
    put(0, 2, "DEADLOCK DEFUSER : The Resource Tycoon", C_TITLE, true);
    char right[100];
    snprintf(right, sizeof right, "MODE: %s  |  ADMIN: %s ", modeName(v.mode), policyName(v.policy));
    put(0, COLS - (int)strlen(right) - 1, right, C_TITLE, true);

    int jobsDone = 0, jobsTotal = 0;
    for (int i = 0; i < v.n; ++i) { jobsDone += v.apps[i].jobsDone; jobsTotal += v.apps[i].jobsTotal; }
    int secs = (int)v.elapsed;
    putf(1, 2, C_CYAN, true,
         "Level %d   Score %d   Time %02d:%02d   Speed x%.1f   %s %d   Jobs %d/%d   Unsafe approvals %d",
         v.level, v.score, secs / 60, secs % 60, v.speed, v.processMode ? "Processes" : "Threads", v.n,
         jobsDone, jobsTotal, v.unsafeApprovals);
    if (v.paused) put(1, COLS - 12, " PAUSED ", C_UNSAFEBAR, true);

    // ---- state banner ----
    if (!v.dead.empty()) {
        fillLine(3, C_DEADBAR);
        put(3, 2, "SYSTEM STATE: DEADLOCK  ##  CIRCULAR WAIT DETECTED  ##  no application can continue",
            C_DEADBAR, true);
    } else if (!v.safe) {
        fillLine(3, C_UNSAFEBAR);
        put(3, 2, "SYSTEM STATE: UNSAFE  !!  no safe sequence exists - deadlock is POSSIBLE (not certain)",
            C_UNSAFEBAR, true);
    } else {
        fillLine(3, C_SAFEBAR);
        put(3, 2, "SYSTEM STATE: SAFE  --  a safe sequence exists, every application can finish", C_SAFEBAR, true);
    }
    bool showSeq = v.hints || v.policy != Policy::HUMAN;
    if (showSeq && v.dead.empty()) {
        std::string s = v.safe ? "Safe sequence: " : "Apps that can still finish: ";
        for (size_t i = 0; i < v.seq.size(); ++i) s += (i ? " -> P" : "P") + std::to_string(v.seq[i]);
        if (v.seq.empty()) s += "(none)";
        put(4, 2, s, v.safe ? C_GREEN : C_YELLOW, true);
    } else if (v.policy == Policy::HUMAN && v.dead.empty()) {
        put(4, 2, "Calculate it yourself: is there an order in which every app can get its Need?", C_BLUE);
    }

    // ---- resources ----
    drawBox(5, 0, 6, COLS, std::string("SYSTEM RESOURCES  (shared table, protected by a ") +
                               (v.processMode ? "process-shared robust mutex in shared memory)" : "pthread mutex)"));
    for (int j = 0; j < NRES; ++j) {
        int used = v.total[j] - v.available[j];
        putf(6 + j, 2, C_NORMAL, false, "%-12s Total %3d   Free %3d   In use %3d  ", RES_LONG[j],
             v.total[j], v.available[j], used);
        drawBar(6 + j, 54, 30, v.total[j] ? (double)used / v.total[j] : 0);
        putf(6 + j, 86, C_NORMAL, false, "%3d%% used", v.total[j] ? used * 100 / v.total[j] : 0);
    }
    putf(9, 2, C_CYAN, true, "Available = (%s)      Total = (%s)      vector order: (MEM CPU GPU)",
         vecStr(v.available).c_str(), vecStr(v.total).c_str());

    if (graph) {
        drawBox(11, 0, 15, COLS, "LIVE GRAPH  ([G] back to the tables)", C_BLUE);
        drawRagAscii(ragOfView(v), 12, 1, 13, COLS - 2);
    } else {
        // ---- applications ----
        drawBox(11, 0, 8, COLS, v.processMode ? "APPLICATIONS  (each one is a real PROCESS: fork + execve)"
                                              : "APPLICATIONS  (each one is a real POSIX thread)");
        put(12, 2, v.processMode
                       ? "ID  Application   Process          State               Alloc     Max       Need      Jobs"
                       : "ID  Application   Sched policy     State               Alloc     Max       Need      Jobs",
            C_CYAN, true);
        for (int i = 0; i < v.n; ++i) {
            const AppSlot& a = v.apps[i];
            int y = 13 + i;
            bool isDead = contains(v.dead, i);
            putf(y, 2, a.critical ? C_MAGENTA : C_NORMAL, a.critical, "P%d  %-12s  %-15s", i, a.name, a.sched);
            char st[40];
            int col = C_NORMAL;
            switch (a.state) {
                case AppState::IDLE:    snprintf(st, sizeof st, "IDLE"); col = C_BLUE; break;
                case AppState::WORKING: snprintf(st, sizeof st, "WORKING"); col = C_GREEN; break;
                case AppState::WAITING: snprintf(st, sizeof st, "WAITING (%s)", vecStr(a.req).c_str()); col = C_YELLOW; break;
                case AppState::DENIED: {
                    double left = a.cooldownUntil - v.now;
                    if (left < 0) left = 0;
                    snprintf(st, sizeof st, "DENIED, retry %.0fs", left + 0.4);
                    col = C_MAGENTA;
                    break;
                }
                case AppState::KILLED:  snprintf(st, sizeof st, "KILLED (restarting)"); col = C_RED; break;
                case AppState::DONE:    snprintf(st, sizeof st, "DONE"); col = C_CYAN; break;
            }
            if (a.zombie) { snprintf(st, sizeof st, "ZOMBIE (exited)"); col = C_MAGENTA; }
            else if (a.reaped) { snprintf(st, sizeof st, "REAPED (exit %d)", a.exitStatus); col = C_CYAN; }
            if (isDead) { snprintf(st, sizeof st, "DEADLOCKED"); col = C_RED; }
            put(y, 35, st, col, isDead || a.zombie);
            putf(y, 55, C_NORMAL, false, "%-9s %-9s %-9s %d/%d", vecStr(a.alloc).c_str(),
                 vecStr(a.max).c_str(), vecStr(sub(a.max, a.alloc)).c_str(), a.jobsDone, a.jobsTotal);
        }

        // ---- pending requests OR deadlock analysis ----
        if (!v.dead.empty()) {
            drawBox(19, 0, 7, COLS, "DEADLOCK ANALYSIS  (detection algorithm result)", C_RED);
            for (int i = 0; i < (int)v.deadlockReport.size() && i < 5; ++i)
                put(20 + i, 2, v.deadlockReport[i], C_RED);
        } else {
            drawBox(19, 0, 7, COLS, "PENDING REQUESTS  (applications blocked on their semaphore)", C_YELLOW);
            if (v.pending.empty()) put(20, 2, "(no request waiting for a decision)", C_BLUE);
            for (int k = 0; k < (int)v.pending.size() && k < 5; ++k) {
                int id = v.pending[k];
                const AppSlot& a = v.apps[id];
                int y = 20 + k;
                bool sel = (id == v.selId) && v.policy == Policy::HUMAN;
                char line[200];
                snprintf(line, sizeof line, "%s P%d %-12s asks (%s)   need left (%s)   waiting %4.1fs",
                         sel ? ">" : " ", id, a.name, vecStr(a.req).c_str(),
                         vecStr(sub(a.max, a.alloc)).c_str(), v.now - a.reqSince);
                std::string l = line;
                l.resize(70, ' ');
                put(y, 2, l, sel ? C_SELECT : C_NORMAL, sel);
                Verdict vd = v.verdict[id];
                if (vd == Verdict::INSUFFICIENT) put(y, 73, "not enough free: WAIT", C_BLUE);
                else if (v.hints || v.policy != Policy::HUMAN) {
                    if (vd == Verdict::SAFE) put(y, 73, "approve -> SAFE", C_GREEN, true);
                    else put(y, 73, "approve -> UNSAFE", C_YELLOW, true);
                } else if (v.starving[id]) put(y, 73, "STARVING -1/s", C_RED, true);
                else put(y, 73, "decide: A / D", C_CYAN);
            }
        }
    }

    if (!v.feedback.empty()) put(26, 2, v.feedback, toneColor(v.tone), true);

    std::string ctl;
    if (v.policy != Policy::HUMAN)
        ctl = "AUTOPILOT is deciding   [G] graph   [P] pause   [Q] stop this round";
    else if (v.canRecover)
        ctl = "RECOVERY: press the ID [0-4] of a RED app to terminate it   [G] graph   [Q] quit";
    else {
        ctl = "[Up/Down] select  [A] approve  [D] deny  [G] graph  [P] pause  [Q] quit";
        if (v.mode == Mode::TUTORIAL || v.mode == Mode::PROCESS) ctl += v.canUndo ? "  [U] UNDO" : "  [U] undo";
        if (v.mode == Mode::TUTORIAL || v.mode == Mode::PREVENTION || v.mode == Mode::PROCESS) ctl += "  [H] hints";
    }
    put(27, 2, ctl, C_CYAN, true);

    int logH = LINES - 28 > 6 ? 6 : LINES - 28;
    drawBox(28, 0, logH, COLS, "EVENT LOG", C_BLUE);
    int k0 = (int)v.log.size() - (logH - 2);
    if (k0 < 0) k0 = 0;
    for (int i = k0, row = 0; i < (int)v.log.size(); ++i, ++row) put(29 + row, 2, v.log[i]);
    refresh();
}

static RoundResult playRound(Engine& eng, const RoundSpec& spec, int* score) {
    std::string err;
    if (!eng.start(spec, score, &err)) {
        textPage("COULD NOT START", {"-The round could not start:", "  " + err}, C_RED);
        RoundResult r;
        r.aborted = true;
        return r;
    }
    bool graph = false;
    timeout(100);
    flushinp();
    while (true) {
        ensureSize();
        int ch = getch();
        View v = eng.view();
        if (ch == 'q' || ch == 'Q') eng.quit();
        else if (ch == 'p' || ch == 'P') eng.togglePause();
        else if (ch == 'g' || ch == 'G') graph = !graph;
        else if (ch == 'h' || ch == 'H') eng.toggleHints();
        else if (ch == 'u' || ch == 'U') eng.undo();
        else if (v.canRecover && ch >= '0' && ch <= '4') eng.kill(ch - '0');
        else if (ch == KEY_UP) eng.select(-1);
        else if (ch == KEY_DOWN || ch == '\t') eng.select(+1);
        else if (ch == 'a' || ch == 'A') eng.approve();
        else if (ch == 'd' || ch == 'D') eng.deny();

        eng.update();
        if (eng.over()) break;
        render(eng.view(), graph);
    }
    RoundResult r = eng.finish();
    timeout(-1);
    return r;
}

// ---------------------------------------------------------------------
//  Result screens
// ---------------------------------------------------------------------
static std::vector<std::string> statsLines(const RoundResult& r) {
    std::vector<std::string> L;
    char buf[200];
    snprintf(buf, sizeof buf, "  Jobs completed        : %d / %d", r.jobsDone, r.jobsTotal); L.push_back(buf);
    snprintf(buf, sizeof buf, "  Simulated time        : %.1f s", r.duration); L.push_back(buf);
    snprintf(buf, sizeof buf, "  Average request wait  : %.2f s", r.avgWait); L.push_back(buf);
    snprintf(buf, sizeof buf, "  Resource utilization  : %.1f %%", r.utilization); L.push_back(buf);
    snprintf(buf, sizeof buf, "  Unsafe approvals      : %d", r.unsafeApprovals); L.push_back(buf);
    if (r.recoveries) { snprintf(buf, sizeof buf, "  Recoveries performed  : %d", r.recoveries); L.push_back(buf); }
    if (r.undos) { snprintf(buf, sizeof buf, "  Undos used            : %d", r.undos); L.push_back(buf); }
    return L;
}

// Shows a results page; [R] opens the replay. Returns after the page is closed.
static void resultsWithReplay(const std::string& title, std::vector<std::string> L, int color,
                              const RoundResult& r) {
    while (true) {
        int ch = textPageKey(title, L, color, "[R] watch the REPLAY of this round   [any other key] continue");
        if (ch == 'r' || ch == 'R') runReplay(r, title);
        else return;
    }
}

static void deadlockScreen(const RoundResult& r, int score) {
    std::vector<std::string> L;
    L.push_back("-   ____  _____    _    ____  _     ___   ____ _  __");
    L.push_back("-  |  _ \\| ____|  / \\  |  _ \\| |   / _ \\ / ___| |/ /");
    L.push_back("-  | | | |  _|   / _ \\ | | | | |  | | | | |   | ' / ");
    L.push_back("-  | |_| | |___ / ___ \\| |_| | |__| |_| | |___| . \\ ");
    L.push_back("-  |____/|_____/_/   \\_\\____/|_____\\___/ \\____|_|\\_\\");
    L.push_back("");
    L.push_back("!SYSTEM FROZEN: a circular wait has formed. No application can ever continue.");
    L.push_back("");
    L.push_back("#Who is waiting for whom");
    for (auto& s : r.deadlockReport) L.push_back("-  " + s);
    L.push_back("");
    L.push_back("#Why did it happen?");
    char buf[200];
    snprintf(buf, sizeof buf, "  You approved %d UNSAFE request(s). Each one removed the guarantee that a",
             r.unsafeApprovals);
    L.push_back(buf);
    L.push_back("  safe sequence exists. An unsafe state does not ALWAYS lead to deadlock,");
    L.push_back("  but this time the applications ended up holding what the others needed.");
    if (r.firstUnsafe >= 0) {
        L.push_back("");
        L.push_back("!Press [R] to watch the REPLAY: it stops at the exact approval that started it.");
    }
    L.push_back("");
    L.push_back("#The four Coffman conditions were all true");
    L.push_back("  1. Mutual exclusion   2. Hold and wait   3. No preemption   4. Circular wait");
    L.push_back("");
    snprintf(buf, sizeof buf, "!FINAL SCORE: %d", score);
    L.push_back(buf);
    resultsWithReplay("GAME OVER - DEADLOCK", L, C_RED, r);
}

// =====================================================================
//  MODE: TUTORIAL
// =====================================================================
void runTutorial() {
    textPage("TUTORIAL - How to play", {
        "#Your job",
        "  You are the operating system's RESOURCE ADMINISTRATOR.",
        "  Three applications (real POSIX threads) need Memory, CPU cores and GPU units.",
        "  Each one first declares its MAXIMUM claim, then asks for resources step by step.",
        "  Every request blocks the application on a semaphore until YOU decide.",
        "",
        "#The tables (Banker's Algorithm)",
        "  Max        = the most an application will ever need",
        "  Allocation = what it holds right now",
        "  Need       = Max - Allocation  (what it may still ask for)",
        "  Available  = free instances of each resource",
        "",
        "#Safe or unsafe?",
        "+  SAFE    : there is an order (safe sequence) in which every app can finish.",
        "!  UNSAFE  : no such order exists. A deadlock is POSSIBLE, not certain.",
        "-  DEADLOCK: apps hold what the others need, in a circle. Nobody can move.",
        "",
        "#Tutorial extras",
        "  Hints are ON: you see the safe sequence and what each approval would cause.",
        "  [U] UNDO takes your last approval back (resource preemption).",
        "  [G] shows the Resource Allocation Graph: a deadlock appears as a RED cycle.",
        "  If a deadlock happens, you practise RECOVERY by terminating a victim (keys 0-4).",
        "  At the end, [R] replays every decision you made.",
        "",
        "#Controls",
        "  Up/Down select   A approve   D deny   U undo   G graph   H hints   P pause   Q quit",
    });
    Engine eng;
    int score = 0;
    RoundSpec spec;
    spec.mode = Mode::TUTORIAL;
    spec.cfg = LevelConfig{3, {8, 5, 6}, 1, 0.7, freshSeed()};
    spec.hints = true;
    RoundResult r = playRound(eng, spec, &score);
    if (r.aborted) return;
    auto L = statsLines(r);
    L.insert(L.begin(), "");
    L.insert(L.begin(), "+Tutorial complete! Every application finished its work.");
    L.push_back("");
    L.push_back("#Next step");
    L.push_back("  Try ADMINISTRATOR mode: no hints, a timer, and a deadlock means GAME OVER.");
    char buf[64];
    snprintf(buf, sizeof buf, "!Practice score: %d", score);
    L.push_back(buf);
    resultsWithReplay("TUTORIAL COMPLETE", L, C_GREEN, r);
}

// =====================================================================
//  MODE: ADMINISTRATOR (3 levels)
// =====================================================================
void runAdministrator() {
    textPage("ADMINISTRATOR MODE", {
        "#Rules",
        "  3 levels. More applications, tighter resources and faster requests each level.",
        "  No hints: calculate the safe state yourself (Banker's Algorithm).",
        "",
        "#Scoring",
        "+  +10  approve a SAFE request",
        "+   +5  deny an UNSAFE request",
        "!   -5  deny a SAFE request (too careful)",
        "!   -1  per second a SAFE request is left waiting (starvation)",
        "-  -20  approve an UNSAFE request (state turns YELLOW)",
        "-  DEADLOCK (state turns RED) = GAME OVER",
        "+  +50  bonus when every application finishes a level",
        "",
        "#Remember",
        "  An UNSAFE state is a warning, not a loss. You only lose if a real",
        "  circular wait forms. But every unsafe approval makes that more likely.",
        "  [G] shows the live Resource Allocation Graph.",
        "",
        "  Application P0 (VideoEditor) is CRITICAL: it is created with SCHED_RR priority",
        "  (needs sudo; otherwise it falls back to the normal policy).",
    });
    const LevelConfig levels[3] = {
        {3, {8, 5, 6}, 2, 1.0, 0},
        {4, {10, 6, 8}, 2, 1.2, 0},
        {5, {12, 7, 9}, 2, 1.4, 0},
    };
    Engine eng;
    int score = 0;
    for (int lv = 0; lv < 3; ++lv) {
        RoundSpec spec;
        spec.mode = Mode::ADMIN;
        spec.cfg = levels[lv];
        spec.cfg.seed = freshSeed() + lv;
        spec.level = lv + 1;
        char title[32], l1[120];
        snprintf(title, sizeof title, "LEVEL %d", lv + 1);
        snprintf(l1, sizeof l1, "  Applications: %d     Resources (MEM CPU GPU): (%s)     Jobs each: %d",
                 spec.cfg.n, vecStr(spec.cfg.total).c_str(), spec.cfg.jobs);
        textPage(title, {"#Get ready", l1, "", "  Press any key to start."});

        RoundResult r = playRound(eng, spec, &score);
        if (r.aborted) return;
        if (r.deadlock) { deadlockScreen(r, score); return; }

        score += PTS_LEVEL_BONUS;
        auto L = statsLines(r);
        L.insert(L.begin(), "");
        char buf[120];
        snprintf(buf, sizeof buf, "+Level %d cleared! +%d bonus", lv + 1, PTS_LEVEL_BONUS);
        L.insert(L.begin(), buf);
        L.push_back("");
        snprintf(buf, sizeof buf, "!Score so far: %d", score);
        L.push_back(buf);
        resultsWithReplay("LEVEL COMPLETE", L, C_GREEN, r);
    }
    char buf[80];
    snprintf(buf, sizeof buf, "!FINAL SCORE: %d", score);
    textPage("YOU WIN!", {
        "+All three levels cleared without a single deadlock.",
        "",
        "  You kept the system in a state where every application could finish:",
        "  that is exactly what the Banker's Algorithm does inside a real OS.",
        "",
        buf,
    }, C_GREEN);
}

// =====================================================================
//  MODE: PREVENTION
// =====================================================================
void runPrevention() {
    textPage("PREVENTION MODE - break a Coffman condition", {
        "#The four conditions for deadlock (all must hold)",
        "  1. Mutual exclusion  - a resource instance is used by one application at a time",
        "  2. Hold and wait     - an application holds some resources while waiting for more",
        "  3. No preemption     - resources cannot be taken away by force",
        "  4. Circular wait     - a cycle of applications, each waiting for the next",
        "",
        "#In this mode we BREAK condition 2 (Hold and Wait)",
        "  Every application must request its WHOLE maximum claim in ONE request.",
        "  It either gets everything, or nothing and waits holding nothing.",
        "",
        "+  Result: a deadlock is IMPOSSIBLE, whatever you approve.",
        "!  Cost  : resources sit idle more often (lower utilization, longer waits).",
    });
    Engine eng;
    int score = 0;
    RoundSpec spec;
    spec.mode = Mode::PREVENTION;
    spec.cfg = LevelConfig{4, {10, 6, 8}, 2, 1.2, freshSeed()};
    spec.hints = true;
    RoundResult r = playRound(eng, spec, &score);
    if (r.aborted) return;
    auto L = statsLines(r);
    L.insert(L.begin(), "");
    L.insert(L.begin(), r.deadlock ? "-A deadlock occurred (should be impossible!)"
                                   : "+No deadlock was possible: Hold-and-Wait was broken.");
    L.push_back("");
    L.push_back("#Prevention vs Avoidance");
    L.push_back("  Prevention: change the RULES so deadlock can never happen (simple, wasteful).");
    L.push_back("  Avoidance : keep the rules, but check every request with the Banker's");
    L.push_back("              Algorithm and refuse the unsafe ones (smarter, more work).");
    char buf[64];
    snprintf(buf, sizeof buf, "!Score: %d", score);
    L.push_back(buf);
    resultsWithReplay("PREVENTION RESULTS", L, C_GREEN, r);
}

// =====================================================================
//  MODE: BENCHMARK (Greedy vs Banker's autopilot)
// =====================================================================
void runBenchmark() {
    textPage("BENCHMARK MODE", {
        "#Two automatic administrators run the SAME workload",
        "  GREEDY   : approves every request that fits in Available (no safety check)",
        "  BANKER'S : approves a request only if the system stays SAFE",
        "",
        "  5 application threads, 2 jobs each, simulation speed x3.",
        "  Two different workloads (random seeds) are tested with both policies.",
        "  Watch the state banner: GREEDY often drives the system UNSAFE and into DEADLOCK.",
        "",
        "  [G] graph   [P] pause   [Q] skip a round",
    });
    struct Row { int workload; Policy pol; RoundResult r; };
    std::vector<Row> rows;
    unsigned base = freshSeed();
    Engine eng;
    for (int w = 0; w < 2; ++w) {
        for (Policy pol : {Policy::GREEDY, Policy::BANKER}) {
            RoundSpec spec;
            spec.mode = Mode::BENCHMARK;
            spec.policy = pol;
            spec.cfg = LevelConfig{5, {12, 7, 9}, 2, 3.0, base + (unsigned)w * 977u};
            spec.level = w + 1;
            spec.hints = true;
            spec.timeLimit = 60.0;
            rows.push_back({w + 1, pol, playRound(eng, spec, nullptr)});
        }
    }
    std::vector<std::string> L;
    L.push_back("#Results");
    L.push_back("  #  Workload  Policy               Outcome        Jobs    Avg wait   Utilization  Unsafe");
    L.push_back("  -  --------  -------------------  -------------  ------  ---------  -----------  ------");
    for (size_t k = 0; k < rows.size(); ++k) {
        const RoundResult& r = rows[k].r;
        const char* out = r.deadlock ? "DEADLOCK" : r.completed ? "completed" : r.timeLimit ? "time limit" : "skipped";
        char buf[200];
        snprintf(buf, sizeof buf, "  %zu  %-8d  %-19s  %-13s  %2d/%-3d  %6.2f s   %8.1f %%   %4d", k + 1,
                 rows[k].workload, policyName(rows[k].pol), out, r.jobsDone, r.jobsTotal, r.avgWait,
                 r.utilization, r.unsafeApprovals);
        L.push_back((r.deadlock ? "-" : r.completed ? "+" : " ") + std::string(buf));
    }
    L.push_back("");
    L.push_back("#How to read this");
    L.push_back("  GREEDY keeps resources busier, but it can walk straight into a deadlock.");
    L.push_back("  BANKER'S may make applications wait a little longer, but it NEVER deadlocks,");
    L.push_back("  because it only ever moves from one SAFE state to another.");
    while (true) {
        int ch = textPageKey("BENCHMARK RESULTS", L, C_CYAN,
                             "[1-4] replay that round (see how GREEDY deadlocked)   [any other key] continue");
        if (ch >= '1' && ch <= '4' && ch - '1' < (int)rows.size()) {
            const Row& row = rows[ch - '1'];
            runReplay(row.r, std::string(policyName(row.pol)) + ", workload " + std::to_string(row.workload));
        } else {
            break;
        }
    }
}

// =====================================================================
//  MODE: PROCESS MODE (fork + execve + shared memory + named semaphores)
// =====================================================================
void runProcessMode() {
    textPage("PROCESS MODE - the same game with real PROCESSES", {
        "#What is different?",
        "  Every application is a separate PROCESS instead of a thread:",
        "",
        "  1. The parent (this screen) creates the shared tables in SHARED MEMORY",
        "     (shm_open + mmap) and one NAMED SEMAPHORE per application (sem_open).",
        "  2. fork() creates a child for every application.",
        "  3. Each child calls execve() to load this program again with ARGUMENTS",
        "     (id, seed, speed ...) and explicit ENVIRONMENT variables (DD_SHM=...).",
        "  4. The children send messages back through a PIPE.",
        "  5. The mutex lives in shared memory too: PROCESS-SHARED and ROBUST.",
        "  6. When a child exits it becomes a ZOMBIE until the parent calls waitpid().",
        "     Watch the State column: ZOMBIE -> REAPED (exit status = jobs done).",
        "  7. Recovery sends a real SIGKILL to the victim process and forks a new one.",
        "  8. If the parent dies, the children notice they became ORPHANS and exit.",
        "",
        "#Same controls as the Tutorial",
        "  A approve   D deny   U undo   G graph   H hints   0-4 terminate (deadlock)   Q quit",
        "",
        "  Tip: open a second terminal and run   ps -ef --forest | grep deadlock   to see",
        "  the real processes, or   ls /dev/shm   to see the shared memory and semaphores.",
    });
    Engine eng;
    int score = 0;
    RoundSpec spec;
    spec.mode = Mode::PROCESS;
    spec.cfg = LevelConfig{4, {10, 6, 8}, 1, 0.9, freshSeed()};
    spec.hints = true;
    RoundResult r = playRound(eng, spec, &score);
    if (r.aborted) return;
    auto L = statsLines(r);
    L.insert(L.begin(), "");
    L.insert(L.begin(), "+Every child process finished and was reaped by the parent.");
    L.push_back("");
    L.push_back("#Threads vs Processes");
    L.push_back("  Threads  : share memory automatically, cheap to create, one crash can kill all.");
    L.push_back("  Processes: own memory, sharing needs shm_open/mmap + named semaphores,");
    L.push_back("             more expensive, but a crash stays inside one process.");
    resultsWithReplay("PROCESS MODE COMPLETE", L, C_GREEN, r);
}

// =====================================================================
//  MODE: DETECTIVE (detection + recovery puzzles)
// =====================================================================
static void drawPuzzle(const Puzzle& p, int round, int score, const std::string& phase,
                       const std::array<bool, MAXAPPS>& marked, const std::vector<std::string>& extra,
                       const std::string& feedback, int fbColor, bool graph) {
    erase();
    fillLine(0, C_TITLE);
    put(0, 2, "DEADLOCK DEFUSER : DETECTIVE MODE", C_TITLE, true);
    putf(0, COLS - 26, C_TITLE, true, "Case %d/3   Score %d ", round, score);
    fillLine(2, C_DEADBAR);
    put(2, 2, "ALERT: the system has stopped responding. Something is deadlocked...", C_DEADBAR, true);

    drawBox(4, 0, 4, COLS, "SYSTEM RESOURCES  (MEM CPU GPU)");
    putf(5, 2, C_NORMAL, false, "Total     = (%s)", vecStr(p.total).c_str());
    putf(6, 2, C_CYAN, true, "Available = (%s)", vecStr(p.available).c_str());

    drawBox(8, 0, p.n + 4, COLS, "SNAPSHOT  (Allocation = held now, Request = waiting for)");
    put(9, 2, "ID  Application    Allocation   Request      Your mark", C_CYAN, true);
    for (int i = 0; i < p.n; ++i) {
        putf(10 + i, 2, C_NORMAL, false, "P%d  %-12s   %-10s   %-10s", i, APP_NAMES[i],
             vecStr(p.alloc[i]).c_str(), vecStr(p.req[i]).c_str());
        if (marked[i]) put(10 + i, 45, "[X] marked", C_RED, true);
        else put(10 + i, 45, "[ ]", C_NORMAL);
    }
    int y = 10 + p.n + 2;
    put(y, 2, phase, C_YELLOW, true);
    if (graph) {
        std::string names[MAXAPPS];
        for (int i = 0; i < MAXAPPS; ++i) names[i] = APP_NAMES[i];
        RagModel m = buildRag(p.n, names, p.total, p.available, p.alloc, p.req, p.done);
        drawRagAscii(m, y + 1, 0, LINES - y - 4, COLS);
    } else {
        for (int i = 0; i < (int)extra.size() && y + 2 + i < LINES - 3; ++i) {
            const std::string& l = extra[i];
            int col = l.find("DEADLOCKED") != std::string::npos ? C_RED
                    : l.find("finishes") != std::string::npos ? C_GREEN : C_NORMAL;
            put(y + 2 + i, 4, l, col);
        }
    }
    if (!feedback.empty()) put(LINES - 3, 2, feedback, fbColor, true);
    put(LINES - 1, 2, "[0-4] toggle mark (key = ID)   [G] graph on/off   [Enter] submit   [Q] quit", C_CYAN, true);
    refresh();
}

void runDetective() {
    textPage("DETECTIVE MODE - deadlock detection & recovery", {
        "#The case",
        "  The system is already frozen. You receive a snapshot of the resource tables.",
        "  Unlike the Banker's Algorithm (which uses MAX claims), detection uses the",
        "  CURRENT REQUESTS: who is waiting for what, right now.",
        "",
        "#Step 1 - Find the deadlocked applications",
        "    Work = Available. An app that holds nothing cannot be in a cycle.",
        "    If an app's Request <= Work, it can finish: Work += its Allocation.",
        "    Repeat. Whoever can never finish is DEADLOCKED.",
        "  Mark them with keys 0-4 (key = ID), then Enter.  (+10 per correct app)",
        "  [G] shows the Resource Allocation Graph (it does NOT reveal the answer",
        "  until you submit).",
        "",
        "#Step 2 - Recover",
        "  Choose victim(s) to terminate. Their resources go back to Available.",
        "  Free the system while losing as FEW resource instances as possible.",
        "+  +50 optimal victims   +25 deadlock solved but not optimal   0 still stuck",
    });
    unsigned seed = freshSeed();
    int score = 0;
    for (int round = 1; round <= 3; ++round) {
        Puzzle p = makePuzzle(round == 1 ? 4 : 5, &seed);
        std::array<bool, MAXAPPS> marked{};
        std::string fb;
        int fbc = C_NORMAL;
        bool graph = false;
        timeout(-1);

        // --- step 1: identify (graph without red colouring) ---
        while (true) {
            ensureSize();
            drawPuzzle(p, round, score, "STEP 1: Mark every DEADLOCKED application, then press Enter.",
                       marked, {}, fb, fbc, false);
            if (graph) {
                std::string names[MAXAPPS];
                for (int i = 0; i < MAXAPPS; ++i) names[i] = APP_NAMES[i];
                RagModel m = buildRag(p.n, names, p.total, p.available, p.alloc, p.req, p.done);
                m.deadlock = false;                               // don't give the answer away
                for (auto& e : m.edges) e.hot = false;
                for (int i = 0; i < MAXAPPS; ++i) m.dead[i] = false;
                int y = 10 + p.n + 3;
                drawRagAscii(m, y, 0, LINES - y - 4, COLS);
                put(y, 28, "                                              ", C_NORMAL);
                put(y, 28, "(answer hidden until you submit)", C_BLUE);
                refresh();
            }
            int ch = getch();
            if (ch == 'q' || ch == 'Q') return;
            if (ch == 'g' || ch == 'G') graph = !graph;
            if (ch >= '0' && ch <= '4' && ch - '0' < p.n) marked[ch - '0'] = !marked[ch - '0'];
            if (ch == '\n' || ch == KEY_ENTER) break;
        }
        int correct = 0;
        for (int i = 0; i < p.n; ++i) if (marked[i] == contains(p.dead, i)) correct++;
        score += correct * 10;
        std::string ans = "Deadlocked:";
        for (int d : p.dead) ans += " P" + std::to_string(d);
        char buf[200];
        snprintf(buf, sizeof buf, "%d/%d applications classified correctly (+%d).  %s", correct, p.n,
                 correct * 10, ans.c_str());
        fb = buf;
        fbc = correct == p.n ? C_GREEN : C_YELLOW;

        // --- step 2: recover ---
        auto trace = detectionTrace(p);
        trace.insert(trace.begin(), "Detection algorithm, step by step:");
        std::array<bool, MAXAPPS> victims{};
        while (true) {
            ensureSize();
            drawPuzzle(p, round, score, "STEP 2: Mark VICTIM(s) to terminate (deadlocked apps only), then Enter.",
                       victims, trace, fb, fbc, graph);
            int ch = getch();
            if (ch == 'q' || ch == 'Q') return;
            if (ch == 'g' || ch == 'G') graph = !graph;
            if (ch >= '0' && ch <= '4' && ch - '0' < p.n) {
                int id = ch - '0';
                if (contains(p.dead, id)) victims[id] = !victims[id];
                else { fb = "P" + std::to_string(id) + " is not deadlocked - killing it would waste work."; fbc = C_YELLOW; }
            }
            if (ch == '\n' || ch == KEY_ENTER) {
                bool any = false;
                for (int i = 0; i < p.n; ++i) any = any || victims[i];
                if (any) break;
                fb = "Choose at least one victim.";
                fbc = C_YELLOW;
            }
        }
        VictimEval e = evaluateVictims(p, victims);
        std::string optStr;
        for (int v : e.optimal) optStr += " P" + std::to_string(v);
        std::vector<std::string> L;
        if (!e.solved) {
            L.push_back("-The system is STILL deadlocked after terminating your victims.");
        } else if (e.cost <= e.best) {
            score += 50;
            L.push_back("+Perfect recovery! Optimal victims, only " + std::to_string(e.cost) +
                        " resource instances lost. (+50)");
        } else {
            score += 25;
            L.push_back("!Deadlock solved, but you lost " + std::to_string(e.cost) +
                        " instances. The optimal choice loses " + std::to_string(e.best) + ". (+25)");
        }
        L.push_back("");
        L.push_back("  Optimal victim set:" + optStr + "  (cost " + std::to_string(e.best) + ")");
        L.push_back("");
        L.push_back("#Recovery options in a real OS");
        L.push_back("  * Terminate ALL deadlocked processes (simple, very expensive)");
        L.push_back("  * Terminate ONE at a time until the cycle breaks (choose the cheapest victim)");
        L.push_back("  * Preempt resources and ROLL BACK the victim to a safe checkpoint");
        L.push_back("");
        snprintf(buf, sizeof buf, "!Score so far: %d", score);
        L.push_back(buf);
        textPage("CASE " + std::to_string(round) + " CLOSED", L, e.solved ? C_GREEN : C_RED);
    }
    char buf[64];
    snprintf(buf, sizeof buf, "!FINAL DETECTIVE SCORE: %d / 240", score);
    textPage("INVESTIGATION COMPLETE", {"+All three cases are closed.", "", buf}, C_GREEN);
}

// =====================================================================
//  HELP
// =====================================================================
void showHelp() {
    textPage("HOW IT WORKS - the OS concepts inside this project", {
        "#Threads (Weeks 7, 9)",
        "  Every application is a real POSIX thread created with pthread_create().",
        "  Its parameters are packed in one struct; it identifies itself with",
        "  pthread_self() and ends with pthread_exit(); the main thread uses pthread_join().",
        "",
        "#Thread attributes (Week 10)",
        "  Joinable threads with a 256 KB stack. The critical app (P0) asks for SCHED_RR",
        "  with priority 10.",
        "",
        "#Processes (Weeks 3, 4, 5) - PROCESS MODE",
        "  fork() creates the children, execve() loads the program with arguments and",
        "  explicit environment variables, a pipe carries messages to the parent,",
        "  waitpid() reaps ZOMBIES, kill() terminates victims, orphans exit by themselves.",
        "",
        "#Semaphores and mutex (Weeks 11, 12)",
        "  Each application blocks on its own semaphore (sem_wait) until approved (sem_post).",
        "  Thread mode: unnamed semaphores. Process mode: NAMED semaphores (sem_open).",
        "  One mutex protects the tables (process-shared + robust in process mode).",
        "",
        "#Deadlock avoidance - Banker's Algorithm (Week 13)",
        "  A request is granted only if a safe sequence still exists.",
        "  BANKER'S SOLVER solves any exam question step by step.",
        "",
        "#Deadlock detection and recovery (Week 13)",
        "  Detection uses the CURRENT requests. The Resource Allocation Graph [G] shows",
        "  the circular wait in RED. Recovery terminates a victim and rolls it back.",
        "",
        "#Deadlock prevention",
        "  Prevention mode breaks HOLD AND WAIT: everything must be requested at once.",
        "",
        "#Undo and Replay",
        "  UNDO takes a grant back (resource preemption). REPLAY shows every decision",
        "  and stops at the approval that first made the system UNSAFE.",
        "",
        "#Safe vs Unsafe vs Deadlock",
        "+  SAFE      : guaranteed that everyone can finish",
        "!  UNSAFE    : no guarantee - deadlock is possible, not certain",
        "-  DEADLOCK  : it has actually happened",
    });
}
