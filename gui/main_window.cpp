// =====================================================================
//  main_window.cpp - the Qt GUI: home, modes, results, replay, help
// =====================================================================
#include "main_window.h"
#include "detective_page.h"
#include "game_page.h"
#include "replay_page.h"
#include "solver_page.h"
#include "theme.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <ctime>

enum NavIdx { NAV_HOME, NAV_TUTORIAL, NAV_ADMIN, NAV_DETECTIVE, NAV_PREVENTION, NAV_BENCH, NAV_PROCESS,
              NAV_SOLVER, NAV_HELP };

static unsigned freshSeed() { return (unsigned)time(nullptr) ^ ((unsigned)(nowSec() * 1000) * 2654435761u); }

static QString statsHtml(const RoundResult& r) {
    QString s = "<table cellpadding='4'>";
    auto row = [&](const QString& k, const QString& v) { s += "<tr><td style='color:#8a90a2'>" + k + "</td><td><b>" + v + "</b></td></tr>"; };
    row("Jobs completed", QString("%1 / %2").arg(r.jobsDone).arg(r.jobsTotal));
    row("Simulated time", QString::number(r.duration, 'f', 1) + " s");
    row("Average request wait", QString::number(r.avgWait, 'f', 2) + " s");
    row("Resource utilization", QString::number(r.utilization, 'f', 1) + " %");
    row("Unsafe approvals", QString::number(r.unsafeApprovals));
    if (r.recoveries) row("Recoveries performed", QString::number(r.recoveries));
    if (r.undos) row("Undos used", QString::number(r.undos));
    return s + "</table>";
}

static const char* INTRO_STYLE = "<style>h2{color:#4fc3f7} b{color:#f5c542} .g{color:#3ecf8e} .y{color:#f5c542} "
                                 ".r{color:#ff5c5c} li{margin:4px}</style>";

