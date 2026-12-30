// Macro input engine. Rebuilt from Infinity.exe 1.1 (based on the exe's own strings,
// default bind table and self-test descriptions; see analysis/dossiers/selftest.md).
//
// The engine takes scan-code key events (from the platform hooks), runs the enabled macro
// state machines and sends game key events back out through `send` (default: SendInput).
#include "engine.h"
#include "../platform/platform.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace app {
namespace {

inline int clampi(int v, int lo, int hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

// Send one key / mouse button event to Windows. Scan codes are set 1 (extended bit 0x100),
// mouse buttons are 0x201 (left) .. 0x205 (X2). Never called in simulation mode.
void SendScanKey(int code, bool down) {
  if (code <= 0) return;
  if (code >= 0x201 && code <= 0x205) {
    INPUT in;
    ZeroMemory(&in, sizeof(in));
    in.type = INPUT_MOUSE;
    switch (code) {
      case 0x201: in.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP; break;
      case 0x202: in.mi.dwFlags = down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP; break;
      case 0x203: in.mi.dwFlags = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP; break;
      case 0x204:
        in.mi.dwFlags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;
        in.mi.mouseData = XBUTTON1;
        break;
      case 0x205:
        in.mi.dwFlags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;
        in.mi.mouseData = XBUTTON2;
        break;
      default: return;
    }
    SendInput(1, &in, sizeof(in));
    return;
  }
  INPUT in;
  ZeroMemory(&in, sizeof(in));
  in.type = INPUT_KEYBOARD;
  in.ki.wScan = (WORD)(code & 0xFF);
  in.ki.dwFlags = KEYEVENTF_SCANCODE;
  if ((code & 0x100) != 0) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
  if (!down) in.ki.dwFlags |= KEYEVENTF_KEYUP;
  SendInput(1, &in, sizeof(in));
}

void SendRelativeMouse(int dx, int dy) {
  if (dx == 0 && dy == 0) return;
  INPUT in;
  ZeroMemory(&in, sizeof(in));
  in.type = INPUT_MOUSE;
  in.mi.dx = dx;
  in.mi.dy = dy;
  in.mi.dwFlags = MOUSEEVENTF_MOVE;
  SendInput(1, &in, sizeof(in));
}

}  // namespace

struct Engine::Impl {
  struct Step {
    uint64_t at;
    int code;
    bool down;
    int owner;
  };

  enum Owner {
    O_DRAG = 1, O_SINGLE, O_DOUBLE, O_SIMPLE, O_QR, O_INSTANT, O_PREFIRE, O_RETAKE,
    O_SPRINT, O_MANTLE, O_CROUCHPEEK, O_ANTIAIM, O_PULLOUT, O_QUICKFIRE, O_FASTHEAL,
    O_PICKUP, O_COMBO
  };

  struct DragState {
    bool active = false;
    bool selecting = false;
    int phase = 0;            // 1 = waiting to open, 2 = selecting, 3 = finishing
    uint64_t start = 0;
    uint64_t selectAt = 0;
    uint64_t selectStart = 0;
    uint64_t finishAt = 0;
  };
  struct SingleState { bool active = false; uint64_t end = 0; };
  struct DoubleState {
    bool active = false, held = false, on = false, stop = false;
    uint64_t roundEnd = 0, nextAt = 0;
  };
  struct QuickResetState { bool active = false; uint64_t end = 0; };
  struct PieceState { bool held = false; int state = 0; uint64_t at = 0; };
  struct QuickFireState {
    bool active = false, held = false, on = false, stop = false;
    uint64_t roundEnd = 0, nextAt = 0;
  };
  struct FastHealState {
    bool active = false, held = false, on = false, stop = false;
    uint64_t roundEnd = 0;
  };
  struct ComboState {
    bool active = false, held = false, on = false, stop = false;
    uint64_t cycleEnd = 0, nextAt = 0;
  };

  Engine* self = nullptr;
  EngineConfig* cfg = nullptr;

  uint64_t nowMs = 0;         // event time, milliseconds
  bool running = false;       // macros started (they always start stopped)
  bool panicHeld = false;     // F12 is down
  bool simMode = false;       // --selftest: do not touch the real keyboard
  bool toggleDown = false;

  // Key capture (for the Keys page).
  bool capt = false;
  int captureBind = -1;
  int captureResult = -1;     // -1 none, -2 cancelled, else the captured code

  // Own Combo recording.
  bool rec = false;
  uint64_t recStart = 0;

  // Physical key state.
  std::set<int> physDown;
  bool lookHeld = false;
  bool crouchHeld = false;
  bool aimHeld = false;

  // Output bookkeeping.
  std::vector<std::pair<int, bool>> sent;
  std::vector<Step> steps;
  std::map<int, int> held;                  // code -> hold count
  std::map<int, std::map<int, int>> owners; // owner -> code -> count

  // Feature state.
  DragState drag;
  SingleState single;
  DoubleState dbl;
  bool simpleActive = false, simpleHeld = false, simpleOn = false;
  uint64_t simpleNext = 0;
  QuickResetState qr;
  bool prefireActive = false;
  uint64_t prefireEnd = 0;
  bool retakeActive = false;
  uint64_t retakeEnd = 0;
  PieceState piece[4];
  uint64_t crouchPeekEnd = 0;
  bool mantleActive = false, mantleHeld = false, mantleOn = false;
  uint64_t mantleNext = 0;
  uint64_t aaNext = 0;
  QuickFireState qf;
  FastHealState fh;
  bool puActive = false, puHeld = false, puOn = false;
  uint64_t puNext = 0;
  ComboState combo;
  uint64_t pulloutEnd = 0;

  // ---------------------------------------------------------------- config helpers
  // Feature id aliases: the exe's own ids are "instabuild", "clicksprint" and "pullout".
  static const char* exeAlias(const char* id) {
    if (std::strcmp(id, "instant") == 0) return "instabuild";
    if (std::strcmp(id, "sprint") == 0) return "clicksprint";
    if (std::strcmp(id, "weaponpull") == 0) return "pullout";
    return nullptr;
  }
  static const char* rebuildAlias(const char* id) {
    if (std::strcmp(id, "instabuild") == 0) return "instant";
    if (std::strcmp(id, "clicksprint") == 0) return "sprint";
    if (std::strcmp(id, "pullout") == 0) return "weaponpull";
    return nullptr;
  }
  bool featureOnAny(const char* id) const {
    if (cfg->featureOn(id)) return true;
    const char* a = exeAlias(id);
    if (a && cfg->featureOn(a)) return true;
    const char* b = rebuildAlias(id);
    if (b && cfg->featureOn(b)) return true;
    return false;
  }
  int valueAny(const char* id, const char* k, int missing) const {
    int v = cfg->value(id, k, missing);
    if (v != missing) return v;
    const char* a = exeAlias(id);
    if (a) {
      v = cfg->value(a, k, missing);
      if (v != missing) return v;
    }
    const char* b = rebuildAlias(id);
    if (b) {
      v = cfg->value(b, k, missing);
      if (v != missing) return v;
    }
    return missing;
  }

