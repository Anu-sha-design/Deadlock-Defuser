// =====================================================================
//  Deadlock Defuser: The Resource Tycoon  (terminal version)
//  A gamified simulator for deadlock avoidance, detection and recovery
//  using the Banker's Algorithm, POSIX threads and processes.
//
//  Operating Systems Lab - BSCS 5th Semester
// =====================================================================
#include "process_group.h"
#include "tui.h"
#include "ui.h"
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <string>

static void onSignal(int) {
    uiShutdown();
    std::_Exit(0);
}

int main(int argc, char** argv) {
    // An application process started by fork() + execve() in PROCESS MODE
    if (argc > 1 && std::strcmp(argv[1], "--child") == 0) return childMain(argc, argv);

    signal(SIGINT, onSignal);
    signal(SIGTERM, onSignal);
    cleanupStaleIpc();

    // Environment variables (set by scripts/run.sh, all optional)
    //   DD_PLAYER  name shown on the menu
    //   DD_SPEED   global speed multiplier, e.g. 0.8 = slower, 1.5 = faster
    const char* player = std::getenv("DD_PLAYER");
    const char* speed = std::getenv("DD_SPEED");
    std::string footer = "OS Lab Project - BSCS 5th Semester";
    if (player && *player) footer += "   |   Administrator: " + std::string(player);
    if (speed && *speed) footer += "   |   Speed x" + std::string(speed);

    uiInit();
    setFooter(footer);
    const std::vector<std::string> items = {
        "1. Tutorial Mode        - learn with hints + undo",
        "2. Administrator Mode   - the main game (3 levels)",
        "3. Detective Mode       - find & fix a deadlock",
        "4. Prevention Mode      - break Hold-and-Wait",
        "5. Benchmark Mode       - Greedy vs Banker's",
        "6. Process Mode         - fork + exec + shared memory",
        "7. Banker's Solver      - solve any exam question",
        "8. How it works         - OS concepts used",
        "9. Exit",
    };
    const std::vector<std::string> hints = {
        "Hints, safe sequence, UNDO, graph [G], recovery practice and REPLAY",
        "No hints, scoring, deadlock = game over. Deadlock AVOIDANCE",
        "Snapshot of a frozen system. Deadlock DETECTION + RECOVERY",
        "Apps must request everything at once. Deadlock PREVENTION",
        "Two autopilots run the same workload: who deadlocks? (with replay)",
        "Apps become real processes: pipe, named semaphores, zombies, waitpid",
        "Type Allocation / Max / Available and watch the solution step by step",
        "Threads, processes, attributes, mutex, semaphores, avoidance, detection",
        "Shut down the simulator",
    };
    while (true) {
        int c = menu("DEADLOCK DEFUSER : The Resource Tycoon",
                     "A gamified simulator for deadlock avoidance, detection & recovery", items, hints);
        if (c == 0) runTutorial();
        else if (c == 1) runAdministrator();
        else if (c == 2) runDetective();
        else if (c == 3) runPrevention();
        else if (c == 4) runBenchmark();
        else if (c == 5) runProcessMode();
        else if (c == 6) runSolver();
        else if (c == 7) showHelp();
        else break;
    }
    uiShutdown();
    return 0;
}
