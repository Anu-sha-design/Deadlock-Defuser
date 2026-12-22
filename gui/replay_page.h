// =====================================================================
//  replay_page.h - step through a finished round ("how did it happen?")
// =====================================================================
#pragma once
#include <QWidget>
#include <QTimer>
#include <functional>
#include "engine.h"

class QLabel;
class QListWidget;
class QPushButton;
class QSlider;
class QTableWidget;
class RagWidget;

class ReplayPage : public QWidget {
public:
    explicit ReplayPage(QWidget* parent = nullptr);
    void load(const RoundResult& r, const QString& title, std::function<void()> onBack);

private:
    void showStep(int idx);

    RoundResult r_;
    std::function<void()> onBack_;
    int idx_ = 0;
    QTimer play_;
    QLabel *title_, *banner_, *text_, *marker_, *seq_;
    QListWidget* timeline_;
    QTableWidget* table_;
    RagWidget* rag_;
    QSlider* slider_;
    QPushButton *prev_, *next_, *playBtn_, *jump_, *back_;
};