  bool isOn(std::initializer_list<const char*> ids) const {
    if (!cfg) return false;
    for (const char* id : ids) {
      if (featureOnAny(id)) return true;
    }
    return false;
  }

  int val(std::initializer_list<const char*> ids, std::initializer_list<const char*> keys,
          int def) const {
    if (!cfg) return def;
    const int missing = INT_MIN;
    for (const char* id : ids) {
      for (const char* k : keys) {
        int v = valueAny(id, k, missing);
        if (v != missing) return v;
      }
    }
    return def;
  }

  int keyOf(int bind) const {
    if (!cfg || bind < 0 || bind >= 31) return 0;
    return cfg->keys[(size_t)bind];
  }

  // ---------------------------------------------------------------- output helpers
  void installDefaultSend() {
    self->send = [this](int code, bool down) {
      if (!simMode) SendScanKey(code, down);
    };
  }

  void rawOut(int code, bool down) {
    if (code <= 0) return;
    if (simMode) sent.push_back(std::make_pair(code, down));
    if (self->send) self->send(code, down);
  }

  void emitDown(int code, int owner) {
    if (code <= 0) return;
    int before = held[code];
    held[code] = before + 1;
    owners[owner][code] += 1;
    if (before == 0) rawOut(code, true);
  }

  void emitUp(int code, int owner) {
    if (code <= 0) return;
    auto hit = held.find(code);
    if (hit == held.end() || hit->second <= 0) return;
    hit->second -= 1;
    auto oit = owners.find(owner);
    if (oit != owners.end()) {
      auto cit = oit->second.find(code);
      if (cit != oit->second.end()) {
        cit->second -= 1;
        if (cit->second <= 0) oit->second.erase(cit);
      }
      if (oit->second.empty()) owners.erase(oit);
    }
    if (hit->second <= 0) {
      held.erase(hit);
      rawOut(code, false);
    }
  }

  void addStep(uint64_t at, int code, bool down, int owner) {
    if (code <= 0) return;
    Step s;
    s.at = at;
    s.code = code;
    s.down = down;
    s.owner = owner;
    steps.push_back(s);
  }

  void scheduleTap(uint64_t at, int code, int owner, int holdMs = 30) {
    if (code <= 0) return;
    if (at < nowMs) at = nowMs;
    int h = clampi(holdMs, 1, 5000);
    addStep(at, code, true, owner);
    addStep(at + (uint64_t)h, code, false, owner);
  }

  void runDue() {
    for (;;) {
      int best = -1;
      for (size_t i = 0; i < steps.size(); ++i) {
        if (steps[i].at <= nowMs && (best < 0 || steps[i].at < steps[best].at)) best = (int)i;
      }
      if (best < 0) break;
      Step s = steps[(size_t)best];
      steps.erase(steps.begin() + best);
      if (s.down) emitDown(s.code, s.owner);
      else emitUp(s.code, s.owner);
    }
  }

  void releaseOwner(int owner) {
    auto oit = owners.find(owner);
    if (oit != owners.end()) {
      std::vector<std::pair<int, int>> list(oit->second.begin(), oit->second.end());
      owners.erase(oit);
      for (size_t i = 0; i < list.size(); ++i) {
        int code = list[i].first;
        int count = list[i].second;
        for (int n = 0; n < count; ++n) {
          auto hit = held.find(code);
          if (hit == held.end() || hit->second <= 0) break;
          hit->second -= 1;
          if (hit->second <= 0) {
            held.erase(hit);
            rawOut(code, false);
          }
        }
      }
    }
    steps.erase(std::remove_if(steps.begin(), steps.end(),
                               [owner](const Step& s) { return s.owner == owner; }),
                steps.end());
  }

  void releaseAllOutputs() {
    std::vector<int> keys;
    keys.reserve(held.size());
    for (auto& kv : held) {
      if (kv.second > 0) keys.push_back(kv.first);
    }
    held.clear();
    owners.clear();
    for (size_t i = 0; i < keys.size(); ++i) rawOut(keys[i], false);
  }

  void resetMacros() {
    steps.clear();
    releaseAllOutputs();
    drag = DragState();
    single = SingleState();
    dbl = DoubleState();
    qr = QuickResetState();
    qf = QuickFireState();
    fh = FastHealState();
    combo = ComboState();
    simpleActive = simpleHeld = simpleOn = false;
    simpleNext = 0;
    prefireActive = false;
    prefireEnd = 0;
    retakeActive = false;
    retakeEnd = 0;
    crouchPeekEnd = 0;
    mantleActive = mantleHeld = mantleOn = false;
    mantleNext = 0;
    aaNext = 0;
    for (int i = 0; i < 4; ++i) piece[i] = PieceState();
    puActive = puHeld = puOn = false;
    puNext = 0;
    pulloutEnd = 0;
  }

  // ---------------------------------------------------------------- shared macro helpers
  bool pulloutOn() const { return isOn({"weaponpull"}); }

  void schedulePullout(uint64_t t, int owner) {
    if (!pulloutOn()) return;
    int weapon = clampi(val({"weaponpull"}, {"weapon"}, 0), 0, 1);
    int k = keyOf(weapon == 1 ? 19 : 3);
    if (k == 0) return;
    int after = clampi(val({"weaponpull"}, {"after"}, 40), 0, 1000);
    uint64_t at = t + (uint64_t)after;
    scheduleTap(at, k, owner, 30);
    uint64_t end = at + 30;
    if (end > pulloutEnd) pulloutEnd = end;
  }

  // Extras bit mask: 1 reset tiles first, 2 equip pickaxe, 4 shoot after, 8 sprint after.
  // (The exe exposes these as an "extras" setting next to the edit modes.)
  void finishExtras(uint64_t t, int owner, int extras) {
    uint64_t tt = t;
    if ((extras & 2) != 0 && !pulloutOn()) {
      int k = keyOf(3);
      if (k != 0) { scheduleTap(tt, k, owner, 30); tt += 35; }
    }
    if ((extras & 4) != 0) {
      int k = keyOf(18);
      if (k != 0) { scheduleTap(tt, k, owner, 30); tt += 35; }
    }
    if ((extras & 8) != 0) {
      int k = keyOf(10);
      if (k != 0) { scheduleTap(tt, k, owner, 30); tt += 35; }
    }
    schedulePullout(tt, owner);
  }

