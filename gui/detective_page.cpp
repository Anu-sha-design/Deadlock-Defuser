// =====================================================================
//  detective_page.cpp - 3 cases: find the deadlocked apps, then recover
// =====================================================================
#include "detective_page.h"
#include "rag_widget.h"
#include "theme.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <ctime>

static QString vq(const Vec& v) { return QString::fromStdString("(" + vecStr(v) + ")"); }

DetectivePage::DetectivePage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 12);
    title_ = new QLabel;
    title_->setStyleSheet("font-size: 20px; font-weight: 800; color: #4fc3f7;");
    root->addWidget(title_);
    auto* alert = new QLabel("ALERT: the system has stopped responding. Something is deadlocked…");
    alert->setAlignment(Qt::AlignCenter);
    alert->setWordWrap(true);
    alert->setStyleSheet("background:#8b2525; color:white; font-size:15px; font-weight:800; border-radius:8px; padding:8px;");
    root->addWidget(alert);
    res_ = new QLabel;
    res_->setStyleSheet("font-size: 14px; font-weight: 700;");
    root->addWidget(res_);

    auto* split = new QSplitter(Qt::Horizontal);
    auto* left = new QWidget;
    auto* lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 0, 0);
    phaseLbl_ = new QLabel;
    phaseLbl_->setWordWrap(true);
    phaseLbl_->setStyleSheet("font-size: 15px; font-weight: 800; color: #f5c542;");
    lv->addWidget(phaseLbl_);
    table_ = new QTableWidget(0, 4);
    table_->setHorizontalHeaderLabels({"Mark", "Application", "Allocation", "Request"});
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table_->verticalHeader()->setVisible(false);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setMaximumHeight(230);
    lv->addWidget(table_);
    auto* tl = new QLabel("Detection algorithm (shown after step 1)");
    tl->setStyleSheet("color:#8a90a2; font-weight:700;");
    lv->addWidget(tl);
    trace_ = new QListWidget;
    lv->addWidget(trace_, 1);
    fb_ = new QLabel;
    fb_->setWordWrap(true);
    fb_->setStyleSheet("font-weight:700;");
    lv->addWidget(fb_);
    submit_ = new QPushButton("Submit");
    submit_->setObjectName("primary");
    lv->addWidget(submit_);
    split->addWidget(left);
    rag_ = new RagWidget;
    split->addWidget(rag_);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 1);
    root->addWidget(split, 1);

    connect(submit_, &QPushButton::clicked, this, [this] { submit(); });
}

void DetectivePage::startCases() {
    seed_ = (unsigned)time(nullptr);
    round_ = 0;
    score_ = 0;
    newCase();
}

void DetectivePage::newCase() {
    ++round_;
    p_ = makePuzzle(round_ == 1 ? 4 : 5, &seed_);
    phase_ = 1;
    marked_ = {};
    victims_ = {};
    trace_->clear();
    fb_->clear();
    refresh();
}

