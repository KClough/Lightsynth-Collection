// On-screen readout (see readout.h): an ImGui window over the picture. It exists only while shown - with any
// ImGui dialog present the SDK's presenter paints on the UI thread (see the Galaga port's notes) - and it never
// takes focus or input, so the keyboard keeps driving Neon.

#include "readout.h"

#include <rex/ui/imgui_dialog.h>

#include <imgui.h>

#include <chrono>
#include <mutex>
#include <string>

namespace neon_readout {
namespace {

std::mutex g_mutex;
Info g_info;

// XInput button bits, in the order they are listed.
struct ButtonName {
  uint16_t bit;
  const char* name;
};
constexpr ButtonName Buttons[] = {{0x1000, "A"},  {0x2000, "B"},     {0x4000, "X"},    {0x8000, "Y"},
                                  {0x0100, "LB"}, {0x0200, "RB"},    {0x0010, "Start"}, {0x0001, "Up"},
                                  {0x0002, "Down"}, {0x0004, "Left"}, {0x0008, "Right"}};

class ReadoutDialog : public rex::ui::ImGuiDialog {
 public:
  explicit ReadoutDialog(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO&) override {
    const Info info = Latest();
    ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.55f);
    constexpr ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                       ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                                       ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("Neon##readout", nullptr, Flags)) {
      if (info.bank >= 0)
        ImGui::Text("Bank %d   Slot %d", info.bank + 1, info.slot + 1);
      if (info.preset >= 0)
        ImGui::Text("Preset %d of %d", info.preset + 1, info.preset_count);
      ImGui::Text("Music: %s", info.music.empty() ? "-" : info.music.c_str());
      ImGui::Text("%.0f fps", info.fps);

      std::string held;
      for (const ButtonName& button : Buttons) {
        if (info.buttons & button.bit)
          held += std::string(held.empty() ? "" : " ") + button.name;
      }
      ImGui::Text("Held: %s", held.empty() ? "-" : held.c_str());
      if (info.buttons & 0x0100)
        ImGui::TextUnformatted("LB: D-pad edits layer parameters (X / Y / both: other pairs)");

      ImGui::Separator();
      ImGui::TextUnformatted("D-pad / arrows: left-right preset, up-down bank (up = previous)");
      ImGui::TextUnformatted("Sticks / WASD + IJKL   A B X Y / Space B X Y");
      ImGui::TextUnformatted("LB RB / Q E   Start / Enter: reset layers   Back / Tab / Esc: settings");
      ImGui::TextUnformatted("Music: O = files, Shift+O = a folder, or drop them on the window");
    }
    ImGui::End();
  }
};

// Deletes itself when its time is up (ImGuiDialog::Close), so it is created with new and not owned.
class HintDialog : public rex::ui::ImGuiDialog {
 public:
  HintDialog(rex::ui::ImGuiDrawer* drawer, std::string text, double seconds)
      : ImGuiDialog(drawer),
        text_(std::move(text)),
        until_(std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                                       std::chrono::duration<double>(seconds))) {}
  ~HintDialog() override {
    if (current_ == this)
      current_ = nullptr;
  }
  void Dismiss() { dismissed_ = true; }

  static inline HintDialog* current_ = nullptr;

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (dismissed_ || std::chrono::steady_clock::now() >= until_) {
      Close();
      return;
    }
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.7f);
    constexpr ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                       ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                                       ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("Neon##hint", nullptr, Flags))
      ImGui::TextUnformatted(text_.c_str());
    ImGui::End();
  }

 private:
  std::string text_;
  std::chrono::steady_clock::time_point until_;
  bool dismissed_ = false;
};

}  // namespace

void ShowHint(rex::ui::ImGuiDrawer* drawer, const char* text, double seconds) {
  if (HintDialog::current_ != nullptr)
    HintDialog::current_->Dismiss();
  HintDialog::current_ = new HintDialog(drawer, text, seconds);
}

void Publish(const Info& info) {
  std::lock_guard lock(g_mutex);
  g_info = info;
}

Info Latest() {
  std::lock_guard lock(g_mutex);
  return g_info;
}

std::unique_ptr<rex::ui::ImGuiDialog> CreateReadoutDialog(rex::ui::ImGuiDrawer* drawer) {
  return std::make_unique<ReadoutDialog>(drawer);
}

}  // namespace neon_readout
