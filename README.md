# Deadlock Defuser: The Resource Tycoon

*A gamified simulator for deadlock avoidance, detection and recovery, built with the Banker's Algorithm, POSIX threads and real processes.*

Operating Systems Lab project, BSCS 5th semester.

The project comes in **two versions** that share the same engine:

| Version | Binary | Looks like |
|---------|--------|------------|
| Terminal (ncurses) | `./deadlock_defuser` | coloured terminal screens, runs on any lab PC |
| Window (Qt 6) | `./deadlock_defuser_gui` | real window with buttons, animated graph, dialogs |

---

## 1. Install the requirements (Ubuntu)

```bash
sudo apt update
sudo apt install -y build-essential libncurses-dev     # terminal version
sudo apt install -y qt6-base-dev                       # only for the window (Qt) version
```

## 2. Build and run

```bash
make                  # terminal version
./deadlock_defuser

make gui              # Qt window version
./deadlock_defuser_gui

bash scripts/run.sh   # launcher: asks your name, speed, version, can run the tests
make test             # algorithm unit tests (textbook examples)
make clean
```

> Terminal version: maximise the window (at least 100 x 34).
> If the terminal freezes, press **Ctrl + Q** (Ctrl + S freezes a Linux terminal).
> Run with `sudo` if you want the critical thread to really get the SCHED_RR real-time policy.

---

## 3. Modes

| # | Mode | What you do | OS concept |
|---|------|-------------|------------|
| 1 | **Tutorial** | Approve/deny with hints, **Undo**, live graph, recovery practice, **Replay** | Banker's basics |
| 2 | **Administrator** | 3 levels, scoring, no hints. A deadlock means game over | Deadlock **avoidance** |
| 3 | **Detective** | A frozen system: find the deadlocked apps, then choose the cheapest victims | Deadlock **detection + recovery** |
| 4 | **Prevention** | Every app requests everything at once, so a deadlock is impossible | Deadlock **prevention** (Hold and Wait) |
| 5 | **Benchmark** | Greedy vs Banker's autopilot on the same workload, with replay | Policy comparison |
| 6 | **Process Mode** | The same game with **real processes**: fork, execve, pipe, shared memory, named semaphores, zombies | Processes + IPC |
| 7 | **Banker's Solver** | Type any exam question and watch the full solution step by step | Banker's Algorithm |
| 8 | **How it works** | Every concept explained | - |

### The five "wow" features
1. **Banker's Solver**: up to 10 processes × 6 resource types. It accepts *Available* or *Total* instances and an optional "can request X of Pi be granted?" check. It shows the Need matrix and every step of the safety algorithm (Work, Finish, safe sequence).
2. **Live Resource Allocation Graph**: apps, resources and request/allocation arrows. The edges of the circular wait turn **red** (key `G` in the terminal, always visible in the GUI).
3. **Replay + Undo**: after a round, step through every decision. The replay stops at the exact approval that made the system UNSAFE. In Tutorial and Process mode, **Undo** takes the last grant back (resource preemption).
4. **Process Mode**: applications become real processes (see section 5).
5. **Qt GUI**: the whole game in a real window.

### System states
| Colour | State | Meaning |
|--------|-------|---------|
| Green | SAFE | A safe sequence exists, so every application can finish |
| Yellow | UNSAFE | No safe sequence. A deadlock is **possible, not certain** |
| Red | DEADLOCK | A circular wait has actually formed |

### Controls (terminal)
| Key | Action |
|-----|--------|
| Up / Down | select a pending request |
| A / D | approve / deny |
| U | undo the last approval (Tutorial, Process mode) |
| G | Resource Allocation Graph on/off |
| H | hints on/off |
| P | pause |
| 0-4 | terminate a deadlocked app (recovery) / mark an app (Detective) |
| R | replay (on the results screens) |
| Q | quit to the menu |

The GUI has the same keyboard shortcuts plus buttons.

### Scoring (Administrator)
+10 approve SAFE · +5 deny UNSAFE · -5 deny SAFE · -1/s for a SAFE request left waiting · -20 approve UNSAFE · deadlock = game over · +50 per level cleared.

---

## 4. OS concepts and where they are