// =====================================================================
MainWindow::MainWindow() {
    setWindowTitle("Deadlock Defuser - The Resource Tycoon");
    auto* central = new QWidget;
    auto* h = new QHBoxLayout(central);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);

    // ---- sidebar ----
    auto* side = new QFrame;
    side->setObjectName("sidebar");
    side->setFixedWidth(205);
    auto* sv = new QVBoxLayout(side);
    sv->setContentsMargins(14, 18, 14, 14);
    auto* logo = new QLabel("DEADLOCK\nDEFUSER");
    logo->setObjectName("logo");
    auto* sub = new QLabel("The Resource Tycoon\nOS Lab Project · BSCS 5th Semester");
    sub->setObjectName("subtitle");
    sub->setWordWrap(true);
    sv->addWidget(logo);
    sv->addWidget(sub);
    sv->addSpacing(14);
    const char* labels[] = {"🏠  Home", "🎓  Tutorial", "🛡  Administrator", "🔍  Detective", "🚧  Prevention",
                            "📊  Benchmark", "⚙  Process Mode", "🧮  Banker's Solver", "📖  How it works"};
    for (int i = 0; i < 9; ++i) {
        auto* b = new QPushButton(labels[i]);
        b->setObjectName("nav");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        connect(b, &QPushButton::clicked, this, [this, i] { navigate(i); });
        sv->addWidget(b);
        nav_.push_back(b);
    }
    sv->addStretch();
    auto* foot = new QLabel("Threads · Processes · Mutex\nSemaphores · Banker's Algorithm\nDetection · Recovery");
    foot->setObjectName("subtitle");
    sv->addWidget(foot);
    h->addWidget(side);

    // ---- pages ----
    stack_ = new QStackedWidget;
    home_ = buildHome();
    game_ = new GamePage;
    replay_ = new ReplayPage;
    solver_ = new SolverPage;
    detective_ = new DetectivePage;
    help_ = new QTextBrowser;
    help_->setStyleSheet("font-family: sans-serif; font-size: 14px; padding: 18px;");
    help_->setHtml(QString(INTRO_STYLE) + R"(
<h2>How it works — the OS concepts inside this project</h2>
<h3>Threads (Weeks 7, 9)</h3><p>Every application is a real POSIX thread (<b>pthread_create</b>). Its parameters are packed in
one struct, it identifies itself with <b>pthread_self()</b>, ends with <b>pthread_exit()</b>, and is collected with <b>pthread_join()</b>.</p>
<h3>Thread attributes (Week 10)</h3><p>Joinable threads with a 256 KB stack. The critical application P0 asks for <b>SCHED_RR</b> priority 10.</p>
<h3>Processes (Weeks 3, 4, 5) — Process Mode</h3><p><b>fork()</b> creates the children, <b>execve()</b> loads the program with
arguments and explicit environment variables, a <b>pipe</b> carries messages to the parent, <b>waitpid()</b> reaps
<b>zombies</b>, <b>kill()</b> terminates victims, and orphans exit by themselves.</p>
<h3>Semaphores and mutex (Weeks 11, 12)</h3><p>Each application blocks on its own semaphore (<b>sem_wait</b>) until it is approved (<b>sem_post</b>).
Thread mode uses unnamed semaphores, process mode uses <b>named semaphores</b> (sem_open). One mutex protects the tables;
in process mode it lives in <b>shared memory</b> and is process-shared and robust.</p>
<h3>Deadlock avoidance — Banker's Algorithm (Week 13)</h3><p>A request is granted only if a safe sequence still exists.
The <b>Banker's Solver</b> solves any exam question step by step.</p>
<h3>Deadlock detection and recovery (Week 13)</h3><p>Detection uses the <b>current requests</b>. The Resource Allocation Graph shows the circular
wait in <span class='r'>red</span>. Recovery terminates a victim and rolls it back.</p>
<h3>Deadlock prevention</h3><p>Prevention mode breaks <b>Hold and Wait</b>: every application must request everything at once.</p>
<h3>Undo and Replay</h3><p><b>Undo</b> takes a grant back (resource preemption). <b>Replay</b> shows every decision and stops at the approval
that first made the system unsafe.</p>
<h3>Safe vs Unsafe vs Deadlock</h3><ul><li class='g'>SAFE: guaranteed that every application can finish</li>
<li class='y'>UNSAFE: no guarantee — a deadlock is possible, not certain</li><li class='r'>DEADLOCK: it has actually happened</li></ul>)");
    for (QWidget* w : {home_, (QWidget*)game_, (QWidget*)replay_, (QWidget*)solver_, (QWidget*)detective_, (QWidget*)help_})
        stack_->addWidget(w);
    h->addWidget(stack_, 1);
    setCentralWidget(central);

    game_->onFinished = [this](const RoundResult& r) { roundFinished(r); };
    detective_->onDone = [this] { goHome(); };
    goHome();
}

MainWindow::~MainWindow() {
    game_->abortRound();
}

