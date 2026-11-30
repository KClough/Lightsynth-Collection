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
#include <map>
#include <string>

#include "vlm2_bank.h"
#include "vlm2_firmware.h"
#include "vlm2_render.h"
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

// --records: vlm2rec --records dumps (r<frame>_<k>.rec: the target after k records of that frame's job, MPE2's local
// memory with it). Each record of the routines we have is run on dump k-1 (+ the previous frame's last dump as the
// source) and compared with dump k over the 176x120 view.
struct Rec {
  uint32_t frame = 0, k = 0, tag = 0, target = 0;
  std::vector<uint8_t> px;  // 360 x 120 x 4
  vlm2::Local local;
  std::vector<uint8_t> bank;  // version 2: the bank as it was (empty: take the firmware's)
};

static bool LoadRec(const fs::path& p, Rec& r) {
  FILE* f = _wfopen(p.c_str(), L"rb");
  if (!f) return false;
  uint32_t h[6];
  r.px.resize(360 * 120 * 4);
  const bool ok = fread(h, 4, 6, f) == 6 && h[0] == 0x43523256 && fread(r.px.data(), 1, r.px.size(), f) == r.px.size() &&
                  fread(r.local.b, 1, sizeof r.local.b, f) == sizeof r.local.b;
  uint32_t n = 0;
  if (ok && h[1] >= 2 && fread(&n, 4, 1, f) == 1 && n <= (1u << 20)) {
    r.bank.resize(n);
    if (fread(r.bank.data(), 1, n, f) != n) r.bank.clear();
  }
  fclose(f);
  r.frame = h[2]; r.k = h[3]; r.tag = h[4]; r.target = h[5];
  return ok;
}

