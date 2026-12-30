// Keys page, Settings/Profiles panel and Automatic tuning panel.
#include "ui.h"

#include "imgui.h"

#include "app/config.h"
#include "app/data.h"
#include "app/engine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace ui {
namespace {

void SaveQuiet(app::Store& store, UiState& st, double now) {
  std::string msg;
  if (!store.saveAll(&msg)) {
    st.say(msg.empty() ? "Your settings could not be saved. Trying again" : msg, now);
  }
}

void Tooltip(const char* text) {
  if (text && text[0] && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text);
}

void ApplyPalette(app::UiSettings& ui, int index) {
  if (index < 0 || index >= 7) return;
  uint32_t c = app::kPalettes[index].accent;
  ui.accent[0] = (float)((c >> 16) & 0xff) / 255.0f;
  ui.accent[1] = (float)((c >> 8) & 0xff) / 255.0f;
  ui.accent[2] = (float)(c & 0xff) / 255.0f;
}

void HandleCapture(app::Store& store, app::Engine& engine, UiState& st, double now) {
  int r = engine.takeCapture();
  if (r == -1) return;
  if (r == -2) {
    st.captureBind = -1;
    return;
  }
  if (r <= 0) return;
  if (st.captureBind == -2) {
    store.ui.menuKey = r;
    st.say(std::string("Open menu: ") + app::KeyDisplayName(r), now);
  } else if (st.captureBind >= 0 && st.captureBind < app::kBindCount) {
    int id = st.captureBind;
    store.engine.keys[id] = r;
    st.say(std::string(app::kBinds[id].action) + ": " + app::KeyDisplayName(r), now);
  }
  st.captureBind = -1;
  std::string msg;
  if (!store.saveAll(&msg) && !msg.empty()) st.say(msg, now);
}

}  // namespace

// ===================================================================== Keys page

void DrawKeysPage(app::Store& store, app::Engine& engine, UiState& st, double now) {
  HandleCapture(store, engine, st, now);

  ImGui::TextUnformatted("Keys");
  ImGui::TextUnformatted("Lit keys start something. Drag an action to move it.");
  ImGui::TextDisabled("Click to press a new key, drag it onto one, right-click to clear");

  bool changed = false;

  // Top rows: Start / stop and Open menu.
  ImGui::Separator();
  ImGui::TextUnformatted("Start / stop");
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("%s", "Starts and stops every macro. They always start stopped.");
  ImGui::SameLine();
  ImGui::PushID("k-toggle");
  {
    int id = 4;  // Toggle all macros (F8)
    const char* label = (st.captureBind == id) ? "Press a key" : app::KeyDisplayName(store.engine.keys[id]).c_str();
    if (ImGui::Button(label, ImVec2(120, 0))) {
      engine.beginCapture(id);
      st.captureBind = id;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", "Click to press a new key, drag it onto one, right-click to clear");
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
      store.engine.keys[id] = 0;
      changed = true;
    }
  }
  ImGui::PopID();

  ImGui::TextUnformatted("Open menu");
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", "Opens and closes this menu.");
  ImGui::SameLine();
  ImGui::PushID("k-menu");
  {
    const char* label = (st.captureBind == -2) ? "Press a key" : app::KeyDisplayName(store.ui.menuKey).c_str();
    if (ImGui::Button(label, ImVec2(120, 0))) {
      engine.beginCapture(-2);
      st.captureBind = -2;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", "Click to press a new key, drag it onto one, right-click to clear");
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
      store.ui.menuKey = 0;
      changed = true;
    }
  }
  ImGui::PopID();

  ImGui::Separator();
  ImGui::TextUnformatted("Macros");

  for (int i = 0; i < app::kBindCount; ++i) {
    const app::BindDef& b = app::kBinds[i];
    ImGui::PushID(i);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(b.action);
    ImGui::SameLine(300.0f);
    int id = b.id;
    const char* label = (st.captureBind == id) ? "Press a key" : app::KeyDisplayName(store.engine.keys[id]).c_str();
    char btn[160];
    std::snprintf(btn, sizeof(btn), "%s##bind%d", label, id);
    if (ImGui::Button(btn, ImVec2(120, 0))) {
      engine.beginCapture(id);
      st.captureBind = id;
    }
    Tooltip("Click to press a new key, drag it onto one, right-click to clear");
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && st.captureBind != id) {
      store.engine.keys[id] = 0;
      changed = true;
    }
    ImGui::PopID();
  }

  ImGui::Separator();
  if (ImGui::Button("Defaults")) {
    for (int i = 0; i < app::kBindCount; ++i) store.engine.keys[i] = app::kBinds[i].defaultKey;
    store.ui.menuKey = 0x152;  // Insert
    st.captureBind = -1;
    engine.cancelCapture();
    changed = true;
    st.say("Keys reset to defaults", now);
  }
  ImGui::SameLine();
  if (ImGui::Button("Stop capture") && st.captureBind != -1) {
    st.captureBind = -1;
    engine.cancelCapture();
  }

  if (changed) SaveQuiet(store, st, now);
}