QWidget* MainWindow::buildHome() {
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    v->setContentsMargins(40, 30, 40, 30);
    auto* t = new QLabel("DEADLOCK DEFUSER");
    t->setStyleSheet("font-size: 40px; font-weight: 900; color: #ff5c5c; letter-spacing: 2px;");
    auto* s = new QLabel("A gamified simulator for deadlock avoidance, detection & recovery — "
                         "Banker's Algorithm, POSIX threads and real processes.");
    s->setStyleSheet("font-size: 15px; color: #f5c542;");
    s->setWordWrap(true);
    v->addWidget(t);
    v->addWidget(s);
    v->addSpacing(16);
    auto* grid = new QGridLayout;
    grid->setSpacing(14);
    struct Card { int nav; const char* title; const char* text; const char* color; };
    const Card cards[] = {
        {NAV_TUTORIAL, "🎓  Tutorial", "Learn with hints, the safe sequence, UNDO and recovery practice.", "#3ecf8e"},
        {NAV_ADMIN, "🛡  Administrator", "The main game: 3 levels, scoring, no hints. Deadlock = game over.", "#4fc3f7"},
        {NAV_DETECTIVE, "🔍  Detective", "A frozen system: find the deadlocked apps and choose the cheapest victims.", "#ff9e64"},
        {NAV_PREVENTION, "🚧  Prevention", "Break Hold-and-Wait so that a deadlock becomes impossible.", "#c792ea"},
        {NAV_BENCH, "📊  Benchmark", "Greedy vs Banker's autopilot on the same workload — who deadlocks?", "#f5c542"},
        {NAV_PROCESS, "⚙  Process Mode", "Apps become real processes: fork, execve, pipe, shared memory, zombies.", "#7aa2f7"},
        {NAV_SOLVER, "🧮  Banker's Solver", "Type any exam question and watch the full solution step by step.", "#3ecf8e"},
        {NAV_HELP, "📖  How it works", "Every OS concept used in the project, lab by lab.", "#8a90a2"},
    };
    int k = 0;
    for (const Card& c : cards) {
        auto* b = new QPushButton;
        b->setCursor(Qt::PointingHandCursor);
        b->setMinimumHeight(110);
        b->setStyleSheet(QString("QPushButton { background:#20222b; border:1px solid #2a2d38; border-left:5px solid %1; "
                                 "border-radius:12px; text-align:left; padding:14px; }"
                                 "QPushButton:hover { background:#272a35; border-color:%1; }").arg(c.color));
        auto* bl = new QVBoxLayout(b);
        auto* tt = new QLabel(c.title);
        tt->setStyleSheet(QString("background:transparent; font-size:18px; font-weight:800; color:%1;").arg(c.color));
        auto* tx = new QLabel(c.text);
        tx->setWordWrap(true);
        tx->setStyleSheet("background:transparent; color:#c8ccd6; font-size:13px;");
        tt->setAttribute(Qt::WA_TransparentForMouseEvents);
        tx->setAttribute(Qt::WA_TransparentForMouseEvents);
        bl->addWidget(tt);
        bl->addWidget(tx);
        int nav = c.nav;
        connect(b, &QPushButton::clicked, this, [this, nav] { navigate(nav); });
        grid->addWidget(b, k / 2, k % 2);
        ++k;
    }
    v->addLayout(grid);
    v->addStretch();
    auto* legend = new QLabel("<span style='color:#3ecf8e'>■ SAFE</span> — every application can finish &nbsp;&nbsp;&nbsp; "
                              "<span style='color:#f5c542'>■ UNSAFE</span> — deadlock possible, not certain &nbsp;&nbsp;&nbsp; "
                              "<span style='color:#ff5c5c'>■ DEADLOCK</span> — circular wait has happened");
    legend->setStyleSheet("font-size: 14px;");
    legend->setWordWrap(true);
    v->addWidget(legend);
    return w;
}

void MainWindow::goHome() {
    for (size_t i = 0; i < nav_.size(); ++i) nav_[i]->setChecked(i == NAV_HOME);
    stack_->setCurrentWidget(home_);
}

bool MainWindow::confirmLeaveRound() {
    if (!game_->running()) return true;
    auto ans = QMessageBox::question(this, "Leave the round?", "A round is running. Stop it and leave?");
    if (ans != QMessageBox::Yes) return false;
    game_->onFinished = nullptr;
    game_->abortRound();
    game_->onFinished = [this](const RoundResult& r) { roundFinished(r); };
    return true;
}

