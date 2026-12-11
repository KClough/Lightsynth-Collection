// vlm_menu.cpp - see vlm_menu.h.
#include "vlm_menu.h"

#include "controls.h"
#include "crt_menu.h"
#include "settings.h"

namespace vlm_menu {
namespace {

// controls:: functions (index 0 = none).
enum Fn { kNone, kJagA, kJagB, kJagC, kNextFx, kPrevFx, kNextBank, kPrevBank, kRandom, kAuto, kFnCount };

// Edges with auto-repeat for held steps (0.45 s, then 8 a second).
struct Repeat {
  bool was = false;
  uint64_t next = 0;
  bool Fire(bool held, uint64_t now) {
    bool fire = false;
    if (held && !was) { fire = true; next = now + 450'000'000ull; }
    else if (held && now >= next) { fire = true; next = now + 125'000'000ull; }
    was = held;
    return fire;
  }
};

}  // namespace

void Install(bool from_launcher) {
  //                                             a      b      x      y        lb       rb       lt     rt     start  ls     rs
  const int defaults[controls::kButtonCount] = {kJagA, kJagB, kJagC, kRandom, kPrevFx, kNextFx, kNone, kNone, kAuto, kNone, kNone};
  controls::Setup({{"jag_a", "Jaguar A (trigger)"},
                   {"jag_b", "Jaguar B (trigger)"},
                   {"jag_c", "Jaguar C (trigger)"},
                   {"next_fx", "Next effect"},
                   {"prev_fx", "Previous effect"},
                   {"next_bank", "Next bank"},
                   {"prev_bank", "Previous bank"},
                   {"random_fx", "Random effect"},
                   {"auto_fx", "Auto change on / off"}},
                  defaults);
  menu::SetAccent(1.f, 120 / 255.f, 220 / 255.f);
  menu::SetPausedNote(false);   // the light show goes on behind the menu
  menu::Page p;
  p.Button("Resume", menu::kClose, true);
  p.Header("EFFECTS");
  p.Choice("Auto change", "auto_fx", {"0", "15", "30", "60", "120", "beats"},
           {"Off", "Every 15 s", "Every 30 s", "Every minute", "Every 2 minutes", "With the music (32 beats)"})
      ->def_value = "60";
  p.Choice("Auto change picks", "auto_order", {"random", "next"}, {"At random", "The next one"});
  // (auto change and random pick from banks 1-8 only - vlm_fx kChanceBanks; this is the d-pad's reach)
  p.Choice("Hidden bank 10 (Jaguar logo)", "hidden_bank", {"1", "0"}, {"On the d-pad", "Left out"});
  p.Choice("Show the effect's name", "show_names", {"1", "0"}, {"Yes", "No"});
  p.Header("MUSIC");
  p.Number("Music level into VLM", "music_gain", 0.25, 4.0, 0.25, "%.2f", 1.0);
  p.Button("Restart the light machine", kReset, true);
  p.Header("CONTROLS");
  p.Info("D-pad left / right", "Effect");
  p.Info("D-pad up / down", "Bank");
  p.Info("Left stick", "Steer the effect");
  p.Info("Right stick", "CRT++ trails");
  p.Info("Number row - =", "Jaguar keypad (- is *, = is #)");
  p.Info("Back / Esc", "This menu");
  p.Binds();
  p.Header("PICTURE");
  p.Button("Fullscreen", menu::kToggleFullscreen);
  p.Choice("Widescreen", "widescreen", {"1", "0"}, {"As wide as the screen", "4:3 as the Jaguar"});
  p.Choice("Picture scaling", "picture_filter", {"smooth", "sharp"}, {"Smooth (bilinear)", "Sharp pixels"});
  crt_menu::Add(p, 2, 2);
  p.Header("");
  p.Button(from_launcher ? "Return to launcher" : "Quit", menu::kQuit, true);
  menu::SetPage("VIRTUAL LIGHT MACHINE - SETTINGS", std::move(p));
}

Commands Read(SDL_Gamepad* pad, const bool* keys, uint64_t now) {
  Commands c;
  const uint32_t held = controls::Held(pad);
  auto fn = [&](int f) { return controls::FnHeld(held, f); };
  auto key = [&](SDL_Scancode s) { return keys && keys[s]; };
  auto button = [&](SDL_GamepadButton b) { return pad && SDL_GetGamepadButton(pad, b); };
  const int lx = pad ? SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) : 0;
  const int ly = pad ? SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) : 0;
  if (pad) {
    c.rx = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX) / 32767.f;
    c.ry = -SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY) / 32767.f;
  }

  auto set = [&](int bit, bool on) { if (on) c.jaguar.buttons |= uint16_t(1u << bit); };
  set(host::A, fn(kJagA) || key(SDL_SCANCODE_Z));
  set(host::B, fn(kJagB) || key(SDL_SCANCODE_X));
  set(host::Y, fn(kJagC) || key(SDL_SCANCODE_C));
  // The left stick = the Jaguar's d-pad: VLM's interactor (VLM mode).
  constexpr int kStick = 11500;   // ~35%
  set(host::LEFT, lx < -kStick);
  set(host::RIGHT, lx > kStick);
  set(host::UP, ly < -kStick);
  set(host::DOWN, ly > kStick);
  c.interact = c.jaguar.buttons != 0;
  if (keys) {
    static const SDL_Scancode digits[10] = {SDL_SCANCODE_0, SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3,
                                            SDL_SCANCODE_4, SDL_SCANCODE_5, SDL_SCANCODE_6, SDL_SCANCODE_7,
                                            SDL_SCANCODE_8, SDL_SCANCODE_9};
    for (int d = 0; d < 10; ++d)
      if (keys[digits[d]]) c.jaguar.keypad |= uint16_t(1u << d);
    if (keys[SDL_SCANCODE_MINUS]) c.jaguar.keypad |= 1u << 10;
    if (keys[SDL_SCANCODE_EQUALS]) c.jaguar.keypad |= 1u << 11;
  }

  static Repeat next_fx, prev_fx, next_bank, prev_bank;
  static bool was_random = false, was_auto = false;
  if (next_fx.Fire(fn(kNextFx) || button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || key(SDL_SCANCODE_RIGHT), now))
    c.effect_step = 1;
  if (prev_fx.Fire(fn(kPrevFx) || button(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || key(SDL_SCANCODE_LEFT), now))
    c.effect_step = -1;
  if (next_bank.Fire(fn(kNextBank) || button(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || key(SDL_SCANCODE_DOWN), now))
    c.bank_step = 1;
  if (prev_bank.Fire(fn(kPrevBank) || button(SDL_GAMEPAD_BUTTON_DPAD_UP) || key(SDL_SCANCODE_UP), now))
    c.bank_step = -1;
  const bool random = fn(kRandom) || key(SDL_SCANCODE_R), autof = fn(kAuto) || key(SDL_SCANCODE_SPACE);
  c.random = random && !was_random;
  c.toggle_auto = autof && !was_auto;
  was_random = random;
  was_auto = autof;
  return c;
}

}  // namespace vlm_menu
