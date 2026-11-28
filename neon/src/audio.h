// Audio input for Neon: plays music files or listens to the PC's own output, and turns the newest samples into
// the 20 spectrum band levels Neon reads each frame.

#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace neon_audio {

constexpr int BandCount = 20;

// A path from UTF-8 text (the command line, SDL).
inline std::filesystem::path PathFromUtf8(const std::string& text) {
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

// Starts the source chosen by --neon_audio: a file or folder (played through the default output device),
// "fake" (a built-in test signal), or empty for loopback capture of whatever the PC is playing.
void Start();

// Switches to music files while running (drag and drop, the file picker): files as given and folders searched
// recursively, played in that order and looping, from whatever was playing before. Any thread; it reads the
// disk, so not the UI thread. False if nothing in them can be played - what was playing then carries on.
bool PlayFiles(const std::vector<std::filesystem::path>& sources);

// Back to listening to whatever the PC plays (the settings menu), from files or the test signal. False if loopback
// capture can't start (the test signal then).
bool ListenToPc();

// Band levels 0..1, low to high, for the frame being drawn. seconds = time since the first frame (fake signal).
void GetBands(float out[BandCount], double seconds);

// What is playing, for the log and window title ("" if nothing in particular).
std::string NowPlaying();

}  // namespace neon_audio
