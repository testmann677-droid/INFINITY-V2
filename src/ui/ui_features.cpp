// Feature pages: cards for every macro from kFeatures with enable toggle, key bind and
// the settings defined in data_features.cpp. Text comes from the exe (see dossiers).
#include "ui.h"
#include "imgui.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace ui {
namespace {

ImVec4 Accent(const app::Store& store) {
  return ImVec4(store.ui.accent[0], store.ui.accent[1], store.ui.accent[2], 1.0f);
}

void Help(const char* text) {
  if (text && *text && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
  }
}

// Key bind button. Starts capture on click; DrawFeaturePage assigns the captured key.
void BindButton(const char* id, int bindId, app::Store& store, app::Engine& engine,
                UiState& st, const char* tooltip) {
  if (bindId < 0 || bindId >= app::kBindCount) return;
  ImGui::PushID(bindId);
  const bool waiting = (st.captureBind == bindId);
  const std::string name = waiting ? std::string("Press a key")
                                   : app::KeyDisplayName(store.engine.keys[bindId]);
  const ImVec2 size(190.0f, 0.0f);
  ImVec4 col = Accent(store);
  if (waiting) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(col.x, col.y, col.z, 0.35f));
  }
  if (ImGui::Button(name.c_str(), size)) {
    engine.beginCapture(bindId);
    st.captureBind = bindId;
  }
  if (waiting) ImGui::PopStyleColor();
  if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
    store.engine.keys[bindId] = 0;
    st.captureBind = -1;
    engine.cancelCapture();
    store.saveAll();
  }
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
    ImGui::BeginTooltip();
    ImGui::TextUnformatted(tooltip && *tooltip ? tooltip
                                                : "Click to press a new key, right-click to clear");
    ImGui::EndTooltip();
  }
  ImGui::PopID();
  (void)id;
}

// Checkbox row for a key bind: label on the left, key button on the right.
void BindRow(const char* id, const char* label, const char* tooltip, int bindId,
             app::Store& store, app::Engine& engine, UiState& st) {
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(label);
  ImGui::SameLine(230.0f);
  BindButton(id, bindId, store, engine, st, tooltip);
}

// Renders one SettingDef and returns true if the value changed.
bool DrawSetting(const app::FeatureDef& f, const app::SettingDef& s, app::Store& store,
                 app::Engine& engine, UiState& st) {
  bool changed = false;
  int val = store.engine.value(f.id, s.key, s.def);
  ImGui::PushID(s.key);

  switch (s.type) {
    case app::SetType::Toggle: {
      bool on = val != 0;
      if (ImGui::Checkbox(s.label, &on)) {
        store.engine.vals[f.id][s.key] = on ? 1 : 0;
        changed = true;
      }
      Help(s.tooltip);
      break;
    }
    case app::SetType::IntSlider: {
      if (s.maxv > s.minv) {
        val = std::min(std::max(val, s.minv), s.maxv);
        if (ImGui::SliderInt(s.label, &val, s.minv, s.maxv)) {
          store.engine.vals[f.id][s.key] = val;
          changed = true;
        }
        Help(s.tooltip);
      }
      break;
    }
    case app::SetType::Choice: {
      if (s.choices && s.choiceCount > 0) {
        val = std::min(std::max(val, 0), s.choiceCount - 1);
        if (ImGui::Combo(s.label, &val, s.choices, s.choiceCount)) {
          store.engine.vals[f.id][s.key] = val;
          changed = true;
        }
        Help(s.tooltip);
      }
      break;
    }
    case app::SetType::Key: {
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(s.label);
      ImGui::SameLine(230.0f);
      BindButton(s.key, s.bindId, store, engine, st, s.tooltip);
      break;
    }
  }
  ImGui::PopID();
  return changed;
}

// Editing-page extras row (Reset tiles first / Equip pickaxe / Shoot after / Sprint after).
bool DrawExtras(const app::FeatureDef& f, app::Store& store) {
  bool changed = false;
  int mask = store.engine.value(f.id, "extras", 0);
  ImGui::Separator();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Extras");
  Help("What else happens around this edit. Only for this edit mode; the others have their own.");
  const bool supported[] = {std::strcmp(f.id, "drag") == 0, std::strcmp(f.id, "single") == 0,
                            std::strcmp(f.id, "double") == 0, std::strcmp(f.id, "simple") == 0};
  for (int i = 0; i < 4; ++i) {
    bool on = (mask & (1 << i)) != 0;
    ImGui::PushID(i);
    if (ImGui::Checkbox(app::kEditExtras[i], &on)) {
      if (on) mask |= (1 << i); else mask &= ~(1 << i);
      store.engine.vals[f.id]["extras"] = mask;
      changed = true;
    }
    ImGui::PopID();
    if (i == 0) ImGui::SameLine();
  }
  (void)supported;
  Help("What else happens around this edit. Only for this edit mode; the others have their own.");
  return changed;
}

