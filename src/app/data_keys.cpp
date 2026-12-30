// Key name table, display names, parser and default bind table.
// All tables and strings below are taken from Infinity.exe:
//   wide key-name table : file 0x17a960, 90 entries x 16 bytes (code, wchar_t* name)
//   default bind table  : file 0x1771e0, 31 entries x 24 bytes (label, action, key)
//   display names       : .rdata 0x177c90..0x177d3c
#include "app/data.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>

namespace app {

// ---------------------------------------------------------------------------
// 90-entry wide key-name table from the exe (AutoHotkey style names).
// ---------------------------------------------------------------------------
const struct WideKeyName kWideKeyNames[] = {
    {0x201, L"LButton"},
    {0x202, L"RButton"},
    {0x203, L"MButton"},
    {0x204, L"XButton1"},
    {0x205, L"XButton2"},
    {0x001, L"Escape"},
    {0x00e, L"Backspace"},
    {0x00f, L"Tab"},
    {0x01c, L"Enter"},
    {0x039, L"Space"},
    {0x03a, L"CapsLock"},
    {0x02a, L"LShift"},
    {0x036, L"RShift"},
    {0x01d, L"LControl"},
    {0x11d, L"RControl"},
    {0x038, L"LAlt"},
    {0x138, L"RAlt"},
    {0x02a, L"Shift"},
    {0x01d, L"Control"},
    {0x01d, L"LCtrl"},
    {0x11d, L"RCtrl"},
    {0x038, L"Alt"},
    {0x15b, L"LWin"},
    {0x15c, L"RWin"},
    {0x15d, L"AppsKey"},
    {0x03b, L"F1"},
    {0x03c, L"F2"},
    {0x03d, L"F3"},
    {0x03e, L"F4"},
    {0x03f, L"F5"},
    {0x040, L"F6"},
    {0x041, L"F7"},
    {0x042, L"F8"},
    {0x043, L"F9"},
    {0x044, L"F10"},
    {0x057, L"F11"},
    {0x058, L"F12"},
    {0x064, L"F13"},
    {0x065, L"F14"},
    {0x066, L"F15"},
    {0x067, L"F16"},
    {0x068, L"F17"},
    {0x069, L"F18"},
    {0x06a, L"F19"},
    {0x06b, L"F20"},
    {0x06c, L"F21"},
    {0x06d, L"F22"},
    {0x06e, L"F23"},
    {0x076, L"F24"},
    {0x045, L"Pause"},
    {0x046, L"ScrollLock"},
    {0x145, L"NumLock"},
    {0x137, L"PrintScreen"},
    {0x147, L"Home"},
    {0x148, L"Up"},
    {0x149, L"PgUp"},
    {0x14b, L"Left"},
    {0x14d, L"Right"},
    {0x14f, L"End"},
    {0x150, L"Down"},
    {0x151, L"PgDn"},
    {0x152, L"Insert"},
    {0x153, L"Delete"},
    {0x135, L"NumpadDiv"},
    {0x037, L"NumpadMult"},
    {0x04a, L"NumpadSub"},
    {0x04e, L"NumpadAdd"},
    {0x11c, L"NumpadEnter"},
    {0x053, L"NumpadDot"},
    {0x052, L"Numpad0"},
    {0x04f, L"Numpad1"},
    {0x050, L"Numpad2"},
    {0x051, L"Numpad3"},
    {0x04b, L"Numpad4"},
    {0x04c, L"Numpad5"},
    {0x04d, L"Numpad6"},
    {0x047, L"Numpad7"},
    {0x048, L"Numpad8"},
    {0x049, L"Numpad9"},
    {0x053, L"NumpadDel"},
    {0x052, L"NumpadIns"},
    {0x04f, L"NumpadEnd"},
    {0x050, L"NumpadDown"},
    {0x051, L"NumpadPgDn"},
    {0x04b, L"NumpadLeft"},
    {0x04c, L"NumpadClear"},
    {0x04d, L"NumpadRight"},
    {0x047, L"NumpadHome"},
    {0x048, L"NumpadUp"},
    {0x049, L"NumpadPgUp"},
};
const int kWideKeyNameCount =
    static_cast<int>(sizeof(kWideKeyNames) / sizeof(kWideKeyNames[0]));

// ---------------------------------------------------------------------------
// 31 action binds (labels, action names, default keys and output flag straight from the exe).
// Output flag = high dword 0x1 in the static table (game-key rows).
// ---------------------------------------------------------------------------
const BindDef kBinds[] = {
    {0, L"Edit", "Edit", 0x2e, false},
    {1, L"Select", "Select edit tiles", 0x18, true},
    {2, L"Reset", "Reset edit", 0x202, true},
    {3, L"Pickaxe", "Pickaxe slot", 0x02, true},
    {4, L"Toggle", "Toggle all macros", 0x42, false},
    {5, L"Wall", "Wall", 0x10, false},
    {6, L"Stairs", "Stairs", 0x12, false},
    {7, L"Floor", "Floor", 0x21, false},
    {8, L"Cone", "Cone", 0x2f, false},
    {9, L"Place", "Place building", 0x201, true},
    {10, L"Sprint", "Sprint", 0x2a, true},
    {11, L"PrefireKey", "Prefire trigger", 0x3e, false},
    {12, L"RetakeKey", "Wall Retake trigger", 0x3f, false},
    {13, L"MantleKey", "Zenn Mantle trigger", 0x40, false},
    {14, L"QuickFireKey", "Quick Fire trigger", 0x41, false},
    {15, L"HealKey", "Fast Heal trigger", 0x43, false},
    {16, L"PickupKey", "Pickup trigger", 0x44, false},
    {17, L"ComboKey", "Own combo trigger", 0x00, false},
    {18, L"Fire", "Fire / use item", 0x201, true},
    {19, L"Shotgun", "Shotgun slot", 0x03, true},
    {20, L"HealSlot", "Heal slot", 0x06, true},
    {21, L"Jump", "Jump / mantle", 0x39, true},
    {22, L"Crouch", "Crouch", 0x1d, true},
    {23, L"Interact", "Pickup / interact", 0x22, true},
    {24, L"AimKey", "Dynamic sensitivity", 0x00, false},
    {25, L"TurnKey", "Full turn finder", 0x57, false},
    {26, L"LookKey", "Look around", 0x38, false},
    {27, L"SingleKey", "Single edit trigger", 0x00, false},
    {28, L"DoubleKey", "Double edit trigger", 0x00, false},
    {29, L"SimpleKey", "Simple edit trigger", 0x00, false},
    {30, L"QuickResetKey", "Quick reset trigger", 0x3d, false},
};
const int kBindCount = static_cast<int>(sizeof(kBinds) / sizeof(kBinds[0]));

namespace {

// Scan codes from MapVirtualKeyW(..., MAPVK_VK_TO_VSC_EX) carry the extended
// prefix 0xE0 in the high byte; the app stores extended keys as 0x100 | scan.
// 0x136 is stored as 0x36 (RShift scan).
int NormalizeScan(unsigned s) {
  if ((s & 0xFF00u) == 0xE000u) s = 0x100u | (s & 0xFFu);
  if (s == 0x136u) s = 0x36u;
  return static_cast<int>(s);
}

std::wstring TrimWide(const std::wstring& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r' || s[a] == L'\n')) ++a;
  while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r' || s[b - 1] == L'\n')) --b;
  return s.substr(a, b - a);
}

std::wstring LowerAscii(std::wstring s) {
  for (auto& c : s) {
    if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
  }
  return s;
}

// Convert a virtual key to the app's scan-code format (0x100 | scan when extended).
int ScanFromVirtualKey(unsigned vk) {
  if (vk == 0) return 0;
  UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
  if (sc == 0) sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
  if (sc == 0) return 0;
  int r = NormalizeScan(sc);
  return (r > 0 && r < 0x200) ? r : 0;
}

// Accept a stored scan code from sc%x / vk%2xsc%x; only values below 0x200 are kept.
int ScanFromStored(unsigned sc) {
  int r = NormalizeScan(sc);
  return (r > 0 && r < 0x200) ? r : 0;
}

} // namespace

const wchar_t* WideKeyName(int code) {
  for (int i = 0; i < kWideKeyNameCount; ++i) {
    if (kWideKeyNames[i].code == code) return kWideKeyNames[i].name;
  }
  return nullptr;
}

std::string KeyDisplayName(int code) {
  // Human-readable display names from the exe (.rdata 0x177c90..0x177d3c).
  switch (code) {
    case 0x000: return "None";
    case 0x201: return "Left click";
    case 0x202: return "Right click";
    case 0x203: return "Middle click";
    case 0x204: return "Mouse 4";
    case 0x205: return "Mouse 5";
    case 0x02a: return "L Shift";
    case 0x036: return "R Shift";
    case 0x01d: return "L Ctrl";
    case 0x11d: return "R Ctrl";
    case 0x038: return "L Alt";
    case 0x138: return "R Alt";
    case 0x03a: return "Caps Lock";
    case 0x15b: return "L Win";
    case 0x15c: return "R Win";
    case 0x15d: return "Menu";
    case 0x149: return "Page Up";
    case 0x151: return "Page Down";
    default: break;
  }

  // Fallback: wide table name, without the L prefix.
  if (const wchar_t* w = WideKeyName(code)) {
    std::string out;
    for (const wchar_t* p = w; *p; ++p) {
      if (*p >= 0x20 && *p <= 0x7e) out.push_back(static_cast<char>(*p));
    }
    if (!out.empty()) return out;
  }

  // Single-character keys (letters, digits, punctuation) are not in the wide
  // table; the app shows the character the scan code produces.
  const unsigned scan = static_cast<unsigned>(code & 0xFF);
  const UINT vk = MapVirtualKeyW(scan, MAPVK_VSC_TO_VK);
  if (vk != 0) {
    const UINT ch = MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) & 0xFFFFu;
    if (ch >= 0x21 && ch <= 0x7e) return std::string(1, static_cast<char>(ch));
  }

