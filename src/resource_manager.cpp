// =====================================================================
//  resource_manager.cpp - shared tables, mutex, semaphores, shared memory
// =====================================================================
#include "resource_manager.h"
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <new>
#include <sys/mman.h>
#include <unistd.h>

double nowSec() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);       // system-wide: same in every process
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

const char* appStateName(AppState s) {
    switch (s) {
        case AppState::IDLE:    return "IDLE";
        case AppState::WORKING: return "WORKING";
        case AppState::WAITING: return "WAITING";
        case AppState::DENIED:  return "DENIED";
        case AppState::KILLED:  return "KILLED";
        case AppState::DONE:    return "DONE";
    }
    return "?";
}

ResourceManager::ResourceManager() {}
ResourceManager::~ResourceManager() { teardown(); }

// ------------------------------------------------------------- set-up

void ResourceManager::initMutex(bool pshared) {
    pthread_mutexattr_t at;
    pthread_mutexattr_init(&at);
    if (pshared) {
        // visible to every process that maps the shared memory ...
        pthread_mutexattr_setpshared(&at, PTHREAD_PROCESS_SHARED);
        // ... and ROBUST: if the owner dies, the next locker is told so
        pthread_mutexattr_setrobust(&at, PTHREAD_MUTEX_ROBUST);
    }
    pthread_mutex_init(&s->mtx, &at);
    pthread_mutexattr_destroy(&at);
}

void ResourceManager::setupLocal() {
    teardown();
    s = new SharedState();
    initMutex(false);
    for (int i = 0; i < MAXAPPS; ++i) {
        sem_init(&s->localSem[i], 0, 0);      // unnamed, thread-shared
        sem_[i] = &s->localSem[i];
    }
    shared_ = false;
    owner_ = true;
}

void ResourceManager::openSems(bool create) {
    // "/dd_shm_<tag>"  ->  "/dd_sem_<tag>_<i>"
    std::string tag = shmName_.substr(strlen("/dd_shm_"));
    for (int i = 0; i < MAXAPPS; ++i) {
        semNames_[i] = "/dd_sem_" + tag + "_" + std::to_string(i);
        if (create) {
            sem_unlink(semNames_[i].c_str());
            sem_[i] = sem_open(semNames_[i].c_str(), O_CREAT | O_EXCL, 0600, 0);
        } else {
            sem_[i] = sem_open(semNames_[i].c_str(), 0);
        }
    }
}

bool ResourceManager::setupShared(std::string* err) {
    teardown();
    static int counter = 0;
    shmName_ = "/dd_shm_" + std::to_string(getpid()) + "_" + std::to_string(++counter);
    int fd = shm_open(shmName_.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0) { if (err) *err = std::string("shm_open: ") + strerror(errno); return false; }
    if (ftruncate(fd, sizeof(SharedState)) != 0) {
        if (err) *err = std::string("ftruncate: ") + strerror(errno);
        close(fd);
        shm_unlink(shmName_.c_str());
        return false;
    }
    void* p = mmap(nullptr, sizeof(SharedState), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED) {
        if (err) *err = std::string("mmap: ") + strerror(errno);
        shm_unlink(shmName_.c_str());
        return false;
    }
    s = new (p) SharedState();                // construct inside shared memory
    initMutex(true);
    s->processMode = 1;
    shared_ = true;
    owner_ = true;
    openSems(true);
    for (int i = 0; i < MAXAPPS; ++i) {
        if (sem_[i] == SEM_FAILED) {
            if (err) *err = std::string("sem_open: ") + strerror(errno);
            teardown();
            return false;
        }
    }
    return true;
}

bool ResourceManager::attachShared(const std::string& name, std::string* err) {
    shmName_ = name;
    int fd = shm_open(name.c_str(), O_RDWR, 0600);
    if (fd < 0) { if (err) *err = "shm_open failed"; return false; }
    void* p = mmap(nullptr, sizeof(SharedState), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED) { if (err) *err = "mmap failed"; return false; }
    s = static_cast<SharedState*>(p);           // already constructed by parent
    shared_ = true;
    owner_ = false;
    openSems(false);
    for (int i = 0; i < MAXAPPS; ++i)
        if (sem_[i] == SEM_FAILED) { if (err) *err = "sem_open failed"; return false; }
    return true;
}

void ResourceManager::teardown() {
    if (!s) return;
    if (shared_) {
        for (int i = 0; i < MAXAPPS; ++i) {
            if (sem_[i] && sem_[i] != SEM_FAILED) sem_close(sem_[i]);
            if (owner_ && !semNames_[i].empty()) sem_unlink(semNames_[i].c_str());
            sem_[i] = nullptr;
        }
        if (owner_) pthread_mutex_destroy(&s->mtx);
        munmap(s, sizeof(SharedState));
        if (owner_) shm_unlink(shmName_.c_str());
    } else {
        for (int i = 0; i < MAXAPPS; ++i) sem_destroy(&s->localSem[i]);
        pthread_mutex_destroy(&s->mtx);
        delete s;
    }
    s = nullptr;
    shared_ = false;
    owner_ = false;
}