| Lab | Concept | Where |
|-----|---------|-------|
| Week 2 | Shell input, variables, environment variables, conditionals | `scripts/run.sh` (DD_PLAYER, DD_SPEED) |
| Week 3 | `fork()` of several children, passing data (pipe, argv, shared memory) | `src/process_group.cpp` |
| Week 4 | Zombie processes, `waitpid()`, wait for any child, `kill()`, orphan detection | `ProcessGroup::poll/stopAll/killAndRespawn`, `simSleep()` |
| Week 5 | `execve()` with arguments and explicit environment variables | `ProcessGroup::spawn()`, `childMain()` |
| Week 7, 9 | Threads, argument struct, `pthread_self()`, `pthread_exit()`, `pthread_join()` | `src/app_thread.cpp`, `src/engine.cpp` |
| Week 10 | Thread attributes: joinable, 256 KB stack, SCHED_RR, priority | `startAppThread()` |
| Week 11 | Semaphores: unnamed (threads) and **named** `sem_open` (processes) | `src/resource_manager.cpp` |
| Week 12 | Mutex; **process-shared robust** mutex in shared memory | `ResourceManager::initMutex()` |
| Week 13 | Banker's safety and request algorithms (avoidance) | `src/banker.cpp`, `src/solver.cpp` |
| Week 13 | Deadlock detection, Resource Allocation Graph | `detectDeadlock()`, `src/rag.cpp` |
| Week 13 | Recovery: victim selection, termination, rollback, preemption (undo) | `optimalVictims()`, `killL()`, `undoGrantL()` |
| Week 13 | Prevention: break Hold and Wait | Prevention mode |

## 5. How Process Mode works

```
parent (administrator)                       child (application)
shm_open + mmap  -> shared tables
sem_open         -> one named semaphore per app
pipe()           -> messages back to the parent
fork()  ─────────────────────────────────►  execve("deadlock_defuser", "--child id seed speed ...",
                                                    envp = DD_SHM=/dd_shm_...)
                                             shm_open + mmap (attach), runApp()
                                             write(pipe, "finished ...") ; exit(jobs)
/proc/<pid>/stat == 'Z'  -> shown as ZOMBIE
waitpid()                -> REAPED, exit status = jobs done
kill(pid, SIGKILL)       -> recovery, then fork a replacement
```
Try `ps -ef --forest | grep deadlock` and `ls /dev/shm` in a second terminal while it runs.

---

## 6. Project structure

```
DeadlockDefuser/
├── Makefile, CMakeLists.txt, README.md
├── scripts/run.sh               launcher (input, env variables, conditions)
├── include/  src/               shared engine + terminal version
│   ├── banker.*                 Banker's, detection, optimal victims
│   ├── solver.*                 step-by-step solver for any question size
│   ├── resource_manager.*       shared tables, mutex, semaphores, shared memory
│   ├── app_thread.*             life of one application (thread or process)
│   ├── process_group.*          fork / execve / pipe / zombies / waitpid
│   ├── engine.*                 game logic, scoring, undo, history for replay
│   ├── rag.*                    Resource Allocation Graph model
│   ├── detective.*              detection puzzles
│   └── ui.*, tui_*.cpp, main.cpp  terminal screens
├── gui/                         Qt window version (uses the same engine)
└── tests/test_banker.cpp        unit tests (Silberschatz textbook examples)
```

## 7. Suggested work division (3 members)

| Member | Part |
|--------|------|
| Member 1 | `banker`, `solver`, `detective`, `rag`: algorithms + unit tests + Banker's Solver |
| Member 2 | `resource_manager`, `app_thread`, `process_group`: threads, processes, mutex, semaphores, shared memory |
| Member 3 | `engine`, terminal screens and Qt GUI, `run.sh`: modes, scoring, replay, graph, integration |

## 8. Viva points

1. **Unsafe is not deadlock.** The game shows yellow first, and red only for a real circular wait.
2. **The Banker's Algorithm is avoidance**, not prevention.
3. **Banker's uses MAX claims; detection uses CURRENT requests.**
4. **The applications are real threads, or real processes in Process Mode.**
5. **Benchmark:** Greedy keeps resources busier but deadlocks. Banker's makes apps wait a bit longer but never deadlocks.
6. **Undo = resource preemption** (one of the three recovery methods).
