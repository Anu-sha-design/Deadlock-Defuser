// =====================================================================
//  game_page.cpp - live round: tables, pending requests, buttons, graph
// =====================================================================
#include "game_page.h"
#include "rag_widget.h"
#include "theme.h"

#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>

static QString vq(const Vec& v) { return QString::fromStdString("(" + vecStr(v) + ")"); }

static QPushButton* button(const QString& text, const char* objName, QWidget* parent) {
    auto* b = new QPushButton(text, parent);
    if (objName) b->setObjectName(objName);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

GamePage::GamePage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 12);
    root->setSpacing(8);

    // ---- header ----
    auto* head = new QHBoxLayout;
    modeLbl_ = new QLabel;
    modeLbl_->setStyleSheet("font-size: 20px; font-weight: 800; color: #4fc3f7;");
    infoLbl_ = new QLabel;
    infoLbl_->setStyleSheet("color: #8a90a2; font-size: 13px;");
    infoLbl_->setWordWrap(true);                 // long status line may wrap on small screens
    infoLbl_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    head->addWidget(modeLbl_);
    head->addStretch();
    head->addWidget(infoLbl_, 1);
    root->addLayout(head);

    banner_ = new QLabel;
    banner_->setAlignment(Qt::AlignCenter);
    banner_->setMinimumHeight(40);
    banner_->setWordWrap(true);
    root->addWidget(banner_);
    seqLbl_ = new QLabel;
    seqLbl_->setStyleSheet("font-weight: 700;");
    seqLbl_->setWordWrap(true);
    root->addWidget(seqLbl_);

    auto* split = new QSplitter(Qt::Horizontal);
    root->addWidget(split, 1);

    // ================= left column =================
    auto* left = new QWidget;
    auto* lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 0, 0);

    auto* resBox = new QGroupBox("System resources (shared table protected by a mutex)");
    auto* rg = new QGridLayout(resBox);
    for (int j = 0; j < NRES; ++j) {
        auto* name = new QLabel(RES_LONG[j]);
        name->setMinimumWidth(110);
        bars_[j] = new QProgressBar;
        bars_[j]->setTextVisible(true);
        barText_[j] = new QLabel;
        barText_[j]->setMinimumWidth(150);
        rg->addWidget(name, j, 0);
        rg->addWidget(bars_[j], j, 1);
        rg->addWidget(barText_[j], j, 2);
    }
    lv->addWidget(resBox);

    auto* appBox = new QGroupBox("Applications");
    auto* av = new QVBoxLayout(appBox);
    apps_ = new QTableWidget(0, 8);
    apps_->setHorizontalHeaderLabels({"ID", "Application", "Thread / Process", "State", "Allocation",
                                      "Max", "Need", "Jobs"});
    apps_->verticalHeader()->setVisible(false);
    apps_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    apps_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);   // State gets the rest
    apps_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    apps_->setSelectionBehavior(QAbstractItemView::SelectRows);
    apps_->setSelectionMode(QAbstractItemView::SingleSelection);
    apps_->setMinimumHeight(140);
    av->addWidget(apps_);
    lv->addWidget(appBox);

    auto* penBox = new QGroupBox;
    auto* pv = new QVBoxLayout(penBox);
    pendingTitle_ = new QLabel;
    pendingTitle_->setStyleSheet("font-weight: 800;");
    pv->addWidget(pendingTitle_);
    pending_ = new QListWidget;
    pending_->setMinimumHeight(80);
    pv->addWidget(pending_);
    auto* btns = new QHBoxLayout;
    approveBtn_ = button("Approve [A]", "approve", this);
    denyBtn_ = button("Deny [D]", "deny", this);
    undoBtn_ = button("Undo [U]", nullptr, this);
    killBtn_ = button("Terminate [0-4]", "deny", this);
    pauseBtn_ = button("Pause [P]", nullptr, this);
    hintBtn_ = button("Hints [H]", nullptr, this);
    quitBtn_ = button("Quit", nullptr, this);
    for (auto* b : {approveBtn_, denyBtn_, undoBtn_, killBtn_}) btns->addWidget(b);
    btns->addStretch();
    pv->addLayout(btns);
    // round controls live in the header, so the window also fits small screens
    for (auto* b : {pauseBtn_, hintBtn_, quitBtn_}) head->addWidget(b);
    lv->addWidget(penBox, 1);

    feedback_ = new QLabel;
    feedback_->setWordWrap(true);
    feedback_->setMinimumHeight(24);
    feedback_->setStyleSheet("font-weight: 700; font-size: 14px;");
    lv->addWidget(feedback_);
    split->addWidget(left);

    // ================= right column =================
    auto* right = new QWidget;
    auto* rv = new QVBoxLayout(right);
    rv->setContentsMargins(0, 0, 0, 0);
    rag_ = new RagWidget;
    rv->addWidget(rag_, 3);
    auto* logBox = new QGroupBox("Event log");
    auto* lgv = new QVBoxLayout(logBox);
    log_ = new QPlainTextEdit;
    log_->setReadOnly(true);
    log_->setLineWrapMode(QPlainTextEdit::NoWrap);
    lgv->addWidget(log_);
    rv->addWidget(logBox, 2);
    split->addWidget(right);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);

    // ---- actions ----
    connect(approveBtn_, &QPushButton::clicked, this, [this] { engine_.approve(); tick(); });
    connect(denyBtn_, &QPushButton::clicked, this, [this] { engine_.deny(); tick(); });
    connect(undoBtn_, &QPushButton::clicked, this, [this] { engine_.undo(); tick(); });
    connect(pauseBtn_, &QPushButton::clicked, this, [this] { engine_.togglePause(); tick(); });
    connect(hintBtn_, &QPushButton::clicked, this, [this] { engine_.toggleHints(); tick(); });
    connect(killBtn_, &QPushButton::clicked, this, [this] { killSelected(); });
    connect(quitBtn_, &QPushButton::clicked, this, [this] { engine_.quit(); tick(); });
    connect(pending_, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) {
        engine_.selectApp(it->data(Qt::UserRole).toInt());
    });

    auto key = [this](const QKeySequence& k, std::function<void()> f) {
        auto* s = new QShortcut(k, this);
        s->setContext(Qt::WidgetWithChildrenShortcut);
        connect(s, &QShortcut::activated, this, [this, f] { if (timer_.isActive()) { f(); tick(); } });
    };
    key(QKeySequence("A"), [this] { engine_.approve(); });
    key(QKeySequence("D"), [this] { engine_.deny(); });
    key(QKeySequence("U"), [this] { engine_.undo(); });
    key(QKeySequence("P"), [this] { engine_.togglePause(); });
    key(QKeySequence("H"), [this] { engine_.toggleHints(); });
    key(QKeySequence(Qt::Key_Up), [this] { engine_.select(-1); });
    key(QKeySequence(Qt::Key_Down), [this] { engine_.select(+1); });
    for (int i = 0; i < MAXAPPS; ++i)
        key(QKeySequence(QString::number(i)), [this, i] { if (last_.canRecover) engine_.kill(i); });

    timer_.setInterval(100);
    connect(&timer_, &QTimer::timeout, this, [this] { tick(); });
}

