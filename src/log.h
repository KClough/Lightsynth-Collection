// log.h - one-line messages to stderr (the run log when started from the launcher).
#pragma once
#include <cstdio>
#define LOG(...) (std::fprintf(stderr, __VA_ARGS__), std::fputc('\n', stderr))
