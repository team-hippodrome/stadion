#pragma once
#include <memory>
#include <string>

namespace Fast {
class Fast3dWindow;
}

namespace Port {
// The launcher (launcher.cpp) in the game window: returns the chosen ROM after setting the save and Transfer Pak
// environment, or "" when the user quit. Shows nothing when "start directly" is on (unless Shift is held).
std::string RunLauncher(const std::shared_ptr<Fast::Fast3dWindow>& window, bool& restart);
// The fonts the port's windows draw during play (Port::CardFont) when the launcher did not show (Auto-play, a ROM
// given on the command line): before the first frame builds the font atlas.
void EnsureGameFonts();
// Adds the characters those windows need for the in-game text language to their fonts, when it is not the one they were
// last made for (the options screen changes it). Between two frames only: the font atlas is locked while one is drawn.
void UpdateGameFonts();
// Default recordings and saves follow the same data folder as the config on every platform.
// Desktop data lives beside the launcher artifact; Android/iOS use their writable app-files directory.
// SHIP_HOME explicitly overrides that directory.
// japanese: the save of the Japanese game (it keeps its own, see launcher.cpp's DefaultSave).
void UseShipHomeDefaults(bool japanese);
} // namespace Port
