// Main menu shell: top bar, page tabs, status pill, search field, panel switching.
// Uses only the public Dear ImGui API (1.93.2 WIP) and the tables in app/data.h.
#include "ui.h"

#include "app/config.h"
#include "app/data.h"
#include "app/engine.h"
#include "platform/platform.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace ui {
namespace {

ImVec4 Rgb(uint32_t c, float a = 1.0f) {
  return ImVec4(static_cast<float>((c >> 16) & 0xFF) / 255.0f,
                static_cast<float>((c >> 8) & 0xFF) / 255.0f,
                static_cast<float>(c & 0xFF) / 255.0f, a);
}

ImVec4 AccentVec(const app::Store& store, float a = 1.0f) {
  return ImVec4(store.ui.accent[0], store.ui.accent[1], store.ui.accent[2], a);
}

float UiScale(const app::Store& store) {
  return static_cast<float>(std::clamp(store.ui.scale, 50, 200)) / 100.0f;
}

int CountOn(const app::Store& store) {
  int on = 0;
  for (int i = 0; i < app::kFeatureCount; ++i) {
    if (store.engine.featureOn(app::kFeatures[i].id)) ++on;
  }
  return on;
}

bool AnyPanelOpen(const UiState& st) {
  return st.showSettings || st.showKeys || st.showVisuals || st.showTutorial ||
         st.showTime || st.showTuning || st.showSearch;
}

void ClosePanels(UiState& st) {
  st.showSettings = false;
  st.showKeys = false;
  st.showVisuals = false;
  st.showTutorial = false;
  st.showTime = false;
  st.showTuning = false;
  st.showSearch = false;
}

// One button with the accent fill when active, raised grey when idle.
bool MenuButton(const char* label, bool active, const ImVec4& accent,
                const ImVec4& raised0, const ImVec4& raised1,
                const ImVec4& text, const ImVec4& darkText) {
  const ImVec4 base = active ? accent : raised0;
  const ImVec4 hover = active ? ImVec4(std::min(1.0f, accent.x + 0.08f),
                                       std::min(1.0f, accent.y + 0.08f),
                                       std::min(1.0f, accent.z + 0.08f), 1.0f)
                              : raised1;
  const ImVec4 down = active ? ImVec4(accent.x * 0.82f, accent.y * 0.82f,
                                      accent.z * 0.82f, 1.0f)
                             : raised1;
  ImGui::PushStyleColor(ImGuiCol_Button, base);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hover);
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, down);
  ImGui::PushStyleColor(ImGuiCol_Text, active ? darkText : text);
  const bool clicked = ImGui::Button(label);
  ImGui::PopStyleColor(4);
  return clicked;
}

// Runs one entry of the exe's main menu (kMenuCommands order).
void RunMenuCommand(app::Store& store, app::Engine& engine, UiState& st, double now, int cmd) {
  switch (cmd) {
    case 0: // Start or stop macros
      engine.toggle();
      if (store.ui.sound) platform::PlayNote(engine.running() ? 1 : 2);
      break;
    case 1: // Switch view
      store.ui.clickView = !store.ui.clickView;
      store.saveAll();
      st.say(store.ui.clickView ? "Show everything in columns" : "Back to the window", now);
      break;
    case 2: // Open settings
      ClosePanels(st);
      st.showSettings = true;
      break;
    case 3: // Tutorial
      ClosePanels(st);
      st.showTutorial = true;
      break;
    case 4: // Automatic tuning
      ClosePanels(st);
      st.showTuning = true;
      break;
    case 5: // Calibrate aim
      st.page = 4;
      ClosePanels(st);
      st.say("Calibrate your aim", now);
      break;
    case 6: // Compare aim with and without
      st.page = 4;
      ClosePanels(st);
      st.say("Compare with and without", now);
      break;
    case 7: // Show keys
      ClosePanels(st);
      st.showKeys = true;
      break;
    case 8: // Visuals
      ClosePanels(st);
      st.showVisuals = true;
      break;
    case 9: // Move visuals on screen
      ClosePanels(st);
      st.arrange = true;
      st.say("Drag to move, scroll to resize", now);
      break;
    default:
      break;
  }
}

} // namespace

