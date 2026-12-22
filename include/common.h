// =====================================================================
//  Deadlock Defuser: The Resource Tycoon
//  common.h - shared types, constants and small helpers
// =====================================================================
#pragma once

#include <array>
#include <string>
#include <vector>

constexpr int NRES    = 3;   // number of resource types
constexpr int MAXAPPS = 5;   // maximum number of application threads

// A vector of resource amounts: [MEM, CPU, GPU]
using Vec = std::array<int, NRES>;

inline const char* RES_NAMES[NRES] = {"MEM", "CPU", "GPU"};
inline const char* RES_LONG[NRES]  = {"Memory (GB)", "CPU Cores", "GPU Units"};

// Names of the five applications
inline const char* APP_NAMES[MAXAPPS] = {
    "VideoEditor", "WebBrowser", "GameEngine", "AI-Trainer", "MusicStudio"};

// ---------- vector helpers ----------
inline bool lessEq(const Vec& a, const Vec& b) {
    for (int j = 0; j < NRES; ++j) if (a[j] > b[j]) return false;
    return true;
}
inline bool isZero(const Vec& a) {
    for (int j = 0; j < NRES; ++j) if (a[j] != 0) return false;
    return true;
}
inline Vec add(const Vec& a, const Vec& b) {
    Vec r{}; for (int j = 0; j < NRES; ++j) r[j] = a[j] + b[j]; return r;
}
inline Vec sub(const Vec& a, const Vec& b) {
    Vec r{}; for (int j = 0; j < NRES; ++j) r[j] = a[j] - b[j]; return r;
}
inline int sum(const Vec& a) {
    int s = 0; for (int v : a) s += v; return s;
}
inline std::string vecStr(const Vec& a) {
    std::string s;
    for (int j = 0; j < NRES; ++j) {
        if (j) s += ' ';
        s += std::to_string(a[j]);
    }
    return s;
}

// Monotonic clock in seconds (defined in resource_manager.cpp)
double nowSec();
