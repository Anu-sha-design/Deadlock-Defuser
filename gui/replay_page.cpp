// =====================================================================
//  replay_page.cpp - timeline + system snapshot + graph for every step
// =====================================================================
#include "replay_page.h"
#include "rag_widget.h"
#include "theme.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QShortcut>
#include <QSlider>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>

static QString vq(const Vec& v) { return QString::fromStdString("(" + vecStr(v) + ")"); }
static const char* stName(int s) { return s == 0 ? "SAFE" : s == 1 ? "UNSAFE" : "DEADLOCK"; }

ReplayPage::ReplayPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 12);

    auto* head = new QHBoxLayout;
    title_ = new QLabel;
    title_->setStyleSheet("font-size: 20px; font-weight: 800; color: #4fc3f7;");
    back_ = new QPushButton("← Back");
    head->addWidget(title_);
    head->addStretch();
    head->addWidget(back_);
    root->addLayout(head);

    banner_ = new QLabel;
    banner_->setAlignment(Qt::AlignCenter);
    banner_->setWordWrap(true);
    root->addWidget(banner_);
    text_ = new QLabel;
    text_->setStyleSheet("font-size: 15px; font-weight: 700;");
    text_->setWordWrap(true);
    root->addWidget(text_);
    marker_ = new QLabel;
    marker_->setWordWrap(true);
    root->addWidget(marker_);

    auto* split = new QSplitter(Qt::Horizontal);
    timeline_ = new QListWidget;
    timeline_->setMinimumWidth(260);
    split->addWidget(timeline_);

    auto* right = new QWidget;
    auto* rv = new QVBoxLayout(right);
    rv->setContentsMargins(0, 0, 0, 0);
    table_ = new QTableWidget(0, 6);
    table_->setHorizontalHeaderLabels({"ID", "Application", "Allocation", "Max", "Need", "Request"});
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setMaximumHeight(200);
    rv->addWidget(table_);
    seq_ = new QLabel;
    seq_->setStyleSheet("font-weight: 700;");
    rv->addWidget(seq_);
    rag_ = new RagWidget;
    rv->addWidget(rag_, 1);
    split->addWidget(right);
    split->setStretchFactor(1, 2);
    root->addWidget(split, 1);

    auto* ctl = new QHBoxLayout;
    prev_ = new QPushButton("◀  Previous");
    playBtn_ = new QPushButton("▶  Play");
    playBtn_->setObjectName("primary");
    next_ = new QPushButton("Next  ▶");
    jump_ = new QPushButton("Jump to the first UNSAFE approval");
    slider_ = new QSlider(Qt::Horizontal);
    ctl->addWidget(prev_);
    ctl->addWidget(playBtn_);
    ctl->addWidget(next_);
    ctl->addWidget(slider_, 1);
    ctl->addWidget(jump_);
    root->addLayout(ctl);

    connect(prev_, &QPushButton::clicked, this, [this] { if (idx_ > 0) showStep(idx_ - 1); });
    connect(next_, &QPushButton::clicked, this, [this] { if (idx_ + 1 < (int)r_.history.size()) showStep(idx_ + 1); });
    connect(jump_, &QPushButton::clicked, this, [this] { if (r_.firstUnsafe >= 0) showStep(r_.firstUnsafe); });
    connect(slider_, &QSlider::valueChanged, this, [this](int v) { if (v != idx_) showStep(v); });
    connect(timeline_, &QListWidget::currentRowChanged, this, [this](int row) { if (row >= 0 && row != idx_) showStep(row); });
    connect(back_, &QPushButton::clicked, this, [this] { play_.stop(); if (onBack_) onBack_(); });
    connect(playBtn_, &QPushButton::clicked, this, [this] {
        if (play_.isActive()) { play_.stop(); playBtn_->setText("▶  Play"); }
        else { play_.start(900); playBtn_->setText("❚❚  Pause"); }
    });
    connect(&play_, &QTimer::timeout, this, [this] {
        if (idx_ + 1 < (int)r_.history.size()) showStep(idx_ + 1);
        else { play_.stop(); playBtn_->setText("▶  Play"); }
    });
    auto* l = new QShortcut(QKeySequence(Qt::Key_Left), this);
    connect(l, &QShortcut::activated, this, [this] { if (idx_ > 0) showStep(idx_ - 1); });
    auto* rgt = new QShortcut(QKeySequence(Qt::Key_Right), this);
    connect(rgt, &QShortcut::activated, this, [this] { if (idx_ + 1 < (int)r_.history.size()) showStep(idx_ + 1); });
}

