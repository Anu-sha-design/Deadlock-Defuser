// =====================================================================
//  solver_page.cpp - editable matrices on the left, animated solution
//  of the Banker's Algorithm on the right
// =====================================================================
#include "solver_page.h"
#include "theme.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

static QStringList resHeaders(int m) {
    QStringList h;
    for (int j = 0; j < m; ++j) h << QString(QChar('A' + j));
    return h;
}

static QTableWidget* matrix(int rows, int cols, bool editable) {
    auto* t = new QTableWidget(rows, cols);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    t->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    t->verticalHeader()->setDefaultSectionSize(26);
    if (!editable) t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setMinimumWidth(95);
    return t;
}

static int cellInt(QTableWidget* t, int r, int c) {
    auto* it = t->item(r, c);
    if (!it) return 0;
    bool ok = false;
    int v = it->text().trimmed().toInt(&ok);
    return ok ? v : 0;
}

static void setCell(QTableWidget* t, int r, int c, int v, const QColor& col = theme::text) {
    auto* it = t->item(r, c);
    if (!it) { it = new QTableWidgetItem; it->setTextAlignment(Qt::AlignCenter); t->setItem(r, c, it); }
    it->setText(QString::number(v));
    it->setForeground(col);
}

SolverPage::SolverPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 12);
    root->setSpacing(14);

    // ======================= QUESTION =======================
    auto* left = new QVBoxLayout;
    auto* title = new QLabel("Banker's Solver");
    title->setStyleSheet("font-size: 22px; font-weight: 800; color: #4fc3f7;");
    auto* sub = new QLabel("Type any exam question. The solver explains every step of the Banker's Algorithm.");
    sub->setStyleSheet("color: #8a90a2;");
    sub->setWordWrap(true);
    left->addWidget(title);
    left->addWidget(sub);

    auto* sizeRow = new QHBoxLayout;
    nSpin_ = new QSpinBox;
    nSpin_->setRange(1, SOLVER_MAX_P);
    mSpin_ = new QSpinBox;
    mSpin_->setRange(1, SOLVER_MAX_R);
    sizeRow->addWidget(new QLabel("Processes:"));
    sizeRow->addWidget(nSpin_);
    sizeRow->addSpacing(16);
    sizeRow->addWidget(new QLabel("Resource types:"));
    sizeRow->addWidget(mSpin_);
    sizeRow->addStretch();
    left->addLayout(sizeRow);

    auto* tables = new QHBoxLayout;
    auto mk = [&](const QString& name, QTableWidget*& t, bool editable) {
        auto* box = new QVBoxLayout;
        auto* l = new QLabel(name);
        l->setStyleSheet(editable ? "font-weight:700; color:#f5c542;" : "font-weight:700; color:#7aa2f7;");
        box->addWidget(l);
        t = matrix(5, 3, editable);
        box->addWidget(t);
        tables->addLayout(box);
    };
    mk("Allocation", alloc_, true);
    mk("Max", max_, true);
    mk("Need = Max − Allocation", need_, false);
    left->addLayout(tables, 1);

    auto* availRow = new QHBoxLayout;
    availRadio_ = new QRadioButton("Available");
    totalRadio_ = new QRadioButton("Total");
    availRadio_->setChecked(true);
    auto* grp = new QButtonGroup(this);
    grp->addButton(availRadio_);
    grp->addButton(totalRadio_);
    availRow->addWidget(new QLabel("Last row:"));
    availRow->addWidget(availRadio_);
    availRow->addWidget(totalRadio_);
    availRow->addStretch();
    left->addLayout(availRow);
    availLbl_ = new QLabel("Available");
    availLbl_->setStyleSheet("font-weight:700; color:#f5c542;");
    left->addWidget(availLbl_);
    avail_ = matrix(1, 3, true);
    avail_->setMaximumHeight(62);
    avail_->verticalHeader()->setVisible(false);
    left->addWidget(avail_);

    auto* reqRow = new QHBoxLayout;
    reqCheck_ = new QCheckBox("Check a request of");
    reqProc_ = new QComboBox;
    reqRow->addWidget(reqCheck_);
    reqRow->addWidget(reqProc_);
    reqRow->addStretch();
    left->addLayout(reqRow);
    request_ = matrix(1, 3, true);
    request_->setMaximumHeight(62);
    request_->verticalHeader()->setVisible(false);
    left->addWidget(request_);

    auto* btnRow = new QHBoxLayout;
    auto* example = new QPushButton("Textbook example");
    auto* clear = new QPushButton("Clear");
    auto* solveBtn = new QPushButton("SOLVE");
    solveBtn->setObjectName("primary");
    btnRow->addWidget(example);
    btnRow->addWidget(clear);
    btnRow->addStretch();
    btnRow->addWidget(solveBtn);
    left->addLayout(btnRow);
    msg_ = new QLabel;
    msg_->setWordWrap(true);
    left->addWidget(msg_);

    auto* leftW = new QWidget;
    leftW->setLayout(left);
    root->addWidget(leftW, 5);

    // ======================= SOLUTION =======================
    auto* rightBox = new QGroupBox("Step-by-step solution");
    auto* right = new QVBoxLayout(rightBox);
    stepLbl_ = new QLabel("Press SOLVE to start.");
    stepLbl_->setWordWrap(true);
    stepLbl_->setMinimumHeight(54);
    stepLbl_->setStyleSheet("font-size: 15px; font-weight: 700; color: #e7e9ee;");
    right->addWidget(stepLbl_);
    sol_ = new QTableWidget(0, 5);
    sol_->setHorizontalHeaderLabels({"Process", "Allocation", "Max", "Need", "Finish"});
    sol_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    sol_->verticalHeader()->setVisible(false);
    sol_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    sol_->setSelectionMode(QAbstractItemView::NoSelection);
    right->addWidget(sol_, 2);
    work_ = new QLabel;
    work_->setStyleSheet("font-size: 16px; font-weight: 800; color: #f5c542;");
    seqLbl_ = new QLabel;
    seqLbl_->setStyleSheet("font-size: 15px; font-weight: 800; color: #3ecf8e;");
    right->addWidget(work_);
    right->addWidget(seqLbl_);
    steps_ = new QListWidget;
    right->addWidget(steps_, 2);
    auto* ctl = new QHBoxLayout;
    prev_ = new QPushButton("◀ Back");
    play_ = new QPushButton("▶ Play");
    play_->setObjectName("primary");
    next_ = new QPushButton("Next ▶");
    end_ = new QPushButton("Answer");
    for (auto* b : {prev_, play_, next_, end_}) ctl->addWidget(b);
    right->addLayout(ctl);
    answer_ = new QLabel;
    answer_->setWordWrap(true);
    answer_->setStyleSheet("font-size: 16px; font-weight: 800;");
    right->addWidget(answer_);
    root->addWidget(rightBox, 6);

    // ---- behaviour ----
    connect(nSpin_, &QSpinBox::valueChanged, this, [this] { if (!loading_) resizeTables(); });
    connect(mSpin_, &QSpinBox::valueChanged, this, [this] { if (!loading_) resizeTables(); });
    for (auto* t : {alloc_, max_}) connect(t, &QTableWidget::cellChanged, this, [this] { if (!loading_) updateNeed(); });
    connect(totalRadio_, &QRadioButton::toggled, this, [this](bool on) {
        availLbl_->setText(on ? "Total instances (Available will be calculated)" : "Available");
    });
    connect(reqCheck_, &QCheckBox::toggled, this, [this](bool on) {
        request_->setEnabled(on);
        reqProc_->setEnabled(on);
    });
    connect(example, &QPushButton::clicked, this, [this] {
        loadInput(SolverInput::textbook());
        msg_->setText("<span style='color:#3ecf8e'>Textbook example (Silberschatz) loaded.</span>");
    });
    connect(clear, &QPushButton::clicked, this, [this] {
        SolverInput in;
        in.resize(nSpin_->value(), mSpin_->value());
        for (auto& r : in.alloc) std::fill(r.begin(), r.end(), 0);
        for (auto& r : in.max) std::fill(r.begin(), r.end(), 0);
        std::fill(in.avail.begin(), in.avail.end(), 0);
        std::fill(in.request.begin(), in.request.end(), 0);
        loadInput(in);
        msg_->setText("<span style='color:#f5c542'>All values cleared.</span>");
    });
    connect(solveBtn, &QPushButton::clicked, this, [this] { solve(); });
    connect(prev_, &QPushButton::clicked, this, [this] { if (step_ > 0) showStep(step_ - 1); });
    connect(next_, &QPushButton::clicked, this, [this] { if (step_ + 1 < (int)res_.steps.size()) showStep(step_ + 1); });
    connect(end_, &QPushButton::clicked, this, [this] { if (!res_.steps.empty()) showStep((int)res_.steps.size() - 1); });
    connect(steps_, &QListWidget::currentRowChanged, this, [this](int r) { if (r >= 0 && r != step_) showStep(r); });
    connect(play_, &QPushButton::clicked, this, [this] {
        if (timer_.isActive()) { timer_.stop(); play_->setText("▶ Play"); }
        else if (!res_.steps.empty()) {
            if (step_ + 1 >= (int)res_.steps.size()) showStep(0);
            timer_.start(850);
            play_->setText("❚❚ Pause");
        }
    });
    connect(&timer_, &QTimer::timeout, this, [this] {
        if (step_ + 1 < (int)res_.steps.size()) showStep(step_ + 1);
        else { timer_.stop(); play_->setText("▶ Play"); }
    });

    loadInput(SolverInput::textbook());
    reqCheck_->setChecked(false);
    request_->setEnabled(false);
    reqProc_->setEnabled(false);
    for (auto* b : {prev_, play_, next_, end_}) b->setEnabled(false);
}

