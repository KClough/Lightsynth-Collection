// neon_lite (NATIVE.md, step 2): the SDK's logging macros, on our own small log (src\lite_runtime.cpp) - the same
// line format as the SDK's ("[time] [info] [core] [t<thread>] text"), to --log_file or logs\neon.log.
#pragma once

#include <fmt/format.h>

#include <string>
#include <string_view>

namespace neon_lite {
enum class Level { Debug, Info, Warn, Error };
void Log(Level level, std::string_view text);
}  // namespace neon_lite

namespace rex {
void FlushLogging();
}  // namespace rex

#define REXLOG_DEBUG(...) ::neon_lite::Log(::neon_lite::Level::Debug, ::fmt::format(__VA_ARGS__))
#define REXLOG_INFO(...) ::neon_lite::Log(::neon_lite::Level::Info, ::fmt::format(__VA_ARGS__))
#define REXLOG_WARN(...) ::neon_lite::Log(::neon_lite::Level::Warn, ::fmt::format(__VA_ARGS__))
#define REXLOG_ERROR(...) ::neon_lite::Log(::neon_lite::Level::Error, ::fmt::format(__VA_ARGS__))
#define REXCPU_DEBUG(...) REXLOG_DEBUG(__VA_ARGS__)
#define REXCPU_WARN(...) REXLOG_WARN(__VA_ARGS__)
#define REXKRNL_WARN(...) REXLOG_WARN(__VA_ARGS__)