void UiState::say(const std::string& text, double now) {
  status = text;
  statusUntil = now + 3.0;
}

void DrawTopBar(app::Store& store, app::Engine& engine, UiState& st, double now) {
  (void)now;
  const app::Palette& pal = app::kPalettes[std::clamp(store.ui.palette, 0, 6)];
  const ImVec4 accent = AccentVec(store);
  const ImVec4 raised0 = Rgb(pal.raised[0]);
  const ImVec4 raised1 = Rgb(pal.raised[1]);
  const ImVec4 text(0.92f, 0.90f, 0.89f, 1.0f);
  const ImVec4 darkText(0.07f, 0.06f, 0.055f, 1.0f);
  const float sp = ImGui::GetStyle().ItemSpacing.x;
  const float padx = ImGui::GetStyle().FramePadding.x;

  // Brand button (opens the main menu), then the right-aligned status pill and panel buttons.
  const char* homePopup = "Infinity##home";
  const bool homeOpen = ImGui::IsPopupOpen(homePopup);
  if (MenuButton("Infinity", homeOpen, accent, raised0, raised1, text, darkText)) {
    ImGui::OpenPopup(homePopup);
  }
  if (ImGui::IsItemHovered() && !homeOpen) {
    ImGui::SetTooltip("Open menu");
  }
  const float brandW = ImGui::CalcTextSize("Infinity").x + padx * 2.0f;

  const bool running = engine.running();
  const int on = CountOn(store);
  char pill[128];
  if (on == 0 && !running) {
    std::snprintf(pill, sizeof(pill), "All off");
  } else if (running && on == 0) {
    std::snprintf(pill, sizeof(pill), "Running, nothing on");
  } else if (running) {
    std::snprintf(pill, sizeof(pill), "Running, %d on", on);
  } else {
    const int toggleKey = store.engine.keys[4]; // "Toggle all macros", default F8
    if (toggleKey > 0) {
      const std::string keyName = app::KeyDisplayName(toggleKey);
      std::snprintf(pill, sizeof(pill), "Paused, %s to start", keyName.c_str());
    } else {
      std::snprintf(pill, sizeof(pill), "Paused");
    }
  }

  const char* panelLabels[6] = {"Keys", "Visuals", "Settings", "Tutorial", "Tuning", "Time"};
  float total = ImGui::CalcTextSize(pill).x + padx * 2.0f;
  for (int i = 0; i < 6; ++i) {
    total += ImGui::CalcTextSize(panelLabels[i]).x + padx * 2.0f + sp;
  }
  float rightX = ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - total;
  const float leftX = ImGui::GetStyle().WindowPadding.x + brandW + sp;
  if (rightX < leftX) rightX = leftX;
  ImGui::SameLine(rightX);

  const bool pillActive = running && on > 0;
  if (MenuButton(pill, pillActive, accent, raised0, raised1, text, darkText)) {
    engine.toggle();
    if (store.ui.sound) platform::PlayNote(engine.running() ? 1 : 2);
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("%s", engine.running() ? "Click to stop all macros"
                                              : "Click to start your macros");
  }

  bool* panelFlags[6] = {&st.showKeys, &st.showVisuals, &st.showSettings, &st.showTutorial,
                         &st.showTuning, &st.showTime};
  for (int i = 0; i < 6; ++i) {
    ImGui::SameLine();
    bool* flag = panelFlags[i];
    ImGui::PushID(i);
    if (MenuButton(panelLabels[i], *flag, accent, raised0, raised1, text, darkText)) {
      const bool wasOpen = *flag;
      ClosePanels(st);
      *flag = !wasOpen;
    }
    ImGui::PopID();
  }

  // Main menu popup: the exe's ten top-left commands, plus the Time row.
  if (ImGui::BeginPopup(homePopup)) {
    bool closePopup = false;
    for (int i = 0; i < 10; ++i) {
      ImGui::PushID(200 + i);
      if (ImGui::Selectable(app::kMenuCommands[i][0])) {
        RunMenuCommand(store, engine, st, now, i);
        closePopup = true;
      }
      ImGui::PopID();
      if (app::kMenuCommands[i][1] && std::strcmp(app::kMenuCommands[i][1], "Action") != 0) {
        ImGui::TextDisabled("%s", app::kMenuCommands[i][1]);
      }
    }
    ImGui::Separator();
    if (ImGui::Selectable("Time left")) {
      ClosePanels(st);
      st.showTime = true;
      closePopup = true;
    }
    ImGui::TextDisabled("How long your macros can still run, and how to get more hours.");
    if (closePopup) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }

  // Page tabs, with the search box on the right of the same row.
  for (int i = 0; i < 5; ++i) {
    if (i > 0) ImGui::SameLine();
    ImGui::PushID(100 + i);
    const bool active = (st.page == i) && !AnyPanelOpen(st);
    if (MenuButton(app::kPages[i], active, accent, raised0, raised1, text, darkText)) {
      st.page = i;
      ClosePanels(st);
    }
    ImGui::PopID();
  }

  const float searchW = std::clamp(300.0f * UiScale(store), 180.0f, 440.0f);
  const float searchX = ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - searchW;
  if (searchX < ImGui::GetCursorPosX() + sp) {
    ImGui::SameLine();
  } else {
    ImGui::SameLine(searchX);
  }
  ImGui::SetNextItemWidth(searchW);
  if (ImGui::InputTextWithHint("##search", "Search features and settings", st.search,
                               sizeof(st.search))) {
    // Typing in the search box opens the search panel.
    if (st.search[0] != '\0' && !st.showSearch) {
      ClosePanels(st);
      st.showSearch = true;
    }
  }
  if (ImGui::IsItemActivated()) {
    ClosePanels(st);
    st.showSearch = true;
  }
  if (ImGui::IsItemHovered() && !ImGui::IsItemActive()) {
    ImGui::SetTooltip("Search every feature and setting");
  }
}