void MainWindow::navigate(int idx) {
    if (!confirmLeaveRound()) {
        for (size_t i = 0; i < nav_.size(); ++i) nav_[i]->setChecked(stack_->currentWidget() == game_ && (int)i == (int)s_.mode + 1);
        return;
    }
    for (size_t i = 0; i < nav_.size(); ++i) nav_[i]->setChecked((int)i == idx);
    switch (idx) {
        case NAV_HOME: goHome(); return;
        case NAV_SOLVER: stack_->setCurrentWidget(solver_); return;
        case NAV_HELP: stack_->setCurrentWidget(help_); return;
        case NAV_DETECTIVE:
            if (!intro("Detective Mode", "<h2>Deadlock detection &amp; recovery</h2><p>The system is already frozen. You get a "
                       "snapshot of the tables. Detection uses the <b>current requests</b> (not the Max claims).</p>"
                       "<ol><li><b>Step 1:</b> tick every deadlocked application (+10 per correct app). The graph hides the "
                       "answer until you submit.</li><li><b>Step 2:</b> choose the victim(s). Free the system losing as few "
                       "resource instances as possible (+50 optimal, +25 solved).</li></ol><p>3 cases.</p>")) { goHome(); return; }
            detective_->startCases();
            stack_->setCurrentWidget(detective_);
            return;
        default: break;
    }

    s_ = Session{};
    s_.seed = freshSeed();
    RoundSpec spec;
    if (idx == NAV_TUTORIAL) {
        if (!intro("Tutorial", "<h2>You are the OS Resource Administrator</h2><p>Three applications (real POSIX threads) need "
                   "Memory, CPU cores and GPU units. Each declares its <b>Max</b> claim, then asks step by step. Every request "
                   "blocks the application on a semaphore until <b>you</b> decide.</p><ul><li class='g'>SAFE: a safe sequence exists</li>"
                   "<li class='y'>UNSAFE: deadlock possible, not certain</li><li class='r'>DEADLOCK: circular wait — terminate a victim</li></ul>"
                   "<p>Hints are on. <b>Undo</b> takes your last approval back. The graph on the right shows who holds and who waits. "
                   "At the end you can <b>replay</b> every decision.</p><p>Keys: <b>A</b> approve, <b>D</b> deny, <b>U</b> undo, "
                   "<b>H</b> hints, <b>P</b> pause, <b>0-4</b> terminate a deadlocked app.</p>")) { goHome(); return; }
        s_.mode = Mode::TUTORIAL;
        spec.mode = Mode::TUTORIAL;
        spec.cfg = LevelConfig{3, {8, 5, 6}, 1, 0.7, s_.seed};
        spec.hints = true;
        startRound(spec);
    } else if (idx == NAV_ADMIN) {
        if (!intro("Administrator Mode", "<h2>3 levels — no hints</h2><table cellpadding='3'>"
                   "<tr><td class='g'>+10</td><td>approve a SAFE request</td></tr><tr><td class='g'>+5</td><td>deny an UNSAFE request</td></tr>"
                   "<tr><td class='y'>−5</td><td>deny a SAFE request (too careful)</td></tr><tr><td class='y'>−1/s</td><td>a SAFE request left waiting (starvation)</td></tr>"
                   "<tr><td class='r'>−20</td><td>approve an UNSAFE request</td></tr><tr><td class='r'>GAME OVER</td><td>a real deadlock</td></tr>"
                   "<tr><td class='g'>+50</td><td>every level cleared</td></tr></table><p>An UNSAFE state is a warning, not a loss.</p>")) { goHome(); return; }
        s_.mode = Mode::ADMIN;
        startAdminLevel(1);
    } else if (idx == NAV_PREVENTION) {
        if (!intro("Prevention Mode", "<h2>Break a Coffman condition</h2><p>Deadlock needs all four: mutual exclusion, "
                   "<b>hold and wait</b>, no preemption, circular wait.</p><p>Here every application must request its <b>whole</b> "
                   "claim in one request, so <b>Hold and Wait</b> is broken.</p><p class='g'>Result: a deadlock is impossible.</p>"
                   "<p class='y'>Cost: resources sit idle more often (lower utilization, longer waits).</p>")) { goHome(); return; }
        s_.mode = Mode::PREVENTION;
        spec.mode = Mode::PREVENTION;
        spec.cfg = LevelConfig{4, {10, 6, 8}, 2, 1.2, s_.seed};
        spec.hints = true;
        startRound(spec);
    } else if (idx == NAV_BENCH) {
        if (!intro("Benchmark Mode", "<h2>Greedy vs Banker's</h2><p><b>GREEDY</b> approves everything that fits in Available. "
                   "<b>BANKER'S</b> approves a request only if the system stays SAFE.</p><p>Both run the same two workloads "
                   "(5 threads, 2 jobs each, speed ×3). Afterwards you can replay any round.</p>")) { goHome(); return; }
        s_.mode = Mode::BENCHMARK;
        startBenchmarkRound();
    } else if (idx == NAV_PROCESS) {
        if (!intro("Process Mode", "<h2>The same game with real PROCESSES</h2><ol>"
                   "<li>The tables live in <b>shared memory</b> (shm_open + mmap), one <b>named semaphore</b> per application.</li>"
                   "<li><b>fork()</b> creates a child per application; <b>execve()</b> reloads this program with arguments and "
                   "explicit environment variables.</li><li>Children report through a <b>pipe</b>.</li>"
                   "<li>The mutex is <b>process-shared</b> and <b>robust</b>.</li><li>An exited child is a <b>ZOMBIE</b> until "
                   "the parent calls <b>waitpid()</b> — watch the State column.</li><li>Recovery sends a real <b>SIGKILL</b> "
                   "and forks a replacement.</li></ol><p>Tip: run <b>ps -ef --forest</b> in a terminal to see the processes.</p>")) { goHome(); return; }
        s_.mode = Mode::PROCESS;
        spec.mode = Mode::PROCESS;
        spec.cfg = LevelConfig{4, {10, 6, 8}, 1, 0.9, s_.seed};
        spec.hints = true;
        startRound(spec);
    }
}

