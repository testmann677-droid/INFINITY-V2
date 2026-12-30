// Static tables taken from Infinity.exe (strings, key names, feature definitions).
#pragma once
#include <cstdint>
#include <string>

namespace app {

// ---- key names (AutoHotkey style names from the exe's wide key table) ----
struct WideKeyName { int code; const wchar_t* name; };
extern const WideKeyName kWideKeyNames[];
extern const int kWideKeyNameCount;

const wchar_t* WideKeyName(int code);
std::string KeyDisplayName(int code);
int ParseKeyName(const std::wstring& text);

// ---- 31 action binds (labels, names and default keys from the exe's static bind table) ----
// `output` is the exe's static-table high-dword flag (0x100000000): true on game-key
// output rows (ids 1, 2, 3, 9, 10, 18, 19, 20, 21, 22, 23); false on triggers.
struct BindDef { int id; const wchar_t* label; const char* action; int defaultKey; bool output; };
extern const BindDef kBinds[];
extern const int kBindCount;

// ---- feature / setting definitions (labels and tooltips from the exe) ----
enum class SetType { Toggle, IntSlider, Choice, Key };
struct SettingDef {
  const char* key;
  const char* label;
  const char* tooltip;
  SetType type;
  int def;
  int minv;
  int maxv;
  int step;
  const char* const* choices;
  int choiceCount;
  int bindId;
};
struct FeatureDef {
  const char* id;
  const char* page;
  const char* name;
  const char* shortLine;
  const char* desc;
  int bindId;
  const SettingDef* settings;
  int settingCount;
};
extern const FeatureDef kFeatures[];
extern const int kFeatureCount;
extern const char* const kPages[5];

int FindFeature(const char* id);
int FindBindByLabel(const wchar_t* label);

// ---- look / options lists (order taken from the exe) ----
struct Palette { const char* name; uint32_t dark[2]; uint32_t raised[2]; uint32_t accent; };
extern const Palette kPalettes[7];
extern const char* const kBackgrounds[15];   // None + 14 effects
extern const char* const kScaleLabels[6];
extern const int kScaleValues[6];
extern const char* const kHudStyles[6];
extern const char* const kHudColours[4];
extern const char* const kHudShow[3];
extern const char* const kHudScopes[2];
extern const char* const kHudOrders[3];
extern const char* const kHudMarks[3];
extern const char* const kHudLayouts[4];
extern const char* const kHudEffects[4];
extern const char* const kHudFrom[3];
extern const char* const kHudRibbon[2];
extern const char* const kMouseShow[3];
extern const char* const kTuningLimit[9];
extern const char* const kTuneFor[3];
extern const char* const kLookUse[2];
extern const char* const kInstantModes[3];
extern const char* const kWeaponChoices[2];
extern const char* const kQuickFireModes[2];
extern const char* const kDynamicWhere[2];
extern const char* const kEditExtras[4];

// ---- menu commands and tutorial ----
extern const char* const kMenuCommands[10][2];
extern const char* const kTutorialPartNames[4];
struct TutorialCard { const char* title; const char* body; };
extern const TutorialCard kTutorialCards[];
extern const int kTutorialCardCount;

} // namespace app
