// vlm_fx.cpp - see vlm_fx.h.
#include "vlm_fx.h"

#include <cstdint>
#include <random>

#ifdef VLM_WITH_EMULATOR
extern "C" uint8_t jagMemSpace[];   // the Jaguar's address space, big-endian (Virtual Jaguar; vlmcheck.exe only)
#endif

namespace vlm_fx {
namespace {

#ifdef VLM_WITH_EMULATOR
constexpr uint32_t kImatrix = 0x1AF068;   // word: bank, 0-based
constexpr uint32_t kSkid = 0x1AF05E;      // word: effect, 1-9
constexpr uint32_t kAction = 0x1AE524;    // long: routine to run on the next frame (0 = none)
constexpr uint32_t kGm = 0x196814;        // gm: load bank imatrix + effect skid

uint16_t R16(uint32_t a) { return uint16_t(jagMemSpace[a] << 8 | jagMemSpace[a + 1]); }
uint32_t R32(uint32_t a) { return uint32_t(R16(a)) << 16 | R16(a + 2); }
void W16(uint32_t a, uint16_t v) {
  jagMemSpace[a] = uint8_t(v >> 8);
  jagMemSpace[a + 1] = uint8_t(v);
}
void W32(uint32_t a, uint32_t v) {
  W16(a, uint16_t(v >> 16));
  W16(a + 2, uint16_t(v));
}
#endif

// Names (2026-11-24). VLM never had any - the CD player showed
// "bank-effect" only (Jaguar CD manual p12) - so these are ours, from how each one looks playing a 120 bpm track
// (frame sheets: logs/vlmfx/bank<n>.png). Bank 9 is near black here (mean brightness < 3 of 255, with loud music
// and button presses too): named for what little shows. Bank 10 = the splash screen's, the Jaguar logo over each.
const char* const kNames[kBanks][kEffects] = {
    {"Pink Star Mandala", "Blue Flower Wheel", "Jewelled Kaleidoscope", "Violet Starburst", "Cyan Diamond Rings",
     "Golden Lattice", "Orange Bloom", "Green Fireflies", "Ember Pentagram"},
    {"Purple Star Blades", "Spark Scatter", "Red Moth", "Blue Lotus Pool", "Pink Sunwheel", "Neon Horizon",
     "Teal Star Lattice", "Lime Hexagram", "Octagon Ring"},
    {"Spinning Star", "Colour Bars", "Shattered Rainbow", "Rainbow Frames", "Melting Spectrum", "Light Beam",
     "Blue Whirlpool", "Psychedelic Vortex", "Flower Power Swirl"},
    {"Green Pulse Tunnel", "Confetti Cloud", "Rainbow Nautilus", "Comet Streak", "Paint Splash", "Blue Spider Web",
     "Magenta Pinwheel", "Blue Petal Cross", "Pink Tidal Smear"},
    {"Ice Fountain", "Fire Fern", "Rainbow Wheel", "Pink Pentacle", "Wave Strata", "Teal Starburst Grid",
     "Golden Arch", "Blue Cascade", "Spectrum Curtain"},
    {"Butterfly Dots", "Dot Wings", "Dot Globe", "Sunflower", "Mirror Twins", "Yellow Propeller",
     "Coral Kaleidoscope", "Spiral Galaxy", "Sun Swirl"},
    {"Fountain Glow", "Twisting Ribbon", "Rose Cross", "Dot Whirlwind", "Phoenix Wings", "Fire Cross",
     "Rising Streams", "Blue Pinwheel", "Golden Quartet"},
    {"Amethyst Fronds", "Sunflower Rays", "Neon Eye", "Dust Storm", "Spirograph Rings", "Pink Mosaic", "Lace Wings",
     "Pinwheel Knot", "Cyan Knotwork"},
    {"Stardust", "Night Lattice", "Ghost Mandala", "Ghost Web", "Deep Night", "Midnight", "Violet X", "Faint Dust",
     "Shard Mirror"},
    {"Jaguar Rings", "Jaguar Sparks", "Jaguar Prism", "Jaguar Aurora", "Jaguar Flare", "Jaguar Shards",
     "Rainbow Jaguar", "Jaguar Web", "Jaguar Radar"},
};

int Index(Choice c) { return c.bank * kEffects + (c.effect - 1); }
Choice FromIndex(int i) { return Choice{i / kEffects, i % kEffects + 1}; }

}  // namespace

#ifdef VLM_WITH_EMULATOR
Choice Current() {
  Choice c{R16(kImatrix), R16(kSkid)};
  if (c.bank < 0 || c.bank >= kBanks) c.bank = 0;
  if (c.effect < 1 || c.effect > kEffects) c.effect = 1;
  return c;
}

bool Select(Choice c) {
  if (R32(kAction) != 0) return false;   // VLM hasn't run the last one yet
  W16(kImatrix, uint16_t(c.bank));
  W16(kSkid, uint16_t(c.effect));
  W32(kAction, kGm);
  return true;
}
#endif

std::string Name(Choice c) {
  return std::to_string(c.bank + 1) + "-" + std::to_string(c.effect) + "  " + kNames[c.bank][c.effect - 1];
}

Choice Step(Choice c, int by, bool hidden) {
  const int n = (hidden ? kBanks : kBanks - 1) * kEffects;
  return FromIndex(((Index(c) + by) % n + n) % n);
}

Choice StepBank(Choice c, int by, bool hidden) {
  const int n = hidden ? kBanks : kBanks - 1;
  c.bank = ((c.bank + by) % n + n) % n;
  return c;
}

// Mostly black even in loud music (mostly black with occasional flashes of pixel patterns):
// mean brightness < 5 of 255 and near black (< 4) at 4 or more of 10 moments over a minute of logs\long.wav
// (logs/vdark). Left to the d-pad, like bank 9.
bool Dark(Choice c) {
  static const Choice kDark[] = {{2, 1}, {5, 1}, {1, 3}, {0, 9}, {5, 6}, {6, 8}};   // 3-1 6-1 2-3 1-9 6-6 7-8
  for (const Choice& d : kDark)
    if (d.bank == c.bank && d.effect == c.effect) return true;
  return false;
}

Choice Random(Choice not_this) {
  static std::mt19937 rng{std::random_device{}()};
  const int n = kChanceBanks * kEffects;   // (banks 1-8)
  int i;
  do i = int(rng() % uint32_t(n));
  while (i == Index(not_this) || Dark(FromIndex(i)));
  return FromIndex(i);
}

Choice Next(Choice c) {
  const int n = kChanceBanks * kEffects;
  int i = c.bank < kChanceBanks ? (Index(c) + 1) % n : 0;
  while (Dark(FromIndex(i))) i = (i + 1) % n;
  return FromIndex(i);
}

}  // namespace vlm_fx