bool MainWindow::intro(const QString& title, const QString& html) {
    QDialog d(this);
    d.setWindowTitle(title);
    d.resize(700, 520);
    auto* v = new QVBoxLayout(&d);
    auto* tb = new QTextBrowser;
    tb->setStyleSheet("font-family: sans-serif; font-size: 14px; padding: 10px;");
    tb->setHtml(QString(INTRO_STYLE) + html);
    v->addWidget(tb);
    auto* bb = new QDialogButtonBox;
    auto* start = bb->addButton("Start", QDialogButtonBox::AcceptRole);
    start->setObjectName("primary");
    bb->addButton("Cancel", QDialogButtonBox::RejectRole);
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    v->addWidget(bb);
    return d.exec() == QDialog::Accepted;
}

int MainWindow::resultDialog(const QString& title, const QString& html, const QString& contText, bool replay) {
    QDialog d(this);
    d.setWindowTitle(title);
    d.resize(720, 540);
    auto* v = new QVBoxLayout(&d);
    auto* tb = new QTextBrowser;
    tb->setStyleSheet("font-family: sans-serif; font-size: 14px; padding: 10px;");
    tb->setHtml(QString(INTRO_STYLE) + html);
    v->addWidget(tb);
    auto* row = new QHBoxLayout;
    int code = 1;
    if (replay) {
        auto* rb = new QPushButton("⏪  Watch the replay");
        connect(rb, &QPushButton::clicked, &d, [&] { code = 2; d.accept(); });
        row->addWidget(rb);
    }
    row->addStretch();
    auto* cb = new QPushButton(contText);
    cb->setObjectName("primary");
    connect(cb, &QPushButton::clicked, &d, [&] { code = 1; d.accept(); });
    row->addWidget(cb);
    v->addLayout(row);
    d.exec();
    return code;
}

void MainWindow::presentResult(const QString& title, const QString& html, const RoundResult& r,
                               std::function<void()> onContinue, const QString& contText) {
    int code = resultDialog(title, html, contText, !r.history.empty());
    if (code == 2) {
        showReplay(r, title, [=] { presentResult(title, html, r, onContinue, contText); });
    } else {
        onContinue();
    }
}

void MainWindow::showReplay(const RoundResult& r, const QString& title, std::function<void()> back) {
    replay_->load(r, title, back);
    stack_->setCurrentWidget(replay_);
}

void MainWindow::startRound(const RoundSpec& spec) {
    QString err;
    stack_->setCurrentWidget(game_);
    if (!game_->startRound(spec, &s_.score, &err)) {
        QMessageBox::critical(this, "Could not start", "The round could not start:\n" + err);
        goHome();
    }
}

