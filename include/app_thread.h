// =====================================================================
//  app_thread.h - the life of one "application"
//  The same code runs as a POSIX THREAD (thread mode) or inside a
//  separate PROCESS created with fork() + execve() (process mode).
// =====================================================================
#pragma once
#include <pthread.h>
#include "resource_manager.h"

// Everything an application needs, packed in ONE struct and passed as the
// single void* argument of pthread_create (argument encapsulation).
struct AppParams {
    ResourceManager* rm = nullptr;
    int id = 0;
    unsigned seed = 1;        // own random seed -> reproducible behaviour
    double speed = 1.0;       // > 1 = faster simulation
    bool allAtOnce = false;   // Prevention mode: request the whole claim at once
    bool isProcess = false;   // running as a separate process?
    int parentPid = 0;        // to detect becoming an ORPHAN
};

// The application's whole life (jobs, requests, waiting, releasing).
void runApp(AppParams* p);

// Thread mode: creates the thread with explicit attributes
//   joinable, 256 KB stack, and (for critical apps) SCHED_RR + priority.
int startAppThread(pthread_t* t, AppParams* p, bool critical, std::string* schedInfo);

// Sleep that respects pause / stop / speed (and orphan detection).
void simSleep(const AppParams* p, double seconds);