void SolverPage::loadInput(const SolverInput& in) {
    loading_ = true;
    nSpin_->setValue(in.n);
    mSpin_->setValue(in.m);
    loading_ = false;
    resizeTables();
    loading_ = true;
    for (int i = 0; i < in.n; ++i)
        for (int j = 0; j < in.m; ++j) {
            setCell(alloc_, i, j, in.alloc[i][j]);
            setCell(max_, i, j, in.max[i][j]);
        }
    for (int j = 0; j < in.m; ++j) {
        setCell(avail_, 0, j, in.avail[j]);
        setCell(request_, 0, j, j < (int)in.request.size() ? in.request[j] : 0);
    }
    (in.givenTotal ? totalRadio_ : availRadio_)->setChecked(true);
    reqCheck_->setChecked(in.hasRequest);
    reqProc_->setCurrentIndex(in.reqProc);
    loading_ = false;
    updateNeed();
}

void SolverPage::resizeTables() {
    int n = nSpin_->value(), m = mSpin_->value();
    loading_ = true;
    for (auto* t : {alloc_, max_, need_}) {
        t->setRowCount(n);
        t->setColumnCount(m);
        t->setHorizontalHeaderLabels(resHeaders(m));
        QStringList rows;
        for (int i = 0; i < n; ++i) rows << "P" + QString::number(i);
        t->setVerticalHeaderLabels(rows);
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < m; ++j)
                if (!t->item(i, j)) setCell(t, i, j, 0);
    }
    for (auto* t : {avail_, request_}) {
        t->setColumnCount(m);
        t->setHorizontalHeaderLabels(resHeaders(m));
        for (int j = 0; j < m; ++j) if (!t->item(0, j)) setCell(t, 0, j, 0);
    }
    int keep = reqProc_->currentIndex();
    reqProc_->clear();
    for (int i = 0; i < n; ++i) reqProc_->addItem("P" + QString::number(i));
    reqProc_->setCurrentIndex(keep >= 0 && keep < n ? keep : std::min(1, n - 1));
    loading_ = false;
    updateNeed();
}

