// vlm2test: checks for the native VLM-2 (src/vlm2_*).
//   vlm2test --firmware=<nuon.zip | NUON.CD | flash dump> --list
//     the firmware's version and the bank as vlmdump.py prints its effect / record headers (to diff against it)
//   vlm2test --pairs=<dir of vlm2rec --state files>
//     renderer tests: each consecutive pair (state N -> the frame finished in state N+1). Checks the chain (N's
//     target = N+1's finished buffer; the other buffers untouched) and scores a renderer against the real frames
//     over the 176x120 view: exact pixels, mean |difference| per channel. Renderer for now: "previous frame" (the
//     baseline the real routines improve on).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "vlm2_bank.h"
#include "vlm2_firmware.h"
#include "vlm2_state.h"

namespace fs = std::filesystem;

static int Pairs(const fs::path& dir) {
  std::vector<fs::path> files;
  for (auto& e : fs::directory_iterator(dir))
    if (e.path().extension() == ".vst") files.push_back(e.path());
  std::sort(files.begin(), files.end());
  std::vector<vlm2::State> st(files.size());
  for (size_t i = 0; i < files.size(); ++i)
    if (!vlm2::LoadState(files[i], st[i])) {
      fprintf(stderr, "can't read %s\n", files[i].filename().string().c_str());
      return 1;
    }
  int pairs = 0, chain_bad = 0;
  double exact_sum = 0, diff_sum = 0;
  auto next = [](const vlm2::State& x, const vlm2::State& y) {
    return y.pe_frame == ((x.pe_frame + 1) & 0x7FFF) && x.effect == y.effect;
  };
  // The renderer starts a job as soon as VLMTick sends it, so a state's own copy of its target buffer may already be
  // part drawn: the target's contents before the job are the frame finished three frames earlier (three buffers in
  // turn), i.e. state N-2's finished frame. Pairs need N-2, N-1 (unused), N and N+1.
  for (size_t i = 2; i + 1 < st.size(); ++i) {
    const vlm2::State &c = st[i - 2], &a = st[i], &b = st[i + 1];
    if (!next(st[i - 2], st[i - 1]) || !next(st[i - 1], a) || !next(a, b)) continue;  // not consecutive
    const int target = a.IndexOf(a.packet[0]), source = a.IndexOf(a.fb_finished);
    const bool ok = target == b.IndexOf(b.fb_finished) && a.fbs[size_t(source)] == b.fbs[size_t(source)] &&
                    c.IndexOf(c.fb_finished) == target;
    if (!ok) { ++chain_bad; continue; }
    const std::vector<uint8_t>& before = c.Finished();  // the target's contents when the job starts
    (void)before;
    // the renderer under test: previous frame (source) as the new frame
    const std::vector<uint8_t>& want = b.Finished();
    const std::vector<uint8_t>& got = a.fbs[size_t(source)];
    long exact = 0;
    double diff = 0;
    for (int y = 0; y < vlm2::kViewH; ++y)
      for (int x = 0; x < vlm2::kViewW; ++x) {
        const uint8_t* p = &want[(y * vlm2::kFbW + x) * 4];
        const uint8_t* q = &got[(y * vlm2::kFbW + x) * 4];
        if (p[0] == q[0] && p[1] == q[1] && p[2] == q[2]) ++exact;
        diff += abs(p[0] - q[0]) + abs(p[1] - q[1]) + abs(p[2] - q[2]);
      }
    const double n = double(vlm2::kViewW) * vlm2::kViewH;
    exact_sum += exact / n;
    diff_sum += diff / (n * 3);
    ++pairs;
  }
  printf("%d pairs (%d broke the chain): exact pixels %.1f%%, mean |diff| %.2f\n", pairs, chain_bad,
         pairs ? 100 * exact_sum / pairs : 0.0, pairs ? diff_sum / pairs : 0.0);
  return chain_bad ? 1 : 0;
}

static bool Arg(const char* a, const char* name, std::string& v) {
  const size_t n = strlen(name);
  if (strncmp(a, name, n) != 0) return false;
  if (a[n] == '=') { v = a + n + 1; return true; }
  if (a[n] == 0) { v.clear(); return true; }
  return false;
}

static void List(const vlm2::Bank& b) {
  printf("%zu effects, %zu routines\n", b.effects.size(), b.routines.size());
  for (size_t i = 0; i < b.routines.size(); ++i) {
    const auto& r = b.routines[i];
    printf("  ov%-2zu code +%05x %4x -> %08x   data +%05x %4x -> %08x\n", i, r.code_off, r.code_size, r.code_dest,
           r.data_off, r.data_size, r.data_dest);
  }
  for (size_t e = 0; e < b.effects.size(); ++e) {
    const auto& fx = b.effects[e];
    printf("=== effect %zu  flags %02x  descriptor +%05x  program +%05x (%zu ops)\n", e, fx.flags, fx.desc_off,
           fx.prog_off, fx.program.size());
    for (size_t r = 0; r < fx.records.size(); ++r) {
      const auto& rec = fx.records[r];
      printf("  R%zu tag %04x.%02x%02x  overlay %d\n", r, rec.Type(), (rec.Tag() >> 8) & 0xFF, rec.Routine(),
             rec.Routine());
    }
  }
}

int main(int argc, char** argv) {
  std::string firmware, pairs, v;
  bool list = false;
  for (int i = 1; i < argc; ++i) {
    if (Arg(argv[i], "--firmware", v)) firmware = v;
    else if (Arg(argv[i], "--list", v)) list = true;
    else if (Arg(argv[i], "--pairs", v)) pairs = v;
    else { fprintf(stderr, "vlm2test: unknown option %s\n", argv[i]); return 2; }
  }
  if (!pairs.empty()) return Pairs(fs::u8path(pairs));
  if (firmware.empty()) { fprintf(stderr, "usage: vlm2test --firmware=<file> --list\n"); return 2; }
  vlm2::Firmware fw;
  std::string err;
  if (!vlm2::LoadFirmware(fs::u8path(firmware), fw, err)) { fprintf(stderr, "firmware: %s\n", err.c_str()); return 1; }
  printf("PE %s, %zu sections, bank at %08X (%zu bytes)\n", fw.version.c_str(), fw.sections.size(), fw.bank_addr,
         fw.bank.size());
  vlm2::Bank bank;
  if (!vlm2::ParseBank(fw.bank, bank, err)) { fprintf(stderr, "bank: %s\n", err.c_str()); return 1; }
  if (list) List(bank);
  return 0;
}
