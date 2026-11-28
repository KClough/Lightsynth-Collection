// The Windows file picker for choosing music while Neon runs (O key: files, Shift+O: a folder).

#pragma once

#include <filesystem>
#include <vector>

namespace neon_picker {

// Shows the standard open dialog, owned by `owner` (an HWND), and blocks until it closes: music files (several
// may be chosen) or, with folder = true, one folder. Empty if cancelled. Call on a thread of its own, not the UI
// thread - the dialog runs its own message loop.
std::vector<std::filesystem::path> PickMusic(void* owner, bool folder);

}  // namespace neon_picker