void SolverPage::updateNeed() {
    loading_ = true;
    for (int i = 0; i < need_->rowCount(); ++i)
        for (int j = 0; j < need_->columnCount(); ++j) {
            int v = cellInt(max_, i, j) - cellInt(alloc_, i, j);
            setCell(need_, i, j, v, v < 0 ? theme::red : theme::blue);
        }
    loading_ = false;
}

SolverInput SolverPage::readInput() const {
    SolverInput in;
    in.resize(nSpin_->value(), mSpin_->value());
    for (int i = 0; i < in.n; ++i)
        for (int j = 0; j < in.m; ++j) {
            in.alloc[i][j] = cellInt(alloc_, i, j);
            in.max[i][j] = cellInt(max_, i, j);
        }
    for (int j = 0; j < in.m; ++j) {
        in.avail[j] = cellInt(avail_, 0, j);
        in.request[j] = cellInt(request_, 0, j);
    }
    in.givenTotal = totalRadio_->isChecked();
    in.hasRequest = reqCheck_->isChecked();
    in.reqProc = std::max(0, reqProc_->currentIndex());
    return in;
}

void SolverPage::solve() {
    timer_.stop();
    play_->setText("▶ Play");
    solvedIn_ = readInput();
    res_ = solveBankers(solvedIn_);
    answer_->clear();
    if (!res_.ok) {
        msg_->setText("<span style='color:#ff5c5c'><b>Input error:</b> " + QString::fromStdString(res_.error) + "</span>");
        steps_->clear();
        sol_->setRowCount(0);
        stepLbl_->setText("Fix the input and press SOLVE again.");
        for (auto* b : {prev_, play_, next_, end_}) b->setEnabled(false);
        return;
    }
    msg_->setText("<span style='color:#3ecf8e'>Solved. Use Next / Auto-play to walk through every step.</span>");
    steps_->blockSignals(true);
    steps_->clear();
    for (size_t k = 0; k < res_.steps.size(); ++k)
        steps_->addItem(QString("%1.  %2").arg(k + 1).arg(QString::fromStdString(res_.steps[k].text)));
    steps_->blockSignals(false);
    for (auto* b : {prev_, play_, next_, end_}) b->setEnabled(true);
    showStep(0);
}

