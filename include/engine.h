// =====================================================================
//  engine.h - one live round of the game, independent of the screen.
//  The terminal UI (ncurses) and the Qt GUI both drive this class.
// =====================================================================
#pragma once
#include <pthread.h>
#include <string>
#include <vector>
#include "app_thread.h"
#include "process_group.h"
#include "resource_manager.h"

enum class Mode { TUTORIAL, ADMIN, DETECTIVE, PREVENTION, BENCHMARK, PROCESS };
enum class Policy { HUMAN, GREEDY, BANKER };
enum class Tone { NORMAL, GOOD, WARN, BAD, INFO, ALT };

const char* modeName(Mode m);
const char* policyName(Policy p);

struct LevelConfig {
    int n = 3;              // number of applications
    Vec total{};            // total instances of each resource
    int jobs = 2;           // jobs every application must finish
    double speed = 1.0;     // simulation speed factor
    unsigned seed = 1;      // base random seed
};

// A recorded moment of the round, used by REPLAY
struct HistoryEntry {
    double t = 0;                 // seconds since the round started
    std::string action;           // APPROVE, DENY, UNDO, KILL, STATE, START ...
    std::string text;             // human-readable description
    int app = -1;
    Vec req{};
    int state = 0;                // after the event: 0 SAFE, 1 UNSAFE, 2 DEADLOCK
    int score = 0;
    int n = 0;
    Vec total{}, available{};
    std::array<Vec, MAXAPPS> alloc{}, max{}, request{};
    std::array<bool, MAXAPPS> hasReq{}, done{};
    std::vector<int> seq, dead;
};

struct RoundResult {
    bool completed = false;     // every application finished
    bool deadlock = false;      // a real deadlock ended the round
    bool aborted = false;       // player quit
    bool timeLimit = false;     // benchmark time cap reached
    double duration = 0;        // simulated seconds
    int jobsDone = 0, jobsTotal = 0;
    double avgWait = 0;         // average request waiting time (sim seconds)
    double utilization = 0;     // average % of resources in use
    int unsafeApprovals = 0;
    int recoveries = 0;
    int undos = 0;
    std::vector<std::string> deadlockReport;
    std::vector<HistoryEntry> history;
    int firstUnsafe = -1;       // index in history of the first unsafe approval
};

struct RoundSpec {
    Mode mode = Mode::TUTORIAL;
    Policy policy = Policy::HUMAN;
    LevelConfig cfg;
    int level = 1;
    bool hints = false;
    double timeLimit = 0;       // real seconds, 0 = none
};

// Everything a screen needs, copied under the lock in one go
struct View {
    int n = 0;
    Vec total{}, available{};
    AppSlot apps[MAXAPPS];
    std::vector<std::string> log;
    bool safe = true;
    std::vector<int> seq;
    std::vector<int> dead;
    std::vector<int> pending;
    Verdict verdict[MAXAPPS] = {};
    bool starving[MAXAPPS] = {};
    double now = 0, elapsed = 0;
    bool paused = false;
    int score = 0;
    int selId = -1;
    bool hints = false;
    std::string feedback;
    Tone tone = Tone::NORMAL;
    Mode mode = Mode::TUTORIAL;
    Policy policy = Policy::HUMAN;
    int level = 1;
    double speed = 1;
    int unsafeApprovals = 0;
    bool processMode = false;
    bool canUndo = false;
    bool canRecover = false;
    std::vector<std::string> deadlockReport;
};

class Engine {
public:
    Engine();
    ~Engine();

    bool start(const RoundSpec& spec, int* score, std::string* err = nullptr);
    void update();                  // call about 10 times per second
    View view();
    bool over() const { return over_; }
    RoundResult finish();           // stop threads / processes, return results

    // ---- player actions ----
    void approve();
    void deny();
    bool undo();
    void kill(int id);              // recovery: terminate a deadlocked app
    void select(int dir);           // move the selection up/down
    void selectApp(int id);
    void togglePause();
    void toggleHints();
    void quit();

    const std::vector<HistoryEntry>& history() const { return history_; }
    bool isRunning() const { return running_; }

private:
    void setFeedback(const std::string& t, Tone tone, double secs = 6);
    std::vector<int> visiblePendingL(double now) const;
    double elapsedReal() const;
    void record(const std::string& action, const std::string& text, int app, const Vec& req);
    std::vector<std::string> deadlockReportL() const;
    int stateCodeL() const;

    ResourceManager rm_;
    ProcessGroup procs_;
    pthread_t threads_[MAXAPPS];
    AppParams params_[MAXAPPS];
    int threadCount_ = 0;

    RoundSpec spec_;
    int* score_ = nullptr;
    int dummyScore_ = 0;
    bool running_ = false;
    bool over_ = false;
    bool aborted_ = false;
    bool deadlockEnd_ = false;
    bool timeLimitEnd_ = false;
    bool completed_ = false;
    bool hints_ = false;
    int selId_ = -1;
    bool manualSel_ = false;
    std::string fb_;
    Tone fbTone_ = Tone::NORMAL;
    double fbUntil_ = 0;
    double pauseStart_ = 0, pausedTotal_ = 0;
    double deadlockSince_ = 0;
    double lastPenalty_ = 0;
    double utilSum_ = 0;
    long utilSamples_ = 0;
    int unsafeApprovals_ = 0, recoveries_ = 0, undos_ = 0;
    bool starving_[MAXAPPS] = {};
    int lastState_ = 0;
    std::vector<std::string> deadlockReport_;
    std::vector<HistoryEntry> history_;

    struct LastGrant { bool valid = false; int id = -1; Vec req{}; int scoreDelta = 0; int grantsAfter = 0; bool wasUnsafe = false; };
    LastGrant lastGrant_;
    RoundResult result_;
    bool finished_ = false;
};