  uint64_t scheduleEditRound(uint64_t now, int owner, int extras, int delay, int minHold,
                             int clickWait) {
    int ek = keyOf(0);
    if (ek == 0) return now + 1;
    uint64_t t = now;
    scheduleTap(t, ek, owner, 25);                       // open the edit
    t += 25 + (uint64_t)clampi(delay, 0, 2000);
    int sk = keyOf(1);
    if (sk != 0) scheduleTap(t, sk, owner, clampi(minHold, 10, 2000)); // select the tile
    t += (uint64_t)clampi(minHold, 10, 2000);
    t += (uint64_t)clampi(clickWait, 0, 1000);
    scheduleTap(t, ek, owner, 25);                       // confirm
    t += 35;
    finishExtras(t, owner, extras);
    uint64_t end = t;
    if (pulloutEnd > end) end = pulloutEnd;
    return end;
  }

  // ---------------------------------------------------------------- drag edit
  int dragDelay() const { return clampi(val({"drag"}, {"delay"}, 15), 0, 2000); }
  int dragMinHold() const { return clampi(val({"drag"}, {"minHold"}, 1), 0, 2000); }
  int dragExtraHold() const { return clampi(val({"drag"}, {"extraHold"}, 0), 0, 1000); }
  int dragClickWait() const { return clampi(val({"drag"}, {"wait", "clickWait"}, 100), 0, 1000); }
  int dragLookType() const { return clampi(val({"drag"}, {"look"}, 0), 0, 1); }

  void startDrag() {
    if (!isOn({"drag"})) return;
    drag = DragState();
    drag.active = true;
    drag.phase = 1;
    drag.start = nowMs;
    drag.selectAt = nowMs + (uint64_t)dragDelay();
    int ex = val({"drag"}, {"extras"}, 0);
    if ((ex & 1) != 0) {
      int rk = keyOf(2);
      if (rk != 0) scheduleTap(nowMs, rk, O_DRAG, 30);
    }
  }

  void dragEditUp() {
    if (!drag.active) return;
    if (drag.phase == 1) {
      // Released before the edit opened: cancel, do not select or confirm.
      releaseOwner(O_DRAG);
      drag = DragState();
      return;
    }
    if (drag.phase == 2) {
      drag.phase = 3;
      uint64_t upAt = nowMs + (uint64_t)dragExtraHold();
      if (drag.selecting) {
        uint64_t minAt = drag.selectStart + (uint64_t)dragMinHold();
        if (minAt > upAt) upAt = minAt;
      }
      drag.finishAt = upAt;
    }
  }

  void tickDrag() {
    if (!drag.active) return;
    if (!isOn({"drag"})) {
      releaseOwner(O_DRAG);
      drag = DragState();
      return;
    }
    const int lookType = dragLookType();
    const bool allowSelect = (lookType == 0) ? !lookHeld : lookHeld;
    if (drag.phase == 1) {
      if (nowMs >= drag.selectAt) {
        drag.phase = 2;
        drag.selectStart = nowMs;
        int sk = keyOf(1);
        if (allowSelect && sk != 0) {
          emitDown(sk, O_DRAG);
          drag.selecting = true;
          drag.selectStart = nowMs;
        }
      }
    } else if (drag.phase == 2) {
      int sk = keyOf(1);
      if (sk != 0) {
        if (allowSelect && !drag.selecting) {
          emitDown(sk, O_DRAG);
          drag.selecting = true;
          drag.selectStart = nowMs;
        } else if (!allowSelect && drag.selecting) {
          if (nowMs >= drag.selectStart + (uint64_t)dragMinHold()) {
            emitUp(sk, O_DRAG);
            drag.selecting = false;
          }
        }
      }
    } else if (drag.phase == 3) {
      if (nowMs >= drag.finishAt) {
        int sk = keyOf(1);
        if (drag.selecting && sk != 0) {
          emitUp(sk, O_DRAG);
          drag.selecting = false;
        }
        uint64_t t = drag.finishAt;
        int ek = keyOf(0);
        t += (uint64_t)dragClickWait();
        if (ek != 0) scheduleTap(t, ek, O_DRAG, 25);
        t += 35;
        finishExtras(t, O_DRAG, val({"drag"}, {"extras"}, 0));
        drag = DragState();
      }
    }
  }

  // ---------------------------------------------------------------- edit mode trigger keys
  int singleKey() const {
    if (!isOn({"single"})) return 0;
    int own = keyOf(27);
    if (own != 0) return own;
    int ek = keyOf(0);
    if (ek != 0 && !isOn({"drag"})) return ek;
    return 0;
  }

  int doubleKey() const {
    if (!isOn({"double"})) return 0;
    int own = keyOf(28);
    if (own != 0) return own;
    int ek = keyOf(0);
    if (ek == 0 || isOn({"drag"})) return 0;
    if (isOn({"single"}) && keyOf(27) == 0) return 0;  // single already runs on the Edit key
    return ek;
  }

  bool dragOwns(int code) const {
    int ek = keyOf(0);
    return isOn({"drag"}) && ek != 0 && code == ek;
  }

  // ---------------------------------------------------------------- single edit
  void onSingleDown() {
    if (!isOn({"single"}) || single.active) return;
    int ex = val({"single"}, {"extras"}, 0);
    int delay = clampi(val({"single"}, {"delay"}, 15), 0, 2000);
    int minHold = clampi(val({"single"}, {"minHold"}, 1), 0, 2000);
    int wait = clampi(val({"single"}, {"wait", "clickWait"}, 100), 0, 1000);
    single.active = true;
    single.end = scheduleEditRound(nowMs, O_SINGLE, ex, delay, minHold, wait);
    if (single.end <= nowMs) single.end = nowMs + 1;
  }

  void tickSingle() {
    if (!single.active) return;
    if (!isOn({"single"}) || nowMs >= single.end) {
      releaseOwner(O_SINGLE);
      single.active = false;
    }
  }

  // ---------------------------------------------------------------- double edit
  void startDoubleRound(uint64_t now) {
    int ex = val({"double"}, {"extras"}, 0);
    int delay = clampi(val({"double"}, {"delay"}, 15), 0, 2000);
    int minHold = clampi(val({"double"}, {"minHold"}, 1), 0, 2000);
    int wait = clampi(val({"double"}, {"wait", "clickWait"}, 100), 0, 1000);
    int interval = clampi(val({"double"}, {"interval"}, 100), 10, 3000);
    dbl.roundEnd = scheduleEditRound(now, O_DOUBLE, ex, delay, minHold, wait);
    if (dbl.roundEnd <= now) dbl.roundEnd = now + 1;
    dbl.nextAt = dbl.roundEnd + (uint64_t)interval;
  }

  void onDoubleDown() {
    if (!isOn({"double"})) return;
    if (dbl.active) {
      // Press on/off mode: a second press stops after the current round.
      if (val({"double"}, {"hold"}, 0) == 1) dbl.stop = true;
      return;
    }
    dbl = DoubleState();
    dbl.active = true;
    dbl.held = true;
    startDoubleRound(nowMs);
  }

