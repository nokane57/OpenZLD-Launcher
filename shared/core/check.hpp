#pragma once
#include <cstdio>
#include <exception>

inline int g_failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { std::printf("ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #cond); g_failures++; } } while (0)
template <class F> bool throws(F&& f) {
    try { f(); } catch (const std::exception&) { return true; }
    return false;
}
