// =====================================================================
//  process_group.h - PROCESS MODE: applications as real processes
//
//   parent (administrator)                 child (application)
//   ----------------------                 -------------------
//   shm_open + mmap   (shared tables)
//   sem_open          (named semaphores)
//   pipe()            (child -> parent messages)
//   fork()  ------------------------------> execve("deadlock_defuser",
//                                              argv = id seed speed ...,
//                                              envp = DD_SHM=/dd_shm_..)
//                                           shm_open + mmap (attach)
//                                           runApp()  (same code as threads)
//                                           write(pipe, "finished ...")
//                                           exit(jobsDone)
//   /proc/<pid>/stat == 'Z'  -> ZOMBIE
//   waitpid()  -> reaped, exit status read
//   kill(pid, SIGKILL) for recovery, then fork a replacement
// =====================================================================
#pragma once
#include <sys/types.h>
#include <string>
#include "resource_manager.h"

class ProcessGroup {
public:
    bool start(ResourceManager* rm, int n, const unsigned* seeds, double speed,
               bool allAtOnce, std::string* err);
    void poll(ResourceManager* rm);                // pipe, zombies, reaping
    bool allReaped() const;
    void killAndRespawn(ResourceManager* rm, int id);   // lock must NOT be held
    void stopAll(ResourceManager* rm);             // stop + wait for any child
    bool active() const { return n_ > 0; }

private:
    bool spawn(ResourceManager* rm, int id, std::string* err);
    int n_ = 0;
    int pipeRd_ = -1, pipeWr_ = -1;
    pid_t pids_[MAXAPPS] = {};
    double zombieSince_[MAXAPPS] = {};
    bool reaped_[MAXAPPS] = {};
    unsigned seeds_[MAXAPPS] = {};
    double speed_ = 1.0;
    bool allAtOnce_ = false;
    std::string shm_;
    std::string exe_;
    std::string pipeBuf_;
};

// Entry point of an application process (called from main() when the
// program is started with "--child ...").
int childMain(int argc, char** argv);

// Removes shared memory / semaphores left behind by a crashed earlier run.
void cleanupStaleIpc();