  void onDoubleUp() {
    if (!isOn({"double"})) return;
    if (val({"double"}, {"hold"}, 0) == 0) {
      dbl.held = false;
      if (dbl.active) dbl.stop = true;   // finish the round that is on
    }
  }

  void tickDouble() {
    if (!dbl.active) return;
    if (!isOn({"double"})) {
      releaseOwner(O_DOUBLE);
      dbl = DoubleState();
      return;
    }
    if (nowMs < dbl.roundEnd) return;
    if (dbl.stop) {
      releaseOwner(O_DOUBLE);
      dbl.active = false;
      dbl.stop = false;
      return;
    }
    if (val({"double"}, {"hold"}, 0) == 0 && !dbl.held) {
      dbl.stop = true;
      return;
    }
    if (nowMs >= dbl.nextAt) startDoubleRound(nowMs);
  }

  // ---------------------------------------------------------------- simple edit
  void startSimpleTap() {
    int ek = keyOf(0);
    if (ek != 0) scheduleTap(nowMs, ek, O_SIMPLE, 30);
    int gap = clampi(val({"simple"}, {"interval"}, 100), 10, 3000);
    simpleNext = nowMs + (uint64_t)gap;
  }

  void onSimpleDown() {
    if (!isOn({"simple"})) return;
    if (val({"simple"}, {"hold"}, 0) == 1) {
      simpleOn = !simpleOn;
      simpleActive = simpleOn;
      if (simpleActive) startSimpleTap();
    } else {
      simpleHeld = true;
      simpleActive = true;
      startSimpleTap();
    }
  }

  void onSimpleUp() {
    if (!isOn({"simple"})) return;
    if (val({"simple"}, {"hold"}, 0) == 0) {
      simpleHeld = false;
      simpleActive = false;
    }
  }

  void tickSimple() {
    if (!simpleActive) return;
    if (!isOn({"simple"})) {
      releaseOwner(O_SIMPLE);
      simpleActive = false;
      simpleOn = false;
      return;
    }
    if (nowMs >= simpleNext) startSimpleTap();
  }

  // ---------------------------------------------------------------- quick reset
  void onQuickResetDown() {
    if (!isOn({"quickreset"}) || qr.active) return;
    if (drag.active) return;                 // not while you hold a drag edit
    int ek = keyOf(0);
    if (ek == 0) return;
    int delay = clampi(val({"quickreset"}, {"delay"}, 20), 0, 2000);
    int wait = clampi(val({"quickreset"}, {"wait"}, 100), 0, 3000);
    int minHold = clampi(val({"quickreset"}, {"minHold"}, 1), 10, 2000);
    uint64_t t = nowMs;
    scheduleTap(t, ek, O_QR, 25);            // open the edit
    t += 25 + (uint64_t)delay;
    int rk = keyOf(2);
    if (rk != 0) scheduleTap(t, rk, O_QR, minHold); // reset the tiles
    t += (uint64_t)minHold + (uint64_t)wait;
    scheduleTap(t, ek, O_QR, 25);            // confirm
    t += 35;
    finishExtras(t, O_QR, val({"quickreset"}, {"extras"}, 0));
    uint64_t end = t;
    if (pulloutEnd > end) end = pulloutEnd;
    qr.active = true;
    qr.end = (end > nowMs) ? end : nowMs + 1;
  }

  void tickQuickReset() {
    if (!qr.active) return;
    if (!isOn({"quickreset"}) || nowMs >= qr.end) {
      releaseOwner(O_QR);
      qr.active = false;
    }
  }

  // ---------------------------------------------------------------- prefire
  void onPrefireDown() {
    if (!isOn({"prefire"}) || prefireActive) return;
    int fire = keyOf(18), wall = keyOf(5), place = keyOf(9);
    if (fire == 0 || wall == 0 || place == 0) return;  // no timeline without the output keys
    int shots = clampi(val({"prefire"}, {"shots"}, 1), 1, 10);
    int wait = clampi(val({"prefire"}, {"wait"}, 80), 0, 3000);
    int gap = clampi(val({"prefire"}, {"gap"}, 60), 0, 1000);
    const int hold = 30;
    uint64_t t = nowMs;
    for (int i = 0; i < shots; ++i) {
      scheduleTap(t, fire, O_PREFIRE, hold);
      t += (uint64_t)hold + (uint64_t)gap;
    }
    t += (uint64_t)wait;
    scheduleTap(t, wall, O_PREFIRE, hold);
    t += (uint64_t)hold + 20;
    scheduleTap(t, place, O_PREFIRE, hold);
    t += (uint64_t)hold;
    prefireActive = true;
    prefireEnd = (t > nowMs) ? t : nowMs + 1;
  }

  void tickPrefire() {
    if (!prefireActive) return;
    if (!isOn({"prefire"}) || nowMs >= prefireEnd) {
      releaseOwner(O_PREFIRE);
      prefireActive = false;
    }
  }

  // ---------------------------------------------------------------- wall retake
  void onRetakeDown() {
    if (!isOn({"retake"}) || retakeActive) return;
    int fire = keyOf(18), wall = keyOf(5), place = keyOf(9);
    if (fire == 0 || wall == 0 || place == 0) return;
    int wait = clampi(val({"retake"}, {"wait"}, 120), 0, 3000);
    uint64_t t = nowMs;
    scheduleTap(t, fire, O_RETAKE, 30);
    t += 30 + (uint64_t)wait;
    scheduleTap(t, wall, O_RETAKE, 30);
    t += 50;
    scheduleTap(t, place, O_RETAKE, 30);
    t += 30;
    retakeActive = true;
    retakeEnd = (t > nowMs) ? t : nowMs + 1;
  }

  void tickRetake() {
    if (!retakeActive) return;
    if (!isOn({"retake"}) || nowMs >= retakeEnd) {
      releaseOwner(O_RETAKE);
      retakeActive = false;
    }
  }

  // ---------------------------------------------------------------- instant build
  static const char* pieceKeyName(int i) {
    switch (i) {
      case 0: return "wall";
      case 1: return "stairs";
      case 2: return "floor";
      default: return "cone";
    }
  }

  bool pieceAllowed(int i) const {
    int mask = val({"instant"}, {"pieces"}, 15);
    return ((mask >> i) & 1) != 0;
  }

  void pieceDown(int i) {
    if (!isOn({"instant"}) || !pieceAllowed(i)) return;
    int wait = clampi(val({"instant"}, {pieceKeyName(i)}, 1), 0, 500);
    piece[i].held = true;
    piece[i].state = 1;                    // waiting for the piece switch
    piece[i].at = nowMs + (uint64_t)wait;
  }

