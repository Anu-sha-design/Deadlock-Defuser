// =====================================================================
//  resource_manager.h - the shared "OS resource table"
//
//  All data lives in ONE plain struct (SharedState) so it can be placed
//  either in normal memory (THREAD mode) or in POSIX shared memory
//  (PROCESS mode, shm_open + mmap) and used by several processes.
//
//  * One MUTEX protects every table (Available, Max, Allocation,
//    pending requests). In process mode it is a PROCESS-SHARED, ROBUST
//    mutex, so it still works if an application process dies.
//  * One SEMAPHORE per application. The app blocks on sem_wait() until
//    the administrator approves its request.
//      - thread mode : unnamed semaphores   (sem_init)
//      - process mode: NAMED semaphores     (sem_open "/dd_<pid>_s<i>")
// =====================================================================
#pragma once
#include <pthread.h>
#include <semaphore.h>
#include <sys/types.h>
#include <atomic>
#include <functional>
#include <string>
#include "banker.h"

enum class AppState : int { IDLE, WORKING, WAITING, DENIED, KILLED, DONE };
const char* appStateName(AppState s);

// One application slot. Plain data only (no std::string) -> shm-safe.
struct AppSlot {
    char name[16] = {};
    AppState state = AppState::IDLE;
    Vec max{};              // maximum claim for the current job
    Vec alloc{};            // currently held resources
    bool hasReq = false;    // pending request?
    Vec req{};              // the pending request
    double reqSince = 0;    // when the request was made
    double cooldownUntil = 0; // a denied request comes back after this time
    bool denyScored = false;
    int jobsDone = 0, jobsTotal = 0;
    char sched[24] = "-";   // scheduling policy text
    unsigned long tid = 0;  // pthread_self()  (thread mode)
    int pid = 0;            // getpid()        (process mode)
    bool killFlag = false;  // recovery asked this app to roll back
    bool undone = false;    // its last grant was undone (preempted)
    bool inWait = false;    // currently blocked in sem_wait()
    bool zombie = false;    // process exited, not yet reaped by parent
    bool reaped = false;    // parent collected it with waitpid()
    int exitStatus = -1;
    double totalWait = 0;
    int grants = 0;
    bool critical = false;
};

constexpr int LOG_LINES = 64;
constexpr int LOG_WIDTH = 120;

struct SharedState {
    pthread_mutex_t mtx;
    sem_t localSem[MAXAPPS];          // used only in thread mode
    int n = 0;
    Vec total{}, available{};
    AppSlot apps[MAXAPPS];
    char log[LOG_LINES][LOG_WIDTH];
    int logHead = 0, logCount = 0;
    std::atomic<int> stop{0};
    std::atomic<int> pause{0};
    double startTime = 0;
    int processMode = 0;
};

enum class WakeReason { GRANTED, KILLED, STOPPED };
enum class NextStep { WAIT, JOB_DONE, KILLED, STOPPED };

class ResourceManager {
public:
    ResourceManager();
    ~ResourceManager();

    // ---- set-up ----
    void setupLocal();                         // thread mode
    bool setupShared(std::string* err);        // process mode (creator)
    bool attachShared(const std::string& shmName, std::string* err);  // child
    void teardown();                           // free / unlink
    const std::string& shmName() const { return shmName_; }
    bool isShared() const { return shared_; }

    // (re)initialise the tables: n apps, total resources, jobs per app
    void reset(int n, const Vec& total, const char* const* names, int jobsPerApp);

    void lock();
    void unlock() { pthread_mutex_unlock(&s->mtx); }

    // ---------- called by APPLICATIONS (lock taken inside) ----------
    void setIdentity(int id, unsigned long tid, int pid, const std::string& sched, bool critical);
    void beginJob(int id, const Vec& max);
    // Atomically: re-use an undone request, or create a new one with gen().
    NextStep prepareRequest(int id, const std::function<Vec(const Vec& need)>& gen);
    WakeReason waitForDecision(int id);        // blocks on the semaphore
    void finishJob(int id);                    // release everything
    void afterKill(int id);
    void markDone(int id);
    void logf(const char* fmt, ...);           // lock taken inside

    // ---------- called by the ADMINISTRATOR (caller holds the lock) ----
    BankerState snapshotL() const;
    Verdict previewL(int id) const;
    Verdict grantL(int id);                    // allocate + sem_post
    void denyL(int id, double cooldownSec);
    void killL(int id);                        // recovery by rollback (threads)
    void releaseVictimL(int id);               // recovery by real kill (process)
    bool undoGrantL(int id, const Vec& req);   // preempt the last grant back
    std::vector<int> deadlockedL() const;
    std::array<Vec, MAXAPPS> requestMatrixL() const;
    void logL(const char* fmt, ...);
    std::vector<std::string> logTailL(int k) const;

    void stopAll();                            // set stop flag, wake everybody

    SharedState* s = nullptr;

private:
    void initMutex(bool pshared);
    void openSems(bool create);
    sem_t* sem_[MAXAPPS] = {};
    bool shared_ = false;
    bool owner_ = false;
    std::string shmName_;
    std::string semNames_[MAXAPPS];
};