void ResourceManager::reset(int count, const Vec& tot, const char* const* names, int jobsPerApp) {
    lock();
    for (int i = 0; i < MAXAPPS; ++i)          // empty every semaphore
        while (sem_trywait(sem_[i]) == 0) {}
    s->n = count;
    s->total = tot;
    s->available = tot;
    for (int i = 0; i < MAXAPPS; ++i) {
        s->apps[i] = AppSlot{};
        if (i < count && names) snprintf(s->apps[i].name, sizeof s->apps[i].name, "%s", names[i]);
        s->apps[i].jobsTotal = jobsPerApp;
    }
    s->logHead = s->logCount = 0;
    s->stop = 0;
    s->pause = 0;
    s->startTime = nowSec();
    unlock();
}

void ResourceManager::lock() {
    int rc = pthread_mutex_lock(&s->mtx);
    if (rc == EOWNERDEAD) {
        // an application process died while holding the lock
        pthread_mutex_consistent(&s->mtx);
        logL("ROBUST MUTEX: previous owner died, lock recovered");
    }
}

// ------------------------------------------------------------- logging

static void vformat(char* out, size_t n, const char* fmt, va_list ap) {
    vsnprintf(out, n, fmt, ap);
}

void ResourceManager::logL(const char* fmt, ...) {
    char msg[LOG_WIDTH - 12];
    va_list ap;
    va_start(ap, fmt);
    vformat(msg, sizeof msg, fmt, ap);
    va_end(ap);
    double t = nowSec() - s->startTime;
    int idx;
    if (s->logCount < LOG_LINES) {             // ring buffer not full yet
        idx = (s->logHead + s->logCount) % LOG_LINES;
        s->logCount++;
    } else {                                   // overwrite the oldest line
        idx = s->logHead;
        s->logHead = (s->logHead + 1) % LOG_LINES;
    }
    snprintf(s->log[idx], LOG_WIDTH, "[%05.1fs] %s", t, msg);
}

void ResourceManager::logf(const char* fmt, ...) {
    char msg[LOG_WIDTH];
    va_list ap;
    va_start(ap, fmt);
    vformat(msg, sizeof msg, fmt, ap);
    va_end(ap);
    lock();
    logL("%s", msg);
    unlock();
}

std::vector<std::string> ResourceManager::logTailL(int k) const {
    std::vector<std::string> out;
    int start = s->logCount > k ? s->logCount - k : 0;
    for (int i = start; i < s->logCount; ++i)
        out.push_back(s->log[(s->logHead + i) % LOG_LINES]);
    return out;
}

// ------------------------------------------------------ application side

void ResourceManager::setIdentity(int id, unsigned long tid, int pid,
                                  const std::string& sched, bool critical) {
    lock();
    AppSlot& a = s->apps[id];
    a.tid = tid;
    a.pid = pid;
    snprintf(a.sched, sizeof a.sched, "%s", sched.c_str());
    a.critical = critical;
    unlock();
}

void ResourceManager::beginJob(int id, const Vec& max) {
    lock();
    AppSlot& a = s->apps[id];
    a.max = max;
    a.alloc = Vec{};
    a.state = AppState::WORKING;
    logL("P%d %s starts job %d/%d, declares MAX claim (%s)", id, a.name, a.jobsDone + 1,
         a.jobsTotal, vecStr(max).c_str());
    unlock();
}

NextStep ResourceManager::prepareRequest(int id, const std::function<Vec(const Vec&)>& gen) {
    lock();
    AppSlot& a = s->apps[id];
    NextStep r;
    if (s->stop) {
        r = NextStep::STOPPED;
    } else if (a.killFlag) {
        a.killFlag = false;
        r = NextStep::KILLED;
    } else if (a.undone) {
        a.undone = false;                      // the old request is pending again
        r = NextStep::WAIT;
    } else {
        Vec need = sub(a.max, a.alloc);
        if (isZero(need)) {
            r = NextStep::JOB_DONE;
        } else {
            a.req = gen(need);
            a.hasReq = true;
            a.reqSince = nowSec();
            a.cooldownUntil = 0;
            a.denyScored = false;
            a.state = AppState::WAITING;
            logL("P%d %s REQUESTS (%s)", id, a.name, vecStr(a.req).c_str());
            r = NextStep::WAIT;
        }
    }
    unlock();
    return r;
}

WakeReason ResourceManager::waitForDecision(int id) {
    lock();
    AppSlot& a = s->apps[id];
    if (s->stop) { unlock(); return WakeReason::STOPPED; }
    if (a.killFlag) { a.killFlag = false; unlock(); return WakeReason::KILLED; }
    a.inWait = true;
    unlock();

    while (sem_wait(sem_[id]) != 0) { /* retry on EINTR */ }   // <-- BLOCKS HERE

    lock();
    a.inWait = false;
    WakeReason r = WakeReason::GRANTED;
    if (s->stop) r = WakeReason::STOPPED;
    else if (a.killFlag) { a.killFlag = false; r = WakeReason::KILLED; }
    unlock();
    return r;
}

