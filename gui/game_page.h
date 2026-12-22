// =====================================================================
//  game_page.h - the live simulation screen of the Qt GUI
// =====================================================================
#pragma once
#include <QWidget>
#include <QTimer>
#include <functional>
#include "engine.h"

class QLabel;
class QListWidget;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTableWidget;
class RagWidget;

class GamePage : public QWidget {
public:
    explicit GamePage(QWidget* parent = nullptr);
    ~GamePage() override;

    bool startRound(const RoundSpec& spec, int* score, QString* err);
    void abortRound();
    bool running() const { return timer_.isActive(); }

    std::function<void(const RoundResult&)> onFinished;   // called when a round ends

private:
    void tick();
    void refresh(const View& v);
    void killSelected();

    Engine engine_;
    QTimer timer_;
    double pulse_ = 0;
    View last_;

    QLabel *modeLbl_, *infoLbl_, *banner_, *seqLbl_, *feedback_;
    QProgressBar* bars_[NRES];
    QLabel* barText_[NRES];
    QTableWidget* apps_;
    QListWidget* pending_;
    QPushButton *approveBtn_, *denyBtn_, *undoBtn_, *pauseBtn_, *hintBtn_, *killBtn_, *quitBtn_;
    QLabel* pendingTitle_;
    RagWidget* rag_;
    QPlainTextEdit* log_;
};
