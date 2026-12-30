// Win32 helpers: clipboard, URL open, soft tones, foreground/cursor checks.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "platform.h"

#include <windows.h>
#include <shellapi.h>
#include <mmsystem.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace platform {
namespace {

constexpr double kPi = 3.14159265358979323846;

std::wstring Utf8ToWide(const std::string& s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  if (n <= 0) return std::wstring();
  std::wstring w((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

std::string WideToUtf8(const wchar_t* p, int len) {
  if (!p || len <= 0) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, p, len, nullptr, 0, nullptr, nullptr);
  if (n <= 0) return std::string();
  std::string s((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, p, len, s.data(), n, nullptr, nullptr);
  return s;
}

std::string WideToUtf8(const std::wstring& w) {
  return WideToUtf8(w.data(), (int)w.size());
}

// ---- tiny in-memory WAV for the start/stop notes ----
std::vector<char> MakeWav(const std::vector<std::pair<double, double>>& notes) {
  const int rate = 44100;
  std::vector<int16_t> pcm;
  const int fade = (int)(rate * 0.012);
  const int gap = (int)(rate * 0.012);
  for (const auto& note : notes) {
    const double freq = note.first;
    const int count = (int)(rate * note.second);
    for (int i = 0; i < count; ++i) {
      double env = 0.18;
      if (i < fade) env *= (double)i / (double)fade;
      if (i > count - fade) env *= (double)(count - i) / (double)fade;
      double t = (double)i / (double)rate;
      // Mostly sine with a little second harmonic so it sounds soft, not harsh.
      double s = std::sin(2.0 * kPi * freq * t) * 0.85 +
                 std::sin(4.0 * kPi * freq * t) * 0.15;
      pcm.push_back((int16_t)(s * env * 32767.0));
    }
    for (int i = 0; i < gap; ++i) pcm.push_back(0);
  }
  const uint32_t dataBytes = (uint32_t)(pcm.size() * sizeof(int16_t));
  std::vector<char> wav(44 + dataBytes);
  auto put32 = [&](size_t at, uint32_t v) { std::memcpy(wav.data() + at, &v, 4); };
  auto put16 = [&](size_t at, uint16_t v) { std::memcpy(wav.data() + at, &v, 2); };
  std::memcpy(wav.data() + 0, "RIFF", 4);
  put32(4, 36 + dataBytes);
  std::memcpy(wav.data() + 8, "WAVE", 4);
  std::memcpy(wav.data() + 12, "fmt ", 4);
  put32(16, 16);
  put16(20, 1);                 // PCM
  put16(22, 1);                 // mono
  put32(24, (uint32_t)rate);
  put32(28, (uint32_t)(rate * 2));
  put16(32, 2);                 // block align
  put16(34, 16);                // bits per sample
  std::memcpy(wav.data() + 36, "data", 4);
  put32(40, dataBytes);
  if (dataBytes) std::memcpy(wav.data() + 44, pcm.data(), dataBytes);
  return wav;
}

const std::vector<char>& StartWav() {
  static const std::vector<char> wav =
      MakeWav({{659.25, 0.090}, {880.00, 0.120}});   // rising: E5 -> A5
  return wav;
}

const std::vector<char>& StopWav() {
  static const std::vector<char> wav =
      MakeWav({{659.25, 0.090}, {440.00, 0.120}});   // falling: E5 -> A4
  return wav;
}

std::wstring WindowClassName(HWND hwnd) {
  wchar_t buf[128];
  int n = GetClassNameW(hwnd, buf, 128);
  if (n <= 0) return std::wstring();
  return std::wstring(buf, (size_t)n);
}

bool IsShellClass(const std::wstring& cls) {
  return cls == L"Progman" || cls == L"WorkerW" || cls == L"Shell_TrayWnd" ||
         cls == L"Shell_SecondaryTrayWnd" || cls == L"NotifyIconOverflowWindow";
}

} // namespace

std::string GetClipboardText() {
  for (int attempt = 0; attempt < 5; ++attempt) {
    if (!OpenClipboard(nullptr)) {
      Sleep(5);
      continue;
    }
    std::string out;
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    if (data) {
      const wchar_t* p = (const wchar_t*)GlobalLock(data);
      if (p) {
        out = WideToUtf8(p, (int)wcslen(p));
        GlobalUnlock(data);
      }
    }
    CloseClipboard();
    return out;
  }
  return std::string();
}

bool SetClipboardText(const std::string& text) {
  std::wstring w = Utf8ToWide(text);
  for (int attempt = 0; attempt < 5; ++attempt) {
    if (!OpenClipboard(nullptr)) {
      Sleep(5);
      continue;
    }
    bool ok = false;
    if (EmptyClipboard()) {
      SIZE_T bytes = (w.size() + 1) * sizeof(wchar_t);
      HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
      if (mem) {
        void* dst = GlobalLock(mem);
        if (dst) {
          std::memcpy(dst, w.c_str(), bytes);
          GlobalUnlock(mem);
          if (SetClipboardData(CF_UNICODETEXT, mem)) {
            ok = true;          // clipboard owns the memory now
          } else {
            GlobalFree(mem);
          }
        } else {
          GlobalFree(mem);
        }
      }
    }
    CloseClipboard();
    return ok;
  }
  return false;
}

void OpenUrl(const std::string& url) {
  if (url.empty()) return;
  std::wstring w = Utf8ToWide(url);
  if (w.empty()) return;
  ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void PlayNote(int kind) {
  const std::vector<char>& wav = (kind == 2) ? StopWav() : StartWav();
  if (wav.empty()) return;
  PlaySoundW((LPCWSTR)wav.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

bool CursorHidden() {
  CURSORINFO ci;
  std::memset(&ci, 0, sizeof(ci));
  ci.cbSize = sizeof(ci);
  if (!GetCursorInfo(&ci)) return false;
  return (ci.flags & CURSOR_SHOWING) == 0;
}

std::string ForegroundProcessName() {
  HWND fg = GetForegroundWindow();
  if (!fg) return std::string();
  DWORD pid = 0;
  GetWindowThreadProcessId(fg, &pid);
  if (!pid) return std::string();
  HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!proc) return std::string();
  wchar_t path[1024];
  DWORD len = 1024;
  std::string out;
  if (QueryFullProcessImageNameW(proc, 0, path, &len)) {
    std::wstring full(path, (size_t)len);
    size_t slash = full.find_last_of(L"\\/");
    std::wstring base = (slash == std::wstring::npos) ? full : full.substr(slash + 1);
    out = WideToUtf8(base);
  }
  CloseHandle(proc);
  return out;
}

bool IsGameForeground() {
  HWND fg = GetForegroundWindow();
  if (!fg) return false;
  HWND desktop = GetDesktopWindow();
  if (fg == desktop) return false;
  std::wstring cls = WindowClassName(fg);
  if (cls == L"InfiniteMacro" || IsShellClass(cls)) return false;
  std::string proc = ForegroundProcessName();
  if (proc.empty()) return true;
  for (char& c : proc) {
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
  }
  if (proc == "explorer.exe") return false;
  return true;
}

} // namespace platform
