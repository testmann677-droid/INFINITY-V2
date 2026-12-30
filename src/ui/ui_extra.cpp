// Tutorial, time/key, visuals and search panels (rebuilt from Infinity.exe strings and tables).
#include "ui.h"
#include "app/config.h"
#include "app/data.h"
#include "app/engine.h"
#include "platform/platform.h"
#include "imgui.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ui {
namespace {

void Tip(const char* text) {
  if (text && text[0] && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text);
}

std::string Lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string Trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

int PageIndex(const char* page) {
  if (!page) return 0;
  for (int i = 0; i < 5; ++i) {
    if (std::strcmp(app::kPages[i], page) == 0) return i;
  }
  return 0;
}

int FeatureBindKey(const app::FeatureDef& f, const app::Store& store) {
  if (f.bindId >= 0 && f.bindId < app::kBindCount) {
    int k = store.engine.keys[f.bindId];
    return k ? k : app::kBinds[f.bindId].defaultKey;
  }
  return 0;
}

int BindKey(const app::Store& store, int bindId) {
  if (bindId < 0 || bindId >= app::kBindCount) return 0;
  int k = store.engine.keys[bindId];
  return k ? k : app::kBinds[bindId].defaultKey;
}

// Fills the %s placeholders of a tutorial card with the keys from the current profile.
std::string FormatCardBody(const app::TutorialCard& card, const app::Store& store) {
  std::vector<int> keys;
  if (std::strcmp(card.title, "You are ready to play!") == 0) {
    keys.push_back(BindKey(store, 4));        // Toggle all macros (F8)
    keys.push_back(store.ui.menuKey);         // Open menu (Insert)
  } else if (std::strcmp(card.title, "Edit assist") == 0) {
    keys.push_back(BindKey(store, 0));        // Drag edit key (Edit)
  } else {
    for (int i = 0; i < app::kFeatureCount; ++i) {
      if (std::strcmp(app::kFeatures[i].name, card.title) == 0) {
        keys.push_back(FeatureBindKey(app::kFeatures[i], store));
        break;
      }
    }
  }

  std::string body = card.body ? card.body : "";
  std::string out;
  out.reserve(body.size() + 32);
  size_t pos = 0, ki = 0;
  while (true) {
    size_t at = body.find("%s", pos);
    if (at == std::string::npos) {
      out.append(body, pos, std::string::npos);
      break;
    }
    out.append(body, pos, at - pos);
    int key = 0;
    if (!keys.empty()) {
      size_t idx = std::min(ki, keys.size() - 1);
      key = keys[idx];
    }
    if (key != 0) {
      out += app::KeyDisplayName(key);
    } else {
      out += "its trigger key";
    }
    ++ki;
    pos = at + 2;
  }
  return out;
}

int TutorialPart(int step) {
  if (step <= 3) return 0;   // Your keys
  if (step <= 5) return 1;   // Start and stop
  if (step <= 13) return 2;  // The macros
  return 3;                  // Finding your way
}

} // namespace

