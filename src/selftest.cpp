// Built-in self test (--selftest), rebuilt from the exe's engineSelfTest idea:
// suites for config/persistence, keys, the macro engine, data tables and the tutorial/time data.
#include "selftest.h"

#include "app/config.h"
#include "app/data.h"
#include "app/engine.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace app {
namespace {

int g_failed = 0;

void check(bool ok, const char* name) {
  if (!ok) {
    ++g_failed;
    printf("FAIL: %s\n", name);
    fflush(stdout);
  }
}

inline uint64_t U(uint64_t ms) { return ms * 1000ull; }

bool contains(const std::vector<std::pair<int, bool>>& sent, int code, bool down) {
  for (const auto& e : sent) {
    if (e.first == code && e.second == down) return true;
  }
  return false;
}

// Every key that went down has gone up again (nothing left held).
bool balanced(const std::vector<std::pair<int, bool>>& sent) {
  std::map<int, int> count;
  for (const auto& e : sent) count[e.first] += (e.second ? 1 : -1);
  for (const auto& kv : count) {
    if (kv.second != 0) return false;
  }
  return true;
}

std::vector<std::pair<int, bool>> runTicks(Engine& e, uint64_t fromMs, uint64_t toMs, uint64_t stepMs) {
  for (uint64_t t = fromMs; t <= toMs; t += stepMs) e.simTick(U(t));
  return e.takeSent();
}

bool hasProfile(const std::vector<std::string>& list, const std::string& name) {
  for (const auto& p : list) {
    if (p.size() == name.size()) {
      bool same = true;
      for (size_t i = 0; i < p.size(); ++i) {
        char a = p[i], b = name[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) { same = false; break; }
      }
      if (same) return true;
    }
  }
  return false;
}

// ------------------------------------------------------------------ suite 1: config
void configSuite(const std::string& baseDir) {
  std::error_code ec;
  std::filesystem::remove_all(std::filesystem::u8path(baseDir), ec);
  std::filesystem::create_directories(std::filesystem::u8path(baseDir), ec);

  Store s;
  bool ok = s.init(baseDir);
  check(ok, "config store initialises");
  check(hasProfile(s.profiles, "Default"), "default profile is created");
  check(FileExists(baseDir + "\\profiles\\Default.json") || FileExists(baseDir + "/profiles/Default.json"),
        "default profile file is written");
  const std::filesystem::path root = std::filesystem::u8path(baseDir);

  // --- DPAPI round trip
  std::string enc, plain;
  bool prot = DpapiProtect("INFINITY-TEST-KEY-123", enc);
  check(prot, "dpapi protect works");
  check(enc.rfind("dpapi:", 0) == 0 && enc.size() > 10, "dpapi blob has the dpapi: prefix");
  bool unprot = DpapiUnprotect(enc, plain);
  check(unprot && plain == "INFINITY-TEST-KEY-123", "dpapi unprotect round trip");

  // --- change settings and save
  s.ui.glass = false;
  s.ui.frost = 77;
  s.ui.menuKey = 0x57;
  s.ui.accent[0] = 0.5f;
  s.ui.hoursKey = enc;
  s.engine.on["prefire"] = true;
  s.engine.vals["prefire"]["wait"] = 140;
  s.engine.keys[4] = 0x57;
  std::string status;
  ok = s.saveAll(&status);
  check(ok, "saveAll succeeds");
  check(std::filesystem::exists(root / "Macros.json", ec), "Macros.json is written");
  check(std::filesystem::exists(root / "profiles" / "Default.json", ec), "profile json is written");

  // --- reload in a fresh Store
  Store s2;
  ok = s2.init(baseDir);
  check(ok, "config store reloads");
  check(s2.ui.glass == false, "ui.glass round trip");
  check(s2.ui.frost == 77, "ui.frost round trip");
  check(s2.ui.menuKey == 0x57, "ui.menuKey round trip");
  check(std::fabs(s2.ui.accent[0] - 0.5f) < 0.01f, "ui.accent round trip");
  check(s2.engine.featureOn("prefire"), "engine feature on round trip");
  check(s2.engine.value("prefire", "wait", -1) == 140, "engine feature value round trip");
  check(s2.engine.keys[4] == 0x57, "engine key bind round trip");
  std::string dec;
  check(DpapiUnprotect(s2.ui.hoursKey, dec) && dec == "INFINITY-TEST-KEY-123",
        "stored hours key round trip");

  // --- profile operations
  std::string err;
  ok = s2.createProfile("Work One", &err);
  check(ok && hasProfile(s2.profiles, "Work One"), "profile create");
  ok = s2.renameProfile("Work One", "Work Two", &err);
  check(ok && hasProfile(s2.profiles, "Work Two") && !hasProfile(s2.profiles, "Work One"),
        "profile rename");
  ok = s2.loadProfile("Default", &err);
  check(ok, "profile load");
  ok = s2.deleteProfile("Work Two", &err);
  check(ok && !hasProfile(s2.profiles, "Work Two"), "profile delete");
  check(!s2.deleteProfile("Default", &err), "Default profile is protected");

  // --- name validation
  check(!Store::validateName("").empty(), "empty profile name rejected");
  check(!Store::validateName("CON").empty(), "reserved profile name rejected");
  check(!Store::validateName("Bad/Name").empty(), "bad character rejected");
  check(!Store::validateName("Trailing ").empty(), "trailing space rejected");
  check(Store::validateName("Good Name").empty(), "valid profile name accepted");

  // --- damaged Macros.json is backed up and defaults restored
  {
    std::ofstream f(baseDir + "/Macros.json", std::ios::binary | std::ios::trunc);
    f << "{ this is not json";
  }
  Store s3;
  ok = s3.init(baseDir);
  check(ok, "store survives damaged Macros.json");
  check(s3.ui.frost == 45, "damaged settings fall back to defaults");
  bool backup = false;
  for (const auto& entry : std::filesystem::directory_iterator(std::filesystem::u8path(baseDir), ec)) {
    std::string name = entry.path().filename().u8string();
    if (name.rfind("Macros.json.bad", 0) == 0) backup = true;
  }
  check(backup, "damaged Macros.json is backed up");
}

// ------------------------------------------------------------------ suite 2: keys/data
void keySuite() {
  check(kBindCount == 31, "31 action binds");
  check(kFeatureCount == 19, "19 features");
  check(kWideKeyNameCount == 90, "90 wide key names");

  check(ParseKeyName(L"F8") == 0x42, "parse F8");
  check(ParseKeyName(L"Insert") == 0x152, "parse Insert");
  check(ParseKeyName(L"LButton") == 0x201, "parse LButton");
  check(ParseKeyName(L"Escape") == 0x01, "parse Escape");
  check(ParseKeyName(L"Space") == 0x39, "parse Space");
  check(ParseKeyName(L"c") == 0x2e, "parse single letter c");

  check(KeyDisplayName(0x201) == "Left click", "display name Left click");
  check(KeyDisplayName(0x202) == "Right click", "display name Right click");
  check(KeyDisplayName(0x42) == "F8", "display name F8");
  const wchar_t* w = WideKeyName(0x42);
  check(w != nullptr && std::wcscmp(w, L"F8") == 0, "wide name table F8");

  check(kBinds[0].defaultKey == 0x2e, "default Edit key is C");
  check(kBinds[4].defaultKey == 0x42, "default toggle key is F8");
  check(kBinds[27].defaultKey == 0, "Single edit trigger starts unbound");
  check(kBinds[30].defaultKey == 0x3d, "default Quick reset trigger is F3");
  check(FindBindByLabel(L"Edit") == 0, "bind lookup Edit");
  check(FindBindByLabel(L"PrefireKey") == 11, "bind lookup PrefireKey");
  check(FindBindByLabel(L"NoSuchBind") == -1, "bind lookup unknown");
}

// ------------------------------------------------------------------ suite 3: engine
void engineSuite() {
  // --- default engine configuration matches the exe initializer
  {
    EngineConfig cfg;
    cfg.setDefaults();
    int onCount = 0;
    for (const auto& kv : cfg.on) {
      if (kv.second) ++onCount;
    }
    check(onCount == 1 && cfg.featureOn("drag"), "default config has only Drag edit on");
    check(cfg.value("drag", "delay", -1) == 15, "drag delay default 15");
    check(cfg.value("drag", "minHold", -1) == 1, "drag shortest click default 1");
    check(cfg.value("drag", "extraHold", -1) == 0, "drag extra hold default 0");
    check(cfg.value("drag", "look", -1) == 0, "drag look key use default Hold to look");
    check(cfg.fps[0] == 60 && cfg.fps[1] == 144, "tuning fps default 60..144");
    check(cfg.ping[0] == 0 && cfg.ping[1] == 0, "tuning ping default 0..0");
    check(cfg.displayLimit == 0, "tuning display limit default 0");
    check(cfg.tuneFor == 2, "tune for default Reliability (2)");
    check(!cfg.tuningOn, "automatic tuning starts off");
    check(cfg.value("instant", "mode", -1) == 0, "instant build default While held");
    check(cfg.value("double", "interval", -1) == 100, "double edit interval default 100");
    check(cfg.value("pickup", "interval", -1) == 100, "pickup interval default 100");
    check(cfg.value("quickfire", "hold", -1) == 0 && cfg.value("quickfire", "equip", -1) == 0 &&
              cfg.value("quickfire", "shoot", -1) == 165 && cfg.value("quickfire", "pause", -1) == 1505,
          "quickfire defaults While held / 0 / 165 / 1505");
    check(cfg.value("prefire", "shots", -1) == 1 && cfg.value("prefire", "wait", -1) == 80,
          "prefire defaults 1 shot / 80 ms");
    check(cfg.value("retake", "count", -1) == 1 && cfg.value("retake", "wait", -1) == 120,
          "retake defaults 1 shot / 120 ms");
    check(cfg.value("combo", "hold", -1) == 2, "own combo default Just once (2)");
    check(cfg.value("combo", "speed", -1) == 100, "own combo speed default 100");
    check(cfg.value("dynamic", "strength", -1) == 80, "dynamic strength default 80");
    const int single = FindFeature("single");
    check(single >= 0 && kFeatures[single].settingCount == 0 && kFeatures[single].bindId == 27,
          "single edit has no settings and trigger bind 27");
    check(cfg.keys[0] == 0x2e && cfg.keys[4] == 0x42, "default bind keys come from kBinds");

    Engine e;
    e.attach(&cfg);
    e.simReset();
    e.setRunning(true);
    // With the 15 ms default wait, 10 ms is too early and 20 ms is enough to select.
    e.simKey(0x2e, true, U(1000));
    e.simTick(U(1010));
    auto early = e.takeSent();
    check(!contains(early, 0x18, true), "drag default timing waits 15 ms");
    e.simTick(U(1020));
    auto sel = e.takeSent();
    check(contains(sel, 0x18, true), "drag default timing selects at 20 ms");
    e.simKey(0x2e, false, U(1030));
  }

  // --- start / stop toggle (bind 4, F8)
  {
    EngineConfig cfg;
    cfg.setDefaults();
    Engine e;
    e.attach(&cfg);
    e.simReset();
    check(!e.running(), "macros start stopped");
    e.simKey(0x42, true, U(100));
    check(e.running(), "F8 starts the macros");
    e.simKey(0x42, false, U(200));
    e.simKey(0x42, true, U(300));
    check(!e.running(), "F8 stops the macros again");
    e.simKey(0x42, false, U(400));
  }

  // --- drag edit: delay, select down, release selects up, confirm tap
  {
    EngineConfig cfg;
    cfg.setDefaults();
    cfg.on["drag"] = true;
    Engine e;
    e.attach(&cfg);
    e.simReset();
    e.setRunning(true);

    e.simKey(0x2e, true, U(1000));
    e.simTick(U(1010));                       // 10 ms: before the 15 ms default wait
    auto early = e.takeSent();
    check(!contains(early, 0x18, true), "drag waits its delay");

    e.simTick(U(1020));                       // 20 ms: select key goes down
    auto sel = e.takeSent();
    check(contains(sel, 0x18, true), "drag selects");

    e.simKey(0x2e, false, U(1050));           // let go: finish after the shortest hold
    e.simTick(U(1080));
    auto rel = e.takeSent();
    check(contains(rel, 0x18, false), "drag releases the select key");

    auto tail = runTicks(e, 1100, 1400, 10);
    check(contains(tail, 0x2e, true) && contains(tail, 0x2e, false), "drag confirms the edit");
  }

  // --- F12 releases everything that is held
  {
    EngineConfig cfg;
    cfg.setDefaults();
    cfg.on["drag"] = true;
    Engine e;
    e.attach(&cfg);
    e.simReset();
    e.setRunning(true);
    e.simKey(0x2e, true, U(1000));
    e.simTick(U(1040));
    auto down = e.takeSent();
    check(contains(down, 0x18, true), "drag holds select before F12");
    e.simKey(0x58, true, U(1100));            // F12
    auto panic = e.takeSent();
    check(contains(panic, 0x18, false), "F12 releases everything");
    bool anyDown = false;
    for (const auto& ev : panic) {
      if (ev.second) anyDown = true;
    }
    check(!anyDown, "F12 leaves nothing down");
    e.simKey(0x58, false, U(1200));
    e.simKey(0x2e, false, U(1250));
  }

  // --- stopping the macros releases held keys
  {
    EngineConfig cfg;
    cfg.setDefaults();
    cfg.on["drag"] = true;
    Engine e;
    e.attach(&cfg);
    e.simReset();
    e.setRunning(true);
    e.simKey(0x2e, true, U(1000));
    e.simTick(U(1040));
    e.takeSent();
    e.setRunning(false);
    auto s = e.takeSent();
    check(contains(s, 0x18, false), "stopping releases held keys");
    e.simKey(0x2e, false, U(1100));
  }

  // --- single edit: open, select tile, confirm (nothing left held)
  {
    EngineConfig cfg;
    cfg.setDefaults();
    cfg.on["drag"] = false;                   // drag owns the Edit key; single inherits it when drag is off
    cfg.on["single"] = true;
    Engine e;
    e.attach(&cfg);
    e.simReset();
    e.setRunning(true);
    e.simKey(0x2e, true, U(1000));
    e.simKey(0x2e, false, U(1010));
    auto s = runTicks(e, 1010, 1600, 10);
    check(contains(s, 0x2e, true), "single edit presses the edit key");
    check(contains(s, 0x18, true) && contains(s, 0x18, false), "single edit selects a tile");
    check(balanced(s), "single edit leaves nothing down");
  }

  // --- pickup: repeats interact while held, stops on release
  {
    EngineConfig cfg;
    cfg.setDefaults();
    cfg.on["pickup"] = true;
    Engine e;
    e.attach(&cfg);
    e.simReset();
    e.setRunning(true);
    e.simKey(0x44, true, U(1000));            // F10 pickup trigger
    e.simTick(U(1030));
    auto s1 = e.takeSent();
    check(contains(s1, 0x22, true) && contains(s1, 0x22, false), "pickup taps interact");
    e.simTick(U(1120));
    auto s2 = e.takeSent();
    check(contains(s2, 0x22, true), "pickup repeats while held");
    e.simKey(0x44, false, U(1200));
    auto s3 = runTicks(e, 1210, 1500, 10);
    check(contains(s3, 0x22, false), "pickup releases on release");
    std::vector<std::pair<int, bool>> all = s1;
    all.insert(all.end(), s2.begin(), s2.end());
    all.insert(all.end(), s3.begin(), s3.end());
    check(balanced(all), "pickup leaves nothing down");
  }

  // --- key capture reports the key, Escape cancels
  {
    EngineConfig cfg;
    cfg.setDefaults();
    Engine e;
    e.attach(&cfg);
    e.simReset();
    e.beginCapture(5);
    check(e.capturing(), "capture starts");
    e.simKey(0x2c, true, U(100));
    check(!e.capturing(), "capture ends on a key");
    check(e.takeCapture() == 0x2c, "capture reports the key");
    e.beginCapture(5);
    e.simKey(0x01, true, U(200));
    check(e.takeCapture() == -2, "escape cancels capture");
  }

  // --- combo recording and playback
  {
    EngineConfig cfg;
    cfg.setDefaults();
    cfg.on["combo"] = true;
    cfg.keys[17] = 0x23;                       // give Own Combo a key (H)
    Engine e;
    e.attach(&cfg);
    e.simReset();

    e.startRecord();
    check(e.recording(), "combo recording starts");
    e.simKey(0x2e, true, U(1000));
    e.simKey(0x2e, false, U(1080));
    e.simKey(0x01, true, U(1160));            // Escape ends recording
    check(!e.recording(), "escape stops combo recording");
    check(e.recordedCount() == 2, "combo records the presses with timing");
    e.takeSent();

    e.setRunning(true);
    e.simKey(0x23, true, U(2000));
    auto play = runTicks(e, 2000, 3300, 10);
    check(contains(play, 0x2e, true) && contains(play, 0x2e, false), "combo plays back as recorded");
    e.simKey(0x23, false, U(3400));
    auto rest = runTicks(e, 3400, 3800, 10);
    check(balanced(play), "combo playback leaves nothing down");
    check(balanced(rest), "combo release leaves nothing down");
  }
}

// ------------------------------------------------------------------ suite 4: feature data
void featureSuite() {
  check(std::strcmp(kPages[0], "Editing") == 0, "page 1 is Editing");
  check(std::strcmp(kPages[1], "Building") == 0, "page 2 is Building");
  check(std::strcmp(kPages[2], "Movement") == 0, "page 3 is Movement");
  check(std::strcmp(kPages[3], "Utility") == 0, "page 4 is Utility");
  check(std::strcmp(kPages[4], "Aim") == 0, "page 5 is Aim");

  check(FindFeature("prefire") >= 0, "find feature prefire");
  check(FindFeature("drag") >= 0, "find feature drag");
  check(FindFeature("dynamic") >= 0, "find feature dynamic");
  check(FindFeature("nope") == -1, "unknown feature returns -1");

  bool pagesOk = true, namesOk = true, bindsOk = true, settingsOk = true;
  int onPage[5] = {0, 0, 0, 0, 0};
  for (int i = 0; i < kFeatureCount; ++i) {
    const FeatureDef& f = kFeatures[i];
    if (!f.id || !*f.id || !f.name || !*f.name || !f.shortLine || !f.desc) namesOk = false;
    int pi = -1;
    for (int p = 0; p < 5; ++p) {
      if (f.page && std::strcmp(f.page, kPages[p]) == 0) pi = p;
    }
    if (pi < 0) pagesOk = false; else onPage[pi]++;
    if (f.bindId < -1 || f.bindId >= kBindCount) bindsOk = false;
    for (int s = 0; s < f.settingCount; ++s) {
      if (!f.settings[s].key || !*f.settings[s].key || !f.settings[s].label) settingsOk = false;
    }
  }
  check(namesOk, "every feature has a name and description");
  check(pagesOk, "every feature has a valid page");
  check(bindsOk, "every feature bind id is valid");
  check(settingsOk, "every feature setting has a key and label");
  check(onPage[0] >= 5 && onPage[1] >= 3 && onPage[2] >= 3 && onPage[3] >= 4 && onPage[4] >= 1,
        "features are spread over all pages");

  check(std::strcmp(kPalettes[0].name, "Graphite") == 0 && kPalettes[0].accent == 0x7ea9f2u,
        "first palette is Graphite with its exe accent");
  check(std::strcmp(kBackgrounds[0], "None") == 0 && std::strcmp(kBackgrounds[14], "Tide") == 0,
        "background list None..Tide");
  check(kScaleValues[2] == 100 && std::strcmp(kScaleLabels[2], "100%") == 0, "scale list default");
  check(std::strcmp(kInstantModes[0], "While held") == 0 && std::strcmp(kInstantModes[1], "Just once") == 0,
        "instant build modes");
  check(static_cast<int>(sizeof(kMenuCommands) / sizeof(kMenuCommands[0])) == 10,
        "main menu has 10 commands");
  check(std::strcmp(kMenuCommands[0][0], "Start or stop macros") == 0 &&
            std::strcmp(kMenuCommands[9][0], "Move visuals on screen") == 0,
        "main menu command order matches the exe");
  check(static_cast<int>(sizeof(kLookUse) / sizeof(kLookUse[0])) == 2, "look key use has 2 choices");
  const int dragIdx = FindFeature("drag");
  bool lookOk = false;
  if (dragIdx >= 0) {
    const FeatureDef& df = kFeatures[dragIdx];
    for (int s = 0; s < df.settingCount; ++s) {
      if (std::strcmp(df.settings[s].key, "look") == 0) {
        lookOk = df.settings[s].type == SetType::Choice && df.settings[s].choiceCount == 2 &&
                 df.settings[s].choices == kLookUse && df.settings[s].def == 0 &&
                 df.settings[s].maxv == 1;
      }
    }
  }
  check(lookOk, "drag look setting matches kLookUse");
}

// ------------------------------------------------------------------ suite 5: tutorial / time
void tutorialSuite() {
  bool partsOk = true;
  for (int i = 0; i < 4; ++i) {
    if (!kTutorialPartNames[i] || !*kTutorialPartNames[i]) partsOk = false;
  }
  check(partsOk, "tutorial part names are present");
  check(kTutorialCardCount >= 20, "tutorial has its cards");
  bool cardsOk = true;
  for (int i = 0; i < kTutorialCardCount; ++i) {
    if (!kTutorialCards[i].title || !*kTutorialCards[i].title || !kTutorialCards[i].body ||
        !*kTutorialCards[i].body) cardsOk = false;
  }
  check(cardsOk, "tutorial cards have title and body");
  check(std::strcmp(kTutorialCards[0].title, "Welcome to Infinity!") == 0, "tutorial starts with the welcome card");

  // Time key stored with DPAPI, and the plaintext comes back.
  std::string enc, plain;
  bool ok = DpapiProtect("12-HOUR-KEY", enc);
  check(ok, "time key can be protected");
  check(DpapiUnprotect(enc, plain) && plain == "12-HOUR-KEY", "time key can be read back");
  check(!DpapiUnprotect("plain-text", plain), "plain time key is rejected");
}

}  // namespace

int RunSelfTest(const std::string& baseDir) {
  g_failed = 0;
  printf("Infinity self test\n");
  fflush(stdout);

  configSuite(baseDir);
  keySuite();
  engineSuite();
  featureSuite();
  tutorialSuite();

  std::error_code ec;
  std::filesystem::remove_all(std::filesystem::u8path(baseDir), ec);

  if (g_failed == 0) {
    printf("PASS\n");
    fflush(stdout);
    return 0;
  }
  printf("%d check(s) failed\n", g_failed);
  fflush(stdout);
  return g_failed;
}

}  // namespace app
