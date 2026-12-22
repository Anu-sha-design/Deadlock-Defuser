// =====================================================================
//  tui_replay.cpp - "How did the deadlock happen?"
//  Steps through every recorded decision and shows the system state
//  (tables or graph) at that moment. The first UNSAFE approval is marked.
// =====================================================================
#include "tui.h"
#include "ui.h"
#include <ncurses.h>
#include <algorithm>
#include <cstdio>

static const char* stateName(int s) { return s == 0 ? "SAFE" : s == 1 ? "UNSAFE" : "DEADLOCK"; }
static int stateBar(int s) { return s == 0 ? C_SAFEBAR : s == 1 ? C_UNSAFEBAR : C_DEADBAR; }
static int stateCol(int s) { return s == 0 ? C_GREEN : s == 1 ? C_YELLOW : C_RED; }

static RagModel ragOf(const HistoryEntry& h) {
    std::string names[MAXAPPS];
    for (int i = 0; i < MAXAPPS; ++i) names[i] = APP_NAMES[i];
    return buildRag(h.n, names, h.total, h.available, h.alloc, h.request, h.done);
}

void runReplay(const RoundResult& r, const std::string& title) {
    const auto& H = r.history;
    if (H.empty()) return;
    int sel = r.firstUnsafe >= 0 ? r.firstUnsafe : 0;
    bool graph = false, autoplay = false;

    while (true) {
        ensureSize();
        erase();
        const HistoryEntry& h = H[sel];
        fillLine(0, C_TITLE);
        put(0, 2, "REPLAY - " + title, C_TITLE, true);
        putf(0, COLS - 22, C_TITLE, true, "Step %3d / %-3d ", sel + 1, (int)H.size());

        fillLine(2, stateBar(h.state));
        putf(2, 2, stateBar(h.state), true, "t = %5.1fs   SYSTEM STATE: %s   score %d", h.t,
             stateName(h.state), h.score);
        put(3, 2, h.text, stateCol(h.state), true);
        if (sel == r.firstUnsafe) {
            put(4, 2, "<<< HERE the trouble started: this approval removed the last safe sequence "
                      "(SAFE -> UNSAFE).", C_RED, true);
        } else if (r.firstUnsafe >= 0 && sel > r.firstUnsafe) {
            putf(4, 2, C_YELLOW, false, "The system first became UNSAFE at step %d  (press F to jump there)",
                 r.firstUnsafe + 1);
        } else if (r.firstUnsafe < 0) {
            put(4, 2, "You never approved an unsafe request in this round.", C_GREEN);
        }

        int bodyTop = 6, bodyH = LINES - bodyTop - 2;
        if (graph) {
            drawRagAscii(ragOf(h), bodyTop, 0, bodyH, COLS);
        } else {
            // ---- timeline (left) ----
            int listW = 50;
            drawBox(bodyTop - 1, 0, bodyH + 1, listW, "TIMELINE");
            int rows = bodyH - 1;
            int first = sel - rows / 2;
            if (first < 0) first = 0;
            if (first > (int)H.size() - rows) first = std::max(0, (int)H.size() - rows);
            for (int k = 0; k < rows && first + k < (int)H.size(); ++k) {
                int idx = first + k;
                const HistoryEntry& e = H[idx];
                char buf[120];
                snprintf(buf, sizeof buf, "%c%5.1fs %-7s %-30.30s", idx == r.firstUnsafe ? '!' : ' ',
                         e.t, e.action.c_str(), e.text.c_str());
                std::string l = buf;
                l.resize(listW - 3, ' ');
                put(bodyTop + k, 1, l, idx == sel ? C_SELECT : stateCol(e.state), idx == sel);
            }
            // ---- tables (right) ----
            int x = listW + 1;
            drawBox(bodyTop - 1, listW, bodyH + 1, COLS - listW, "SYSTEM AT THIS MOMENT");
            putf(bodyTop, x + 1, C_CYAN, true, "Available (%s)   Total (%s)", vecStr(h.available).c_str(),
                 vecStr(h.total).c_str());
            put(bodyTop + 1, x + 1, "ID  App          Alloc    Max      Need     Request", C_CYAN, true);
            for (int i = 0; i < h.n; ++i) {
                bool dead = std::find(h.dead.begin(), h.dead.end(), i) != h.dead.end();
                bool hl = (i == h.app);
                char buf[160];
                snprintf(buf, sizeof buf, "P%d  %-11.11s  %-8s %-8s %-8s %-8s%s", i, APP_NAMES[i],
                         vecStr(h.alloc[i]).c_str(), vecStr(h.max[i]).c_str(),
                         vecStr(sub(h.max[i], h.alloc[i])).c_str(),
                         h.hasReq[i] ? vecStr(h.request[i]).c_str() : "-",
                         h.done[i] ? " done" : dead ? " DEADLOCKED" : hl ? " <-" : "");
                put(bodyTop + 2 + i, x + 1, buf, dead ? C_RED : hl ? C_YELLOW : C_NORMAL, hl || dead);
            }
            int y = bodyTop + 3 + h.n;
            if (h.state == 0) {
                std::string s = "Safe sequence:";
                for (int q : h.seq) s += " P" + std::to_string(q);
                put(y, x + 1, s, C_GREEN, true);
            } else if (h.state == 1) {
                put(y, x + 1, "No safe sequence exists (UNSAFE).", C_YELLOW, true);
                std::string s = "Only these could still finish:";
                for (int q : h.seq) s += " P" + std::to_string(q);
                if (h.seq.empty()) s += " none";
                put(y + 1, x + 1, s, C_YELLOW);
            } else {
                std::string s = "Deadlocked:";
                for (int q : h.dead) s += " P" + std::to_string(q);
                put(y, x + 1, s, C_RED, true);
            }
        }
        put(LINES - 1, 2, autoplay ? "PLAYING...  [Space] stop   [G] graph/tables   [Q] back"
                                   : "[Up/Down] step  [Space] play  [F] first unsafe  [G] graph/tables  "
                                     "[Home/End]  [Q] back", C_CYAN, true);
        refresh();

        timeout(autoplay ? 900 : -1);
        int ch = getch();
        if (ch == ERR && autoplay) {
            if (sel + 1 < (int)H.size()) ++sel; else autoplay = false;
            continue;
        }
        if (ch == 'q' || ch == 'Q' || ch == 27) break;
        if (ch == KEY_DOWN || ch == KEY_RIGHT) { if (sel + 1 < (int)H.size()) ++sel; }
        else if (ch == KEY_UP || ch == KEY_LEFT) { if (sel > 0) --sel; }
        else if (ch == KEY_HOME) sel = 0;
        else if (ch == KEY_END) sel = (int)H.size() - 1;
        else if (ch == ' ') autoplay = !autoplay;
        else if ((ch == 'f' || ch == 'F') && r.firstUnsafe >= 0) sel = r.firstUnsafe;
        else if (ch == 'g' || ch == 'G') graph = !graph;
    }
    timeout(-1);
}
