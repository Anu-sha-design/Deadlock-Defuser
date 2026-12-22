// =====================================================================
//  tui_solver.cpp - Banker's Solver screen (editor + step-by-step player)
// =====================================================================
#include "tui.h"
#include "solver.h"
#include "ui.h"
#include <ncurses.h>
#include <cstdio>

// ---------------------------------------------------------------------
//  Step-by-step animation of the solution
// ---------------------------------------------------------------------
static void playSolution(const SolverInput& in, const SolverResult& r) {
    int step = 0;
    bool autoplay = false;
    const int n = in.n, m = in.m;
    const int cw = 3;                               // width of one number
    while (true) {
        ensureSize();
        erase();
        fillLine(0, C_TITLE);
        put(0, 2, "BANKER'S SOLVER - step by step", C_TITLE, true);
        putf(0, COLS - 22, C_TITLE, true, "Step %3d / %-3d ", step + 1, (int)r.steps.size());

        const SolverStep& s = r.steps[step];
        // the most recent Work / Finish / sequence up to this step
        IVec work = r.avail;
        std::vector<bool> fin(n, false);
        IVec seq;
        int needUpto = -1;                          // Need rows revealed so far
        for (int k = 0; k <= step; ++k) {
            const SolverStep& t = r.steps[k];
            if (!t.work.empty()) work = t.work;
            if (!t.finish.empty()) fin = t.finish;
            if (!t.seq.empty() || t.kind == StepKind::CHECK_OK) seq = t.seq;
            if (t.kind == StepKind::NEED) needUpto = t.proc;
            else if (needUpto >= 0) needUpto = n - 1;   // after STEP 1 all are known
        }

        // ---- matrix table ----
        int x0 = 2, y0 = 2;
        int secW = m * cw + 3;
        put(y0, x0, "Proc", C_CYAN, true);
        put(y0, x0 + 6, "Allocation", C_CYAN, true);
        put(y0, x0 + 6 + secW, "Max", C_CYAN, true);
        put(y0, x0 + 6 + 2 * secW, "Need", C_CYAN, true);
        put(y0, x0 + 6 + 3 * secW, "Finish", C_CYAN, true);
        for (int i = 0; i < n; ++i) {
            int y = y0 + 1 + i;
            bool hl = (s.proc == i);
            int col = C_NORMAL;
            if (hl) {
                if (s.kind == StepKind::CHECK_OK || s.kind == StepKind::REQUEST_OK) col = C_SAFEBAR;
                else if (s.kind == StepKind::CHECK_FAIL || s.kind == StepKind::REQUEST_FAIL) col = C_DEADBAR;
                else col = C_SELECT;
            }
            std::string line = "P" + std::to_string(i);
            line.resize(6, ' ');
            auto cells = [&](const IVec& v) {
                std::string c;
                for (int j = 0; j < m; ++j) {
                    char b[8];
                    snprintf(b, sizeof b, "%*d", cw, v[j]);
                    c += b;
                }
                c.resize(secW, ' ');
                return c;
            };
            line += cells(r.alloc[i]) + cells(in.max[i]);
            line += (i <= needUpto) ? cells(r.need[i]) : std::string(secW, ' ');
            line += fin[i] ? "  YES" : "  no ";
            put(y, x0, line, col, hl);
            if (!hl && fin[i]) put(y, x0 + 6 + 3 * secW, "  YES", C_GREEN, true);
        }
        int y = y0 + n + 2;
        putf(y, x0, C_CYAN, true, "Available = %s", vecS(r.avail).c_str());
        putf(y + 1, x0, C_YELLOW, true, "Work      = %s", vecS(work).c_str());
        std::string sq = "Safe sequence so far: <";
        for (size_t k = 0; k < seq.size(); ++k) sq += (k ? ", P" : " P") + std::to_string(seq[k]);
        sq += " >";
        put(y + 2, x0, sq, C_GREEN, true);

        // ---- current step explanation ----
        int sy = y + 4;
        int col = C_NORMAL;
        switch (s.kind) {
            case StepKind::CHECK_OK: case StepKind::REQUEST_OK: case StepKind::RESULT_SAFE: col = C_GREEN; break;
            case StepKind::CHECK_FAIL: case StepKind::REQUEST_FAIL: case StepKind::RESULT_UNSAFE:
            case StepKind::ERROR: col = C_RED; break;
            case StepKind::NEED: col = C_CYAN; break;
            default: col = C_YELLOW;
        }
        drawBox(sy, 0, 3, COLS, "THIS STEP", col);
        put(sy + 1, 2, s.text, col, true);

        // ---- previous steps ----
        int ly = sy + 4;
        int rows = LINES - ly - 2;
        put(ly - 1 + 0, 2, "Previous steps:", C_BLUE, true);
        int first = step - rows + 1;
        if (first < 0) first = 0;
        for (int k = first, row = 0; k < step && row < rows - 1; ++k, ++row) {
            const SolverStep& t = r.steps[k];
            int c = (t.kind == StepKind::CHECK_OK) ? C_GREEN : (t.kind == StepKind::CHECK_FAIL) ? C_RED : C_NORMAL;
            put(ly + row, 4, t.text.substr(0, COLS - 6), c);
        }

        put(LINES - 1, 2, autoplay ? "PLAYING...  [Space] stop   [Q] back to editor"
                                   : "[Right/Enter] next  [Left] back  [Space] auto-play  [End] answer  [Q] back",
            C_CYAN, true);
        refresh();

        timeout(autoplay ? 800 : -1);
        int ch = getch();
        if (ch == ERR && autoplay) {
            if (step + 1 < (int)r.steps.size()) ++step; else autoplay = false;
            continue;
        }
        if (ch == 'q' || ch == 'Q' || ch == 27) break;
        if (ch == KEY_RIGHT || ch == '\n' || ch == KEY_DOWN) { if (step + 1 < (int)r.steps.size()) ++step; }
        else if (ch == KEY_LEFT || ch == KEY_UP) { if (step > 0) --step; }
        else if (ch == ' ') autoplay = !autoplay;
        else if (ch == KEY_END) step = (int)r.steps.size() - 1;
        else if (ch == KEY_HOME) step = 0;
    }
    timeout(-1);
}