  void pieceUp(int i) {
    PieceState& p = piece[i];
    if (!p.held) return;
    p.held = false;
    if (p.state == 1) {
      // Released before the wait ended: cancel the placement.
      p.state = 0;
    } else if (p.state == 2) {
      // While held: let go of place.
      emitUp(keyOf(9), O_INSTANT);
      p.state = 0;
    }
    // state 3 (keep placing) and 4 (single tap finishing) end on their own in tick.
  }

  bool instantBusy() const {
    for (int i = 0; i < 4; ++i) {
      if (piece[i].state != 0) return true;
    }
    return false;
  }

  void tickInstant() {
    if (!isOn({"instant"})) {
      releaseOwner(O_INSTANT);
      for (int i = 0; i < 4; ++i) piece[i] = PieceState();
      return;
    }
    int mode = clampi(val({"instant"}, {"mode"}, 0), 0, 2);
    int turbo = clampi(val({"instant"}, {"turbo"}, 40), 10, 2000);
    int pk = keyOf(9);
    for (int i = 0; i < 4; ++i) {
      PieceState& p = piece[i];
      if (p.state == 0) continue;
      if (p.state == 1) {
        if (nowMs < p.at) continue;
        if (pk == 0) { p.state = 0; continue; }
        if (mode == 0) {
          emitDown(pk, O_INSTANT);       // while held: keep place down
          p.state = 2;
        } else if (mode == 2) {
          scheduleTap(nowMs, pk, O_INSTANT, 30);
          p.at = nowMs + (uint64_t)clampi(turbo, 30, 2000);
          p.state = 3;                   // keep placing
        } else {
          scheduleTap(nowMs, pk, O_INSTANT, 30);
          p.at = nowMs + 30;
          p.state = 4;                   // just once
        }
      } else if (p.state == 3) {
        if (nowMs < p.at) continue;
        if (p.held && pk != 0) {
          scheduleTap(nowMs, pk, O_INSTANT, 30);
          p.at = nowMs + (uint64_t)clampi(turbo, 30, 2000);
        } else {
          p.state = 0;
        }
      } else if (p.state == 4) {
        if (nowMs >= p.at) p.state = 0;
      }
    }
  }

  // ---------------------------------------------------------------- zenn mantle
  void startMantleTap() {
    int k = keyOf(21);
    if (k != 0) scheduleTap(nowMs, k, O_MANTLE, 30);
    int gap = clampi(val({"mantle"}, {"interval"}, 150), 10, 3000);
    mantleNext = nowMs + (uint64_t)gap;
  }

  void onMantleDown() {
    if (!isOn({"mantle"})) return;
    if (val({"mantle"}, {"hold"}, 0) == 1) {
      mantleOn = !mantleOn;
      mantleActive = mantleOn;
    } else {
      mantleHeld = true;
      mantleActive = true;
    }
    if (mantleActive) startMantleTap();
  }

  void onMantleUp() {
    if (!isOn({"mantle"})) return;
    if (val({"mantle"}, {"hold"}, 0) == 0) {
      mantleHeld = false;
      mantleActive = false;
    }
  }

  void tickMantle() {
    if (!mantleActive) return;
    if (!isOn({"mantle"})) {
      releaseOwner(O_MANTLE);
      mantleActive = false;
      mantleOn = false;
      return;
    }
    if (nowMs < mantleNext) return;
    startMantleTap();
  }

  // ---------------------------------------------------------------- anti aim
  void tickAntiAim() {
    if (isOn({"antiaim"}) && crouchHeld) {
      if (aaNext == 0) aaNext = nowMs;
      if (nowMs >= aaNext) {
        int k = keyOf(22);
        if (k != 0) scheduleTap(nowMs, k, O_ANTIAIM, 30);
        int gap = clampi(val({"antiaim"}, {"interval"}, 150), 10, 3000);
        aaNext = nowMs + (uint64_t)gap;
      }
    } else {
      aaNext = 0;
    }
  }

  // ---------------------------------------------------------------- quick fire
  void startQFRound(uint64_t now) {
    int pick = keyOf(3), shot = keyOf(19), fire = keyOf(18);
    if (pick == 0 || shot == 0 || fire == 0) {
      qf.stop = true;
      qf.roundEnd = now + 1;
      qf.nextAt = qf.roundEnd;
      return;
    }
    int equip = clampi(val({"quickfire"}, {"equip"}, 0), 0, 2000);
    int shoot = clampi(val({"quickfire"}, {"shoot"}, 165), 10, 2000);
    int pause = clampi(val({"quickfire"}, {"pause"}, 1505), 0, 5000);
    int click = clampi(val({"quickfire"}, {"click"}, 0), 0, 1);
    scheduleTap(now, pick, O_QUICKFIRE, 30);           // take out the pickaxe
    uint64_t f0 = now + (uint64_t)equip;
    uint64_t end = f0;
    if (click == 0) {
      // Stays held through the switch: fire goes down, shotgun comes out, hold, release.
      addStep(f0, fire, true, O_QUICKFIRE);
      uint64_t ts = f0 + 60;
      addStep(ts, shot, true, O_QUICKFIRE);
      addStep(ts + 30, shot, false, O_QUICKFIRE);
      uint64_t fu = ts + 30 + (uint64_t)shoot;
      addStep(fu, fire, false, O_QUICKFIRE);
      end = fu;
    } else {
      // Clicks again: click with the pickaxe, switch, click again with the shotgun.
      addStep(f0, fire, true, O_QUICKFIRE);
      uint64_t fu = f0 + 40;
      addStep(fu, fire, false, O_QUICKFIRE);
      uint64_t ts = fu + 40;
      addStep(ts, shot, true, O_QUICKFIRE);
      addStep(ts + 30, shot, false, O_QUICKFIRE);
      uint64_t f2 = ts + 60;
      addStep(f2, fire, true, O_QUICKFIRE);
      uint64_t fu2 = f2 + (uint64_t)shoot;
      addStep(fu2, fire, false, O_QUICKFIRE);
      end = fu2;
    }
    qf.roundEnd = end + (uint64_t)pause;
    qf.nextAt = qf.roundEnd;
  }

  void onQuickFireDown() {
    if (!isOn({"quickfire"})) return;
    int hold = val({"quickfire"}, {"hold"}, 0);
    if (hold == 1) {
      qf.on = !qf.on;
      if (qf.on) {
        if (!qf.active) {
          qf.active = true;
          qf.stop = false;
          startQFRound(nowMs);
        }
      } else {
        releaseOwner(O_QUICKFIRE);
        qf.active = false;
        qf.stop = false;
      }
    } else {
      qf.held = true;
      if (!qf.active) {
        qf.active = true;
        qf.stop = false;
        startQFRound(nowMs);
      }
    }
  }

