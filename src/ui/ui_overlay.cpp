// In-game HUD overlay: watermark, macro list, keystrokes and mouse widget.
// Labels and option strings come from the original Infinity.exe; layout here is a
// close rebuild (positions and drawing are re-created, not copied from screenshots).
#include "ui/ui.h"
#include "platform/platform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "imgui.h"

namespace ui {
namespace {

struct Rgb {
  float r;
  float g;
  float b;
};

Rgb AccentRgb(const app::Store& store) {
  Rgb c;
  c.r = std::clamp(store.ui.accent[0], 0.0f, 1.0f);
  c.g = std::clamp(store.ui.accent[1], 0.0f, 1.0f);
  c.b = std::clamp(store.ui.accent[2], 0.0f, 1.0f);
  return c;
}

ImU32 AccentU32(const app::Store& store, int alpha = 255) {
  const Rgb c = AccentRgb(store);
  return IM_COL32((int)(c.r * 255.0f + 0.5f), (int)(c.g * 255.0f + 0.5f),
                  (int)(c.b * 255.0f + 0.5f), alpha);
}

ImVec4 AccentVec4(const app::Store& store, float alpha = 1.0f) {
  const Rgb c = AccentRgb(store);
  return ImVec4(c.r, c.g, c.b, alpha);
}

const ImVec4 kTextStrong(0.91f, 0.91f, 0.93f, 1.0f);
const ImVec4 kTextDim(0.62f, 0.63f, 0.67f, 1.0f);

// "Show" option: 0 Always, 1 In games, 2 While running.
// The HUD always shows while the menu is open or while arranging.
bool HudVisible(const app::Store& store, const app::Engine& engine, const UiState& st) {
  if (st.arrange || st.showMenu) return true;
  if (store.ui.hudShow == 1) return platform::CursorHidden();
  if (store.ui.hudShow == 2) return engine.running();
  return true;
}

ImGuiWindowFlags HudFlags(const UiState& st) {
  ImGuiWindowFlags f = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                       ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                       ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                       ImGuiWindowFlags_NoBringToFrontOnFocus;
  if (!st.arrange) f |= ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove;
  return f;
}

void ArrangeHint(const app::Store& store, const UiState& st, const char* part) {
  if (!st.arrange) return;
  ImGui::Spacing();
  ImGui::TextColored(kTextDim, "Drag to move, scroll to resize");
  ImGui::TextColored(AccentVec4(store), "%s  %d %%", part, store.ui.scale);
}

void DrawKeyBox(ImDrawList* dl, ImVec2 p, float w, float h, const char* label, bool lit,
                ImU32 accent, ImU32 border, ImU32 textCol, ImU32 litTextCol) {
  const ImVec2 p2(p.x + w, p.y + h);
  if (lit) {
    dl->AddRectFilled(p, p2, accent, 7.0f);
    dl->AddRect(p, p2, accent, 7.0f, 0, 1.0f);
  } else {
    dl->AddRectFilled(p, p2, IM_COL32(19, 20, 25, 200), 7.0f);
    dl->AddRect(p, p2, border, 7.0f, 0, 1.0f);
  }
  const ImVec2 ts = ImGui::CalcTextSize(label);
  dl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f), lit ? litTextCol : textCol, label);
}

void DrawWatermark(const app::Store& store, const app::Engine& engine, const UiState& st,
                   double runSeconds, float scale) {
  const float pad = 24.0f;
  ImGui::SetNextWindowPos(ImVec2(pad, pad), ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.0f);
  ImGui::Begin("##hud-watermark", nullptr, HudFlags(st));

  const std::string name = store.ui.watermarkName.empty() ? std::string("Infinity") : store.ui.watermarkName;
  ImGui::PushStyleColor(ImGuiCol_Text, AccentVec4(store));
  ImGui::TextUnformatted(name.c_str());
  ImGui::PopStyleColor();

  ImGui::TextColored(kTextStrong, "%s", engine.running() ? "Running" : "Paused");

  // Stats are live counters in the original; counts here start at zero each run.
  ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
  ImGui::TextUnformatted("0 keys/min");
  ImGui::SameLine(0.0f, 12.0f);
  ImGui::TextUnformatted("0.0 cps");
  ImGui::SameLine(0.0f, 12.0f);
  ImGui::TextUnformatted("1000 Hz");
  ImGui::PopStyleColor();

  const int total = (int)runSeconds;
  const int hh = total / 3600;
  const int mm = (total / 60) % 60;
  const int ss = total % 60;
  char buf[64];
  if (hh > 0)
    std::snprintf(buf, sizeof(buf), "Time running %d:%02d:%02d", hh, mm, ss);
  else
    std::snprintf(buf, sizeof(buf), "Time running %02d:%02d", mm, ss);
  ImGui::TextColored(kTextDim, "%s", buf);
  (void)scale;

  ArrangeHint(store, st, "Watermark");
  ImGui::End();
}

