// sampler.cpp - a small sampling profiler for our programs (no admin, no Visual Studio profiler needed).
//   sampler.exe <seconds> <out.txt> <exe> [args...]
// Starts the program, samples its main thread ~2000 times a second (suspend, walk the stack, resume), and after
// <seconds> writes a flat (self) and an inclusive profile by function, and the hottest lines. The exe needs a PDB
// (build it with -gcodeview and link /DEBUG: tools\build_prof.bat).
// Build: clang++ -std=c++20 -O2 tools\sampler.cpp -o sampler.exe -ldbghelp -lwinmm (in the VS environment).
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

int main(int argc, char** argv) {
  if (argc < 4) { std::fprintf(stderr, "sampler <seconds> <out.txt> <exe> [args...]\n"); return 1; }
  const double seconds = std::atof(argv[1]);
  const char* out_path = argv[2];
  std::string cmd = "\"" + std::string(argv[3]) + "\"";
  for (int i = 4; i < argc; ++i) cmd += " \"" + std::string(argv[i]) + "\"";
  STARTUPINFOA si{sizeof(si)};
  PROCESS_INFORMATION pi{};
  if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
    std::fprintf(stderr, "CreateProcess failed %lu\n", GetLastError());
    return 1;
  }
  Sleep(300);   // (the modules loaded)
  SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
  if (!SymInitialize(pi.hProcess, nullptr, TRUE)) std::fprintf(stderr, "SymInitialize failed\n");
  timeBeginPeriod(1);
  std::vector<std::vector<DWORD64>> stacks;
  const DWORD start = GetTickCount();
  while (GetTickCount() - start < DWORD(seconds * 1000)) {
    DWORD code = 0;
    if (GetExitCodeProcess(pi.hProcess, &code) && code != STILL_ACTIVE) break;
    if (SuspendThread(pi.hThread) == DWORD(-1)) break;
    CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_FULL;
    if (GetThreadContext(pi.hThread, &ctx)) {
      STACKFRAME64 sf{};
      sf.AddrPC.Offset = ctx.Rip; sf.AddrPC.Mode = AddrModeFlat;
      sf.AddrFrame.Offset = ctx.Rbp; sf.AddrFrame.Mode = AddrModeFlat;
      sf.AddrStack.Offset = ctx.Rsp; sf.AddrStack.Mode = AddrModeFlat;
      std::vector<DWORD64> st;
      for (int d = 0; d < 48; ++d) {
        if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, pi.hProcess, pi.hThread, &sf, &ctx, nullptr,
                         SymFunctionTableAccess64, SymGetModuleBase64, nullptr) || !sf.AddrPC.Offset)
          break;
        st.push_back(sf.AddrPC.Offset);
      }
      if (!st.empty()) stacks.push_back(std::move(st));
    }
    ResumeThread(pi.hThread);
    Sleep(0);
    SwitchToThread();
    // ~0.5 ms between samples
    LARGE_INTEGER f, a, b;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&a);
    do { QueryPerformanceCounter(&b); } while ((b.QuadPart - a.QuadPart) * 2000 < f.QuadPart);
  }
  SuspendThread(pi.hThread);
  // resolve
  std::unordered_map<DWORD64, std::string> fn_cache, line_cache;
  alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 512];
  auto fn = [&](DWORD64 a) -> const std::string& {
    auto it = fn_cache.find(a);
    if (it != fn_cache.end()) return it->second;
    auto* s = reinterpret_cast<SYMBOL_INFO*>(buf);
    s->SizeOfStruct = sizeof(SYMBOL_INFO);
    s->MaxNameLen = 511;
    DWORD64 disp = 0;
    std::string name = SymFromAddr(pi.hProcess, a, &disp, s) ? s->Name : "?";
    if (name == "?") {
      char m[64];
      std::snprintf(m, sizeof m, "?%llx", (unsigned long long)SymGetModuleBase64(pi.hProcess, a));
      name = m;
    }
    return fn_cache[a] = name;
  };
  auto line = [&](DWORD64 a) -> const std::string& {
    auto it = line_cache.find(a);
    if (it != line_cache.end()) return it->second;
    IMAGEHLP_LINE64 l{sizeof(l)};
    DWORD disp = 0;
    std::string r;
    if (SymGetLineFromAddr64(pi.hProcess, a, &disp, &l)) {
      std::string f = l.FileName;
      const size_t p = f.find_last_of("\\/");
      r = f.substr(p == std::string::npos ? 0 : p + 1) + ":" + std::to_string(l.LineNumber);
    } else r = "?";
    return line_cache[a] = r;
  };
  std::map<std::string, int> self, incl, lines;
  for (auto& st : stacks) {
    self[fn(st[0])]++;
    lines[fn(st[0]) + " " + line(st[0])]++;
    std::vector<std::string> seen;
    for (DWORD64 a : st) {
      const std::string& n = fn(a);
      if (std::find(seen.begin(), seen.end(), n) == seen.end()) { seen.push_back(n); incl[n]++; }
    }
  }
  TerminateProcess(pi.hProcess, 0);
  FILE* o = std::fopen(out_path, "w");
  if (!o) return 1;
  const double n = double(stacks.size());
  auto dump = [&](const char* title, std::map<std::string, int>& m, int top) {
    std::vector<std::pair<int, std::string>> v;
    for (auto& [k, c] : m) v.push_back({c, k});
    std::sort(v.rbegin(), v.rend());
    std::fprintf(o, "== %s (%zu samples)\n", title, stacks.size());
    for (int i = 0; i < int(v.size()) && i < top; ++i)
      std::fprintf(o, "%6.2f%%  %s\n", 100.0 * v[i].first / n, v[i].second.c_str());
    std::fprintf(o, "\n");
  };
  dump("self", self, 60);
  dump("inclusive", incl, 60);
  dump("lines", lines, 80);
  std::fclose(o);
  std::printf("%zu samples -> %s\n", stacks.size(), out_path);
  return 0;
}