void MainWindow::startAdminLevel(int level) {
    static const LevelConfig levels[3] = {
        {3, {8, 5, 6}, 2, 1.0, 0}, {4, {10, 6, 8}, 2, 1.2, 0}, {5, {12, 7, 9}, 2, 1.4, 0}};
    s_.level = level;
    RoundSpec spec;
    spec.mode = Mode::ADMIN;
    spec.cfg = levels[level - 1];
    spec.cfg.seed = freshSeed() + level;
    spec.level = level;
    QMessageBox::information(this, QString("Level %1").arg(level),
                             QString("Level %1\n\nApplications: %2\nResources (MEM CPU GPU): (%3)\nJobs each: %4\n\nGet ready!")
                                 .arg(level).arg(spec.cfg.n).arg(QString::fromStdString(vecStr(spec.cfg.total))).arg(spec.cfg.jobs));
    startRound(spec);
}

void MainWindow::startBenchmarkRound() {
    int k = s_.benchIndex;               // 0..3: workload = k/2, policy alternates
    RoundSpec spec;
    spec.mode = Mode::BENCHMARK;
    spec.policy = (k % 2 == 0) ? Policy::GREEDY : Policy::BANKER;
    spec.cfg = LevelConfig{5, {12, 7, 9}, 2, 3.0, s_.seed + (unsigned)(k / 2) * 977u};
    spec.level = k / 2 + 1;
    spec.hints = true;
    spec.timeLimit = 60;
    startRound(spec);
}

void MainWindow::roundFinished(const RoundResult& r) {
    switch (s_.mode) {
        case Mode::TUTORIAL:
        case Mode::PREVENTION:
        case Mode::PROCESS: {
            if (r.aborted) { goHome(); return; }
            QString title = s_.mode == Mode::TUTORIAL ? "Tutorial complete" : s_.mode == Mode::PROCESS ? "Process Mode complete"
                                                                                                         : "Prevention results";
            QString html = "<h2>" + title + "</h2>";
            if (s_.mode == Mode::PREVENTION)
                html += "<p class='g'>No deadlock was possible: Hold-and-Wait was broken.</p>";
            else if (s_.mode == Mode::PROCESS)
                html += "<p class='g'>Every child process finished and was reaped by the parent with waitpid().</p>";
            else
                html += "<p class='g'>Every application finished its work.</p>";
            html += statsHtml(r) + QString("<p>Score: <b>%1</b></p>").arg(s_.score);
            if (s_.mode == Mode::PREVENTION)
                html += "<h3>Prevention vs Avoidance</h3><p>Prevention changes the rules so deadlock can never happen (simple, "
                        "wasteful). Avoidance keeps the rules but checks every request with the Banker's Algorithm.</p>";
            if (s_.mode == Mode::PROCESS)
                html += "<h3>Threads vs Processes</h3><p>Threads share memory automatically and are cheap; processes need "
                        "shm_open/mmap and named semaphores to share, cost more, but a crash stays inside one process.</p>";
            presentResult(title, html, r, [this] { goHome(); }, "Back to menu");
            return;
        }
        case Mode::ADMIN: {
            if (r.aborted) { goHome(); return; }
            if (r.deadlock) {
                QString html = "<h2 style='color:#ff5c5c'>GAME OVER — DEADLOCK</h2><p class='y'>A circular wait has formed. "
                               "No application can ever continue.</p><h3>Who is waiting for whom</h3><ul>";
                for (const auto& l : r.deadlockReport) html += "<li class='r'>" + QString::fromStdString(l).toHtmlEscaped() + "</li>";
                html += QString("</ul><p>You approved <b>%1</b> UNSAFE request(s). An unsafe state does not always lead to "
                                "deadlock, but this time it did.</p>").arg(r.unsafeApprovals);
                if (r.firstUnsafe >= 0) html += "<p class='y'><b>Watch the replay</b>: it stops at the exact approval that started it.</p>";
                html += QString("<h3>Final score: %1</h3>").arg(s_.score);
                presentResult("Game over", html, r, [this] { goHome(); }, "Back to menu");
                return;
            }
            s_.score += 50;
            if (s_.level < 3) {
                QString html = QString("<h2 class='g'>Level %1 cleared! +50 bonus</h2>").arg(s_.level) + statsHtml(r) +
                               QString("<p>Score so far: <b>%1</b></p>").arg(s_.score);
                int next = s_.level + 1;
                presentResult("Level complete", html, r, [this, next] { startAdminLevel(next); },
                              QString("Start level %1").arg(next));
            } else {
                QString html = QString("<h2 class='g'>YOU WIN!</h2><p>All three levels cleared without a single deadlock — "
                                       "exactly what the Banker's Algorithm does inside a real OS.</p>") + statsHtml(r) +
                               QString("<h3>Final score: %1</h3>").arg(s_.score);
                presentResult("You win", html, r, [this] { goHome(); }, "Back to menu");
            }
            return;
        }
        case Mode::BENCHMARK: {
            s_.bench.push_back({s_.benchIndex / 2 + 1, (s_.benchIndex % 2 == 0) ? Policy::GREEDY : Policy::BANKER, r});
            if (r.aborted && s_.benchIndex == 0 && r.history.size() <= 1) { goHome(); return; }
            s_.benchIndex++;
            if (s_.benchIndex < 4) startBenchmarkRound();
            else benchmarkSummary();
            return;
        }
        default:
            goHome();
    }
}

