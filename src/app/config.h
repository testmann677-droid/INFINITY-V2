// Configuration and persistence, matching Macros.json + profiles/<Name>.json from the exe.
#pragma once
#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "data.h"

namespace app {

struct EngineConfig {
  std::map<std::string, bool> on;                              // feature id -> on
  std::map<std::string, std::map<std::string, int>> vals;      // feature id -> setting key -> value
  std::array<int, 31> keys{};                                  // bind id -> scan code (0 = unbound)
  std::array<int, 2> fps{90, 144};
  std::array<int, 2> ping{30, 70};
  int displayLimit = 0;                                        // index into kTuningLimit
  int tuneFor = 1;                                             // Speed=0, Balance=1, Reliability=2
  bool tuningOn = false;
  std::vector<std::pair<int, int>> combo;                      // recorded combo: {time ms, key code}
  std::array<float, 4> aim{0.f, 0.f, 0.f, 0.f};
  bool aimValid = false;

  void setDefaults();
  bool featureOn(const std::string& id) const;
  int value(const std::string& id, const std::string& key, int def = 0) const;
};

struct UiSettings {
  float accent[3] = {0.94902f, 0.662745f, 0.494118f};
  int scale = 100;
  int palette = 0;
  bool blur = true;
  bool reducedMotion = false;
  int menuKey = 0x152;                                         // Insert
  bool clickView = false;
  int window[2] = {0, 0};
  bool columnsPlaced = false;
  bool sound = true;
  bool intro = false;
  bool hideTaskbar = false;
  bool hideCapture = false;
  bool glass = true;
  int frost = 45;
  int effect = 0;                                              // index into kBackgrounds
  int tone = 0;
  int effectLevel = 60;
  int effectSpeed = 100;
  int tutorial = 0;                                            // -1 = finished
  std::string hoursKey;                                        // "dpapi:" + hex
  std::string profile = "Default";
  bool activeList = true;

  // HUD / visuals block (persisted under "visuals")
  int hudStyle = 0;
  int hudColour = 0;
  int hudShow = 0;
  bool hudWatermark = true;
  bool hudList = true;
  bool hudKeystrokes = true;
  bool hudMouse = true;
  std::string watermarkName = "Infinity";

  void setDefaults();
};

struct Store {
  std::string baseDir;
  UiSettings ui;
  EngineConfig engine;
  std::vector<std::string> profiles;

  bool init(const std::string& baseDir);
  bool loadAll();
  bool saveAll(std::string* status = nullptr);

  bool loadProfile(const std::string& name, std::string* err = nullptr);
  bool createProfile(const std::string& name, std::string* err = nullptr);
  bool renameProfile(const std::string& from, const std::string& to, std::string* err = nullptr);
  bool deleteProfile(const std::string& name, std::string* err = nullptr);
  static std::string validateName(const std::string& name);
};

std::string ExeDir();
std::string FindConfigDir();
bool FileExists(const std::string& path);
bool DpapiProtect(const std::string& plain, std::string& out);
bool DpapiUnprotect(const std::string& blob, std::string& out);

} // namespace app