void ResourceManager::finishJob(int id) {
    lock();
    AppSlot& a = s->apps[id];
    s->available = add(s->available, a.alloc);
    logL("P%d %s finished job, RELEASES (%s)", id, a.name, vecStr(a.alloc).c_str());
    a.alloc = Vec{};
    a.max = Vec{};
    a.jobsDone++;
    a.state = AppState::IDLE;
    unlock();
}

void ResourceManager::afterKill(int id) {
    lock();
    s->apps[id].state = AppState::IDLE;
    s->apps[id].max = Vec{};
    unlock();
}

void ResourceManager::markDone(int id) {
    lock();
    s->apps[id].state = AppState::DONE;
    s->apps[id].hasReq = false;
    unlock();
}

// ---------------------------------------------------- administrator side

BankerState ResourceManager::snapshotL() const {
    BankerState b;
    b.n = s->n;
    b.available = s->available;
    for (int i = 0; i < s->n; ++i) {
        b.max[i] = s->apps[i].max;
        b.alloc[i] = s->apps[i].alloc;
        b.done[i] = (s->apps[i].state == AppState::DONE);
    }
    return b;
}

Verdict ResourceManager::previewL(int id) const {
    return evaluateRequest(snapshotL(), id, s->apps[id].req);
}

Verdict ResourceManager::grantL(int id) {
    AppSlot& a = s->apps[id];
    if (!a.hasReq) return Verdict::INSUFFICIENT;
    Verdict v = previewL(id);
    if (v == Verdict::INSUFFICIENT || v == Verdict::EXCEEDS_NEED) return v;
    s->available = sub(s->available, a.req);
    a.alloc = add(a.alloc, a.req);
    a.totalWait += nowSec() - a.reqSince;
    a.grants++;
    a.hasReq = false;
    a.state = AppState::WORKING;
    logL("GRANTED P%d (%s) -> %s state", id, vecStr(a.req).c_str(),
         v == Verdict::SAFE ? "SAFE" : "UNSAFE");
    sem_post(sem_[id]);                        // wake the application
    return v;
}

void ResourceManager::denyL(int id, double cooldownSec) {
    AppSlot& a = s->apps[id];
    if (!a.hasReq) return;
    a.state = AppState::DENIED;
    a.cooldownUntil = nowSec() + cooldownSec;
    logL("DENIED P%d (%s) - it stays blocked on its semaphore", id, vecStr(a.req).c_str());
}

void ResourceManager::killL(int id) {
    AppSlot& a = s->apps[id];
    logL("RECOVERY: P%d %s terminated, (%s) returned", id, a.name, vecStr(a.alloc).c_str());
    s->available = add(s->available, a.alloc);
    a.alloc = Vec{};
    a.hasReq = false;
    a.undone = false;
    a.killFlag = true;
    a.state = AppState::KILLED;
    if (a.inWait) sem_post(sem_[id]);          // only wake it if it is waiting
}

void ResourceManager::releaseVictimL(int id) {
    AppSlot& a = s->apps[id];
    logL("RECOVERY: P%d %s (pid %d) gets SIGKILL, (%s) returned", id, a.name, a.pid,
         vecStr(a.alloc).c_str());
    s->available = add(s->available, a.alloc);
    a.alloc = Vec{};
    a.hasReq = false;
    a.undone = false;
    a.killFlag = false;
    a.inWait = false;
    a.state = AppState::KILLED;
}

bool ResourceManager::undoGrantL(int id, const Vec& req) {
    AppSlot& a = s->apps[id];
    if (a.state != AppState::WORKING || a.hasReq || a.undone || !lessEq(req, a.alloc))
        return false;
    s->available = add(s->available, req);     // take the resources back
    a.alloc = sub(a.alloc, req);
    a.req = req;
    a.hasReq = true;
    a.reqSince = nowSec();
    a.cooldownUntil = 0;
    a.denyScored = false;
    a.undone = true;                           // the app must wait again
    a.state = AppState::WAITING;
    if (a.grants > 0) a.grants--;
    logL("UNDO: P%d's grant (%s) taken back (resource preemption)", id, vecStr(req).c_str());
    return true;
}

std::array<Vec, MAXAPPS> ResourceManager::requestMatrixL() const {
    std::array<Vec, MAXAPPS> r{};
    for (int i = 0; i < s->n; ++i) if (s->apps[i].hasReq) r[i] = s->apps[i].req;
    return r;
}

std::vector<int> ResourceManager::deadlockedL() const {
    BankerState b = snapshotL();
    return detectDeadlock(s->n, s->available, b.alloc, requestMatrixL(), b.done);
}

void ResourceManager::stopAll() {
    if (!s) return;
    s->stop = 1;
    s->pause = 0;
    for (int i = 0; i < MAXAPPS; ++i) if (sem_[i] && sem_[i] != SEM_FAILED) sem_post(sem_[i]);
}