void MainWindow::benchmarkSummary() {
    QDialog d(this);
    d.setWindowTitle("Benchmark results");
    d.resize(860, 480);
    auto* v = new QVBoxLayout(&d);
    QString html = QString(INTRO_STYLE) + "<h2>Benchmark results</h2><table cellpadding='6' cellspacing='0' border='0'>"
                   "<tr style='color:#8a90a2'><th>#</th><th>Workload</th><th>Policy</th><th>Outcome</th><th>Jobs</th>"
                   "<th>Avg wait</th><th>Utilization</th><th>Unsafe</th></tr>";
    for (size_t k = 0; k < s_.bench.size(); ++k) {
        const RoundResult& r = s_.bench[k].r;
        QString out = r.deadlock ? "<b style='color:#ff5c5c'>DEADLOCK</b>" : r.completed ? "<b style='color:#3ecf8e'>completed</b>"
                    : r.timeLimit ? "time limit" : "skipped";
        html += QString("<tr><td>%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5/%6</td><td>%7 s</td><td>%8 %</td><td>%9</td></tr>")
                    .arg(k + 1).arg(s_.bench[k].workload).arg(policyName(s_.bench[k].policy)).arg(out)
                    .arg(r.jobsDone).arg(r.jobsTotal).arg(r.avgWait, 0, 'f', 2).arg(r.utilization, 0, 'f', 1).arg(r.unsafeApprovals);
    }
    html += "</table><p>GREEDY keeps resources busier but can walk straight into a deadlock. BANKER'S may make applications "
            "wait a little longer, but it <b>never</b> deadlocks, because it only moves from one SAFE state to another.</p>";
    auto* tb = new QTextBrowser;
    tb->setStyleSheet("font-family: sans-serif; font-size: 14px; padding: 10px;");
    tb->setHtml(html);
    v->addWidget(tb);
    auto* row = new QHBoxLayout;
    int chosen = -1;
    for (size_t k = 0; k < s_.bench.size(); ++k) {
        auto* b = new QPushButton(QString("⏪ Replay #%1").arg(k + 1));
        connect(b, &QPushButton::clicked, &d, [&, k] { chosen = (int)k; d.accept(); });
        row->addWidget(b);
    }
    row->addStretch();
    auto* close = new QPushButton("Back to menu");
    close->setObjectName("primary");
    connect(close, &QPushButton::clicked, &d, [&] { chosen = -1; d.accept(); });
    row->addWidget(close);
    v->addLayout(row);
    d.exec();
    if (chosen >= 0) {
        const BenchRow& b = s_.bench[chosen];
        showReplay(b.r, QString("%1, workload %2").arg(policyName(b.policy)).arg(b.workload), [this] { benchmarkSummary(); });
    } else {
        goHome();
    }
}