GamePage::~GamePage() {
    timer_.stop();
    if (engine_.isRunning()) engine_.finish();
}

bool GamePage::startRound(const RoundSpec& spec, int* score, QString* err) {
    std::string e;
    if (!engine_.start(spec, score, &e)) {
        if (err) *err = QString::fromStdString(e);
        return false;
    }
    log_->clear();
    timer_.start();
    setFocus();
    tick();
    return true;
}

void GamePage::abortRound() {
    if (!engine_.isRunning()) return;
    timer_.stop();
    engine_.quit();
    engine_.finish();
}

void GamePage::killSelected() {
    int row = apps_->currentRow();
    if (row < 0 && !last_.dead.empty()) row = last_.dead[0];
    if (row >= 0) engine_.kill(row);
    tick();
}

void GamePage::tick() {
    if (!engine_.isRunning()) return;
    engine_.update();
    if (engine_.over()) {
        timer_.stop();
        RoundResult r = engine_.finish();
        if (onFinished) onFinished(r);
        return;
    }
    pulse_ += 0.05;
    if (pulse_ > 1) pulse_ -= 1;
    refresh(engine_.view());
}

static QTableWidgetItem* cell(const QString& t, const QColor& c = theme::text, bool bold = false) {
    auto* it = new QTableWidgetItem(t);
    it->setForeground(c);
    if (bold) { QFont f = it->font(); f.setBold(true); it->setFont(f); }
    return it;
}