bool UsesExtras(const app::FeatureDef& f) {
  return std::strcmp(f.id, "drag") == 0 || std::strcmp(f.id, "single") == 0 ||
         std::strcmp(f.id, "double") == 0 || std::strcmp(f.id, "simple") == 0;
}

} // namespace

void DrawFeaturePage(app::Store& store, app::Engine& engine, UiState& st, double now, int page) {
  if (page < 0 || page >= 5) return;
  const char* pageName = app::kPages[page];

  // One capture poll per frame for the whole page.
  const int cap = engine.takeCapture();
  if (cap == -2) {
    st.captureBind = -1;
  } else if (cap >= 0) {
    if (st.captureBind >= 0 && st.captureBind < app::kBindCount) {
      store.engine.keys[st.captureBind] = cap;
      store.saveAll();
    }
    st.captureBind = -1;
  }

  ImGui::PushStyleColor(ImGuiCol_Text, Accent(store));
  ImGui::TextUnformatted(pageName);
  ImGui::PopStyleColor();
  ImGui::Separator();

  // The two edit keys sit at the top of the Editing page.
  if (page == 0) {
    BindRow("edit-key", "Edit key in game", "The key that opens and confirms an edit in your game. All edit modes use it.",
            0, store, engine, st);
    BindRow("select-key", "Select tiles", "The key your game uses to select edit tiles.",
            1, store, engine, st);
    BindRow("look-key", "Look key", "Stops selecting while the edit stays open, so you can look around. Tiles you already selected may confirm, if your game confirms edits on release.",
            26, store, engine, st);
    BindRow("reset-key", "Reset key in game", "The key that puts all tiles back while you edit.",
            2, store, engine, st);
    ImGui::Separator();
  }

  int shown = 0;
  for (int i = 0; i < app::kFeatureCount; ++i) {
    const app::FeatureDef& f = app::kFeatures[i];
    if (std::strcmp(f.page, pageName) != 0) continue;
    ++shown;

    const bool hasBind = f.bindId >= 0 && f.bindId < app::kBindCount;
    const bool hasExtras = UsesExtras(f);
    const float height = 132.0f + f.settingCount * 34.0f + (hasBind ? 32.0f : 0.0f) +
                         (hasExtras ? 64.0f : 0.0f);

    ImGui::PushID(f.id);
    if (ImGui::BeginChild("card", ImVec2(0.0f, height), ImGuiChildFlags_Borders)) {
      bool on = store.engine.featureOn(f.id);
      if (ImGui::Checkbox("##on", &on)) {
        store.engine.on[f.id] = on;
        if (!on && !engine.running()) engine.releaseAll();
        store.saveAll();
      }
      ImGui::SameLine();
      ImGui::PushStyleColor(ImGuiCol_Text, Accent(store));
      ImGui::TextUnformatted(f.name);
      ImGui::PopStyleColor();
      if (engine.featureWorking(f.id)) {
        ImGui::SameLine();
        ImGui::TextDisabled("Working");
      }
      if (f.shortLine && *f.shortLine) {
        ImGui::TextDisabled("%s", f.shortLine);
      }
      if (f.desc && *f.desc) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
        ImGui::TextUnformatted(f.desc);
        ImGui::PopTextWrapPos();
      }

      if (hasBind) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Key");
        ImGui::SameLine(230.0f);
        BindButton("bind", f.bindId, store, engine, st,
                   "Click to press a new key, drag it onto one, right-click to clear");
      }

      bool changed = false;
      for (int s = 0; s < f.settingCount; ++s) {
        if (DrawSetting(f, f.settings[s], store, engine, st)) changed = true;
      }
      if (hasExtras) {
        if (DrawExtras(f, store)) changed = true;
      }
      if (changed) store.saveAll();
      (void)now;
    }
    ImGui::EndChild();
    ImGui::PopID();
  }

  if (shown == 0) {
    ImGui::TextDisabled("Nothing on this page yet.");
  }
}

} // namespace ui
