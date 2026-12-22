// =====================================================================
//  ui.cpp - ncurses helpers
// =====================================================================
#include "ui.h"
#include <ncurses.h>
#include <clocale>
#include <cstdarg>
#include <cstdio>

static std::string g_footer = "OS Lab Project - BSCS 5th Semester";
void setFooter(const std::string& f) { g_footer = f; }

void uiInit() {
    setlocale(LC_ALL, "");
    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    if (has_colors()) {
        start_color();
        use_default_colors();
        init_pair(C_GREEN,    COLOR_GREEN,   -1);
        init_pair(C_YELLOW,   COLOR_YELLOW,  -1);
        init_pair(C_RED,      COLOR_RED,     -1);
        init_pair(C_CYAN,     COLOR_CYAN,    -1);
        init_pair(C_MAGENTA,  COLOR_MAGENTA, -1);
        init_pair(C_BLUE,     COLOR_BLUE,    -1);
        init_pair(C_TITLE,    COLOR_BLACK,   COLOR_CYAN);
        init_pair(C_SAFEBAR,  COLOR_BLACK,   COLOR_GREEN);
        init_pair(C_UNSAFEBAR,COLOR_BLACK,   COLOR_YELLOW);
        init_pair(C_DEADBAR,  COLOR_WHITE,   COLOR_RED);
        init_pair(C_SELECT,   COLOR_BLACK,   COLOR_WHITE);
        init_pair(C_BARFULL,  COLOR_BLACK,   COLOR_BLUE);
        init_pair(C_BAREMPTY, COLOR_BLACK,   COLOR_WHITE);
    }
}

void uiShutdown() {
    endwin();
}

void put(int y, int x, const std::string& s, int color, bool bold) {
    if (color) attron(COLOR_PAIR(color));
    if (bold) attron(A_BOLD);
    mvaddnstr(y, x, s.c_str(), COLS - x > 0 ? COLS - x : 0);
    if (bold) attroff(A_BOLD);
    if (color) attroff(COLOR_PAIR(color));
}

void putf(int y, int x, int color, bool bold, const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    put(y, x, buf, color, bold);
}

void fillLine(int y, int color) {
    attron(COLOR_PAIR(color));
    mvhline(y, 0, ' ', COLS);
    attroff(COLOR_PAIR(color));
}

void drawBox(int y, int x, int h, int w, const std::string& title, int color) {
    attron(COLOR_PAIR(color));
    mvhline(y, x + 1, ACS_HLINE, w - 2);
    mvhline(y + h - 1, x + 1, ACS_HLINE, w - 2);
    mvvline(y + 1, x, ACS_VLINE, h - 2);
    mvvline(y + 1, x + w - 1, ACS_VLINE, h - 2);
    mvaddch(y, x, ACS_ULCORNER);
    mvaddch(y, x + w - 1, ACS_URCORNER);
    mvaddch(y + h - 1, x, ACS_LLCORNER);
    mvaddch(y + h - 1, x + w - 1, ACS_LRCORNER);
    attroff(COLOR_PAIR(color));
    if (!title.empty()) put(y, x + 2, " " + title + " ", color, true);
}

void drawBar(int y, int x, int width, double frac) {
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    int full = (int)(frac * width + 0.5);
    attron(COLOR_PAIR(C_BARFULL));
    mvhline(y, x, ' ', full);
    attroff(COLOR_PAIR(C_BARFULL));
    attron(COLOR_PAIR(C_BAREMPTY));
    mvhline(y, x + full, ' ', width - full);
    attroff(COLOR_PAIR(C_BAREMPTY));
}

void ensureSize() {
    while (LINES < MIN_H || COLS < MIN_W) {
        erase();
        putf(0, 0, C_YELLOW, true, "Please enlarge the terminal to at least %d x %d",
             MIN_W, MIN_H);
        putf(1, 0, C_NORMAL, false, "Current size: %d x %d  (press any key after resizing)",
             COLS, LINES);
        refresh();
        timeout(-1);
        getch();
    }
}

int waitKey() {
    flushinp();
    timeout(-1);
    return getch();
}