static int Records(const fs::path& dir, int only, const vlm2::Bank* bank) {
  std::map<uint32_t, std::map<uint32_t, Rec>> fr;
  for (auto& e : fs::directory_iterator(dir)) {
    if (e.path().extension() != ".rec") continue;
    Rec r;
    if (!LoadRec(e.path(), r)) { fprintf(stderr, "can't read %s\n", e.path().filename().string().c_str()); return 1; }
    const uint32_t f = r.frame, k = r.k;
    fr[f][k] = std::move(r);
  }
  struct Score { int n = 0; double exact = 0, diff = 0; int maxd = 0; long changed = 0, wrong = 0; };
  std::map<int, Score> score;
  bool first_bad = true;
  for (auto& [f, ks] : fr) {
    auto prev = fr.find((f - 1) & 0x7FFF);
    if (prev == fr.end() || prev->second.empty() || !ks.count(0)) continue;
    const Rec& last = prev->second.rbegin()->second;
    if ((last.tag >> 8 & 0xFF) == 0xFF) continue;
    for (auto& [k, after] : ks) {
      if (k == 0 || !ks.count(k - 1)) continue;
      const int routine = int(after.tag & 0xFF), variant = int(after.tag >> 8 & 0xFF);
      const Rec& before = ks.at(k - 1);
      std::vector<uint8_t> out = before.px, src = last.px;
      vlm2::Ctx ctx;
      ctx.m = after.local;
      std::vector<uint8_t> live = before.bank;  // the routines may write it (7's shape stream, 2.3's textures)
      if (live.empty() && bank) live = bank->bytes;
      if (!live.empty()) { ctx.bank = live.data(); ctx.bank_size = live.size(); }
      const vlm2::Frame s{src.data(), 360}, d{out.data(), 360};
      bool have = true;
      if (routine == 5) vlm2::Feedback(ctx, s, d);
      else if (routine == 1 && variant == 2) vlm2::Layer(ctx, d);
      else if (routine == 6) vlm2::Object(ctx, d);
      else if (routine == 7) vlm2::Rays(ctx);
      else have = false;
      const int id = routine * 100 + (routine == 1 || routine == 7 ? variant : 0);
      if (!have || (only >= 0 && routine != only)) continue;
      if (routine == 7) {  // no pixels: the bank it wrote (in words) against the dump's
        if (after.bank.size() != live.size() || before.bank.size() != live.size()) continue;
        long changed = 0, wrong = 0;
        for (size_t i = 0; i + 4 <= live.size(); i += 4) {
          if (memcmp(&before.bank[i], &after.bank[i], 4)) ++changed;
          if (memcmp(&live[i], &after.bank[i], 4)) {
            if (first_bad) {
              first_bad = false;
              printf("frame %u record %u (%d): first bank difference at +%05zx: want %02x%02x%02x%02x, got %02x%02x%02x%02x\n",
                     f, k - 1, id, i, after.bank[i], after.bank[i + 1], after.bank[i + 2], after.bank[i + 3], live[i],
                     live[i + 1], live[i + 2], live[i + 3]);
            }
            ++wrong;
          }
        }
        Score& sc = score[id];
        sc.exact += wrong ? 0 : 1;
        sc.changed += changed;
        sc.wrong += wrong;
        ++sc.n;
        continue;
      }
      if (const char* dump = getenv("VLM2_DUMP")) {  // "frame:k" -> logs\vlm2_dump.bin (our 360 x 120 result)
        unsigned df = 0, dk = 0;
        if (sscanf(dump, "%u:%u", &df, &dk) == 2 && df == f && dk == k)
          if (FILE* fp = fopen("logs/vlm2_dump.bin", "wb")) { fwrite(out.data(), 1, out.size(), fp); fclose(fp); }
      }
      long exact = 0, changed = 0, wrong = 0;
      double diff = 0;
      int maxd = 0;
      for (int y = 0; y < vlm2::kViewH; ++y)
        for (int x = 0; x < vlm2::kViewW; ++x) {
          const uint8_t* p = &after.px[(y * 360 + x) * 4];
          const uint8_t* q = &out[(y * 360 + x) * 4];
          const int dd = abs(p[0] - q[0]) + abs(p[1] - q[1]) + abs(p[2] - q[2]);
          const uint8_t* b = &before.px[(y * 360 + x) * 4];
          if (p[0] != b[0] || p[1] != b[1] || p[2] != b[2]) ++changed;
          if (dd) ++wrong;
          if (!dd) ++exact;
          else if (first_bad) {
            first_bad = false;
            printf("frame %u record %u (%d): first difference at %d,%d: want %02x %02x %02x, got %02x %02x %02x\n",
                   f, k - 1, id, x, y, p[0], p[1], p[2], q[0], q[1], q[2]);
          }
          diff += dd;
          maxd = (std::max)(maxd, dd);
        }
      Score& sc = score[id];
      const double n = double(vlm2::kViewW) * vlm2::kViewH;
      sc.exact += exact / n;
      sc.diff += diff / (n * 3);
      sc.maxd = (std::max)(sc.maxd, maxd);
      sc.changed += changed;
      sc.wrong += wrong;
      ++sc.n;
    }
  }
  for (auto& [r, sc] : score)
    printf("routine %d.%d: %d records, exact pixels %.2f%%, mean |diff| %.4f, max %d; wrong %ld of the %ld it changed\n",
           r / 100, r % 100, sc.n, sc.n ? 100 * sc.exact / sc.n : 0.0, sc.n ? sc.diff / sc.n : 0.0, sc.maxd, sc.wrong,
           sc.changed);
  if (score.empty()) printf("no records of the routines we have\n");
  return 0;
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
  std::string firmware, pairs, records, v;
  bool list = false;
  int routine = -1;
  for (int i = 1; i < argc; ++i) {
    if (Arg(argv[i], "--firmware", v)) firmware = v;
    else if (Arg(argv[i], "--records", v)) records = v;
    else if (Arg(argv[i], "--routine", v)) routine = atoi(v.c_str());
    else if (Arg(argv[i], "--list", v)) list = true;
    else if (Arg(argv[i], "--pairs", v)) pairs = v;
    else { fprintf(stderr, "vlm2test: unknown option %s\n", argv[i]); return 2; }
  }
  if (!pairs.empty()) return Pairs(fs::u8path(pairs));
  if (!records.empty() && firmware.empty()) return Records(fs::u8path(records), routine, nullptr);
  if (firmware.empty()) { fprintf(stderr, "usage: vlm2test --firmware=<file> --list\n"); return 2; }
  vlm2::Firmware fw;
  std::string err;
  if (!vlm2::LoadFirmware(fs::u8path(firmware), fw, err)) { fprintf(stderr, "firmware: %s\n", err.c_str()); return 1; }
  printf("PE %s, %zu sections, bank at %08X (%zu bytes)\n", fw.version.c_str(), fw.sections.size(), fw.bank_addr,
         fw.bank.size());
  vlm2::Bank bank;
  if (!vlm2::ParseBank(fw.bank, bank, err)) { fprintf(stderr, "bank: %s\n", err.c_str()); return 1; }
  if (list) List(bank);
  if (!records.empty()) return Records(fs::u8path(records), routine, &bank);
  return 0;
}
