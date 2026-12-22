// =====================================================================
//  tui_rag.cpp - ASCII drawing of the Resource Allocation Graph
//
//     ( P0 VideoEditor ) ----2--->  [ MEM  ####oooo ]     request
//                        <---1----                         allocation
//  red = the edges of the circular wait (deadlock)
// =====================================================================
#include "tui.h"
#include "ui.h"
#include <ncurses.h>
#include <cstdlib>
#include <utility>
#include <vector>

static void plot(int y, int x, char c, int color, bool bold, int top, int left, int h, int w) {
    if (y < top || y >= top + h || x < left || x >= left + w) return;
    if (color) attron(COLOR_PAIR(color));
    if (bold) attron(A_BOLD);
    mvaddch(y, x, c);
    if (bold) attroff(A_BOLD);
    if (color) attroff(COLOR_PAIR(color));
}

// Bresenham line, choosing - / \ | according to the direction of each step.
// Returns the points so a label can be placed along the line.
static std::vector<std::pair<int, int>> line(int y0, int x0, int y1, int x1, int color, bool bold,
                                             int top, int left, int h, int w) {
    std::vector<std::pair<int, int>> pts;
    int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (!(x0 == x1 && y0 == y1)) {
        int e2 = 2 * err, nx = x0, ny = y0;
        if (e2 >= dy) { err += dy; nx += sx; }
        if (e2 <= dx) { err += dx; ny += sy; }
        char c = (ny == y0) ? '-' : (nx == x0 ? '|' : ((ny - y0) * (nx - x0) > 0 ? '\\' : '/'));
        plot(y0, x0, c, color, bold, top, left, h, w);
        pts.push_back({y0, x0});
        x0 = nx;
        y0 = ny;
    }
    return pts;
}

void drawRagAscii(const RagModel& m, int top, int left, int height, int width) {
    // ---- geometry ----
    const int appW = 20;                         // "( P0 VideoEditor  )"
    const int resW = 20;                         // "[ MEM ####oooo ]"
    int appX = left + 1;
    int resX = left + width - resW - 1;
    int gTop = top + 1, gH = height - 3;         // leave a title and a legend row
    if (resX - (appX + appW) < 12) resX = appX + appW + 12;

    int appY[MAXAPPS], resY[NRES];
    int stepA = m.n > 1 ? (gH - 2) / (m.n - 1) : 0;
    if (stepA > 4) stepA = 4;
    int spanA = stepA * (m.n - 1);
    for (int i = 0; i < m.n; ++i) appY[i] = gTop + (gH - 2 - spanA) / 2 + i * stepA;
    int stepR = (gH - 2) / (NRES - 1);
    if (stepR > 6) stepR = 6;
    int spanR = stepR * (NRES - 1);
    for (int j = 0; j < NRES; ++j) resY[j] = gTop + (gH - 2 - spanR) / 2 + j * stepR;

    // ---- title ----
    put(top, left + 1, "RESOURCE ALLOCATION GRAPH", C_CYAN, true);
    if (m.deadlock) put(top, left + 28, "DEADLOCK: the circular wait is drawn in RED", C_RED, true);
    else put(top, left + 28, "no cycle -> no deadlock", C_GREEN, true);

    // ---- edges: normal ones first, hot (cycle) ones on top ----
    for (int pass = 0; pass < 2; ++pass) {
        for (const RagEdge& e : m.edges) {
            if (e.hot != (pass == 1)) continue;
            int col = e.hot ? C_RED : (e.request ? C_YELLOW : C_GREEN);
            int ax = appX + appW, rx = resX - 1;
            std::vector<std::pair<int, int>> pts;
            if (e.request) {                          // app (row y) -> resource (row ry)
                pts = line(appY[e.app], ax, resY[e.res], rx, col, e.hot, top, left, height, width);
                plot(resY[e.res], rx, '>', col, true, top, left, height, width);
            } else {                                  // resource (row ry+1) -> app (row y+1)
                pts = line(resY[e.res] + 1, rx, appY[e.app] + 1, ax, col, e.hot, top, left, height, width);
                plot(appY[e.app] + 1, ax, '<', col, true, top, left, height, width);
            }
            // the number of instances, written ON the line (different apps' lines
            // meet at the same arrow, so the middle of the line keeps them apart)
            if (!pts.empty()) {
                auto mid = pts[pts.size() * (e.request ? 2 : 1) / 3];
                std::string c = "(" + std::to_string(e.count) + ")";
                for (size_t k = 0; k < c.size(); ++k)
                    plot(mid.first, mid.second + (int)k - 1, c[k], col, true, top, left, height, width);
            }
        }
    }

    // ---- application nodes ----
    for (int i = 0; i < m.n; ++i) {
        int col = m.dead[i] ? C_RED : (m.done[i] ? C_BLUE : C_CYAN);
        char buf[40];
        snprintf(buf, sizeof buf, "( P%d %-11.11s )", i, m.names[i].c_str());
        put(appY[i], appX, buf, col, true);
        snprintf(buf, sizeof buf, "  holds %-8s", vecStr(m.alloc[i]).c_str());
        put(appY[i] + 1, appX, buf, m.dead[i] ? C_RED : C_NORMAL, false);
    }
    // ---- resource nodes: # = in use, o = free ----
    for (int j = 0; j < NRES; ++j) {
        int used = m.total[j] - m.available[j];
        std::string bar;
        for (int k = 0; k < m.total[j] && k < 12; ++k) bar += (k < used ? '#' : 'o');
        char buf[40];
        snprintf(buf, sizeof buf, "[ %s %-12s]", RES_NAMES[j], bar.c_str());
        put(resY[j], resX, buf, C_MAGENTA, true);
        snprintf(buf, sizeof buf, "  free %d of %d", m.available[j], m.total[j]);
        put(resY[j] + 1, resX, buf, C_NORMAL, false);
    }

    // ---- legend ----
    int ly = top + height - 1;
    put(ly, left + 1, "App -(n)-> Res", C_YELLOW, true);
    put(ly, left + 16, "= waits for n", C_NORMAL);
    put(ly, left + 32, "App <-(n)- Res", C_GREEN, true);
    put(ly, left + 47, "= holds n", C_NORMAL);
    put(ly, left + 59, "RED = circular wait", C_RED, true);
    put(ly, left + 80, "# used o free", C_MAGENTA);
}