// ---------------------------------------------------------------------
//  Editor
// ---------------------------------------------------------------------
void runSolver() {
    SolverInput in = SolverInput::textbook();
    // sections: 0 = Allocation, 1 = Max, 2 = Available/Total, 3 = Request
    int sec = 0, row = 0, col = 0;
    bool fresh = true;
    std::string msg = "Textbook example loaded. Type your own numbers or press [S] to solve.";
    int msgCol = C_GREEN;
    const int cw = 4;

    timeout(-1);
    while (true) {
        ensureSize();
        erase();
        fillLine(0, C_TITLE);
        put(0, 2, "BANKER'S SOLVER - type any exam question, get the full solution step by step", C_TITLE, true);

        putf(2, 2, C_CYAN, true, "Processes: %d  [P/p]      Resource types: %d  [R/r]      Third table: %s  [T]",
             in.n, in.m, in.givenTotal ? "TOTAL instances" : "AVAILABLE");
        putf(3, 2, in.hasRequest ? C_YELLOW : C_BLUE, true, "Request check: %s  [K]%s",
             in.hasRequest ? "ON" : "off",
             in.hasRequest ? "   requesting process: [< >] to change" : "   (\"can P1's request be granted?\")");

        int x0 = 2, y0 = 5;
        int secW = in.m * cw + 3;
        put(y0, x0, "Proc", C_CYAN, true);
        put(y0, x0 + 6, "Allocation", sec == 0 ? C_YELLOW : C_CYAN, true);
        put(y0, x0 + 6 + secW, "Max", sec == 1 ? C_YELLOW : C_CYAN, true);
        put(y0, x0 + 6 + 2 * secW, "Need (auto)", C_BLUE, true);
        for (int i = 0; i < in.n; ++i) {
            int y = y0 + 1 + i;
            putf(y, x0, in.hasRequest && in.reqProc == i ? C_YELLOW : C_NORMAL, true, "P%d", i);
            for (int j = 0; j < in.m; ++j) {
                bool cur0 = (sec == 0 && row == i && col == j);
                bool cur1 = (sec == 1 && row == i && col == j);
                putf(y, x0 + 6 + j * cw, cur0 ? C_SELECT : C_NORMAL, cur0, "%*d", cw - 1, in.alloc[i][j]);
                putf(y, x0 + 6 + secW + j * cw, cur1 ? C_SELECT : C_NORMAL, cur1, "%*d", cw - 1, in.max[i][j]);
                int need = in.max[i][j] - in.alloc[i][j];
                putf(y, x0 + 6 + 2 * secW + j * cw, need < 0 ? C_RED : C_BLUE, need < 0, "%*d", cw - 1, need);
            }
        }
        int y = y0 + in.n + 2;
        put(y, x0, in.givenTotal ? "Total" : "Avail", sec == 2 ? C_YELLOW : C_CYAN, true);
        for (int j = 0; j < in.m; ++j) {
            bool cur = (sec == 2 && col == j);
            putf(y, x0 + 6 + j * cw, cur ? C_SELECT : C_NORMAL, cur, "%*d", cw - 1, in.avail[j]);
        }
        if (in.hasRequest) {
            putf(y + 1, x0, sec == 3 ? C_YELLOW : C_CYAN, true, "Req P%d", in.reqProc);
            for (int j = 0; j < in.m; ++j) {
                bool cur = (sec == 3 && col == j);
                putf(y + 1, x0 + 6 + j * cw, cur ? C_SELECT : C_NORMAL, cur, "%*d", cw - 1, in.request[j]);
            }
        }

        int hy = y + 3;
        put(hy, 2, msg, msgCol, true);
        put(hy + 2, 2, "#How to use", C_CYAN, true);
        put(hy + 3, 4, "Arrows: move   Tab: next table   0-9: type a number   Backspace: delete digit", C_NORMAL);
        put(hy + 4, 4, "P/p: more/fewer processes   R/r: more/fewer resource types   T: Available <-> Total", C_NORMAL);
        put(hy + 5, 4, "K: request check on/off   < >: requesting process   E: textbook example   C: clear", C_NORMAL);
        put(LINES - 1, 2, "[S] or [Enter] SOLVE step by step      [Q] back to menu", C_CYAN, true);
        refresh();

        int ch = getch();
        auto cellRef = [&]() -> int& {
            if (sec == 0) return in.alloc[row][col];
            if (sec == 1) return in.max[row][col];
            if (sec == 2) return in.avail[col];
            return in.request[col];
        };
        int maxRow = (sec <= 1) ? in.n - 1 : 0;

        if (ch == 'q' || ch == 'Q' || ch == 27) break;
        else if (ch == KEY_UP) { if (row > 0) --row; else if (sec >= 2) { sec = 1; row = in.n - 1; } fresh = true; }
        else if (ch == KEY_DOWN) {
            if (row < maxRow) ++row;
            else if (sec <= 1) { sec = 2; row = 0; }
            else if (sec == 2 && in.hasRequest) sec = 3;
            fresh = true;
        }
        else if (ch == KEY_LEFT) { if (col > 0) --col; fresh = true; }
        else if (ch == KEY_RIGHT) { if (col < in.m - 1) ++col; fresh = true; }
        else if (ch == '\t') {
            sec = (sec + 1) % (in.hasRequest ? 4 : 3);
            if (sec >= 2) row = 0;
            fresh = true;
        }
        else if (ch >= '0' && ch <= '9') {
            int& v = cellRef();
            int d = ch - '0';
            v = fresh ? d : (v * 10 + d > 99 ? v : v * 10 + d);
            fresh = false;
        }
        else if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) { int& v = cellRef(); v /= 10; fresh = false; }
        else if (ch == 'P') { in.resize(in.n + 1, in.m); }
        else if (ch == 'p') { in.resize(in.n - 1, in.m); if (row >= in.n) row = in.n - 1; }
        else if (ch == 'R') { in.resize(in.n, in.m + 1); }
        else if (ch == 'r') { in.resize(in.n, in.m - 1); if (col >= in.m) col = in.m - 1; }
        else if (ch == 't' || ch == 'T') {
            in.givenTotal = !in.givenTotal;
            msg = in.givenTotal ? "Now the bottom row is TOTAL instances: Available will be calculated."
                                : "Now the bottom row is AVAILABLE (free) instances.";
            msgCol = C_YELLOW;
        }
        else if (ch == 'k' || ch == 'K') { in.hasRequest = !in.hasRequest; if (!in.hasRequest && sec == 3) sec = 2; }
        else if (ch == '<' || ch == ',') { if (in.reqProc > 0) in.reqProc--; }
        else if (ch == '>' || ch == '.') { if (in.reqProc < in.n - 1) in.reqProc++; }
        else if (ch == 'e' || ch == 'E') {
            in = SolverInput::textbook();
            sec = row = col = 0;
            msg = "Textbook example (Silberschatz) loaded.";
            msgCol = C_GREEN;
        }
        else if (ch == 'c' || ch == 'C') {
            int n = in.n, m = in.m;
            in = SolverInput{};
            in.resize(n, m);
            for (auto& r : in.alloc) for (int& v : r) v = 0;
            for (auto& r : in.max) for (int& v : r) v = 0;
            sec = row = col = 0;
            msg = "All values cleared.";
            msgCol = C_YELLOW;
        }
        else if (ch == 's' || ch == 'S' || ch == '\n' || ch == KEY_ENTER) {
            SolverResult r = solveBankers(in);
            if (!r.ok) { msg = r.error; msgCol = C_RED; continue; }
            playSolution(in, r);
            msg = r.summary;
            msgCol = r.safe ? C_GREEN : C_RED;
        }
    }
}
