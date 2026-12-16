#pragma once
#include <cstdio>
#include <cmath>
#include <string>
extern int g_fail, g_pass;
#define CHECK(cond) do { if (cond) g_pass++; else { g_fail++; std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_NEAR(a, b, eps) do { double _a = (a), _b = (b); if (std::fabs(_a - _b) <= (eps)) g_pass++; else { g_fail++; std::printf("  FAIL %s:%d  %s ~ %s  (%g vs %g)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)
#define SECTION(name) std::printf("[%s]\n", name)
