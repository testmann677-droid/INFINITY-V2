// Configuration, profiles and persistence (Macros.json + profiles/<Name>.json).
#include "config.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wincrypt.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

namespace app {
namespace {

using json = nlohmann::json;

// ------------------------------------------------------------------ text helpers

std::wstring U8ToW(const std::string& s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  if (n <= 0) {
    n = MultiByteToWideChar(CP_ACP, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
  }
  std::wstring w((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
  return w;
}

std::string WToU8(const std::wstring& w) {
  if (w.empty()) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  if (n <= 0) return std::string();
  std::string s((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
  return s;
}

std::string LowerAscii(std::string s) {
  for (char& c : s) {
    unsigned char u = (unsigned char)c;
    if (u >= 'A' && u <= 'Z') c = (char)(u - 'A' + 'a');
  }
  return s;
}

bool IEquals(const std::string& a, const std::string& b) {
  return LowerAscii(a) == LowerAscii(b);
}

std::string NarrowLabel(const wchar_t* w) {
  if (!w) return std::string();
  return WToU8(std::wstring(w));
}

std::string JoinPath(const std::string& base, const std::string& name) {
  if (base.empty()) return name;
  char last = base.back();
  if (last == '\\' || last == '/') return base + name;
  return base + "\\" + name;
}

std::string StripTrailingSlash(std::string p) {
  while (p.size() > 3 && (p.back() == '\\' || p.back() == '/')) p.pop_back();
  if (p.size() == 2 && p[1] == ':') p.push_back('\\');
  for (char& c : p)
    if (c == '/') c = '\\';
  return p;
}

// ------------------------------------------------------------------ file helpers

bool ReadTextFile(const std::string& path, std::string& out) {
  out.clear();
  HANDLE h = CreateFileW(U8ToW(path).c_str(), GENERIC_READ,
                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER sz;
  if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 || sz.QuadPart > (64LL << 20)) {
    CloseHandle(h);
    return false;
  }
  out.resize((size_t)sz.QuadPart);
  DWORD rd = 0;
  BOOL ok = TRUE;
  if (!out.empty()) ok = ReadFile(h, &out[0], (DWORD)out.size(), &rd, nullptr);
  CloseHandle(h);
  if (!ok) {
    out.clear();
    return false;
  }
  out.resize((size_t)rd);
  return true;
}

bool WriteTextAtomic(const std::string& path, const std::string& text) {
  std::wstring wpath = U8ToW(path);
  std::wstring wtmp = wpath + L".tmp";
  HANDLE h = CreateFileW(wtmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  DWORD written = 0;
  BOOL ok = TRUE;
  const char* p = text.data();
  size_t left = text.size();
  while (left > 0) {
    DWORD chunk = (DWORD)std::min<size_t>(left, 1u << 24);
    ok = WriteFile(h, p, chunk, &written, nullptr);
    if (!ok || written != chunk) break;
    p += chunk;
    left -= chunk;
  }
  if (ok) FlushFileBuffers(h);
  CloseHandle(h);
  if (!ok || left != 0) {
    DeleteFileW(wtmp.c_str());
    return false;
  }
  if (!MoveFileExW(wtmp.c_str(), wpath.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    if (!CopyFileW(wtmp.c_str(), wpath.c_str(), FALSE)) {
      DeleteFileW(wtmp.c_str());
      return false;
    }
    DeleteFileW(wtmp.c_str());
  }
  return true;
}

void BackupDamagedFile(const std::string& path) {
  if (!FileExists(path)) return;
  std::string suffix = std::to_string((long long)time(nullptr));
  for (int i = 0; i < 1000; ++i) {
    std::string dst = path + ".bad." + suffix + (i ? ("-" + std::to_string(i)) : std::string());
    if (FileExists(dst)) continue;
    std::wstring wsrc = U8ToW(path);
    std::wstring wdst = U8ToW(dst);
    if (MoveFileExW(wsrc.c_str(), wdst.c_str(), 0)) return;
    // fall back to copy + delete so the original is never lost
    if (CopyFileW(wsrc.c_str(), wdst.c_str(), FALSE)) {
      SetFileAttributesW(wsrc.c_str(), FILE_ATTRIBUTE_NORMAL);
      DeleteFileW(wsrc.c_str());
      return;
    }
  }
}

std::string DumpJson(const json& j) {
  try {
    return j.dump(2, ' ', false, json::error_handler_t::replace);
  } catch (...) {
    return "{}";
  }
}

// ------------------------------------------------------------------ small JSON readers

bool GetBool(const json& j, const char* key, bool def) {
  if (!j.is_object()) return def;
  auto it = j.find(key);
  if (it == j.end()) return def;
  if (it->is_boolean()) return it->get<bool>();
  if (it->is_number_integer()) return it->get<long long>() != 0;
  if (it->is_number_float()) return it->get<double>() != 0.0;
  return def;
}

int GetInt(const json& j, const char* key, int def, int lo, int hi) {
  if (!j.is_object()) return def;
  auto it = j.find(key);
  if (it == j.end()) return def;
  long long v = def;
  if (it->is_number_integer()) v = it->get<long long>();
  else if (it->is_number_unsigned()) v = (long long)it->get<unsigned long long>();
  else if (it->is_number_float()) {
    double d = it->get<double>();
    if (d != d) return def;
    v = (long long)d;
  } else if (it->is_boolean()) {
    v = it->get<bool>() ? 1 : 0;
  } else {
    return def;
  }
  if (v < lo) v = lo;
  if (v > hi) v = hi;
  return (int)v;
}

std::string GetStr(const json& j, const char* key, const std::string& def) {
  if (!j.is_object()) return def;
  auto it = j.find(key);
  if (it == j.end() || !it->is_string()) return def;
  return it->get<std::string>();
}

std::string SanitizeText(const std::string& in) {
  // nlohmann accepts UTF-8; invalid bytes are replaced by dump(error_handler replace).
  return in;
}

const SettingDef* FindSetting(const FeatureDef& f, const std::string& key) {
  for (int i = 0; i < f.settingCount; ++i) {
    if (f.settings && f.settings[i].key && key == f.settings[i].key) return &f.settings[i];
  }
  return nullptr;
}

int SanitizeSettingValue(const SettingDef& s, int v) {
  switch (s.type) {
    case SetType::Toggle:
      return v != 0 ? 1 : 0;
    case SetType::IntSlider: {
      if (v < s.minv) v = s.minv;
      if (v > s.maxv) v = s.maxv;
      return v;
    }
    case SetType::Choice: {
      int count = s.choiceCount > 0 ? s.choiceCount : 1;
      if (v < 0) v = 0;
      if (v >= count) v = count - 1;
      return v;
    }
    case SetType::Key:
    default:
      return v;
  }
}

// ------------------------------------------------------------------ engine JSON

json EngineToJson(const EngineConfig& cfg) {
  json root = json::object();

  json features = json::object();
  // stable order: every defined feature, then any extra id in the map
  for (int i = 0; i < kFeatureCount; ++i) {
    const FeatureDef& f = kFeatures[i];
    if (!f.id) continue;
    auto onIt = cfg.on.find(f.id);
    bool on = (onIt != cfg.on.end()) ? onIt->second : false;
    json fj = json::object();
    fj["on"] = on;
    json vals = json::object();
    // defaults from the feature definition first, then overrides from the config
    for (int s = 0; s < f.settingCount; ++s) {
      if (!f.settings || !f.settings[s].key) continue;
      if (f.settings[s].type == SetType::Key) continue;
      vals[f.settings[s].key] = f.settings[s].def;
    }
    auto vit = cfg.vals.find(f.id);
    if (vit != cfg.vals.end()) {
      for (const auto& kv : vit->second) vals[kv.first] = kv.second;
    }
    fj["vals"] = vals;
    features[f.id] = fj;
  }
  for (const auto& kv : cfg.on) {
    if (features.contains(kv.first)) continue;
    json fj = json::object();
    fj["on"] = kv.second;
    json vals = json::object();
    auto vit = cfg.vals.find(kv.first);
    if (vit != cfg.vals.end()) {
      for (const auto& v : vit->second) vals[v.first] = v.second;
    }
    fj["vals"] = vals;
    features[kv.first] = fj;
  }
  root["features"] = features;

  json keys = json::object();
  for (int i = 0; i < kBindCount && i < (int)cfg.keys.size(); ++i) {
    keys[NarrowLabel(kBinds[i].label)] = cfg.keys[(size_t)i];
  }
  root["keys"] = keys;

  json tuning = json::object();
  tuning["fps"] = json::array({cfg.fps[0], cfg.fps[1]});
  tuning["ping"] = json::array({cfg.ping[0], cfg.ping[1]});
  tuning["displayLimit"] = cfg.displayLimit;
  tuning["tuneFor"] = cfg.tuneFor;
  tuning["tuningOn"] = cfg.tuningOn;
  root["tuning"] = tuning;
  json gate = json::object();
  gate["on"] = cfg.tuningOn;
  root["gate"] = gate;

  json combo = json::array();
  for (const auto& step : cfg.combo) {
    json item = json::object();
    item["t"] = step.first;
    item["k"] = step.second;
    combo.push_back(item);
  }
  root["combo"] = combo;

  root["aim"] = json::array({cfg.aim[0], cfg.aim[1], cfg.aim[2], cfg.aim[3]});
  root["aimValid"] = cfg.aimValid;
  return root;
}

bool JsonToEngine(const json& root, EngineConfig& out) {
  if (!root.is_object()) return false;
  EngineConfig c;
  c.setDefaults();

  auto fit = root.find("features");
  if (fit != root.end() && fit->is_object()) {
    for (auto it = fit->begin(); it != fit->end(); ++it) {
      const std::string id = it.key();
      int fi = FindFeature(id.c_str());
      if (fi < 0) continue;  // unknown feature ids are ignored
      const FeatureDef& fd = kFeatures[fi];
      if (!it.value().is_object()) continue;
      const json& fj = it.value();
      auto oit = fj.find("on");
      if (oit != fj.end() && (oit->is_boolean() || oit->is_number())) {
        c.on[id] = GetBool(fj, "on", false);
      }
      const json* vals = nullptr;
      auto vit = fj.find("vals");
      if (vit != fj.end() && vit->is_object()) vals = &*vit;
      else {
        auto sit = fj.find("settings");
        if (sit != fj.end() && sit->is_object()) vals = &*sit;
      }
      if (vals) {
        for (auto v = vals->begin(); v != vals->end(); ++v) {
          const SettingDef* sd = FindSetting(fd, v.key());
          if (!sd) continue;  // unknown setting keys are ignored
          if (!(v.value().is_number() || v.value().is_boolean())) continue;
          int raw = 0;
          if (v.value().is_boolean()) raw = v.value().get<bool>() ? 1 : 0;
          else if (v.value().is_number_integer()) raw = v.value().get<int>();
          else raw = (int)v.value().get<double>();
          c.vals[id][v.key()] = SanitizeSettingValue(*sd, raw);
        }
      }
    }
  }
  // Edit assist keeps its stored settings, but is never on by itself.
  c.on["assist"] = false;

  auto kit = root.find("keys");
  if (kit != root.end() && kit->is_object()) {
    for (int i = 0; i < kBindCount && i < (int)c.keys.size(); ++i) {
      const std::string label = NarrowLabel(kBinds[i].label);
      auto it = kit->find(label);
      if (it == kit->end()) continue;
      if (it->is_number_integer()) {
        long long v = it->get<long long>();
        if (v < 0) v = 0;
        if (v > 0x3ff) v = 0x3ff;
        c.keys[(size_t)i] = (int)v;
      } else if (it->is_number_unsigned()) {
        long long v = (long long)it->get<unsigned long long>();
        if (v < 0) v = 0;
        if (v > 0x3ff) v = 0x3ff;
        c.keys[(size_t)i] = (int)v;
      } else if (it->is_string()) {
        int code = ParseKeyName(U8ToW(it->get<std::string>()));
        c.keys[(size_t)i] = code;
      }
    }
  }

  auto tit = root.find("tuning");
  if (tit != root.end() && tit->is_object()) {
    const json& t = *tit;
    auto fpsIt = t.find("fps");
    if (fpsIt != t.end() && fpsIt->is_array() && fpsIt->size() == 2 &&
        (*fpsIt)[0].is_number() && (*fpsIt)[1].is_number()) {
      int lo = (int)(*fpsIt)[0].get<double>();
      int hi = (int)(*fpsIt)[1].get<double>();
      if (lo < 5) lo = 5;
      if (lo > 900) lo = 900;
      if (hi < 5) hi = 5;
      if (hi > 900) hi = 900;
      if (lo > hi) std::swap(lo, hi);
      c.fps = {lo, hi};
    }
    auto pingIt = t.find("ping");
    if (pingIt != t.end() && pingIt->is_array() && pingIt->size() == 2 &&
        (*pingIt)[0].is_number() && (*pingIt)[1].is_number()) {
      int lo = (int)(*pingIt)[0].get<double>();
      int hi = (int)(*pingIt)[1].get<double>();
      if (lo < 0) lo = 0;
      if (lo > 2000) lo = 2000;
      if (hi < 0) hi = 0;
      if (hi > 2000) hi = 2000;
      if (lo > hi) std::swap(lo, hi);
      c.ping = {lo, hi};
    }
    c.displayLimit = GetInt(t, "displayLimit", c.displayLimit, 0, 8);
    c.tuneFor = GetInt(t, "tuneFor", c.tuneFor, 0, 2);
    if (t.contains("tuningOn")) c.tuningOn = GetBool(t, "tuningOn", c.tuningOn);
    else if (t.contains("on")) c.tuningOn = GetBool(t, "on", c.tuningOn);
  }
  auto git = root.find("gate");
  if (git != root.end() && git->is_object()) {
    if (git->contains("on")) c.tuningOn = GetBool(*git, "on", c.tuningOn);
  }

  auto cit = root.find("combo");
  if (cit != root.end() && cit->is_array()) {
    size_t count = 0;
    for (const auto& item : *cit) {
      if (count >= 4096) break;
      int t = 0, k = 0;
      bool ok = false;
      if (item.is_object()) {
        t = GetInt(item, "t", 0, 0, 3600000);
        k = GetInt(item, "k", 0, 0, 0x3ff);
        ok = item.contains("k") || item.contains("t");
      } else if (item.is_array() && item.size() >= 2 && item[0].is_number() && item[1].is_number()) {
        t = (int)item[0].get<double>();
        k = (int)item[1].get<double>();
        if (t < 0) t = 0;
        if (t > 3600000) t = 3600000;
        if (k < 0) k = 0;
        if (k > 0x3ff) k = 0x3ff;
        ok = true;
      }
      if (ok) {
        c.combo.emplace_back(t, k);
        ++count;
      }
    }
  }

  auto ait = root.find("aim");
  if (ait != root.end() && ait->is_array() && ait->size() == 4) {
    float a[4] = {0, 0, 0, 0};
    bool ok = true;
    for (int i = 0; i < 4; ++i) {
      if (!(*ait)[(size_t)i].is_number()) {
        ok = false;
        break;
      }
      a[i] = (float)(*ait)[(size_t)i].get<double>();
    }
    if (ok) c.aim = {a[0], a[1], a[2], a[3]};
  }
  c.aimValid = GetBool(root, "aimValid", false);

  out = c;
  return true;
}

bool SaveEngineFile(const std::string& path, const EngineConfig& cfg) {
  return WriteTextAtomic(path, DumpJson(EngineToJson(cfg)));
}

bool LoadEngineFile(const std::string& path, EngineConfig& cfg, bool* damaged = nullptr) {
  if (damaged) *damaged = false;
  if (!FileExists(path)) return false;
  std::string text;
  if (!ReadTextFile(path, text)) {
    if (damaged) *damaged = true;
    return false;
  }
  json j;
  try {
    j = json::parse(text);
  } catch (...) {
    if (damaged) *damaged = true;
    return false;
  }
  EngineConfig tmp;
  if (!JsonToEngine(j, tmp)) {
    if (damaged) *damaged = true;
    return false;
  }
  cfg = tmp;
  return true;
}

// ------------------------------------------------------------------ UI JSON

bool DecodeStoredKey(const std::string& raw, std::string& stored) {
  // In-memory form is the stored form ("dpapi:" + hex).  Legacy plaintext is upgraded.
  stored.clear();
  if (raw.empty()) return true;
  if (raw.rfind("dpapi:", 0) == 0) {
    std::string plain;
    if (!DpapiUnprotect(raw, plain) || plain.empty()) return false;
    stored = raw;
    return true;
  }
  std::string enc;
  if (DpapiProtect(raw, enc)) {
    stored = enc;
    return true;
  }
  return false;
}

void UiToJson(const UiSettings& ui, json& root) {
  root = json::object();
  json s = json::object();
  s["accent"] = json::array({ui.accent[0], ui.accent[1], ui.accent[2]});
  s["scale"] = ui.scale;
  s["palette"] = ui.palette;
  s["blur"] = ui.blur;
  s["reducedMotion"] = ui.reducedMotion;
  s["menuKey"] = ui.menuKey;
  s["clickView"] = ui.clickView;
  s["window"] = json::array({ui.window[0], ui.window[1]});
  s["columnsPlaced"] = ui.columnsPlaced;
  s["sound"] = ui.sound;
  s["intro"] = ui.intro;
  s["hideTaskbar"] = ui.hideTaskbar;
  s["hideCapture"] = ui.hideCapture;
  s["glass"] = ui.glass;
  s["frost"] = ui.frost;
  s["effect"] = ui.effect;
  s["tone"] = ui.tone;
  s["effectLevel"] = ui.effectLevel;
  s["effectSpeed"] = ui.effectSpeed;
  s["tutorial"] = ui.tutorial;
  std::string storedKey = ui.hoursKey;
  if (!storedKey.empty() && storedKey.rfind("dpapi:", 0) != 0) {
    std::string enc;
    if (DpapiProtect(storedKey, enc)) storedKey = enc;
  }
  s["hoursKey"] = SanitizeText(storedKey);
  root["settings"] = s;

  json v = json::object();
  v["hudStyle"] = ui.hudStyle;
  v["hudColour"] = ui.hudColour;
  v["hudShow"] = ui.hudShow;
  v["watermark"] = ui.hudWatermark;
  v["list"] = ui.hudList;
  v["keystrokes"] = ui.hudKeystrokes;
  v["mouse"] = ui.hudMouse;
  v["watermarkName"] = SanitizeText(ui.watermarkName);
  root["visuals"] = v;

  root["profile"] = SanitizeText(ui.profile.empty() ? std::string("Default") : ui.profile);
  root["activeList"] = ui.activeList;
}

void JsonToUi(const json& root, UiSettings& ui) {
  UiSettings d;
  d.setDefaults();

  auto sit = root.find("settings");
  if (sit != root.end() && sit->is_object()) {
    const json& s = *sit;
    auto ait = s.find("accent");
    if (ait != s.end() && ait->is_array() && ait->size() == 3) {
      float a[3] = {d.accent[0], d.accent[1], d.accent[2]};
      bool ok = true;
      for (int i = 0; i < 3; ++i) {
        if (!(*ait)[(size_t)i].is_number()) {
          ok = false;
          break;
        }
        double x = (*ait)[(size_t)i].get<double>();
        if (!(x == x)) {
          ok = false;
          break;
        }
        if (x < 0.0) x = 0.0;
        if (x > 1.0) x = 1.0;
        a[i] = (float)x;
      }
      if (ok) {
        d.accent[0] = a[0];
        d.accent[1] = a[1];
        d.accent[2] = a[2];
      }
    }
    d.scale = GetInt(s, "scale", d.scale, 50, 200);
    d.palette = GetInt(s, "palette", d.palette, 0, 6);
    d.blur = GetBool(s, "blur", d.blur);
    d.reducedMotion = GetBool(s, "reducedMotion", d.reducedMotion);
    d.menuKey = GetInt(s, "menuKey", d.menuKey, 0, 0x3ff);
    d.clickView = GetBool(s, "clickView", d.clickView);
    auto wit = s.find("window");
    if (wit != s.end() && wit->is_array() && wit->size() == 2 &&
        (*wit)[0].is_number() && (*wit)[1].is_number()) {
      int x = (int)(*wit)[0].get<double>();
      int y = (int)(*wit)[1].get<double>();
      if (x < -32000) x = -32000;
      if (x > 32000) x = 32000;
      if (y < -32000) y = -32000;
      if (y > 32000) y = 32000;
      d.window[0] = x;
      d.window[1] = y;
    }
    d.columnsPlaced = GetBool(s, "columnsPlaced", d.columnsPlaced);
    d.sound = GetBool(s, "sound", d.sound);
    d.intro = GetBool(s, "intro", d.intro);
    d.hideTaskbar = GetBool(s, "hideTaskbar", d.hideTaskbar);
    d.hideCapture = GetBool(s, "hideCapture", d.hideCapture);
    d.glass = GetBool(s, "glass", d.glass);
    d.frost = GetInt(s, "frost", d.frost, 0, 100);
    d.effect = GetInt(s, "effect", d.effect, 0, 14);
    d.tone = GetInt(s, "tone", d.tone, 0, 14);
    d.effectLevel = GetInt(s, "effectLevel", d.effectLevel, 0, 100);
    d.effectSpeed = GetInt(s, "effectSpeed", d.effectSpeed, 0, 200);
    d.tutorial = GetInt(s, "tutorial", d.tutorial, -1, 10000);
    std::string rawKey = GetStr(s, "hoursKey", std::string());
    if (!rawKey.empty()) {
      std::string stored;
      if (DecodeStoredKey(rawKey, stored)) d.hoursKey = stored;
      else d.hoursKey.clear();  // a key that cannot be unlocked is asked for again
    }
  }
  // tolerate palette at top level as well
  if (root.contains("palette") && !(sit != root.end() && sit->is_object() && sit->contains("palette")))
    d.palette = GetInt(root, "palette", d.palette, 0, 6);

  auto vit = root.find("visuals");
  if (vit != root.end() && vit->is_object()) {
    const json& v = *vit;
    d.hudStyle = GetInt(v, "hudStyle", d.hudStyle, 0, 5);
    d.hudColour = GetInt(v, "hudColour", d.hudColour, 0, 3);
    d.hudShow = GetInt(v, "hudShow", d.hudShow, 0, 2);
    d.hudWatermark = GetBool(v, "watermark", d.hudWatermark);
    d.hudList = GetBool(v, "list", d.hudList);
    d.hudKeystrokes = GetBool(v, "keystrokes", d.hudKeystrokes);
    d.hudMouse = GetBool(v, "mouse", d.hudMouse);
    if (v.contains("watermarkName") && v["watermarkName"].is_string())
      d.watermarkName = v["watermarkName"].get<std::string>();
  }
  std::string prof = GetStr(root, "profile", d.profile);
  if (!prof.empty()) d.profile = prof;
  d.activeList = GetBool(root, "activeList", d.activeList);

  ui = d;
}

// ------------------------------------------------------------------ profiles list

std::vector<std::string> ListProfiles(const std::string& baseDir) {
  std::vector<std::string> out;
  std::string pdir = JoinPath(baseDir, "profiles");
  std::wstring pat = U8ToW(JoinPath(pdir, "*.json"));
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW(pat.c_str(), &fd);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
      std::wstring fn(fd.cFileName, wcslen(fd.cFileName));
      if (fn.size() > 5) {
        std::wstring stem = fn.substr(0, fn.size() - 5);
        std::string name = WToU8(stem);
        if (!name.empty()) out.push_back(name);
      }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  bool hasDefault = false;
  for (auto& p : out) {
    if (IEquals(p, "Default")) {
      hasDefault = true;
      p = "Default";
    }
  }
  if (!hasDefault) out.push_back("Default");
  std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
    bool ad = IEquals(a, "Default");
    bool bd = IEquals(b, "Default");
    if (ad != bd) return ad;
    return LowerAscii(a) < LowerAscii(b);
  });
  std::vector<std::string> uniq;
  for (const auto& p : out) {
    bool dup = false;
    for (const auto& q : uniq)
      if (IEquals(p, q)) {
        dup = true;
        break;
      }
    if (!dup) uniq.push_back(p);
  }
  return uniq;
}

std::string ProfilePath(const std::string& baseDir, const std::string& name) {
  return JoinPath(JoinPath(baseDir, "profiles"), name + ".json");
}

std::string FindProfileName(const std::vector<std::string>& list, const std::string& name) {
  for (const auto& p : list)
    if (IEquals(p, name)) return p;
  return std::string();
}

bool WriteDefaultProfileFile(const std::string& baseDir) {
  EngineConfig def;
  def.setDefaults();
  return SaveEngineFile(ProfilePath(baseDir, "Default"), def);
}

}  // namespace

// ------------------------------------------------------------------ EngineConfig

void EngineConfig::setDefaults() {
  on.clear();
  vals.clear();
  for (int i = 0; i < kFeatureCount; ++i) {
    const FeatureDef& f = kFeatures[i];
    if (!f.id) continue;
    on[f.id] = false;
    std::map<std::string, int> sv;
    for (int s = 0; s < f.settingCount; ++s) {
      if (!f.settings || !f.settings[s].key) continue;
      if (f.settings[s].type == SetType::Key) continue;
      sv[f.settings[s].key] = f.settings[s].def;
    }
    vals[f.id] = sv;
  }
  // The exe's initializer (FUN_140002650) turns only Drag edit on; all other macros start off.
  on["drag"] = true;
  keys.fill(0);
  for (int i = 0; i < kBindCount && i < (int)keys.size(); ++i) keys[(size_t)i] = kBinds[i].defaultKey;
  // Tuning initializer defaults from the exe: fps 60..144, ping 0..0, No limit, Tune for = Reliability (0-based 2).
  fps = {60, 144};
  ping = {0, 0};
  displayLimit = 0;
  tuneFor = 2;
  tuningOn = false;
  combo.clear();
  aim = {0.f, 0.f, 0.f, 0.f};
  aimValid = false;
}

bool EngineConfig::featureOn(const std::string& id) const {
  auto it = on.find(id);
  return it != on.end() && it->second;
}

int EngineConfig::value(const std::string& id, const std::string& key, int def) const {
  auto it = vals.find(id);
  if (it != vals.end()) {
    auto jt = it->second.find(key);
    if (jt != it->second.end()) return jt->second;
  }
  int fi = FindFeature(id.c_str());
  if (fi >= 0) {
    const FeatureDef& f = kFeatures[fi];
    for (int i = 0; i < f.settingCount; ++i) {
      if (f.settings && f.settings[i].key && key == f.settings[i].key) return f.settings[i].def;
    }
  }
  return def;
}

// ------------------------------------------------------------------ UiSettings

void UiSettings::setDefaults() {
  // Values from the exe's .data initializer (analysis/dossiers/defaults.md, hud_defaults.md).
  accent[0] = 0.94902f;
  accent[1] = 0.662745f;
  accent[2] = 0.494118f;
  scale = 100;
  palette = 0;              // Graphite
  blur = true;
  reducedMotion = false;
  menuKey = 0x152;          // Insert
  clickView = false;
  window[0] = 0;
  window[1] = 0;
  columnsPlaced = false;
  sound = true;
  intro = false;
  hideTaskbar = false;
  hideCapture = false;
  glass = true;
  frost = 45;
  effect = 0;               // None
  tone = 0;
  effectLevel = 60;
  effectSpeed = 100;
  tutorial = 0;
  hoursKey.clear();
  profile = "Default";
  activeList = true;

  // HUD defaults: all parts on, Liquid style, Accent colour, Show = Always, name "Infinity".
  hudStyle = 0;             // Liquid
  hudColour = 0;            // Accent
  hudShow = 0;              // Always
  hudWatermark = true;
  hudList = true;
  hudKeystrokes = true;
  hudMouse = true;
  watermarkName = "Infinity";
}

// ------------------------------------------------------------------ path helpers

bool FileExists(const std::string& path) {
  if (path.empty()) return false;
  DWORD a = GetFileAttributesW(U8ToW(path).c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::string ExeDir() {
  wchar_t buf[4096];
  DWORD n = GetModuleFileNameW(nullptr, buf, 4096);
  if (n == 0 || n >= 4096) return ".";
  std::wstring p(buf, n);
  size_t pos = p.find_last_of(L"\\/");
  if (pos != std::wstring::npos) {
    if (pos == 2 && p[1] == L':') p.resize(3);
    else p.resize(pos);
  }
  return StripTrailingSlash(WToU8(p));
}

std::string FindConfigDir() {
  std::string exe = ExeDir();
  std::string cur = exe;
  for (int level = 0; level < 4; ++level) {
    if (FileExists(JoinPath(cur, "Macros.json")) ||
        FileExists(JoinPath(cur, "Macros.ini")) ||
        FileExists(JoinPath(cur, "InfiniteMacro.ini"))) {
      return cur;
    }
    std::wstring w = U8ToW(cur);
    while (w.size() > 3 && (w.back() == L'\\' || w.back() == L'/')) w.pop_back();
    if (w.size() <= 3) break;  // drive root
    size_t pos = w.find_last_of(L"\\/");
    if (pos == std::wstring::npos) break;
    std::wstring parent;
    if (pos == 2 && w[1] == L':') parent = w.substr(0, 3);
    else parent = w.substr(0, pos);
    if (parent.empty() || parent == w) break;
    cur = StripTrailingSlash(WToU8(parent));
  }
  return exe;
}

// ------------------------------------------------------------------ DPAPI

bool DpapiProtect(const std::string& plain, std::string& out) {
  out.clear();
  if (plain.empty()) return true;
  DATA_BLOB in;
  in.pbData = (BYTE*)plain.data();
  in.cbData = (DWORD)plain.size();
  DATA_BLOB enc;
  enc.pbData = nullptr;
  enc.cbData = 0;
  if (!CryptProtectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &enc))
    return false;
  static const char* hex = "0123456789abcdef";
  std::string s = "dpapi:";
  s.reserve(6 + (size_t)enc.cbData * 2);
  for (DWORD i = 0; i < enc.cbData; ++i) {
    BYTE b = enc.pbData[i];
    s.push_back(hex[b >> 4]);
    s.push_back(hex[b & 0x0f]);
  }
  if (enc.pbData) LocalFree(enc.pbData);
  out = s;
  return true;
}

bool DpapiUnprotect(const std::string& blob, std::string& out) {
  out.clear();
  if (blob.rfind("dpapi:", 0) != 0) return false;
  std::string hex = blob.substr(6);
  if (hex.empty() || (hex.size() & 1) != 0) return false;
  auto val = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  std::string raw;
  raw.reserve(hex.size() / 2);
  for (size_t i = 0; i < hex.size(); i += 2) {
    int hi = val(hex[i]);
    int lo = val(hex[i + 1]);
    if (hi < 0 || lo < 0) return false;
    raw.push_back((char)((hi << 4) | lo));
  }
  DATA_BLOB in;
  in.pbData = (BYTE*)raw.data();
  in.cbData = (DWORD)raw.size();
  DATA_BLOB dec;
  dec.pbData = nullptr;
  dec.cbData = 0;
  if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &dec))
    return false;
  out.assign((const char*)dec.pbData, (size_t)dec.cbData);
  if (dec.pbData) {
    SecureZeroMemory(dec.pbData, dec.cbData);
    LocalFree(dec.pbData);
  }
  return true;
}

// ------------------------------------------------------------------ Store

bool Store::init(const std::string& dir) {
  std::string base = dir.empty() ? FindConfigDir() : dir;
  if (base.empty()) base = ExeDir();
  baseDir = StripTrailingSlash(base);
  std::wstring wbase = U8ToW(baseDir);
  CreateDirectoryW(wbase.c_str(), nullptr);
  std::wstring wprof = U8ToW(JoinPath(baseDir, "profiles"));
  CreateDirectoryW(wprof.c_str(), nullptr);
  if (!FileExists(ProfilePath(baseDir, "Default"))) WriteDefaultProfileFile(baseDir);
  return loadAll();
}

bool Store::loadAll() {
  ui.setDefaults();
  engine.setDefaults();

  std::string macPath = JoinPath(baseDir, "Macros.json");
  bool uiDamaged = false;
  bool macExists = FileExists(macPath);
  if (macExists) {
    std::string text;
    if (!ReadTextFile(macPath, text)) {
      uiDamaged = true;
    } else {
      try {
        json root = json::parse(text);
        if (root.is_object()) {
          JsonToUi(root, ui);
        } else {
          uiDamaged = true;
        }
      } catch (...) {
        uiDamaged = true;
      }
    }
  }
  if (uiDamaged) {
    BackupDamagedFile(macPath);
    ui.setDefaults();
    ui.tutorial = -1;  // damaged settings do not start the tutorial again
  }

  profiles = ListProfiles(baseDir);
  if (!FileExists(ProfilePath(baseDir, "Default"))) WriteDefaultProfileFile(baseDir);

  std::string wanted = FindProfileName(profiles, ui.profile);
  if (wanted.empty()) wanted = "Default";
  std::string pfile = ProfilePath(baseDir, wanted);
  bool pDamaged = false;
  EngineConfig loaded;
  if (FileExists(pfile)) {
    if (!LoadEngineFile(pfile, loaded, &pDamaged)) {
      if (pDamaged) {
        BackupDamagedFile(pfile);
        loaded.setDefaults();
      }
    }
    engine = loaded;
    ui.profile = wanted;
  } else {
    engine.setDefaults();
    ui.profile = "Default";
    WriteDefaultProfileFile(baseDir);
  }

  if (uiDamaged || pDamaged) {
    std::string dummy;
    saveAll(&dummy);
  }
  return true;
}

bool Store::saveAll(std::string* status) {
  if (baseDir.empty()) {
    if (status) *status = "Your settings could not be saved. Trying again";
    return false;
  }
  std::wstring wprof = U8ToW(JoinPath(baseDir, "profiles"));
  CreateDirectoryW(wprof.c_str(), nullptr);
  std::string prof = ui.profile.empty() ? std::string("Default") : ui.profile;
  bool ok = SaveEngineFile(ProfilePath(baseDir, prof), engine);
  if (ok) {
    json root;
    UiToJson(ui, root);
    ok = WriteTextAtomic(JoinPath(baseDir, "Macros.json"), DumpJson(root));
  }
  if (!ok && status) *status = "Your settings could not be saved. Trying again";
  return ok;
}

static bool LoadEngineInto(const std::string& baseDir, const std::string& name, EngineConfig& out,
                           bool* damaged) {
  if (damaged) *damaged = false;
  std::string path = ProfilePath(baseDir, name);
  if (!FileExists(path)) return false;
  return LoadEngineFile(path, out, damaged);
}

bool Store::loadProfile(const std::string& name, std::string* err) {
  std::string actual = FindProfileName(profiles, name);
  if (actual.empty() && FileExists(ProfilePath(baseDir, name))) actual = name;
  if (actual.empty()) {
    if (err) *err = "That profile could not be read";
    return false;
  }
  if (!IEquals(actual, ui.profile)) {
    std::string dummy;
    if (!saveAll(&dummy)) {
      if (err) *err = "The current profile could not be saved first";
      return false;
    }
  }
  bool damaged = false;
  EngineConfig loaded;
  if (!LoadEngineInto(baseDir, actual, loaded, &damaged)) {
    if (damaged) BackupDamagedFile(ProfilePath(baseDir, actual));
    if (err) *err = "That profile could not be read";
    return false;
  }
  engine = loaded;
  ui.profile = actual;
  std::string dummy;
  saveAll(&dummy);
  return true;
}

bool Store::createProfile(const std::string& name, std::string* err) {
  std::string verr = validateName(name);
  if (!verr.empty()) {
    if (err) *err = verr;
    return false;
  }
  if (!FindProfileName(profiles, name).empty()) {
    if (err) *err = "That name is taken";
    return false;
  }
  std::string dummy;
  if (!saveAll(&dummy)) {
    if (err) *err = "The current profile could not be saved first";
    return false;
  }
  std::wstring wprof = U8ToW(JoinPath(baseDir, "profiles"));
  CreateDirectoryW(wprof.c_str(), nullptr);
  if (!SaveEngineFile(ProfilePath(baseDir, name), engine)) {
    if (err) *err = "Could not write the profile";
    return false;
  }
  profiles.push_back(name);
  std::sort(profiles.begin(), profiles.end(), [](const std::string& a, const std::string& b) {
    bool ad = IEquals(a, "Default");
    bool bd = IEquals(b, "Default");
    if (ad != bd) return ad;
    return LowerAscii(a) < LowerAscii(b);
  });
  ui.profile = name;
  saveAll(&dummy);
  return true;
}

bool Store::renameProfile(const std::string& from, const std::string& to, std::string* err) {
  if (IEquals(from, "Default")) {
    if (err) *err = "Default always stays";
    return false;
  }
  std::string verr = validateName(to);
  if (!verr.empty()) {
    if (err) *err = verr;
    return false;
  }
  std::string actual = FindProfileName(profiles, from);
  if (actual.empty()) {
    if (err) *err = "Could not rename the profile";
    return false;
  }
  std::string target = FindProfileName(profiles, to);
  if (!target.empty() && !IEquals(target, actual)) {
    if (err) *err = "That name is taken";
    return false;
  }
  std::wstring wold = U8ToW(ProfilePath(baseDir, actual));
  std::wstring wnew = U8ToW(ProfilePath(baseDir, to));
  if (!MoveFileExW(wold.c_str(), wnew.c_str(), 0)) {
    if (err) *err = "Could not rename the profile";
    return false;
  }
  for (auto& p : profiles)
    if (IEquals(p, actual)) p = to;
  if (IEquals(ui.profile, actual)) ui.profile = to;
  std::string dummy;
  saveAll(&dummy);
  return true;
}

bool Store::deleteProfile(const std::string& name, std::string* err) {
  std::string actual = FindProfileName(profiles, name);
  if (actual.empty() && FileExists(ProfilePath(baseDir, name))) actual = name;
  if (actual.empty()) {
    if (err) *err = "Could not delete the profile";
    return false;
  }
  if (IEquals(actual, "Default")) {
    if (err) *err = "Default always stays";
    return false;
  }
  if (IEquals(ui.profile, actual)) {
    EngineConfig def;
    def.setDefaults();
    bool damaged = false;
    EngineConfig loaded;
    if (LoadEngineInto(baseDir, "Default", loaded, &damaged)) def = loaded;
    engine = def;
    ui.profile = "Default";
  }
  std::wstring wpath = U8ToW(ProfilePath(baseDir, actual));
  if (!DeleteFileW(wpath.c_str())) {
    if (GetLastError() != ERROR_FILE_NOT_FOUND) {
      if (err) *err = "Could not delete the profile";
      return false;
    }
  }
  profiles.erase(std::remove_if(profiles.begin(), profiles.end(),
                                [&](const std::string& p) { return IEquals(p, actual); }),
                 profiles.end());
  std::string dummy;
  saveAll(&dummy);
  return true;
}

std::string Store::validateName(const std::string& name) {
  const char* err = "Use up to 48 letters, numbers, spaces, - or _";
  if (name.empty() || name.size() > 48) return err;
  unsigned char first = (unsigned char)name[0];
  if (first >= 0x80 || !std::isalnum(first)) return err;
  if (name.back() == ' ') return err;
  for (unsigned char c : name) {
    if (c >= 0x80) return err;
    if (!(std::isalnum(c) || c == ' ' || c == '-' || c == '_')) return err;
  }
  std::string up = name;
  for (char& c : up)
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
  if (up == "CON" || up == "PRN" || up == "AUX" || up == "NUL" || up == "COM" || up == "LPT")
    return err;
  if (up.size() == 4 && (up.compare(0, 3, "COM") == 0 || up.compare(0, 3, "LPT") == 0) &&
      up[3] >= '1' && up[3] <= '9')
    return err;
  return std::string();
}

}  // namespace app