  void onQuickFireUp() {
    if (!isOn({"quickfire"})) return;
    if (val({"quickfire"}, {"hold"}, 0) == 0) {
      qf.held = false;
      if (qf.active) qf.stop = true;        // finish the round that is on
    }
  }

  void tickQuickFire() {
    if (!qf.active) return;
    if (!isOn({"quickfire"})) {
      releaseOwner(O_QUICKFIRE);
      qf = QuickFireState();
      return;
    }
    if (nowMs < qf.roundEnd) return;
    int hold = val({"quickfire"}, {"hold"}, 0);
    bool more = !qf.stop && (hold == 1 ? qf.on : qf.held);
    if (more) {
      startQFRound(nowMs);
    } else {
      releaseOwner(O_QUICKFIRE);
      qf.active = false;
      qf.stop = false;
    }
  }

  // ---------------------------------------------------------------- fast heal
  void startFHRound(uint64_t now) {
    int slot = keyOf(20), fire = keyOf(18);
    if (slot == 0) {
      fh.stop = true;
      fh.roundEnd = now + 1;
      return;
    }
    int wait = clampi(val({"fastheal"}, {"wait"}, 150), 0, 3000);
    int pause = clampi(val({"fastheal"}, {"pause"}, 250), 0, 5000);
    scheduleTap(now, slot, O_FASTHEAL, 30);            // select the heal slot
    uint64_t t = now + 30 + (uint64_t)wait;
    if (fire != 0) scheduleTap(t, fire, O_FASTHEAL, 30); // use it once
    fh.roundEnd = t + 30 + (uint64_t)pause;
  }

  void onFastHealDown() {
    if (!isOn({"fastheal"})) return;
    int hold = val({"fastheal"}, {"hold"}, 0);
    if (hold == 1) {
      fh.on = !fh.on;
      if (fh.on) {
        if (!fh.active) {
          fh.active = true;
          fh.stop = false;
          startFHRound(nowMs);
        }
      } else {
        releaseOwner(O_FASTHEAL);
        fh.active = false;
        fh.stop = false;
      }
    } else {
      fh.held = true;
      if (!fh.active) {
        fh.active = true;
        fh.stop = false;
        startFHRound(nowMs);
      }
    }
  }

  void onFastHealUp() {
    if (!isOn({"fastheal"})) return;
    if (val({"fastheal"}, {"hold"}, 0) == 0) {
      fh.held = false;
      if (fh.active) fh.stop = true;
    }
  }

  void tickFastHeal() {
    if (!fh.active) return;
    if (!isOn({"fastheal"})) {
      releaseOwner(O_FASTHEAL);
      fh = FastHealState();
      return;
    }
    if (nowMs < fh.roundEnd) return;
    int hold = val({"fastheal"}, {"hold"}, 0);
    bool more = !fh.stop && (hold == 1 ? fh.on : fh.held);
    if (more) {
      startFHRound(nowMs);
    } else {
      releaseOwner(O_FASTHEAL);
      fh.active = false;
      fh.stop = false;
    }
  }

  // ---------------------------------------------------------------- pickup
  void startPickupTap() {
    int k = keyOf(23);
    if (k == 0) {
      puActive = false;
      return;
    }
    scheduleTap(nowMs, k, O_PICKUP, 30);
    int gap = clampi(val({"pickup"}, {"interval"}, 100), 10, 3000);
    puNext = nowMs + (uint64_t)gap;
  }

  void onPickupDown() {
    if (!isOn({"pickup"})) return;
    if (val({"pickup"}, {"hold"}, 0) == 1) {
      puOn = !puOn;
      puActive = puOn;
      if (puOn) startPickupTap();
    } else {
      puHeld = true;
      puActive = true;
      startPickupTap();
    }
  }

  void onPickupUp() {
    if (!isOn({"pickup"})) return;
    if (val({"pickup"}, {"hold"}, 0) == 0) {
      puHeld = false;
      puActive = false;
    }
  }

  void tickPickup() {
    if (!puActive) return;
    if (!isOn({"pickup"})) {
      releaseOwner(O_PICKUP);
      puActive = false;
      puOn = false;
      return;
    }
    if (nowMs < puNext) return;
    startPickupTap();
  }

  // ---------------------------------------------------------------- own combo
  bool startComboCycle(uint64_t now) {
    if (!cfg || cfg->combo.empty()) return false;
    int speed = clampi(val({"combo"}, {"speed"}, 100), 25, 400);
    int repeat = clampi(val({"combo"}, {"repeat"}, 100), 0, 10000);
    uint64_t last = 0;
    std::set<int> open;
    for (size_t i = 0; i < cfg->combo.size(); ++i) {
      int t = cfg->combo[i].first;
      if (t < 0) t = 0;
      int raw = cfg->combo[i].second;
      if (raw == 0) continue;
      bool dn = raw > 0;
      int k = dn ? raw : -raw;
      uint64_t at = now + (uint64_t)(((int64_t)t * 100) / speed);
      addStep(at, k, dn, O_COMBO);
      if (dn) open.insert(k);
      else open.erase(k);
      if (at > last) last = at;
    }
    uint64_t end = last + 60;
    for (std::set<int>::const_iterator it = open.begin(); it != open.end(); ++it) {
      addStep(end, *it, false, O_COMBO);   // never leave a recorded key down
    }
    combo.cycleEnd = end;
    combo.nextAt = end + (uint64_t)repeat;
    return true;
  }

  void stopComboNow() {
    releaseOwner(O_COMBO);
    combo.active = false;
    combo.stop = false;
    if (val({"combo"}, {"hold"}, 2) == 1) combo.on = false;
  }

  void onComboDown() {
    if (!isOn({"combo"})) return;
    if (!cfg || cfg->combo.empty()) return;   // an empty combo does nothing
    int hold = clampi(val({"combo"}, {"hold"}, 2), 0, 2);
    if (hold == 0) {
      combo.held = true;
      if (!combo.active) {
        combo.active = true;
        combo.stop = false;
        if (!startComboCycle(nowMs)) {
          combo.active = false;
          combo.held = false;
        }
      }
    } else if (hold == 1) {
      combo.on = !combo.on;
      if (combo.on) {
        if (!combo.active) {
          combo.active = true;
          combo.stop = false;
          if (!startComboCycle(nowMs)) {
            combo.active = false;
            combo.on = false;
          }
        }
      } else {
        stopComboNow();
      }
    } else {
      if (!combo.active) {
        combo.active = true;
        combo.stop = true;                    // play once, to the end
        if (!startComboCycle(nowMs)) combo.active = false;
      }
    }
  }

  void onComboUp() {
    if (!isOn({"combo"})) return;
    int hold = clampi(val({"combo"}, {"hold"}, 2), 0, 2);
    if (hold == 0) {
      combo.held = false;
      // Letting go of the key releases every recorded key at once.
      if (combo.active) stopComboNow();
    }
  }

