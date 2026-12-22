// =====================================================================
//  rag.h - Resource Allocation Graph model (drawn by both UIs)
//
//    request edge    : application  ->  resource   (it is waiting for it)
//    allocation edge : resource     ->  application (it holds it)
//    "hot" edges     : the edges that form the circular wait (deadlock)
// =====================================================================
#pragma once
#include <string>
#include <vector>
#include "common.h"

struct RagEdge {
    int app = 0;
    int res = 0;
    bool request = false;   // true: app -> res,  false: res -> app
    int count = 0;          // number of instances on this edge
    bool hot = false;       // part of the deadlock cycle
};

struct RagModel {
    int n = 0;
    std::string names[MAXAPPS];
    Vec total{}, available{};
    std::array<Vec, MAXAPPS> alloc{}, req{};
    std::array<bool, MAXAPPS> done{}, dead{};
    std::vector<RagEdge> edges;
    bool deadlock = false;
};

RagModel buildRag(int n, const std::string* names, const Vec& total, const Vec& available,
                  const std::array<Vec, MAXAPPS>& alloc, const std::array<Vec, MAXAPPS>& req,
                  const std::array<bool, MAXAPPS>& done);