void ReplayPage::load(const RoundResult& r, const QString& title, std::function<void()> onBack) {
    r_ = r;
    onBack_ = onBack;
    title_->setText("Replay  ·  " + title);
    timeline_->clear();
    for (size_t i = 0; i < r_.history.size(); ++i) {
        const HistoryEntry& h = r_.history[i];
        QString t = QString("%1%2s   %3   %4").arg((int)i == r_.firstUnsafe ? "⚠ " : "   ")
                        .arg(h.t, 5, 'f', 1).arg(QString::fromStdString(h.action), -8)
                        .arg(QString::fromStdString(h.text));
        auto* it = new QListWidgetItem(t);
        it->setForeground(theme::stateColor(h.state));
        timeline_->addItem(it);
    }
    slider_->setRange(0, std::max(0, (int)r_.history.size() - 1));
    jump_->setEnabled(r_.firstUnsafe >= 0);
    idx_ = -1;
    showStep(r_.firstUnsafe >= 0 ? r_.firstUnsafe : 0);
}

void ReplayPage::showStep(int idx) {
    if (r_.history.empty()) return;
    idx_ = std::clamp(idx, 0, (int)r_.history.size() - 1);
    const HistoryEntry& h = r_.history[idx_];
    QString bc = h.state == 0 ? "#1f6f4d" : h.state == 1 ? "#8a6d12" : "#8b2525";
    banner_->setText(QString("Step %1 / %2   ·   t = %3 s   ·   SYSTEM STATE: %4   ·   score %5")
                         .arg(idx_ + 1).arg(r_.history.size()).arg(h.t, 0, 'f', 1).arg(stName(h.state)).arg(h.score));
    banner_->setStyleSheet(QString("background:%1; color:white; font-size:15px; font-weight:800; "
                                   "border-radius:8px; padding:8px;").arg(bc));
    text_->setText(QString::fromStdString(h.text));
    text_->setStyleSheet(QString("font-size:15px; font-weight:700; color:%1;").arg(theme::stateColor(h.state).name()));
    if (idx_ == r_.firstUnsafe)
        marker_->setText("<span style='color:#ff5c5c; font-weight:800; font-size:14px;'>⚠ HERE the trouble started: "
                         "this approval removed the last safe sequence (SAFE → UNSAFE).</span>");
    else if (r_.firstUnsafe >= 0 && idx_ > r_.firstUnsafe)
        marker_->setText(QString("<span style='color:#f5c542;'>The system first became UNSAFE at step %1.</span>")
                             .arg(r_.firstUnsafe + 1));
    else if (r_.firstUnsafe < 0)
        marker_->setText("<span style='color:#3ecf8e;'>No unsafe approval in this round.</span>");
    else
        marker_->setText("");

    table_->setRowCount(h.n);
    for (int i = 0; i < h.n; ++i) {
        bool dead = std::find(h.dead.begin(), h.dead.end(), i) != h.dead.end();
        QColor c = dead ? theme::red : (i == h.app ? theme::yellow : theme::text);
        auto set = [&](int col, const QString& t) {
            auto* it = new QTableWidgetItem(t);
            it->setForeground(c);
            table_->setItem(i, col, it);
        };
        set(0, "P" + QString::number(i) + (i == h.app ? "  ◀" : ""));
        set(1, APP_NAMES[i]);
        set(2, vq(h.alloc[i]));
        set(3, vq(h.max[i]));
        set(4, vq(sub(h.max[i], h.alloc[i])));
        set(5, h.hasReq[i] ? vq(h.request[i]) : (h.done[i] ? "done" : "-"));
    }
    QString s;
    if (h.state == 0) {
        s = "Available " + vq(h.available) + "     Safe sequence:  ";
        for (size_t k = 0; k < h.seq.size(); ++k) s += (k ? " → P" : "P") + QString::number(h.seq[k]);
    } else if (h.state == 1) {
        s = "Available " + vq(h.available) + "     No safe sequence exists (UNSAFE)";
    } else {
        s = "Available " + vq(h.available) + "     Deadlocked:";
        for (int d : h.dead) s += " P" + QString::number(d);
    }
    seq_->setText(s);
    seq_->setStyleSheet(QString("font-weight:700; color:%1;").arg(theme::stateColor(h.state).name()));

    std::string names[MAXAPPS];
    for (int i = 0; i < MAXAPPS; ++i) names[i] = APP_NAMES[i];
    rag_->setModel(buildRag(h.n, names, h.total, h.available, h.alloc, h.request, h.done));

    timeline_->blockSignals(true);
    timeline_->setCurrentRow(idx_);
    timeline_->blockSignals(false);
    slider_->blockSignals(true);
    slider_->setValue(idx_);
    slider_->blockSignals(false);
    prev_->setEnabled(idx_ > 0);
    next_->setEnabled(idx_ + 1 < (int)r_.history.size());
}