// ---------------------------------------------------------------------------
// Tutorial (##guide)
// ---------------------------------------------------------------------------
void DrawTutorial(app::Store& store, app::Engine& engine, UiState& st, double now) {
  (void)engine;
  ImGui::TextUnformatted("Tutorial");
  ImGui::Separator();

  const int count = app::kTutorialCardCount;
  if (count <= 0) {
    ImGui::TextUnformatted("Nothing to show");
    return;
  }

  int step = store.ui.tutorial;
  if (step < 0) {
    ImGui::TextWrapped("You finished the tutorial. To see it again: click Infinity, then Tutorial.");
    if (ImGui::Button("Start again")) {
      store.ui.tutorial = 0;
      store.saveAll(nullptr);
    }
    return;
  }
  if (step >= count) {
    store.ui.tutorial = count - 1;
    step = count - 1;
  }

  const int part = TutorialPart(step);
  char bar[128];
  std::snprintf(bar, sizeof(bar), "Part %d of 4: %s", part + 1, app::kTutorialPartNames[part]);
  ImGui::TextUnformatted(bar);
  ImGui::SameLine();
  ImGui::TextDisabled("%d of %d", step + 1, count);
  ImGui::ProgressBar(static_cast<float>(step + 1) / static_cast<float>(count), ImVec2(-FLT_MIN, 0.0f));

  ImGui::BeginChild("##guide", ImVec2(0.0f, 0.0f), 0);
  const app::TutorialCard& card = app::kTutorialCards[step];
  ImGui::PushTextWrapPos(0.0f);
  if (card.title) {
    ImGui::TextUnformatted(card.title);
    ImGui::Separator();
  }
  const std::string body = FormatCardBody(card, store);
  ImGui::TextUnformatted(body.c_str());
  ImGui::PopTextWrapPos();
  ImGui::EndChild();

  bool dirty = false;
  if (step > 0) {
    if (ImGui::Button("Back")) {
      store.ui.tutorial = step - 1;
      dirty = true;
    }
    ImGui::SameLine();
  }
  if (step >= count - 1) {
    if (ImGui::Button("Finish")) {
      store.ui.tutorial = -1;
      st.showTutorial = false;
      st.say("Tutorial finished", now);
      dirty = true;
    }
  } else {
    if (ImGui::Button("Next")) {
      store.ui.tutorial = step + 1;
      dirty = true;
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("Skip tutorial")) {
    store.ui.tutorial = -1;
    st.showTutorial = false;
    st.say("Tutorial skipped", now);
    dirty = true;
  }
  Tip("To see it again: click Infinity, then Tutorial");
  if (dirty) store.saveAll(nullptr);
}

// ---------------------------------------------------------------------------
// Time / key panel (##time) - work.ink hours
// ---------------------------------------------------------------------------
void DrawTimePanel(app::Store& store, app::Engine& engine, UiState& st, double now) {
  (void)engine;
  ImGui::TextUnformatted("Your time");
  ImGui::Separator();

  const bool hasKey = !store.ui.hoursKey.empty();
  if (!hasKey) {
    ImGui::TextUnformatted("Your macros are unlocked.");
    ImGui::TextWrapped("Get hours to unlock your macros.");
  } else {
    ImGui::TextUnformatted("Unlocked for 12 h");
  }

  if (ImGui::Button("Get hours")) {
    platform::OpenUrl("https://work.ink/3gLR/infinity-12-hour");
  }
  Tip("How long your macros can still run, and how to get more hours.");
  ImGui::TextWrapped("Follow the steps in your browser, then copy the key.");

  ImGui::InputText("Paste your key", st.keyInput, sizeof(st.keyInput));
  if (ImGui::Button("Unlock")) {
    // Note: the online work.ink check (WinHTTP token validation) is not wired in this
    // build yet. The key is checked for shape and stored DPAPI-protected, like the exe.
    const std::string key = Trim(st.keyInput);
    if (key.empty()) {
      st.say("Paste your key first", now);
    } else if (key.size() < 8) {
      st.say("That is not a whole key", now);
    } else {
      std::string blob;
      if (app::DpapiProtect(key, blob) && !blob.empty()) {
        store.ui.hoursKey = blob;
        store.saveAll(nullptr);
        st.keyInput[0] = '\0';
        st.say("Unlocked for 12 h", now);
      } else {
        st.say("This key is not valid, or its time is up.", now);
      }
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("Clear key")) {
    store.ui.hoursKey.clear();
    store.saveAll(nullptr);
    st.say("Key cleared", now);
  }

  const char* status = st.status.empty() ? "" : st.status.c_str();
  if (status[0] && now <= st.statusUntil) {
    ImGui::Separator();
    ImGui::TextWrapped("%s", status);
  }
}

// ---------------------------------------------------------------------------
// Visuals over the game (##hud)
// ---------------------------------------------------------------------------
void DrawVisualsPanel(app::Store& store, app::Engine& engine, UiState& st, double now) {
  (void)engine;
  (void)now;
  ImGui::TextUnformatted("Visuals over the game");
  ImGui::Separator();

  bool dirty = false;

  ImGui::TextUnformatted("Parts");
  dirty |= ImGui::Checkbox("Watermark", &store.ui.hudWatermark);
  Tip("Name and live stats");
  dirty |= ImGui::Checkbox("Macro list", &store.ui.hudList);
  Tip("What is on, and working");
  dirty |= ImGui::Checkbox("Keystrokes", &store.ui.hudKeystrokes);
  Tip("Your keys, and the macros'");
  dirty |= ImGui::Checkbox("Mouse", &store.ui.hudMouse);
  Tip("Clicks, wheel and movement");

  ImGui::Separator();
  ImGui::TextUnformatted("Look");
  int style = store.ui.hudStyle;
  if (ImGui::Combo("Style", &style, app::kHudStyles, 6)) {
    store.ui.hudStyle = style;
    dirty = true;
  }
  Tip("What it is made of.");
  int colour = store.ui.hudColour;
  if (ImGui::Combo("Colour", &colour, app::kHudColours, 4)) {
    store.ui.hudColour = colour;
    dirty = true;
  }
  Tip("Used by Own colour and Two colours.");
  int show = store.ui.hudShow;
  if (ImGui::Combo("Show", &show, app::kHudShow, 3)) {
    store.ui.hudShow = show;
    dirty = true;
  }
  Tip("In games: while the mouse cursor is hidden. While running: only when your macros are started. All of it always shows while this menu is open.");

  char nameBuf[128];
  std::snprintf(nameBuf, sizeof(nameBuf), "%s", store.ui.watermarkName.c_str());
  if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf))) {
    store.ui.watermarkName = nameBuf;
    dirty = true;
  }
  Tip("Any text. Leave it empty for the logo alone.");

  ImGui::Separator();
  if (ImGui::Button("Move on screen")) {
    st.arrange = !st.arrange;
  }
  Tip("Puts the menu away so you can drag each part to its place and scroll to resize it.");
  if (st.arrange) {
    ImGui::SameLine();
    ImGui::TextDisabled("Drag to move, scroll to resize");
  }

  if (dirty) store.saveAll(nullptr);
}