void SolverPage::showStep(int k) {
    if (res_.steps.empty()) return;
    step_ = std::clamp(k, 0, (int)res_.steps.size() - 1);
    const SolverStep& s = res_.steps[step_];
    const int n = solvedIn_.n, m = solvedIn_.m;

    IVec work = res_.avail;
    std::vector<bool> fin(n, false);
    IVec seq;
    int needUpto = -1;
    for (int q = 0; q <= step_; ++q) {
        const SolverStep& t = res_.steps[q];
        if (!t.work.empty()) work = t.work;
        if (!t.finish.empty()) fin = t.finish;
        if (!t.seq.empty() || t.kind == StepKind::CHECK_OK) seq = t.seq;
        if (t.kind == StepKind::NEED) needUpto = t.proc;
        else if (needUpto >= 0) needUpto = n - 1;
    }

    QColor rowBg = QColor("#34405a");
    QColor textCol = theme::text;
    switch (s.kind) {
        case StepKind::CHECK_OK: case StepKind::REQUEST_OK: case StepKind::RESULT_SAFE:
            rowBg = QColor("#1f6f4d"); textCol = theme::green; break;
        case StepKind::CHECK_FAIL: case StepKind::REQUEST_FAIL: case StepKind::RESULT_UNSAFE: case StepKind::ERROR:
            rowBg = QColor("#7a2a2a"); textCol = theme::red; break;
        case StepKind::NEED: textCol = theme::cyan; break;
        default: textCol = theme::yellow;
    }
    stepLbl_->setText(QString("Step %1 / %2:  %3").arg(step_ + 1).arg(res_.steps.size())
                          .arg(QString::fromStdString(s.text)));
    stepLbl_->setStyleSheet(QString("font-size:15px; font-weight:700; color:%1;").arg(textCol.name()));

    sol_->setRowCount(n);
    for (int i = 0; i < n; ++i) {
        auto put = [&](int col, const QString& t, const QColor& c) {
            auto* it = new QTableWidgetItem(t);
            it->setTextAlignment(Qt::AlignCenter);
            it->setForeground(c);
            if (i == s.proc) it->setBackground(rowBg);
            sol_->setItem(i, col, it);
        };
        put(0, "P" + QString::number(i), theme::text);
        put(1, QString::fromStdString(vecS(res_.alloc[i])), theme::text);
        put(2, QString::fromStdString(vecS(solvedIn_.max[i])), theme::dim);
        put(3, i <= needUpto ? QString::fromStdString(vecS(res_.need[i])) : "", theme::cyan);
        put(4, fin[i] ? "YES ✓" : "no", fin[i] ? theme::green : theme::dim);
    }
    (void)m;
    work_->setText("Work = " + QString::fromStdString(vecS(work)) + "     (Available = " +
                   QString::fromStdString(vecS(res_.avail)) + ")");
    QString sq = "Safe sequence so far:  < ";
    for (size_t q = 0; q < seq.size(); ++q) sq += (q ? ", P" : "P") + QString::number(seq[q]);
    seqLbl_->setText(sq + " >");

    steps_->blockSignals(true);
    steps_->setCurrentRow(step_);
    steps_->blockSignals(false);
    for (int q = 0; q < steps_->count(); ++q) {
        const SolverStep& t = res_.steps[q];
        QColor c = q > step_ ? theme::dim
                 : t.kind == StepKind::CHECK_OK || t.kind == StepKind::RESULT_SAFE || t.kind == StepKind::REQUEST_OK ? theme::green
                 : t.kind == StepKind::CHECK_FAIL || t.kind == StepKind::RESULT_UNSAFE || t.kind == StepKind::REQUEST_FAIL ? theme::red
                 : theme::text;
        steps_->item(q)->setForeground(c);
    }
    prev_->setEnabled(step_ > 0);
    next_->setEnabled(step_ + 1 < (int)res_.steps.size());

    if (step_ == (int)res_.steps.size() - 1) {
        bool good = res_.safe;
        answer_->setText(QString("<span style='color:%1'>ANSWER: %2</span>")
                             .arg(good ? "#3ecf8e" : "#ff5c5c").arg(QString::fromStdString(res_.summary)));
    } else {
        answer_->clear();
    }
}