int menu(const std::string& title, const std::string& subtitle,
         const std::vector<std::string>& items, const std::vector<std::string>& hints) {
    int sel = 0;
    timeout(-1);
    while (true) {
        ensureSize();
        erase();
        fillLine(0, C_TITLE);
        put(0, 2, title, C_TITLE, true);

        const char* logo[] = {
            " ____                 _ _            _      ____        __                     ",
            "|  _ \\  ___  __ _  __| | | ___   ___| | __ |  _ \\  ___ / _|_   _ ___  ___ _ __ ",
            "| | | |/ _ \\/ _` |/ _` | |/ _ \\ / __| |/ / | | | |/ _ \\ |_| | | / __|/ _ \\ '__|",
            "| |_| |  __/ (_| | (_| | | (_) | (__|   <  | |_| |  __/  _| |_| \\__ \\  __/ |   ",
            "|____/ \\___|\\__,_|\\__,_|_|\\___/ \\___|_|\\_\\ |____/ \\___|_|  \\__,_|___/\\___|_|   ",
        };
        int lx = (COLS - 82) / 2; if (lx < 0) lx = 0;
        for (int i = 0; i < 5; ++i) put(2 + i, lx, logo[i], C_RED, true);
        int sx = (COLS - (int)subtitle.size()) / 2;
        put(8, sx > 0 ? sx : 0, subtitle, C_YELLOW, true);

        int bx = (COLS - 60) / 2;
        drawBox(10, bx, (int)items.size() + 4, 60, "MAIN MENU", C_CYAN);
        for (int i = 0; i < (int)items.size(); ++i) {
            std::string line = "  " + items[i];
            line.resize(56, ' ');
            put(12 + i, bx + 2, line, i == sel ? C_SELECT : C_NORMAL, i == sel);
        }
        if (sel < (int)hints.size()) {
            int hy = 12 + (int)items.size() + 3;
            int hx = (COLS - (int)hints[sel].size()) / 2;
            put(hy, hx > 0 ? hx : 0, hints[sel], C_GREEN);
        }
        put(LINES - 2, 2, "[Up/Down] move   [Enter] select   [1-9] quick select   [Q] quit",
            C_CYAN);
        put(LINES - 1, 2, g_footer, C_BLUE);
        refresh();

        int ch = getch();
        if (ch == KEY_UP)   sel = (sel + (int)items.size() - 1) % (int)items.size();
        else if (ch == KEY_DOWN || ch == '\t') sel = (sel + 1) % (int)items.size();
        else if (ch == '\n' || ch == KEY_ENTER || ch == ' ') return sel;
        else if (ch >= '1' && ch <= '9' && ch - '1' < (int)items.size()) return ch - '1';
        else if (ch == 'q' || ch == 'Q' || ch == 27) return -1;
        else if (ch == KEY_RESIZE) continue;
    }
}

int textPageKey(const std::string& title, const std::vector<std::string>& lines, int color,
                const std::string& footer) {
    int top = 0;
    timeout(-1);
    flushinp();
    while (true) {
        ensureSize();
        erase();
        fillLine(0, C_TITLE);
        put(0, 2, title, C_TITLE, true);
        int rows = LINES - 3;
        for (int i = 0; i < rows && top + i < (int)lines.size(); ++i) {
            const std::string& l = lines[top + i];
            if (!l.empty() && l[0] == '#') put(2 + i, 2, l.substr(1), color, true);
            else if (!l.empty() && l[0] == '!') put(2 + i, 2, l.substr(1), C_YELLOW, true);
            else if (!l.empty() && l[0] == '+') put(2 + i, 2, l.substr(1), C_GREEN, false);
            else if (!l.empty() && l[0] == '-') put(2 + i, 2, l.substr(1), C_RED, false);
            else put(2 + i, 2, l);
        }
        bool more = top + rows < (int)lines.size();
        std::string f = footer.empty() ? "[any key] continue" : footer;
        if (more) f = "[Up/Down] scroll   " + f;
        put(LINES - 1, 2, f, C_CYAN);
        refresh();
        int ch = getch();
        if (ch == KEY_DOWN && more) ++top;
        else if (ch == KEY_UP && top > 0) --top;
        else if (ch == KEY_NPAGE && more) top += rows / 2;
        else if (ch == KEY_RESIZE) continue;
        else if (ch != KEY_DOWN && ch != KEY_UP && ch != KEY_NPAGE) return ch;
    }
}

void textPage(const std::string& title, const std::vector<std::string>& lines, int color) {
    textPageKey(title, lines, color, "");
}
