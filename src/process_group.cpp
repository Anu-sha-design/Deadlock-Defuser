// =====================================================================
//  process_group.cpp - fork(), execve(), pipe(), waitpid(), zombies
// =====================================================================
#include "process_group.h"
#include "app_thread.h"
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <dirent.h>
#include <sys/mman.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

static std::string selfExe() {
    char buf[4096];
    ssize_t len = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (len <= 0) return "./deadlock_defuser";
    buf[len] = 0;
    return buf;
}

// Real process state from the kernel: R running, S sleeping, Z zombie ...
static char procState(pid_t pid) {
    std::ifstream f("/proc/" + std::to_string(pid) + "/stat");
    std::string s;
    if (!std::getline(f, s)) return 'X';
    size_t p = s.rfind(')');
    return (p != std::string::npos && p + 2 < s.size()) ? s[p + 2] : '?';
}

bool ProcessGroup::start(ResourceManager* rm, int n, const unsigned* seeds, double speed,
                         bool allAtOnce, std::string* err) {
    n_ = n;
    speed_ = speed;
    allAtOnce_ = allAtOnce;
    shm_ = rm->shmName();
    exe_ = selfExe();
    pipeBuf_.clear();
    for (int i = 0; i < MAXAPPS; ++i) {
        pids_[i] = 0;
        zombieSince_[i] = 0;
        reaped_[i] = false;
        seeds_[i] = seeds ? seeds[i] : 1u + i;
    }
    int fds[2];
    if (pipe(fds) != 0) { if (err) *err = "pipe() failed"; n_ = 0; return false; }
    pipeRd_ = fds[0];
    pipeWr_ = fds[1];
    fcntl(pipeRd_, F_SETFD, FD_CLOEXEC);                  // children don't get it
    fcntl(pipeRd_, F_SETFL, fcntl(pipeRd_, F_GETFL) | O_NONBLOCK);

    for (int i = 0; i < n; ++i) {
        if (!spawn(rm, i, err)) { stopAll(rm); return false; }
    }
    rm->logf("PARENT pid %d created %d child processes with fork()+execve()", getpid(), n);
    return true;
}

bool ProcessGroup::spawn(ResourceManager* rm, int id, std::string* err) {
    // Build EVERYTHING before fork(): after fork() in a multi-threaded
    // program the child may only call async-signal-safe functions.
    std::string sId = std::to_string(id);
    std::string sSeed = std::to_string(seeds_[id]);
    char speedBuf[32];
    snprintf(speedBuf, sizeof speedBuf, "%.3f", speed_);
    std::string sAll = allAtOnce_ ? "1" : "0";
    std::string sFd = std::to_string(pipeWr_);
    std::string sParent = std::to_string(getpid());
    std::string envShm = "DD_SHM=" + shm_;
    std::string envRole = "DD_ROLE=application";

    char* argv[] = {const_cast<char*>("deadlock_defuser"), const_cast<char*>("--child"),
                    const_cast<char*>(sId.c_str()), const_cast<char*>(sSeed.c_str()),
                    speedBuf, const_cast<char*>(sAll.c_str()),
                    const_cast<char*>(sFd.c_str()), const_cast<char*>(sParent.c_str()), nullptr};
    char* envp[] = {const_cast<char*>(envShm.c_str()), const_cast<char*>(envRole.c_str()), nullptr};
    const char* exe = exe_.c_str();

    pid_t pid = fork();
    if (pid < 0) {
        if (err) *err = std::string("fork: ") + strerror(errno);
        return false;
    }
    if (pid == 0) {
        // ---------------- CHILD ----------------
        int nul = open("/dev/null", O_RDWR);          // keep the game screen clean
        if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
        execve(exe, argv, envp);                      // replace the process image
        _exit(127);                                   // only reached if execve failed
    }
    // ---------------- PARENT ----------------
    pids_[id] = pid;
    zombieSince_[id] = 0;
    reaped_[id] = false;
    rm->lock();
    rm->s->apps[id].pid = pid;
    rm->s->apps[id].zombie = false;
    rm->s->apps[id].reaped = false;
    snprintf(rm->s->apps[id].sched, sizeof rm->s->apps[id].sched, "pid %d", (int)pid);
    rm->logL("fork() -> P%d is now process %d, execve() started it", id, (int)pid);
    rm->unlock();
    return true;
}

void ProcessGroup::poll(ResourceManager* rm) {
    if (n_ == 0) return;
    // ---- messages from the children through the pipe ----
    char buf[512];
    ssize_t r;
    while ((r = read(pipeRd_, buf, sizeof buf)) > 0) pipeBuf_.append(buf, r);
    size_t nl;
    while ((nl = pipeBuf_.find('\n')) != std::string::npos) {
        rm->logf("PIPE <- %s", pipeBuf_.substr(0, nl).c_str());
        pipeBuf_.erase(0, nl + 1);
    }
    // ---- zombies and reaping ----
    double now = nowSec();
    for (int i = 0; i < n_; ++i) {
        if (pids_[i] <= 0 || reaped_[i]) continue;
        if (zombieSince_[i] == 0 && procState(pids_[i]) == 'Z') {
            zombieSince_[i] = now;
            rm->lock();
            rm->s->apps[i].zombie = true;
            rm->logL("P%d (pid %d) exited -> ZOMBIE until the parent calls waitpid()", i, pids_[i]);
            rm->unlock();
        }
        if (zombieSince_[i] > 0 && now - zombieSince_[i] > 2.0) {
            int st = 0;
            if (waitpid(pids_[i], &st, WNOHANG) == pids_[i]) {
                reaped_[i] = true;
                int code = WIFEXITED(st) ? WEXITSTATUS(st) : -WTERMSIG(st);
                rm->lock();
                rm->s->apps[i].zombie = false;
                rm->s->apps[i].reaped = true;
                rm->s->apps[i].exitStatus = code;
                rm->logL("waitpid(%d) reaped P%d: exit status %d (= jobs done)", pids_[i], i, code);
                rm->unlock();
            }
        }
    }
}