// ===================================================================== Settings panel

void DrawSettingsPanel(app::Store& store, app::Engine& engine, UiState& st, double now) {
  ImGui::TextUnformatted("Settings");
  ImGui::TextDisabled("Settings, look and profiles");
  ImGui::Separator();

  if (ImGui::Button("Look")) st.settingsTab = 0;
  ImGui::SameLine();
  if (ImGui::Button("Profiles")) st.settingsTab = 1;
  ImGui::Separator();

  bool changed = false;

  if (st.settingsTab == 0) {
    // ---- Look ----
    // 1. Colours (palette)
    ImGui::TextUnformatted("Colours");
    Tooltip("The greys of the menu, and the accent each set starts with.");
    ImGui::SameLine(180.0f);
    {
      const char* names[7];
      for (int i = 0; i < 7; ++i) names[i] = app::kPalettes[i].name;
      int pal = store.ui.palette;
      if (pal < 0 || pal > 6) pal = 0;
      if (ImGui::Combo("##palette", &pal, names, 7)) {
        store.ui.palette = pal;
        ApplyPalette(store.ui, pal);
        changed = true;
      }
    }

    // 2. Accent
    ImGui::TextUnformatted("Accent");
    Tooltip("The colour of everything that is on.");
    ImGui::SameLine(180.0f);
    if (ImGui::ColorEdit3("##accent", store.ui.accent)) changed = true;

    // 3. Scale
    ImGui::TextUnformatted("Scale");
    Tooltip("Size of the whole menu.");
    ImGui::SameLine(180.0f);
    {
      int sel = 2;
      for (int i = 0; i < 6; ++i)
        if (app::kScaleValues[i] == store.ui.scale) sel = i;
      if (ImGui::Combo("##scale", &sel, app::kScaleLabels, 6)) {
        store.ui.scale = app::kScaleValues[sel];
        changed = true;
      }
    }

    // 4. Liquid glass
    if (ImGui::Checkbox("Liquid glass", &store.ui.glass)) changed = true;
    Tooltip("See-through panels that bend what is behind them. Uses the graphics card a little.");
    ImGui::SameLine();
    ImGui::TextDisabled("%s", store.ui.glass ? "Glass" : "Plain");

    // 5. Frost (only with glass)
    if (store.ui.glass) {
      if (ImGui::SliderInt("Frost", &store.ui.frost, 0, 100)) changed = true;
      Tooltip("How blurry the glass is.");
    }

    // 6. Background
    if (ImGui::Combo("Background", &store.ui.effect, app::kBackgrounds, 15)) changed = true;
    Tooltip("A moving picture behind the menu. Rest on one in the list to preview it.");

    // 7. Brightness / 8. Speed (only when a background is on)
    if (store.ui.effect != 0) {
      if (ImGui::SliderInt("Brightness", &store.ui.effectLevel, 0, 100)) changed = true;
      Tooltip("How bright the background is.");
      if (ImGui::SliderInt("Speed", &store.ui.effectSpeed, 0, 200)) changed = true;
      Tooltip("How fast the background moves. 0 % stops it.");
    }

    // 9. Backdrop blur
    if (ImGui::Checkbox("Backdrop blur", &store.ui.blur)) changed = true;
    Tooltip("Blurs whatever is behind the columns.");

    // 10. Intro
    if (ImGui::Checkbox("Intro", &store.ui.intro)) changed = true;
    Tooltip("The short animation when the app starts.");

    // 11. Reduced motion
    if (ImGui::Checkbox("Reduced motion", &store.ui.reducedMotion)) changed = true;
    Tooltip("Skips animations and stops moving backgrounds.");
  } else {
    // ---- Profiles ----
    static int profileSel = 0;
    const int count = (int)store.profiles.size();
    if (count <= 0) {
      ImGui::TextDisabled("No profiles found");
    } else {
      int curIdx = 0;
      for (int i = 0; i < count; ++i)
        if (store.profiles[i] == store.ui.profile) curIdx = i;
      if (profileSel < 0 || profileSel >= count) profileSel = curIdx;
      ImGui::TextUnformatted("Profile");
      ImGui::SameLine(180.0f);
      const char* cur = (profileSel >= 0 && profileSel < count) ? store.profiles[profileSel].c_str() : "Default";
      if (ImGui::BeginCombo("##profile", cur)) {
        for (int i = 0; i < count; ++i) {
          bool selected = (i == profileSel);
          if (ImGui::Selectable(store.profiles[i].c_str(), selected)) profileSel = i;
          if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
      }
      if (profileSel < 0 || profileSel >= count) profileSel = 0;
    }

    // Current profile summary
    ImGui::TextDisabled("Current profile: %s", store.ui.profile.c_str());
    ImGui::Separator();

    // Name field
    ImGui::TextUnformatted("Name");
    ImGui::SetNextItemWidth(220.0f);
    ImGui::InputTextWithHint("##new-name", "Name, then Enter", st.profileName, sizeof(st.profileName));

    bool canAct = st.profileName[0] != '\0';

    // Load
    if (ImGui::Button("Load") && count > 0) {
      std::string err;
      std::string target = store.profiles[std::clamp(profileSel, 0, count - 1)];
      if (store.loadProfile(target, &err)) {
        engine.setRunning(false);
        st.say("Loaded " + target + ". Macros paused.", now);
      } else {
        st.say(err.empty() ? "The current profile could not be saved first" : err, now);
      }
      changed = false;
    }
    ImGui::SameLine();
    // Save as new profile
    if (ImGui::Button("Save as new profile") && canAct) {
      std::string err;
      std::string name(st.profileName);
      if (store.createProfile(name, &err)) {
        st.say("Saved as " + name, now);
        profileSel = (int)store.profiles.size() - 1;
      } else {
        st.say(err.empty() ? "Could not write the profile" : err, now);
      }
    }
    ImGui::SameLine();
    // Rename current
    if (ImGui::Button("Rename") && canAct) {
      std::string err;
      std::string to(st.profileName);
      std::string from = store.ui.profile;
      if (store.renameProfile(from, to, &err)) {
        st.say("Renamed to " + to, now);
        profileSel = 0;
      } else {
        st.say(err.empty() ? "Could not rename the profile" : err, now);
      }
    }
    ImGui::SameLine();
    // Delete current (Default protected by Store)
    if (ImGui::Button("Delete?")) {
      std::string err;
      std::string from = store.ui.profile;
      if (store.deleteProfile(from, &err)) {
        st.say("Deleted " + from, now);
        profileSel = 0;
      } else {
        st.say(err.empty() ? "Could not delete the profile" : err, now);
      }
    }

    ImGui::Separator();
    ImGui::TextDisabled("Default always stays");
    ImGui::TextDisabled("Profiles are saved in profiles/<Name>.json next to the app.");
  }

  if (changed) SaveQuiet(store, st, now);
  (void)engine;
}

// ===================================================================== Automatic tuning

void DrawTuningPanel(app::Store& store, app::Engine& engine, UiState& st, double now) {
  (void)engine;
  ImGui::TextUnformatted("Automatic tuning");
  ImGui::TextDisabled("Makes every press and wait long enough for your frame rate and ping.");
  ImGui::Separator();

  bool changed = false;

  if (ImGui::Checkbox("Fit timing to my game", &store.engine.tuningOn)) changed = true;
  Tooltip("Only ever makes presses and waits longer, never shorter than what you set.");

  ImGui::Separator();
  ImGui::TextUnformatted("Frame rate");
  Tooltip("The lowest and highest frame rate you see while playing.");
  ImGui::SetNextItemWidth(240.0f);
  if (ImGui::SliderInt("Lowest##fpsLo", &store.engine.fps[0], 5, 900)) {
    if (store.engine.fps[0] > store.engine.fps[1]) store.engine.fps[1] = store.engine.fps[0];
    changed = true;
  }
  ImGui::SetNextItemWidth(240.0f);
  if (ImGui::SliderInt("Highest##fpsHi", &store.engine.fps[1], 5, 900)) {
    if (store.engine.fps[1] < store.engine.fps[0]) store.engine.fps[0] = store.engine.fps[1];
    changed = true;
  }

  ImGui::TextUnformatted("Ping");
  Tooltip("The lowest and highest ping you see while playing. Steps the server has to answer wait this long.");
  ImGui::SetNextItemWidth(240.0f);
  if (ImGui::SliderInt("Lowest##pingLo", &store.engine.ping[0], 0, 500)) {
    if (store.engine.ping[0] > store.engine.ping[1]) store.engine.ping[1] = store.engine.ping[0];
    changed = true;
  }
  ImGui::SetNextItemWidth(240.0f);
  if (ImGui::SliderInt("Highest##pingHi", &store.engine.ping[1], 0, 500)) {
    if (store.engine.ping[1] < store.engine.ping[0]) store.engine.ping[0] = store.engine.ping[1];
    changed = true;
  }

  ImGui::Separator();
  if (store.engine.displayLimit < 0 || store.engine.displayLimit > 8) store.engine.displayLimit = 0;
  if (ImGui::Combo("Display limit (V-Sync)", &store.engine.displayLimit, app::kTuningLimit, 9)) changed = true;
  Tooltip("Set this if V-Sync or a frame limiter holds your game back.");

  if (store.engine.tuneFor < 0 || store.engine.tuneFor > 2) store.engine.tuneFor = 1;
  if (ImGui::Combo("Tune for", &store.engine.tuneFor, app::kTuneFor, 3)) changed = true;
  Tooltip("Speed plans for your best frame rate and ping, Reliability for your worst, Balance for the middle.");

  ImGui::Separator();
  if (!store.engine.tuningOn) {
    ImGui::TextUnformatted("Your own timing, unchanged");
  } else {
    int fps = store.engine.fps[1];
    int ping = store.engine.ping[1];
    if (store.engine.tuneFor == 2) {
      fps = store.engine.fps[0];
      ping = store.engine.ping[1];
    } else if (store.engine.tuneFor == 1) {
      fps = (store.engine.fps[0] + store.engine.fps[1]) / 2;
      ping = (store.engine.ping[0] + store.engine.ping[1]) / 2;
    } else {
      fps = store.engine.fps[1];
      ping = store.engine.ping[0];
    }
    if (fps < 1) fps = 1;
    int frameMs = (int)std::ceil(1000.0 / (double)fps);
    if (ping > 0)
      ImGui::Text("Allows %d ms per frame and %d ms for the server", frameMs, ping);
    else
      ImGui::Text("Allows %d ms per frame", frameMs);
  }

  if (changed) SaveQuiet(store, st, now);
}

}  // namespace ui