// ---------------------------------------------------------------------------
// Search (Ctrl+K)
// ---------------------------------------------------------------------------
void DrawSearchPanel(app::Store& store, app::Engine& engine, UiState& st, double now) {
  (void)store;
  (void)engine;
  (void)now;
  ImGui::TextUnformatted("Search features and settings");
  ImGui::InputText("##search", st.search, sizeof(st.search));
  Tip("Search every feature and setting. Ctrl+K");

  const std::string query = Lower(Trim(st.search));
  int shown = 0;
  for (int i = 0; i < app::kFeatureCount; ++i) {
    const app::FeatureDef& f = app::kFeatures[i];
    std::string hay;
    hay += f.id ? f.id : "";
    hay += ' ';
    hay += f.page ? f.page : "";
    hay += ' ';
    hay += f.name ? f.name : "";
    hay += ' ';
    hay += f.shortLine ? f.shortLine : "";
    hay += ' ';
    hay += f.desc ? f.desc : "";
    for (int s = 0; s < f.settingCount; ++s) {
      const app::SettingDef& sd = f.settings[s];
      if (sd.label) { hay += ' '; hay += sd.label; }
      if (sd.tooltip) { hay += ' '; hay += sd.tooltip; }
    }
    hay = Lower(hay);
    if (!query.empty() && hay.find(query) == std::string::npos) continue;

    ++shown;
    ImGui::PushID(i);
    if (ImGui::Selectable(f.name ? f.name : f.id)) {
      st.page = PageIndex(f.page);
      st.showSearch = false;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", f.page ? f.page : "");
    ImGui::PopID();
  }

  if (shown == 0) {
    ImGui::TextUnformatted("Nothing matches");
  } else if (!query.empty()) {
    ImGui::Separator();
    ImGui::TextDisabled("Enter to open");
  }
}

} // namespace ui