void DrawMacroList(const app::Store& store, const app::Engine& engine, const UiState& st,
                   float scale) {
  std::vector<const app::FeatureDef*> on;
  for (int i = 0; i < app::kFeatureCount; ++i) {
    if (store.engine.featureOn(app::kFeatures[i].id)) on.push_back(&app::kFeatures[i]);
  }

  ImGui::SetNextWindowPos(ImVec2(24.0f, 24.0f + 104.0f * scale), ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.0f);
  ImGui::Begin("##hud-macro-list", nullptr, HudFlags(st));

  ImGui::PushStyleColor(ImGuiCol_Text, AccentVec4(store));
  ImGui::TextUnformatted("Macro list");
  ImGui::PopStyleColor();

  char count[32];
  std::snprintf(count, sizeof(count), "%d on", (int)on.size());
  ImGui::TextColored(kTextDim, "%s", count);

  if (on.empty()) {
    ImGui::TextColored(kTextDim, "%s", "All off");
  } else {
    for (const app::FeatureDef* f : on) {
      const bool working = engine.featureWorking(f->id);
      if (working)
        ImGui::TextColored(AccentVec4(store), "> %s", f->name);
      else
        ImGui::TextColored(kTextStrong, "  %s", f->name);
    }
  }

  ArrangeHint(store, st, "Macro list");
  ImGui::End();
}

void DrawKeystrokes(const app::Store& store, const app::Engine& engine, const UiState& st,
                    float scale, const ImGuiIO& io) {
  (void)engine;
  const float key = 34.0f * scale;
  const float gap = 5.0f * scale;
  const float captionH = 16.0f * scale;
  const float w = key * 3.0f + gap * 2.0f;
  const float h = captionH + key * 2.0f + gap;

  ImGui::SetNextWindowPos(ImVec2(24.0f, std::max(24.0f, io.DisplaySize.y - h - 48.0f)), ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
  ImGui::Begin("##hud-keystrokes", nullptr, HudFlags(st));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 org = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(w, h));

  const ImU32 accent = AccentU32(store, 255);
  const ImU32 border = AccentU32(store, 70);
  const ImU32 textCol = IM_COL32(224, 225, 230, 255);
  const ImU32 litText = IM_COL32(18, 18, 22, 255);

  dl->AddText(org, IM_COL32(158, 160, 170, 230), "Keystrokes");
  const float top = org.y + captionH;
  DrawKeyBox(dl, ImVec2(org.x + key + gap, top), key, key, "W", false, accent, border, textCol, litText);
  DrawKeyBox(dl, ImVec2(org.x, top + key + gap), key, key, "A", false, accent, border, textCol, litText);
  DrawKeyBox(dl, ImVec2(org.x + key + gap, top + key + gap), key, key, "S", false, accent, border, textCol, litText);
  DrawKeyBox(dl, ImVec2(org.x + 2.0f * (key + gap), top + key + gap), key, key, "D", false, accent, border, textCol, litText);

  if (st.arrange) {
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    ImGui::TextColored(kTextDim, "Drag to move, scroll to resize");
    ImGui::TextColored(AccentVec4(store), "Keystrokes  %d %%", store.ui.scale);
  }
  ImGui::PopStyleVar();
  ImGui::End();
}

void DrawMouseWidget(const app::Store& store, const app::Engine& engine, const UiState& st,
                     float scale, const ImGuiIO& io) {
  (void)engine;
  const float box = 26.0f * scale;
  const float gap = 5.0f * scale;
  const float captionH = 16.0f * scale;
  const float w = box * 3.0f + gap * 2.0f;
  const float h = captionH + box;

  ImGui::SetNextWindowPos(ImVec2(std::max(24.0f, io.DisplaySize.x - w - 48.0f),
                                 std::max(24.0f, io.DisplaySize.y - h - 48.0f)),
                          ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
  ImGui::Begin("##hud-mouse", nullptr, HudFlags(st));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 org = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(w, h));

  const ImU32 accent = AccentU32(store, 255);
  const ImU32 border = AccentU32(store, 70);
  const ImU32 textCol = IM_COL32(224, 225, 230, 255);
  const ImU32 litText = IM_COL32(18, 18, 22, 255);

  dl->AddText(org, IM_COL32(158, 160, 170, 230), "Mouse");
  const float top = org.y + captionH;
  DrawKeyBox(dl, ImVec2(org.x, top), box, box, "L", false, accent, border, textCol, litText);
  DrawKeyBox(dl, ImVec2(org.x + box + gap, top), box, box, "M", false, accent, border, textCol, litText);
  DrawKeyBox(dl, ImVec2(org.x + 2.0f * (box + gap), top), box, box, "R", false, accent, border, textCol, litText);

  if (st.arrange) {
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    ImGui::TextColored(kTextDim, "Drag to move, scroll to resize");
    ImGui::TextColored(AccentVec4(store), "Mouse  %d %%", store.ui.scale);
  }
  ImGui::PopStyleVar();
  ImGui::End();
}

} // namespace

void DrawOverlay(app::Store& store, app::Engine& engine, UiState& st, double now, float dt) {
  (void)dt;

  // "Time running" statistic: only counts while the macros are started.
  static double lastNow = -1.0;
  static double runSeconds = 0.0;
  if (lastNow >= 0.0 && engine.running()) runSeconds += std::max(0.0, now - lastNow);
  lastNow = now;

  if (!HudVisible(store, engine, st)) return;

  const float scale = std::clamp((float)store.ui.scale / 100.0f, 0.75f, 2.0f);
  const ImGuiIO& io = ImGui::GetIO();

  if (store.ui.hudWatermark) DrawWatermark(store, engine, st, runSeconds, scale);
  if (store.ui.hudList) DrawMacroList(store, engine, st, scale);
  if (store.ui.hudKeystrokes) DrawKeystrokes(store, engine, st, scale, io);
  if (store.ui.hudMouse) DrawMouseWidget(store, engine, st, scale, io);
}

} // namespace ui
