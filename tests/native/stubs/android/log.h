// Host-test stub of <android/log.h> (the real header comes with the NDK on a phone build).
#pragma once
#include <cstdio>
#define ANDROID_LOG_ERROR 6
#define __android_log_print(prio, tag, ...) (std::fprintf(stderr, "[%s] ", tag), std::fprintf(stderr, __VA_ARGS__), std::fprintf(stderr, "\n"))
