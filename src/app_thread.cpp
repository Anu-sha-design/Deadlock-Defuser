// =====================================================================
//  app_thread.cpp - behaviour of an application (thread or process)
//
//     repeat for each job:
//        declare MAX claim (Banker's needs it in advance)
//        while Need > 0:
//            REQUEST some resources  -> block on its semaphore
//            approved -> work for a while
//            killed   -> roll back, restart the job
//        RELEASE everything
// =====================================================================
#include "app_thread.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <sched.h>
#include <unistd.h>

static int randRange(unsigned* seed, int lo, int hi) {       // inclusive
    if (hi <= lo) return lo;
    return lo + (int)(rand_r(seed) % (unsigned)(hi - lo + 1));
}

void simSleep(const AppParams* p, double seconds) {
    SharedState* s = p->rm->s;
    double remaining = seconds / (p->speed > 0 ? p->speed : 1.0);
    while (remaining > 0 && !s->stop) {
        usleep(50 * 1000);
        if (!s->pause) remaining -= 0.05;
        // a process whose parent died is re-parented (ORPHAN): stop cleanly
        if (p->isProcess && getppid() != p->parentPid) {
            p->rm->logf("P%d (pid %d) became an ORPHAN (new parent %d) - exiting",
                        p->id, getpid(), getppid());
            _exit(3);
        }
    }
}

// Maximum claim for a new job: 30%..75% of each resource type
static Vec makeMaxClaim(unsigned* seed, const Vec& total) {
    Vec m{};
    for (int j = 0; j < NRES; ++j) {
        int lo = total[j] * 3 / 10; if (lo < 1) lo = 1;
        int hi = total[j] * 3 / 4;  if (hi < lo) hi = lo;
        m[j] = randRange(seed, lo, hi);
    }
    return m;
}

// A partial request: a random slice of the remaining need
static Vec makeRequest(unsigned* seed, const Vec& need) {
    Vec r{};
    for (int j = 0; j < NRES; ++j) {
        if (need[j] == 0) continue;
        if (randRange(seed, 1, 100) <= 60) {
            int cap = need[j] / 2 + 1;
            if (cap > need[j]) cap = need[j];
            r[j] = randRange(seed, 1, cap);
        }
    }
    if (isZero(r))
        for (int j = 0; j < NRES; ++j) if (need[j] > 0) { r[j] = 1; break; }
    return r;
}

void runApp(AppParams* p) {
    ResourceManager* rm = p->rm;
    const int id = p->id;
    unsigned seed = p->seed;

    if (p->isProcess)
        rm->logf("P%d process started: pid=%d, parent=%d", id, getpid(), getppid());
    else
        rm->logf("P%d thread started, pthread_self() = %lu", id, (unsigned long)pthread_self());

    simSleep(p, 0.3 + randRange(&seed, 0, 15) / 10.0);

    while (!rm->s->stop) {
        rm->lock();
        bool finished = rm->s->apps[id].jobsDone >= rm->s->apps[id].jobsTotal;
        Vec total = rm->s->total;
        rm->unlock();
        if (finished) break;

        rm->beginJob(id, makeMaxClaim(&seed, total));
        simSleep(p, 0.5 + randRange(&seed, 0, 10) / 10.0);

        bool killed = false;
        while (!rm->s->stop) {
            NextStep ns = rm->prepareRequest(id, [&](const Vec& need) {
                return p->allAtOnce ? need : makeRequest(&seed, need);
            });
            if (ns == NextStep::JOB_DONE || ns == NextStep::STOPPED) break;
            if (ns == NextStep::KILLED) { killed = true; break; }

            WakeReason why = rm->waitForDecision(id);      // <-- sem_wait
            if (why == WakeReason::STOPPED) break;
            if (why == WakeReason::KILLED) { killed = true; break; }

            simSleep(p, 1.0 + randRange(&seed, 0, 15) / 10.0);   // use the resources
        }
        if (rm->s->stop) break;

        if (killed) {                          // rollback: restart the same job
            simSleep(p, 1.5);
            rm->afterKill(id);
            continue;
        }
        rm->finishJob(id);                     // release everything
        simSleep(p, 0.8 + randRange(&seed, 0, 10) / 10.0);
    }
    rm->markDone(id);
}

static void* appThreadMain(void* arg) {
    runApp(static_cast<AppParams*>(arg));
    pthread_exit(nullptr);                     // the thread terminates itself
}

int startAppThread(pthread_t* t, AppParams* p, bool critical, std::string* schedInfo) {
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_JOINABLE);
    pthread_attr_setstacksize(&attr, 256 * 1024);

    std::string info = "OTHER";
    int rc;
    if (critical) {
        // Critical app: real-time Round-Robin policy with priority 10
        pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
        pthread_attr_setschedpolicy(&attr, SCHED_RR);
        sched_param sp{};
        sp.sched_priority = 10;
        pthread_attr_setschedparam(&attr, &sp);
        rc = pthread_create(t, &attr, appThreadMain, p);
        if (rc == 0) {
            info = "RR prio 10";
        } else if (rc == EPERM) {
            // real-time policies need root: fall back to the normal policy
            pthread_attr_setinheritsched(&attr, PTHREAD_INHERIT_SCHED);
            rc = pthread_create(t, &attr, appThreadMain, p);
            info = "OTHER (RR=sudo)";
        }
    } else {
        rc = pthread_create(t, &attr, appThreadMain, p);
    }
    pthread_attr_destroy(&attr);
    if (rc == 0) p->rm->setIdentity(p->id, (unsigned long)*t, 0, info, critical);
    if (schedInfo) *schedInfo = info;
    return rc;
}
