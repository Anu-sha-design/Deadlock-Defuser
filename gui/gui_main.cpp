// =====================================================================
//  Deadlock Defuser - Qt GUI entry point
// =====================================================================
#include <QApplication>
#include <QFont>
#include <QScreen>
#include <cstring>
#include "main_window.h"
#include "process_group.h"
#include "theme.h"

int main(int argc, char** argv) {
    // An application process created by fork() + execve() in PROCESS MODE
    if (argc > 1 && std::strcmp(argv[1], "--child") == 0) return childMain(argc, argv);
    cleanupStaleIpc();

    QApplication app(argc, argv);
    app.setApplicationName("Deadlock Defuser");
    app.setStyle("Fusion");
    app.setStyleSheet(theme::styleSheet());
    MainWindow w;
    // fit the screen: on small screens (e.g. a VM window) start maximized
    QRect avail = app.primaryScreen() ? app.primaryScreen()->availableGeometry() : QRect(0, 0, 1440, 900);
    if (avail.width() < 1500 || avail.height() < 920) {
        w.showMaximized();
    } else {
        w.resize(1440, 900);
        w.show();
    }
    return app.exec();
}
