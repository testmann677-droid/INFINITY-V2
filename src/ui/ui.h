// ImGui menu and overlay drawing.
#pragma once
#include <string>
#include "app/config.h"
#include "app/engine.h"

namespace ui {

struct UiState {
  int page = 0;                 // 0..4 feature pages
  bool showSettings = false;
  bool showKeys = false;
  bool showVisuals = false;
  bool showTutorial = false;
  bool showTime = false;
  bool showTuning = false;
  bool showSearch = false;
  bool showMenu = true;
  int settingsTab = 0;
  int hudPart = 0;
  bool arrange = false;
  char search[128] = {};
  char keyInput[128] = {};
  char profileName[64] = {};
  int captureBind = -1;
  std::string status;
  double statusUntil = 0.0;

  void say(const std::string& text, double now);
};

// Draws the full menu (one main window plus panels). Call once per frame.
void DrawMenu(app::Store& store, app::Engine& engine, UiState& st, double now, float dt);

// Draws the in-game HUD widgets (watermark, macro list, keystrokes, mouse).
void DrawOverlay(app::Store& store, app::Engine& engine, UiState& st, double now, float dt);

// Internal page builders (each in its own file).
void DrawTopBar(app::Store& store, app::Engine& engine, UiState& st, double now);
void DrawFeaturePage(app::Store& store, app::Engine& engine, UiState& st, double now, int page);
void DrawKeysPage(app::Store& store, app::Engine& engine, UiState& st, double now);
void DrawSettingsPanel(app::Store& store, app::Engine& engine, UiState& st, double now);
void DrawTuningPanel(app::Store& store, app::Engine& engine, UiState& st, double now);
void DrawTutorial(app::Store& store, app::Engine& engine, UiState& st, double now);
void DrawTimePanel(app::Store& store, app::Engine& engine, UiState& st, double now);
void DrawVisualsPanel(app::Store& store, app::Engine& engine, UiState& st, double now);
void DrawSearchPanel(app::Store& store, app::Engine& engine, UiState& st, double now);

} // namespace ui
