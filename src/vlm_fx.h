// vlm_fx.h - choosing the Virtual Light Machine's effect from the PC.
//
// On the Jaguar CD the effect is chosen on the keypad: hold *, press the bank digit, then the effect digit, let go
// of * (vlm.s no_ed .. setbth). That ends in three writes, which we make directly between frames: imatrix = bank
// (0-based), skid = effect (1-9), action = gm (VLM's routine that loads the bank and the effect; it runs on VLM's next
// frame and clears action). Banks 1-9 as on the Jaguar, plus bank 10: the splash screen's bank, which the keypad
// can't reach (mwenge's SECRET_EFFECTS.md, "buried treasure").
// Addresses: reference/vlm/utils/vlm-syms.txt, checked against the core in VirtualLightMachine.jag.
#pragma once

#include <string>

namespace vlm_fx {

constexpr int kBanks = 10, kEffects = 9;

struct Choice {
  int bank = 0;    // 0-based (0 = "bank 1")
  int effect = 1;  // 1-9
};

// The emulated VLM (vlmcheck.exe only): what it shows now (its own variables).
Choice Current();
// Asks VLM to load this one; false while VLM is still busy with an earlier choice (try again next frame).
bool Select(Choice c);
// "3-8  Psychedelic Vortex": bank-effect as VLM's own readout, then our name (vlm_fx.cpp kNames).
std::string Name(Choice c);

// Stepping through all of them in order: bank 1 effect 1 .. bank 10 effect 9 (hidden: include bank 10).
Choice Step(Choice c, int by, bool hidden);
Choice StepBank(Choice c, int by, bool hidden);
// Chance (auto change, random, the Lightshow) picks from banks 1-8 only: bank 10's effects all
// show the Jaguar logo over the effect and bank 9's are near black here. The d-pad still reaches both (bank 10
// with the hidden_bank setting).
constexpr int kChanceBanks = 8;
Choice Random(Choice not_this);
// The effects that sit mostly in black (3-1 6-1 2-3 1-9 6-6 7-8): chance skips them too (vlm_fx.cpp).
bool Dark(Choice c);
// Auto change "the next one": the following effect within banks 1-8 (from bank 9 or 10: 1-1).
Choice Next(Choice c);

}  // namespace vlm_fx