  void tickCombo() {
    if (!combo.active) return;
    if (!isOn({"combo"})) {
      stopComboNow();
      return;
    }
    if (nowMs < combo.cycleEnd) return;
    int hold = clampi(val({"combo"}, {"hold"}, 2), 0, 2);
    bool more = false;
    if (!combo.stop) {
      if (hold == 0) more = combo.held;
      else if (hold == 1) more = combo.on;
    }
    if (more) {
      if (nowMs >= combo.nextAt) {
        if (!startComboCycle(nowMs)) stopComboNow();
      }
    } else {
      stopComboNow();
    }
  }

  // ---------------------------------------------------------------- left click release macros
  void onLeftClickUp() {
    if (isOn({"sprint"})) {
      int k = keyOf(10);
      if (k != 0) {
        int wait = clampi(val({"sprint"}, {"wait"}, 30), 0, 1000);
        scheduleTap(nowMs + (uint64_t)wait, k, O_SPRINT, 30);
      }
    }
    if (isOn({"crouchpeek"})) {
      int k = keyOf(22);
      if (k != 0) {
        int n = clampi(val({"crouchpeek"}, {"count"}, 2), 1, 12);
        int gap = clampi(val({"crouchpeek"}, {"interval"}, 150), 10, 2000);
        for (int i = 0; i < n; ++i) scheduleTap(nowMs + (uint64_t)(i * gap), k, O_CROUCHPEEK, 30);
        uint64_t end = nowMs + (uint64_t)((n - 1) * gap) + 30;
        if (end > crouchPeekEnd) crouchPeekEnd = end;
      }
    }
  }

  // ---------------------------------------------------------------- tick / key event
  void tickMisc() {
    if (pulloutEnd != 0 && nowMs >= pulloutEnd) pulloutEnd = 0;
    if (single.active && nowMs >= single.end) {
      releaseOwner(O_SINGLE);
      single.active = false;
    }
    if (qr.active && nowMs >= qr.end) {
      releaseOwner(O_QR);
      qr.active = false;
    }
    if (prefireActive && nowMs >= prefireEnd) {
      releaseOwner(O_PREFIRE);
      prefireActive = false;
    }
    if (retakeActive && nowMs >= retakeEnd) {
      releaseOwner(O_RETAKE);
      retakeActive = false;
    }
    if (crouchPeekEnd != 0 && nowMs >= crouchPeekEnd) crouchPeekEnd = 0;
  }

  void step() {
    runDue();
    if (running && !panicHeld) {
      tickDrag();
      tickSingle();
      tickDouble();
      tickSimple();
      tickQuickReset();
      tickInstant();
      tickPrefire();
      tickRetake();
      tickMantle();
      tickAntiAim();
      tickQuickFire();
      tickFastHeal();
      tickPickup();
      tickCombo();
      tickMisc();
    }
    runDue();
  }

  void toggleRunning() {
    if (running) {
      running = false;
      resetMacros();
    } else {
      running = true;
    }
  }

  void keyEvent(int code, bool down) {
    if (code <= 0) return;
    const bool wasDown = physDown.count(code) != 0;
    if (down) physDown.insert(code);
    else physDown.erase(code);
    int lk = keyOf(26), ck = keyOf(22), ak = keyOf(24);
    lookHeld = (lk != 0 && physDown.count(lk) != 0);
    crouchHeld = (ck != 0 && physDown.count(ck) != 0);
    aimHeld = (ak != 0 && physDown.count(ak) != 0);

    // Key capture takes every key.
    if (capt) {
      if (down && !wasDown) {
        if (code == 0x01) cancelCapture();
        else {
          captureResult = code;
          capt = false;
        }
      }
      runDue();
      return;
    }

    // Combo recording keeps keys to itself.
    if (rec) {
      if (down && wasDown) {
        runDue();
        return;
      }
      if (down && code == 0x01) {
        stopRecord();
      } else if (cfg) {
        int t = (int)(nowMs >= recStart ? nowMs - recStart : 0);
        cfg->combo.push_back(std::make_pair(t, down ? code : -code));
      }
      runDue();
      return;
    }

    // Keyboard auto-repeat does not start a macro again.
    if (down && wasDown) {
      runDue();
      return;
    }

    // F12 panic: let go of everything, and send nothing while it is down.
    if (code == 0x58) {
      if (down) {
        panicHeld = true;
        resetMacros();
      } else {
        panicHeld = false;
      }
      runDue();
      return;
    }

    // Start / stop key (bind 4, default F8).
    int tk = keyOf(4);
    if (tk != 0 && code == tk) {
      if (down) {
        if (!toggleDown) {
          toggleDown = true;
          toggleRunning();
        }
      } else {
        toggleDown = false;
      }
      runDue();
      return;
    }

    if (!running || panicHeld) {
      runDue();
      return;
    }

    const int ek = keyOf(0);

    // Drag edit owns the Edit key while it is on.
    if (isOn({"drag"}) && ek != 0 && code == ek) {
      if (down) {
        if (!drag.active) startDrag();
      } else {
        if (drag.active) dragEditUp();
      }
    }

    // Single / double / simple edit triggers.
    int sk = singleKey();
    if (sk != 0 && code == sk && !dragOwns(code)) {
      if (down) onSingleDown();
    }
    int dk = doubleKey();
    if (dk != 0 && code == dk && !dragOwns(code)) {
      if (down) onDoubleDown();
      else onDoubleUp();
    }
    int simp = keyOf(29);
    if (simp != 0 && code == simp) {
      if (down) onSimpleDown();
      else onSimpleUp();
    }

    // Quick reset trigger (bind 30).
    int qk = keyOf(30);
    if (qk != 0 && code == qk && down) onQuickResetDown();

    // Building pieces (binds 5..8).
    for (int i = 0; i < 4; ++i) {
      int pk = keyOf(5 + i);
      if (pk != 0 && code == pk) {
        if (down) pieceDown(i);
        else pieceUp(i);
      }
    }

    // Prefire (bind 11) and Wall Retake (bind 12).
    int pf = keyOf(11);
    if (pf != 0 && code == pf && down) onPrefireDown();
    int rt = keyOf(12);
    if (rt != 0 && code == rt && down) onRetakeDown();

    // Zenn Mantle (bind 13).
    int mk = keyOf(13);
    if (mk != 0 && code == mk) {
      if (down) onMantleDown();
      else onMantleUp();
    }

    // Quick Fire (bind 14).
    int qfKey = keyOf(14);
    if (qfKey != 0 && code == qfKey) {
      if (down) onQuickFireDown();
      else onQuickFireUp();
    }

    // Fast Heal (bind 15).
    int fhKey = keyOf(15);
    if (fhKey != 0 && code == fhKey) {
      if (down) onFastHealDown();
      else onFastHealUp();
    }

    // Pickup (bind 16).
    int pkKey = keyOf(16);
    if (pkKey != 0 && code == pkKey) {
      if (down) onPickupDown();
      else onPickupUp();
    }

    // Own Combo (bind 17).
    int cb = keyOf(17);
    if (cb != 0 && code == cb) {
      if (down) onComboDown();
      else onComboUp();
    }

    // Physical left click release (and the Fire key, bind 18) drives Click sprint and Crouch Peek.
    if (!down) {
      int fireKey = keyOf(18);
      if (code == 0x201 || (fireKey != 0 && code == fireKey)) onLeftClickUp();
    }

    runDue();
  }