void DetectivePage::refresh() {
    title_->setText(QString("Detective Mode  ·  Case %1 / 3  ·  Score %2").arg(round_).arg(score_));
    res_->setText(QString("Total = %1      Available = %2      (MEM CPU GPU)").arg(vq(p_.total)).arg(vq(p_.available)));
    phaseLbl_->setText(phase_ == 1
        ? "STEP 1: Tick every DEADLOCKED application, then Submit.   (Work = Available; an app whose "
          "Request ≤ Work can finish and returns its Allocation; whoever can never finish is deadlocked.)"
        : "STEP 2: Tick the VICTIM(s) to terminate. Free the system while losing as FEW resource instances "
          "as possible, then Submit.");
    submit_->setText(phase_ == 1 ? "Submit my answer" : "Terminate the victims");

    table_->setRowCount(p_.n);
    for (int i = 0; i < p_.n; ++i) {
        auto* box = new QCheckBox(QString("P%1").arg(i));
        box->setStyleSheet("margin-left:12px; background:transparent;");
        box->setChecked(phase_ == 1 ? marked_[i] : victims_[i]);
        bool dead = std::find(p_.dead.begin(), p_.dead.end(), i) != p_.dead.end();
        if (phase_ == 2 && !dead) box->setEnabled(false);
        connect(box, &QCheckBox::toggled, this, [this, i](bool on) {
            if (phase_ == 1) marked_[i] = on; else victims_[i] = on;
        });
        table_->setCellWidget(i, 0, box);
        QColor c = (phase_ == 2 && dead) ? theme::red : theme::text;
        auto item = [&](const QString& t) { auto* it = new QTableWidgetItem(t); it->setForeground(c); return it; };
        table_->setItem(i, 1, item(APP_NAMES[i]));
        table_->setItem(i, 2, item(vq(p_.alloc[i])));
        table_->setItem(i, 3, item(vq(p_.req[i])));
    }
    std::string names[MAXAPPS];
    for (int i = 0; i < MAXAPPS; ++i) names[i] = APP_NAMES[i];
    rag_->setModel(buildRag(p_.n, names, p_.total, p_.available, p_.alloc, p_.req, p_.done));
    rag_->setHideAnswer(phase_ == 1);
}

void DetectivePage::submit() {
    if (phase_ == 1) {
        int correct = 0;
        for (int i = 0; i < p_.n; ++i) {
            bool dead = std::find(p_.dead.begin(), p_.dead.end(), i) != p_.dead.end();
            if (marked_[i] == dead) correct++;
        }
        score_ += correct * 10;
        QString ans;
        for (int d : p_.dead) ans += " P" + QString::number(d);
        fb_->setText(QString("<span style='color:%1'>%2 / %3 applications classified correctly (+%4). "
                             "Deadlocked:%5</span>")
                         .arg(correct == p_.n ? "#3ecf8e" : "#f5c542").arg(correct).arg(p_.n).arg(correct * 10).arg(ans));
        for (const auto& line : detectionTrace(p_)) {
            auto* it = new QListWidgetItem(QString::fromStdString(line));
            QString t = it->text();
            it->setForeground(t.contains("DEADLOCKED") ? theme::red : t.contains("finishes") ? theme::green : theme::text);
            trace_->addItem(it);
        }
        phase_ = 2;
        refresh();
        return;
    }
    bool any = false;
    for (int i = 0; i < p_.n; ++i) any = any || victims_[i];
    if (!any) { fb_->setText("<span style='color:#f5c542'>Choose at least one victim.</span>"); return; }
    VictimEval e = evaluateVictims(p_, victims_);
    QString opt;
    for (int v : e.optimal) opt += " P" + QString::number(v);
    QString msg;
    if (!e.solved) msg = "The system is STILL deadlocked after terminating your victims.";
    else if (e.cost <= e.best) { score_ += 50; msg = QString("Perfect recovery! Only %1 resource instances lost. (+50)").arg(e.cost); }
    else { score_ += 25; msg = QString("Deadlock solved, but you lost %1 instances; the optimal choice loses %2. (+25)").arg(e.cost).arg(e.best); }
    msg += QString("\n\nOptimal victim set:%1 (cost %2)\n\nRecovery in a real OS: terminate all deadlocked "
                   "processes, terminate one at a time (cheapest first), or preempt resources and roll the victim back.")
               .arg(opt).arg(e.best);
    QMessageBox box(this);
    box.setWindowTitle(QString("Case %1 closed").arg(round_));
    box.setText(msg);
    box.exec();
    if (round_ < 3) {
        newCase();
    } else {
        QMessageBox done(this);
        done.setWindowTitle("Investigation complete");
        done.setText(QString("All three cases are closed.\n\nFINAL DETECTIVE SCORE: %1 / 240").arg(score_));
        done.exec();
        if (onDone) onDone();
    }
}