bool ProcessGroup::allReaped() const {
    for (int i = 0; i < n_; ++i) if (!reaped_[i]) return false;
    return true;
}

void ProcessGroup::killAndRespawn(ResourceManager* rm, int id) {
    rm->lock();
    rm->releaseVictimL(id);
    pid_t pid = pids_[id];
    rm->unlock();
    if (pid > 0) {
        kill(pid, SIGKILL);                       // really terminate the victim
        int st = 0;
        waitpid(pid, &st, 0);
        rm->logf("P%d (pid %d) killed by signal %d and reaped", id, (int)pid,
                 WIFSIGNALED(st) ? WTERMSIG(st) : 0);
    }
    seeds_[id] = seeds_[id] * 31u + 7u;           // new behaviour after restart
    std::string err;
    spawn(rm, id, &err);
}

void ProcessGroup::stopAll(ResourceManager* rm) {
    if (n_ == 0) return;
    rm->stopAll();
    // wait for ANY child until every one of ours is collected
    double deadline = nowSec() + 4.0;
    int left = 0;
    for (int i = 0; i < n_; ++i) if (pids_[i] > 0 && !reaped_[i]) left++;
    while (left > 0) {
        int st = 0;
        pid_t p = waitpid(-1, &st, WNOHANG);
        if (p > 0) {
            for (int i = 0; i < n_; ++i)
                if (pids_[i] == p && !reaped_[i]) { reaped_[i] = true; left--; }
        } else if (p < 0 && errno == ECHILD) {
            break;
        } else {
            if (nowSec() > deadline) {               // stubborn child: force it
                for (int i = 0; i < n_; ++i)
                    if (pids_[i] > 0 && !reaped_[i]) kill(pids_[i], SIGKILL);
                deadline = nowSec() + 2.0;
            }
            usleep(20 * 1000);
        }
    }
    if (pipeRd_ >= 0) close(pipeRd_);
    if (pipeWr_ >= 0) close(pipeWr_);
    pipeRd_ = pipeWr_ = -1;
    n_ = 0;
}

// =====================================================================
//  CHILD SIDE (after execve)
//  argv: --child <id> <seed> <speed> <allAtOnce> <pipeFd> <parentPid>
//  env : DD_SHM = name of the shared-memory object
// =====================================================================
int childMain(int argc, char** argv) {
    if (argc < 8) return 2;
    int id = atoi(argv[2]);
    unsigned seed = (unsigned)strtoul(argv[3], nullptr, 10);
    double speed = atof(argv[4]);
    bool allAtOnce = atoi(argv[5]) != 0;
    int pipeFd = atoi(argv[6]);
    int parent = atoi(argv[7]);
    const char* shm = getenv("DD_SHM");
    if (!shm || id < 0 || id >= MAXAPPS) return 2;

    ResourceManager rm;
    std::string err;
    if (!rm.attachShared(shm, &err)) return 2;
    rm.setIdentity(id, 0, getpid(), "pid " + std::to_string(getpid()), false);

    AppParams p;
    p.rm = &rm;
    p.id = id;
    p.seed = seed;
    p.speed = speed;
    p.allAtOnce = allAtOnce;
    p.isProcess = true;
    p.parentPid = parent;
    runApp(&p);

    // pass a summary back to the parent through the pipe
    rm.lock();
    int jobs = rm.s->apps[id].jobsDone;
    double waited = rm.s->apps[id].totalWait;
    rm.unlock();
    char msg[160];
    int len = snprintf(msg, sizeof msg, "P%d (pid %d): finished %d job(s), waited %.1f s in total\n",
                       id, getpid(), jobs, waited);
    if (write(pipeFd, msg, len) < 0) { /* parent gone */ }
    close(pipeFd);
    rm.teardown();
    return jobs;                                  // becomes the exit status
}

// /dev/shm/dd_shm_<pid>_<n>  and  /dev/shm/sem.dd_sem_<pid>_<n>_<i>
void cleanupStaleIpc() {
    DIR* d = opendir("/dev/shm");
    if (!d) return;
    while (dirent* e = readdir(d)) {
        std::string name = e->d_name;
        std::string rest;
        if (name.rfind("dd_shm_", 0) == 0) rest = name.substr(7);
        else if (name.rfind("sem.dd_sem_", 0) == 0) rest = name.substr(11);
        else continue;
        int pid = atoi(rest.c_str());
        if (pid > 0 && kill(pid, 0) != 0 && errno == ESRCH) {     // owner is gone
            if (name.rfind("sem.", 0) == 0) sem_unlink(("/" + name.substr(4)).c_str());
            else shm_unlink(("/" + name).c_str());
        }
    }
    closedir(d);
}
