// =====================================================================
//  main_window.h - sidebar navigation + pages + flow of every mode
// =====================================================================
#pragma once
#include <QMainWindow>
#include <functional>
#include <vector>
#include "engine.h"

class QPushButton;
class QStackedWidget;
class QTextBrowser;
class GamePage;
class ReplayPage;
class SolverPage;
class DetectivePage;

class MainWindow : public QMainWindow {
public:
    MainWindow();
    ~MainWindow() override;

    // used by the screenshot/test helper
    void openMode(int idx) { navigate(idx); }
    QStackedWidget* stack() const { return stack_; }

private:
    QWidget* buildHome();
    void navigate(int idx);
    bool confirmLeaveRound();
    bool intro(const QString& title, const QString& html);
    int resultDialog(const QString& title, const QString& html, const QString& contText, bool replay);
    void presentResult(const QString& title, const QString& html, const RoundResult& r,
                       std::function<void()> onContinue, const QString& contText);
    void showReplay(const RoundResult& r, const QString& title, std::function<void()> back);
    void startRound(const RoundSpec& spec);
    void roundFinished(const RoundResult& r);
    void startAdminLevel(int level);
    void startBenchmarkRound();
    void benchmarkSummary();
    void goHome();

    QStackedWidget* stack_ = nullptr;
    QWidget* home_ = nullptr;
    GamePage* game_ = nullptr;
    ReplayPage* replay_ = nullptr;
    SolverPage* solver_ = nullptr;
    DetectivePage* detective_ = nullptr;
    QTextBrowser* help_ = nullptr;
    std::vector<QPushButton*> nav_;

    struct BenchRow { int workload; Policy policy; RoundResult r; };
    struct Session {
        Mode mode = Mode::TUTORIAL;
        int level = 1;
        int score = 0;
        unsigned seed = 1;
        int benchIndex = 0;
        std::vector<BenchRow> bench;
    } s_;
};