void DrawMenu(app::Store& store, app::Engine& engine, UiState& st, double now, float dt) {
  (void)dt;
  if (!st.showMenu) return;

  const app::Palette& pal = app::kPalettes[std::clamp(store.ui.palette, 0, 6)];
  const ImVec4 accent = AccentVec(store);
  const ImVec4 text(0.92f, 0.90f, 0.89f, 1.0f);
  const ImVec4 dim(0.60f, 0.57f, 0.54f, 1.0f);

  struct StyleColor { ImGuiCol idx; ImVec4 color; };
  const StyleColor colors[] = {
      {ImGuiCol_Text, text},
      {ImGuiCol_TextDisabled, dim},
      {ImGuiCol_WindowBg, Rgb(pal.dark[0], 0.97f)},
      {ImGuiCol_ChildBg, Rgb(pal.dark[1], 0.55f)},
      {ImGuiCol_PopupBg, Rgb(pal.dark[1], 0.98f)},
      {ImGuiCol_Border, Rgb(pal.raised[1], 0.85f)},
      {ImGuiCol_FrameBg, Rgb(pal.raised[0])},
      {ImGuiCol_FrameBgHovered, Rgb(pal.raised[1])},
      {ImGuiCol_FrameBgActive, Rgb(pal.raised[1])},
      {ImGuiCol_Button, Rgb(pal.raised[0])},
      {ImGuiCol_ButtonHovered, Rgb(pal.raised[1])},
      {ImGuiCol_ButtonActive, Rgb(pal.raised[1])},
      {ImGuiCol_CheckMark, accent},
      {ImGuiCol_SliderGrab, accent},
      {ImGuiCol_SliderGrabActive, accent},
      {ImGuiCol_Header, Rgb(pal.raised[1])},
      {ImGuiCol_HeaderHovered, Rgb(pal.raised[1])},
      {ImGuiCol_HeaderActive, Rgb(pal.raised[1])},
      {ImGuiCol_Separator, Rgb(pal.raised[1], 0.85f)},
      {ImGuiCol_ScrollbarBg, Rgb(pal.dark[0], 0.50f)},
      {ImGuiCol_ScrollbarGrab, Rgb(pal.raised[1])},
      {ImGuiCol_TitleBg, Rgb(pal.dark[0])},
      {ImGuiCol_TitleBgActive, Rgb(pal.dark[1])},
      {ImGuiCol_TitleBgCollapsed, Rgb(pal.dark[0])},
      {ImGuiCol_MenuBarBg, Rgb(pal.dark[1])},
      {ImGuiCol_Tab, Rgb(pal.raised[0])},
      {ImGuiCol_TabHovered, Rgb(pal.raised[1])},
      {ImGuiCol_TabSelected, Rgb(pal.raised[1])},
      {ImGuiCol_TabDimmed, Rgb(pal.dark[1])},
      {ImGuiCol_TabDimmedSelected, Rgb(pal.raised[0])},
  };
  for (const StyleColor& c : colors) ImGui::PushStyleColor(c.idx, c.color);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 12.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9.0f, 5.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 7.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(6.0f, 5.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 8.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 8.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 0.45f);

  const float scale = UiScale(store);
  const ImVec2 disp = ImGui::GetIO().DisplaySize;
  float w = 1140.0f * scale;
  float h = 760.0f * scale;
  if (disp.x > 0.0f) w = std::min(w, std::max(480.0f, disp.x - 24.0f));
  if (disp.y > 0.0f) h = std::min(h, std::max(360.0f, disp.y - 24.0f));

  static float lastScale = -1.0f;
  const ImGuiCond sizeCond = (lastScale != scale) ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
  lastScale = scale;
  ImGui::SetNextWindowSize(ImVec2(w, h), sizeCond);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver,
                          ImVec2(0.5f, 0.5f));

  ImGuiStyle& style = ImGui::GetStyle();
  const float prevFontScale = style.FontScaleMain;
  style.FontScaleMain = scale;

  const bool open = ImGui::Begin("Infinity", &st.showMenu, ImGuiWindowFlags_NoCollapse);
  if (open) {
    DrawTopBar(store, engine, st, now);
    ImGui::Separator();

    // Key capture. Pages either set st.captureBind (and the core applies the key) or
    // drive engine.beginCapture() themselves; both paths are covered here.
    if (st.captureBind >= 0) {
      const int pending = engine.takeCapture();
      if (pending >= 0) {
        if (st.captureBind < app::kBindCount) {
          store.engine.keys[st.captureBind] = pending;
          store.saveAll();
          st.say(std::string("Key set: ") + app::KeyDisplayName(pending), now);
        }
        st.captureBind = -1;
      } else if (pending == -2) {
        st.captureBind = -1;
      } else if (!engine.capturing()) {
        engine.beginCapture(st.captureBind);
      }
    }
    if (engine.capturing()) {
      ImGui::PushStyleColor(ImGuiCol_Text, accent);
      ImGui::TextUnformatted("Press a key");
      ImGui::PopStyleColor();
      ImGui::SameLine();
      ImGui::TextDisabled("Esc to cancel");
    }

    if (st.showSearch) {
      DrawSearchPanel(store, engine, st, now);
    } else if (st.showSettings) {
      DrawSettingsPanel(store, engine, st, now);
    } else if (st.showKeys) {
      DrawKeysPage(store, engine, st, now);
    } else if (st.showVisuals) {
      DrawVisualsPanel(store, engine, st, now);
    } else if (st.showTutorial) {
      DrawTutorial(store, engine, st, now);
    } else if (st.showTime) {
      DrawTimePanel(store, engine, st, now);
    } else if (st.showTuning) {
      DrawTuningPanel(store, engine, st, now);
    } else {
      DrawFeaturePage(store, engine, st, now, std::clamp(st.page, 0, 4));
    }

    // Toast line at the bottom of the window.
    if (!st.status.empty() && now < st.statusUntil) {
      const float remain = static_cast<float>(st.statusUntil - now);
      const float alpha = std::clamp(remain / 0.35f, 0.0f, 1.0f);
      ImGui::Separator();
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(accent.x, accent.y, accent.z, alpha));
      ImGui::TextUnformatted(st.status.c_str());
      ImGui::PopStyleColor();
    }
  }
  ImGui::End();

  style.FontScaleMain = prevFontScale;
  ImGui::PopStyleVar(12);
  ImGui::PopStyleColor(static_cast<int>(sizeof(colors) / sizeof(colors[0])));
}

} // namespace ui
