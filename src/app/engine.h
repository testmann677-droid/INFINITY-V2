// Macro input engine (key events in, game key events out). Rebuilt from the exe.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "config.h"

namespace app {

class Engine {
public:
  Engine();
  ~Engine();
  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;

  void attach(EngineConfig* cfg);

  // Scan-code key events (mouse 0x201..0x205), call from the input hooks.
  void keyEvent(int code, bool down);
  void mouseMove(int dx, int dy);
  void tick(uint64_t nowUs);

  void setRunning(bool on);
  bool running() const;
  void toggle();
  void releaseAll();          // F12 / stop: let go of every key the engine holds
  void interrupt();           // focus loss / desktop switch

  // Key capture for the key bind UI
  void beginCapture(int bindId);
  bool capturing() const;
  void captureKey(int code);  // 0x01 (Escape) cancels
  void cancelCapture();
  int  takeCapture();         // returns -1 none, -2 cancelled, else key code

  // Own Combo recording
  void startRecord();
  void stopRecord();
  bool recording() const;
  int  recordedCount() const;

  // Is a given feature working right now (for the macro list / watermark)?
  bool featureWorking(const std::string& id) const;
  bool anyWorking() const;

  // Output sink: key scan code + down. Default sends with SendInput.
  std::function<void(int, bool)> send;

  // Simulation helpers used by --selftest.
  void simReset();
  void simKey(int code, bool down, uint64_t nowUs);
  void simTick(uint64_t nowUs);
  std::vector<std::pair<int, bool>> takeSent();

private:
  struct Impl;
  Impl* impl;
};

} // namespace app
