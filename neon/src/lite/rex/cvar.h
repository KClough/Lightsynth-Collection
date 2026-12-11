// neon_lite (NATIVE.md, step 2): the SDK's command-line options (cvars), ours: --name=value (or --name for a
// bool), the same macros, the help text kept in the exe (the launcher looks for some of it).
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace rex::cvar {

bool Register(const char* name, bool& (*storage)(), const char* help);
bool Register(const char* name, int32_t& (*storage)(), const char* help);
bool Register(const char* name, std::string& (*storage)(), const char* help);
void Init(int argc, char** argv);
inline void ApplyEnvironment() {}
// A registered option's value by name, as text ("" if none).
std::string Text(std::string_view name);
template <class T>
T Query(std::string_view name);
template <>
inline bool Query<bool>(std::string_view name) {
  const std::string v = Text(name);
  return v == "1" || v == "true";
}

}  // namespace rex::cvar

#define REXCVAR_DECLARE(type, name) type& FLAGS_##name##_storage_()
#define REXCVAR_GET(name) (FLAGS_##name##_storage_())
#define REXCVAR_SET(name, value) (FLAGS_##name##_storage_() = (value))

#define REXCVAR_DEFINE_TYPED_(type, name, default_val, desc)          \
  type& FLAGS_##name##_storage_() {                                   \
    static type storage = (default_val);                              \
    return storage;                                                   \
  }                                                                   \
  [[maybe_unused]] static const bool FLAGS_##name##_registered_ =     \
      ::rex::cvar::Register(#name, &FLAGS_##name##_storage_, desc)

#define REXCVAR_DEFINE_BOOL(name, default_val, category, desc) REXCVAR_DEFINE_TYPED_(bool, name, default_val, desc)
#define REXCVAR_DEFINE_INT32(name, default_val, category, desc) \
  REXCVAR_DEFINE_TYPED_(int32_t, name, default_val, desc)
#define REXCVAR_DEFINE_STRING(name, default_val, category, desc) \
  REXCVAR_DEFINE_TYPED_(std::string, name, default_val, desc)
