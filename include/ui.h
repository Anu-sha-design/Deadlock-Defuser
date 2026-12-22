// =====================================================================
//  ui.h - small ncurses helper layer (colours, text, boxes, menus)
// =====================================================================
#pragma once
#include <string>
#include <vector>

enum Col {
    C_NORMAL = 0, C_GREEN, C_YELLOW, C_RED, C_CYAN, C_MAGENTA, C_BLUE,
    C_TITLE, C_SAFEBAR, C_UNSAFEBAR, C_DEADBAR, C_SELECT, C_BARFULL, C_BAREMPTY
};

constexpr int MIN_H = 34;
constexpr int MIN_W = 100;

void uiInit();
void uiShutdown();

void put(int y, int x, const std::string& s, int color = C_NORMAL, bool bold = false);
void putf(int y, int x, int color, bool bold, const char* fmt, ...);
void fillLine(int y, int color);
void drawBox(int y, int x, int h, int w, const std::string& title, int color = C_CYAN);
void drawBar(int y, int x, int width, double frac);

// Blocks until the terminal is at least MIN_H x MIN_W
void ensureSize();

// Simple vertical menu; returns the chosen index or -1 on Esc/q
int menu(const std::string& title, const std::string& subtitle,
         const std::vector<std::string>& items, const std::vector<std::string>& hints);

// Full-screen text page; waits for a key. Lines starting with '#' are headings.
void textPage(const std::string& title, const std::vector<std::string>& lines,
              int color = C_CYAN);

// Same as textPage, but returns the key that closed the page and shows
// `footer` on the last line (e.g. "[R] replay   [any key] continue").
int textPageKey(const std::string& title, const std::vector<std::string>& lines,
                int color, const std::string& footer);

int waitKey();

// Text shown at the bottom of the main menu
void setFooter(const std::string& f);
