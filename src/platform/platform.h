// Small Win32 helpers shared by UI and engine.
#pragma once
#include <string>

namespace platform {
std::string GetClipboardText();
bool SetClipboardText(const std::string& text);
void OpenUrl(const std::string& url);
void PlayNote(int kind);              // 1 = start, 2 = stop (two soft notes)
bool CursorHidden();                  // true while the game hides the cursor
bool IsGameForeground();              // foreground window is not ours and not the desktop
std::string ForegroundProcessName();
}