  char buf[32];
  std::snprintf(buf, sizeof(buf), "Key 0x%X", code);
  return std::string(buf);
}

int ParseKeyName(const std::wstring& raw) {
  const std::wstring text = TrimWide(raw);
  if (text.empty()) return 0;

  // 1. Exact wide key names, case-insensitive (order matches the exe table).
  for (int i = 0; i < kWideKeyNameCount; ++i) {
    if (_wcsicmp(text.c_str(), kWideKeyNames[i].name) == 0) {
      return NormalizeScan(static_cast<unsigned>(kWideKeyNames[i].code));
    }
  }

  const std::wstring low = LowerAscii(text);

  // 2. Stored fallback forms written by the app: vk%2xsc%x, vk%2x, sc%x.
  if (low.size() > 2 && low.compare(0, 2, L"vk") == 0) {
    unsigned vk = 0, sc = 0;
    if (swscanf_s(low.c_str(), L"vk%2xsc%x", &vk, &sc) == 2) {
      return ScanFromStored(sc);
    }
    if (swscanf_s(low.c_str(), L"vk%2x", &vk) == 1) {
      return ScanFromVirtualKey(vk);
    }
    return 0;
  }
  if (low.size() > 2 && low.compare(0, 2, L"sc") == 0) {
    unsigned sc = 0;
    if (swscanf_s(low.c_str() + 2, L"%x", &sc) == 1) {
      return ScanFromStored(sc);
    }
    return 0;
  }

  // 3. Single character: VkKeyScanW -> virtual key -> MapVirtualKeyW(..., 4).
  if (text.size() == 1) {
    const SHORT vks = VkKeyScanW(text[0]);
    if (vks != -1) {
      const unsigned vk = static_cast<unsigned>(vks & 0xFF);
      const UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX); // 4
      const int r = NormalizeScan(sc);
      if (r > 0 && r < 0x200) return r;
    }
  }

  return 0;
}

int FindBindByLabel(const wchar_t* label) {
  if (!label) return -1;
  for (int i = 0; i < kBindCount; ++i) {
    if (_wcsicmp(kBinds[i].label, label) == 0) return i;
  }
  return -1;
}

} // namespace app