  // ---------------------------------------------------------------- capture / recording
  void beginCapture(int bindId) {
    capt = true;
    captureBind = bindId;
    captureResult = -1;
  }

  void captureKey(int code) {
    if (code == 0x01) {
      cancelCapture();
      return;
    }
    if (code > 0) {
      captureResult = code;
      capt = false;
    }
  }

  void cancelCapture() {
    capt = false;
    captureResult = -2;
  }

  int takeCapture() {
    int r = captureResult;
    captureResult = -1;
    return r;
  }

  void startRecord() {
    if (!cfg) return;
    stopComboNow();
    rec = true;
    recStart = nowMs;
    cfg->combo.clear();
  }

  void stopRecord() {
    rec = false;
  }

  // ---------------------------------------------------------------- mouse move
  void mouseMove(int dx, int dy) {
    if (!running || panicHeld) return;
    if (!isOn({"dynamic"})) return;
    int ak = keyOf(24);
    if (ak == 0 || !aimHeld) return;
    int where = clampi(val({"dynamic"}, {"where"}, 0), 0, 1);
    if (where == 0 && !platform::CursorHidden()) return;
    int strength = clampi(val({"dynamic"}, {"strength"}, 80), 0, 200);
    if (strength <= 0) return;
    int mult = clampi(val({"dynamic"}, {"multiplier"}, 100), 0, 400);
    int vert = clampi(val({"dynamic"}, {"vertical"}, 100), 0, 400);
    double sx = mult / 100.0;
    double sy = (mult / 100.0) * (vert / 100.0);
    int ox = (int)std::lround((double)dx * sx);
    int oy = (int)std::lround((double)dy * sy);
    if (ox == 0 && oy == 0) return;
    if (simMode) return;                    // never touch the real mouse in --selftest
    SendRelativeMouse(ox, oy);
  }

  bool featureWorking(const std::string& id) const {
    if (id == "drag") return drag.active;
    if (id == "single") return single.active;
    if (id == "double") return dbl.active;
    if (id == "simple") return simpleActive;
    if (id == "quickreset") return qr.active;
    if (id == "instant") return instantBusy();
    if (id == "prefire") return prefireActive;
    if (id == "retake") return retakeActive;
    if (id == "mantle") return mantleActive;
    if (id == "crouchpeek") return crouchPeekEnd > nowMs;
    if (id == "antiaim") return running && crouchHeld && isOn({"antiaim"});
    if (id == "weaponpull") return pulloutEnd > nowMs;
    if (id == "quickfire") return qf.active;
    if (id == "fastheal") return fh.active;
    if (id == "pickup") return puActive;
    if (id == "combo") return combo.active;
    if (id == "dynamic") return running && aimHeld && isOn({"dynamic"});
    return false;
  }

  bool anyWorking() const {
    static const char* const ids[] = {
        "drag", "single", "double", "simple", "quickreset", "instant", "prefire", "retake",
        "mantle", "crouchpeek", "antiaim", "weaponpull", "quickfire", "fastheal", "pickup",
        "combo", "dynamic"};
    for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); ++i) {
      if (featureWorking(ids[i])) return true;
    }
    return false;
  }
};

// ====================================================================== Engine

Engine::Engine() : impl(new Impl()) {
  impl->self = this;
  impl->installDefaultSend();
}

Engine::~Engine() {
  delete impl;
  impl = nullptr;
}

void Engine::attach(EngineConfig* cfg) {
  impl->cfg = cfg;
  impl->resetMacros();
}

void Engine::keyEvent(int code, bool down) {
  impl->keyEvent(code, down);
}

void Engine::mouseMove(int dx, int dy) {
  impl->mouseMove(dx, dy);
}

void Engine::tick(uint64_t nowUs) {
  impl->nowMs = nowUs / 1000;
  impl->step();
}

void Engine::setRunning(bool on) {
  if (impl->running == on) {
    if (!on) impl->resetMacros();
    return;
  }
  impl->running = on;
  if (!on) impl->resetMacros();
}

bool Engine::running() const {
  return impl->running;
}

void Engine::toggle() {
  impl->toggleRunning();
}

void Engine::releaseAll() {
  impl->resetMacros();
}

void Engine::interrupt() {
  // Focus loss / lock / desktop switch: end every running macro and let go of its keys.
  impl->resetMacros();
}

void Engine::beginCapture(int bindId) {
  impl->beginCapture(bindId);
}

bool Engine::capturing() const {
  return impl->capt;
}

void Engine::captureKey(int code) {
  impl->captureKey(code);
}

void Engine::cancelCapture() {
  impl->cancelCapture();
}

int Engine::takeCapture() {
  return impl->takeCapture();
}

void Engine::startRecord() {
  impl->startRecord();
}

void Engine::stopRecord() {
  impl->stopRecord();
}

bool Engine::recording() const {
  return impl->rec;
}

int Engine::recordedCount() const {
  if (!impl->cfg) return 0;
  return (int)impl->cfg->combo.size();
}

bool Engine::featureWorking(const std::string& id) const {
  return impl->featureWorking(id);
}

bool Engine::anyWorking() const {
  return impl->anyWorking();
}

void Engine::simReset() {
  impl->simMode = true;
  impl->running = false;
  impl->panicHeld = false;
  impl->toggleDown = false;
  impl->capt = false;
  impl->captureBind = -1;
  impl->captureResult = -1;
  impl->rec = false;
  impl->recStart = 0;
  impl->nowMs = 0;
  impl->physDown.clear();
  impl->lookHeld = false;
  impl->crouchHeld = false;
  impl->aimHeld = false;
  impl->resetMacros();
  impl->sent.clear();
}

void Engine::simKey(int code, bool down, uint64_t nowUs) {
  impl->simMode = true;
  impl->nowMs = nowUs / 1000;
  impl->keyEvent(code, down);
}

void Engine::simTick(uint64_t nowUs) {
  impl->simMode = true;
  impl->nowMs = nowUs / 1000;
  impl->step();
}

std::vector<std::pair<int, bool>> Engine::takeSent() {
  std::vector<std::pair<int, bool>> out;
  out.swap(impl->sent);
  return out;
}

}  // namespace app