void GamePage::refresh(const View& v) {
    last_ = v;
    // ---- header ----
    modeLbl_->setText(QString("%1  ·  Level %2").arg(modeName(v.mode)).arg(v.level));
    int jobs = 0, jobsT = 0;
    for (int i = 0; i < v.n; ++i) { jobs += v.apps[i].jobsDone; jobsT += v.apps[i].jobsTotal; }
    int secs = (int)v.elapsed;
    infoLbl_->setText(QString("Admin: <b>%1</b> &nbsp;&nbsp; Score: <b style='color:#f5c542'>%2</b> &nbsp;&nbsp; "
                              "Time: <b>%3:%4</b> &nbsp;&nbsp; Speed x%5 &nbsp;&nbsp; %6: <b>%7</b> &nbsp;&nbsp; "
                              "Jobs: <b>%8/%9</b> &nbsp;&nbsp; Unsafe approvals: <b>%10</b>%11")
                          .arg(policyName(v.policy)).arg(v.score)
                          .arg(secs / 60, 2, 10, QChar('0')).arg(secs % 60, 2, 10, QChar('0'))
                          .arg(v.speed, 0, 'f', 1).arg(v.processMode ? "Processes" : "Threads").arg(v.n)
                          .arg(jobs).arg(jobsT).arg(v.unsafeApprovals)
                          .arg(v.paused ? " &nbsp;&nbsp; <b style='color:#f5c542'>PAUSED</b>" : ""));

    // ---- banner ----
    int state = !v.dead.empty() ? 2 : (v.safe ? 0 : 1);
    QString bannerText = state == 0 ? "SYSTEM STATE: SAFE  —  a safe sequence exists, every application can finish"
                       : state == 1 ? "SYSTEM STATE: UNSAFE  —  no safe sequence: deadlock is POSSIBLE (not certain)"
                                    : "SYSTEM STATE: DEADLOCK  —  circular wait detected, no application can continue";
    QString bc = state == 0 ? "#1f6f4d" : state == 1 ? "#8a6d12" : "#8b2525";
    banner_->setText(bannerText);
    banner_->setStyleSheet(QString("background:%1; color:white; font-size:16px; font-weight:800; "
                                   "border-radius:8px; padding:8px;").arg(bc));
    if ((v.hints || v.policy != Policy::HUMAN) && state != 2) {
        QString s = v.safe ? "Safe sequence:  " : "Apps that can still finish:  ";
        for (size_t i = 0; i < v.seq.size(); ++i) s += (i ? "  →  P" : "P") + QString::number(v.seq[i]);
        if (v.seq.empty()) s += "(none)";
        seqLbl_->setText(s);
        seqLbl_->setStyleSheet(QString("font-weight:700; color:%1;").arg((v.safe ? theme::green : theme::yellow).name()));
    } else if (state != 2) {
        seqLbl_->setText("Calculate it yourself: is there an order in which every application can get its Need?");
        seqLbl_->setStyleSheet("color:#8a90a2;");
    } else {
        seqLbl_->setText("Recovery needed: terminate a victim (select a red row, or press its ID key 0-4).");
        seqLbl_->setStyleSheet("font-weight:700; color:#ff5c5c;");
    }

    // ---- resources ----
    for (int j = 0; j < NRES; ++j) {
        int used = v.total[j] - v.available[j];
        bars_[j]->setMaximum(std::max(1, v.total[j]));
        bars_[j]->setValue(used);
        bars_[j]->setFormat(QString("%1 / %2 in use").arg(used).arg(v.total[j]));
        barText_[j]->setText(QString("free: <b>%1</b>").arg(v.available[j]));
    }

    // ---- applications ----
    apps_->setRowCount(v.n);
    for (int i = 0; i < v.n; ++i) {
        const AppSlot& a = v.apps[i];
        bool dead = std::find(v.dead.begin(), v.dead.end(), i) != v.dead.end();
        QString st;
        QColor sc = theme::text;
        switch (a.state) {
            case AppState::IDLE: st = "IDLE"; sc = theme::blue; break;
            case AppState::WORKING: st = "WORKING"; sc = theme::green; break;
            case AppState::WAITING: st = "WAITING " + vq(a.req); sc = theme::yellow; break;
            case AppState::DENIED: st = "DENIED (retry soon)"; sc = theme::magenta; break;
            case AppState::KILLED: st = "KILLED (restarting job)"; sc = theme::red; break;
            case AppState::DONE: st = "DONE"; sc = theme::cyan; break;
        }
        if (a.zombie) { st = "ZOMBIE (exited, not reaped)"; sc = theme::magenta; }
        else if (a.reaped) { st = QString("REAPED (exit %1)").arg(a.exitStatus); sc = theme::cyan; }
        if (dead) { st = "DEADLOCKED"; sc = theme::red; }
        apps_->setItem(i, 0, cell("P" + QString::number(i), dead ? theme::red : theme::text, true));
        apps_->setItem(i, 1, cell(a.name, a.critical ? theme::magenta : theme::text, a.critical));
        apps_->setItem(i, 2, cell(a.sched, theme::dim));
        apps_->setItem(i, 3, cell(st, sc, true));
        apps_->setItem(i, 4, cell(vq(a.alloc)));
        apps_->setItem(i, 5, cell(vq(a.max), theme::dim));
        apps_->setItem(i, 6, cell(vq(sub(a.max, a.alloc))));
        apps_->setItem(i, 7, cell(QString("%1/%2").arg(a.jobsDone).arg(a.jobsTotal)));
    }

    // ---- pending requests / deadlock report ----
    // Rows are updated in place when the same requests are listed, so a
    // mouse click is never lost because the list was rebuilt underneath.
    struct Row { QString text; QColor color; int id; bool selectable; };
    std::vector<Row> rows;
    if (state == 2) {
        pendingTitle_->setText("Deadlock analysis (detection algorithm)");
        pendingTitle_->setStyleSheet("font-weight:800; color:#ff5c5c;");
        for (const auto& line : v.deadlockReport) rows.push_back({QString::fromStdString(line), theme::red, -1, false});
    } else {
        pendingTitle_->setText("Pending requests (applications blocked on their semaphore)");
        pendingTitle_->setStyleSheet("font-weight:800; color:#f5c542;");
        if (v.pending.empty()) rows.push_back({"No request is waiting for a decision.", theme::dim, -1, false});
        for (int id : v.pending) {
            const AppSlot& a = v.apps[id];
            Verdict vd = v.verdict[id];
            QString hint;
            QColor c = theme::text;
            if (vd == Verdict::INSUFFICIENT) { hint = "not enough free → must WAIT"; c = theme::blue; }
            else if (v.hints || v.policy != Policy::HUMAN) {
                hint = vd == Verdict::SAFE ? "approve → SAFE" : "approve → UNSAFE";
                c = vd == Verdict::SAFE ? theme::green : theme::yellow;
            } else if (v.starving[id]) { hint = "STARVING  −1 / s"; c = theme::red; }
            else hint = "decide: approve or deny";
            rows.push_back({QString("P%1  %2   asks %3    need left %4    waiting %5 s    %6")
                                .arg(id).arg(QString(a.name), -12).arg(vq(a.req)).arg(vq(sub(a.max, a.alloc)))
                                .arg(v.now - a.reqSince, 0, 'f', 1).arg(hint),
                            c, id, true});
        }
    }
    bool same = pending_->count() == (int)rows.size();
    for (int k = 0; same && k < (int)rows.size(); ++k)
        same = pending_->item(k)->data(Qt::UserRole).toInt() == rows[k].id;
    if (!same) {
        pending_->clear();
        for (const Row& r : rows) {
            auto* it = new QListWidgetItem;
            it->setData(Qt::UserRole, r.id);
            if (!r.selectable) it->setFlags(Qt::ItemIsEnabled);
            pending_->addItem(it);
        }
    }
    for (int k = 0; k < (int)rows.size(); ++k) {
        QListWidgetItem* it = pending_->item(k);
        if (it->text() != rows[k].text) it->setText(rows[k].text);
        it->setForeground(rows[k].color);
        if (rows[k].id >= 0 && rows[k].id == v.selId && pending_->currentRow() != k) pending_->setCurrentRow(k);
    }

    bool human = v.policy == Policy::HUMAN;
    bool learning = v.mode == Mode::TUTORIAL || v.mode == Mode::PROCESS;
    approveBtn_->setEnabled(human && state != 2 && !v.pending.empty() && !v.paused);
    denyBtn_->setEnabled(human && state != 2 && !v.pending.empty() && !v.paused);
    undoBtn_->setVisible(learning);
    undoBtn_->setEnabled(v.canUndo && !v.paused);
    killBtn_->setVisible(v.canRecover);
    hintBtn_->setVisible(v.mode == Mode::TUTORIAL || v.mode == Mode::PREVENTION || v.mode == Mode::PROCESS);
    pauseBtn_->setText(v.paused ? "Resume [P]" : "Pause [P]");

    // ---- feedback ----
    feedback_->setText(QString::fromStdString(v.feedback));
    feedback_->setStyleSheet(QString("font-weight:700; font-size:14px; color:%1;").arg(theme::tone(v.tone).name()));

    // ---- graph ----
    std::string names[MAXAPPS];
    std::array<Vec, MAXAPPS> alloc{}, req{};
    std::array<bool, MAXAPPS> done{};
    for (int i = 0; i < v.n; ++i) {
        names[i] = v.apps[i].name;
        alloc[i] = v.apps[i].alloc;
        req[i] = v.apps[i].hasReq ? v.apps[i].req : Vec{};
        done[i] = v.apps[i].state == AppState::DONE;
    }
    rag_->setModel(buildRag(v.n, names, v.total, v.available, alloc, req, done));
    rag_->setPulse(pulse_);

    // ---- log ----
    QString text;
    for (const auto& l : v.log) text += QString::fromStdString(l) + "\n";
    if (log_->toPlainText() != text) {
        log_->setPlainText(text);
        log_->verticalScrollBar()->setValue(log_->verticalScrollBar()->maximum());
    }
}
