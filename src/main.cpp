// Infinity 1.1 - rebuilt from the original Infinity.exe.
// Entry point: Win32 window + D3D11 + DirectComposition overlay + Dear ImGui 1.93.2 WIP.
#include <windows.h>
#include <windowsx.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <shellapi.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

#include "app/config.h"
#include "app/engine.h"
#include "app/data.h"
#include "ui/ui.h"
#include "platform/platform.h"
#include "selftest.h"
#include "resource.h"

using Microsoft::WRL::ComPtr;

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {

HWND g_hwnd = nullptr;
app::Store g_store;
app::Engine g_engine;
ui::UiState g_ui;
HHOOK g_kbHook = nullptr;
HHOOK g_mouseHook = nullptr;
POINT g_lastMouse = {};
bool g_haveLastMouse = false;

ComPtr<ID3D11Device> g_device;
ComPtr<ID3D11DeviceContext> g_ctx;
ComPtr<IDXGISwapChain1> g_swap;
ComPtr<ID3D11RenderTargetView> g_rtv;
ComPtr<IDCompositionDevice> g_dcomp;
ComPtr<IDCompositionTarget> g_target;
ComPtr<IDCompositionVisual> g_visual;
UINT g_width = 0, g_height = 0;
bool g_resize = false;

std::string Narrow(const std::wstring& w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
  return s;
}

std::wstring Widen(const std::string& s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
  return w;
}

// ---- input hooks -> engine ----
void HandleGlobalKey(int code, bool down) {
  if (g_engine.capturing()) {
    g_engine.captureKey(code);
    return;
  }
  if (g_ui.captureBind == -2) { // waiting for a new menu key
    if (down) {
      g_store.ui.menuKey = code;
      g_ui.captureBind = -1;
      g_ui.say(std::string("Menu key: ") + app::KeyDisplayName(code), 0.0);
      g_store.saveAll();
    }
    return;
  }
  if (down && code == g_store.ui.menuKey) {
    g_ui.showMenu = !g_ui.showMenu;
    if (g_hwnd) {
      ShowWindow(g_hwnd, SW_SHOW);
      if (g_ui.showMenu) SetForegroundWindow(g_hwnd);
    }
    return;
  }
  g_engine.keyEvent(code, down);
}

LRESULT CALLBACK KeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) {
  if (nCode == HC_ACTION) {
    const KBDLLHOOKSTRUCT* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
    if (k && !(k->flags & LLKHF_INJECTED)) {
      bool down = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
      bool up = (wParam == WM_KEYUP || wParam == WM_SYSKEYUP);
      if (down || up) {
        int code = (int)(k->scanCode & 0xff);
        if (k->flags & LLKHF_EXTENDED) code |= 0x100;
        HandleGlobalKey(code, down);
      }
    }
  }
  return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

LRESULT CALLBACK MouseProc(int nCode, WPARAM wParam, LPARAM lParam) {
  if (nCode == HC_ACTION) {
    const MSLLHOOKSTRUCT* m = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
    if (m && !(m->flags & LLMHF_INJECTED)) {
      int code = 0;
      bool down = false;
      switch (wParam) {
        case WM_LBUTTONDOWN: code = 0x201; down = true; break;
        case WM_LBUTTONUP: code = 0x201; down = false; break;
        case WM_RBUTTONDOWN: code = 0x202; down = true; break;
        case WM_RBUTTONUP: code = 0x202; down = false; break;
        case WM_MBUTTONDOWN: code = 0x203; down = true; break;
        case WM_MBUTTONUP: code = 0x203; down = false; break;
        case WM_XBUTTONDOWN: code = (HIWORD(m->mouseData) == XBUTTON1) ? 0x204 : 0x205; down = true; break;
        case WM_XBUTTONUP: code = (HIWORD(m->mouseData) == XBUTTON1) ? 0x204 : 0x205; down = false; break;
        case WM_MOUSEMOVE:
          if (g_haveLastMouse) {
            int dx = m->pt.x - g_lastMouse.x;
            int dy = m->pt.y - g_lastMouse.y;
            if (dx || dy) g_engine.mouseMove(dx, dy);
          }
          g_lastMouse = m->pt;
          g_haveLastMouse = true;
          break;
        default: break;
      }
      if (code) HandleGlobalKey(code, down);
    }
  }
  return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

// ---- window ----
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  if (ImGui::GetCurrentContext()) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam)) return TRUE;
  }
  switch (msg) {
    case WM_NCHITTEST: {
      // Let clicks pass to the game unless the menu is open and ImGui wants the mouse.
      if (g_ui.showMenu && ImGui::GetCurrentContext()) {
        const ImGuiIO& io = ImGui::GetIO();
        if (io.WantCaptureMouse) return HTCLIENT;
      }
      return HTTRANSPARENT;
    }
    case WM_SIZE:
      if (wParam != SIZE_MINIMIZED) g_resize = true;
      return 0;
    case WM_APP + 2: // second instance: bring the menu back
      g_ui.showMenu = true;
      ShowWindow(hwnd, SW_SHOW);
      SetForegroundWindow(hwnd);
      return 0;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ---- resources / shaders ----
std::string LoadResourceBytes(int id) {
  HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
  if (!r) return {};
  HGLOBAL g = LoadResource(nullptr, r);
  if (!g) return {};
  const void* p = LockResource(g);
  DWORD n = SizeofResource(nullptr, r);
  if (!p || !n) return {};
  return std::string(reinterpret_cast<const char*>(p), n);
}

bool CompileShader(int id, const char* entry, const char* target, const char* fx) {
  std::string src = LoadResourceBytes(id);
  if (src.empty()) {
    OutputDebugStringA("Infinity: shader resource missing\n");
    return false;
  }
  D3D_SHADER_MACRO macros[2] = {{"FX", fx}, {nullptr, nullptr}};
  ComPtr<ID3DBlob> blob, err;
  HRESULT hr = D3DCompile(src.data(), src.size(), nullptr, macros, nullptr, entry, target, 0, 0, &blob, &err);
  if (FAILED(hr)) {
    std::string msg = "Infinity: shader compile failed: ";
    if (err) msg.append(reinterpret_cast<const char*>(err->GetBufferPointer()), err->GetBufferSize());
    msg.append("\n");
    OutputDebugStringA(msg.c_str());
    return false;
  }
  return true;
}

void CompileAllShaders() {
  CompileShader(IDR_SHADER_BLUR, "vs", "vs_4_0", nullptr);
  CompileShader(IDR_SHADER_BLUR, "ps", "ps_4_0", nullptr);
  CompileShader(IDR_SHADER_BLOBS, "main", "ps_5_0", "0");
  CompileShader(IDR_SHADER_GLASS_A, "main", "ps_5_0", "0");
  CompileShader(IDR_SHADER_GLASS_B, "main", "ps_5_0", "0");
  int fx = g_store.ui.effect > 0 ? g_store.ui.effect : 1;
  char fxbuf[16];
  _snprintf_s(fxbuf, sizeof(fxbuf), _TRUNCATE, "%d", fx);
  CompileShader(IDR_SHADER_BACKGROUND, "main", "ps_5_0", fxbuf);
}

// ---- D3D11 + DirectComposition ----
bool InitD3D(HWND hwnd, UINT width, UINT height) {
  UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
  D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
  D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_11_0;
  HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 3,
                                 D3D11_SDK_VERSION, &g_device, &got, &g_ctx);
  if (FAILED(hr)) {
    hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels, 3,
                           D3D11_SDK_VERSION, &g_device, &got, &g_ctx);
  }
  if (FAILED(hr)) return false;

  ComPtr<IDXGIDevice> dxgiDevice;
  if (FAILED(g_device.As(&dxgiDevice))) return false;
  ComPtr<IDXGIAdapter> adapter;
  if (FAILED(dxgiDevice->GetAdapter(&adapter))) return false;
  ComPtr<IDXGIFactory2> factory;
  if (FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) return false;

  DXGI_SWAP_CHAIN_DESC1 sd = {};
  sd.Width = width;
  sd.Height = height;
  sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  sd.SampleDesc.Count = 1;
  sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  sd.BufferCount = 2;
  sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
  sd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
  hr = factory->CreateSwapChainForComposition(dxgiDevice.Get(), &sd, nullptr, &g_swap);
  if (FAILED(hr)) return false;

  ComPtr<IDXGIDevice> dcompDevice;
  if (FAILED(g_device.As(&dcompDevice))) return false;
  if (FAILED(DCompositionCreateDevice(dcompDevice.Get(), IID_PPV_ARGS(&g_dcomp)))) return false;
  if (FAILED(g_dcomp->CreateTargetForHwnd(hwnd, TRUE, &g_target))) return false;
  if (FAILED(g_dcomp->CreateVisual(&g_visual))) return false;
  if (FAILED(g_visual->SetContent(g_swap.Get()))) return false;
  if (FAILED(g_target->SetRoot(g_visual.Get()))) return false;
  g_dcomp->Commit();

  g_width = width;
  g_height = height;
  ComPtr<ID3D11Texture2D> back;
  if (FAILED(g_swap->GetBuffer(0, IID_PPV_ARGS(&back)))) return false;
  if (FAILED(g_device->CreateRenderTargetView(back.Get(), nullptr, &g_rtv))) return false;
  return true;
}

void ResizeD3D(UINT width, UINT height) {
  if (!g_swap || width == 0 || height == 0) return;
  if (width == g_width && height == g_height) return;
  g_rtv.Reset();
  g_ctx->Flush();
  if (FAILED(g_swap->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0))) {
    width = g_width;
    height = g_height;
    g_swap->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
  }
  g_width = width;
  g_height = height;
  ComPtr<ID3D11Texture2D> back;
  if (SUCCEEDED(g_swap->GetBuffer(0, IID_PPV_ARGS(&back)))) {
    g_device->CreateRenderTargetView(back.Get(), nullptr, &g_rtv);
  }
}

// ---- fonts ----
std::string g_fontRegular;
std::string g_fontMedium;

void LoadFonts() {
  ImGuiIO& io = ImGui::GetIO();
  // Since ImGui 1.92 the font atlas reads the TTF data lazily, so the buffers must
  // live for the whole atlas lifetime. Keep them in globals and do not give
  // ownership to the atlas.
  g_fontRegular = LoadResourceBytes(IDR_FONT_REGULAR);
  g_fontMedium = LoadResourceBytes(IDR_FONT_MEDIUM);
  ImFontConfig cfg;
  cfg.FontDataOwnedByAtlas = false;
  ImFont* def = nullptr;
  if (!g_fontRegular.empty()) {
    def = io.Fonts->AddFontFromMemoryTTF((void*)g_fontRegular.data(), (int)g_fontRegular.size(), 16.0f, &cfg);
  }
  if (!g_fontMedium.empty()) {
    io.Fonts->AddFontFromMemoryTTF((void*)g_fontMedium.data(), (int)g_fontMedium.size(), 16.0f, &cfg);
  }
  if (!def) def = io.Fonts->AddFontDefault();
  io.FontDefault = def;
}

int RunSelfTestMode() {
  // Make printf visible when started without a console (GUI subsystem).
  HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  if (out == nullptr || out == INVALID_HANDLE_VALUE) {
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
      freopen("CONOUT$", "w", stdout);
      freopen("CONOUT$", "w", stderr);
      freopen("CONIN$", "r", stdin);
    }
  }
  wchar_t tmp[MAX_PATH];
  DWORD n = GetTempPathW(MAX_PATH, tmp);
  std::wstring dir = (n ? std::wstring(tmp) : L".\\");
  if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir += L'\\';
  dir += L"macros-selftest-" + std::to_wstring(GetCurrentProcessId());
  int fails = app::RunSelfTest(Narrow(dir));
  return fails ? 1 : 0;
}

HWND CreateMainWindow(HINSTANCE hInst) {
  WNDCLASSEXW wc = {};
  wc.cbSize = sizeof(wc);
  wc.style = 0;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = hInst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON));
  wc.hIconSm = wc.hIcon;
  wc.lpszClassName = L"InfiniteMacro";
  RegisterClassExW(&wc);

  HWND hwnd = CreateWindowExW(0x2c0000, L"InfiniteMacro", L"Infinity", 0x800a0000,
                              0, 0, 100, 100, nullptr, nullptr, hInst, nullptr);
  if (!hwnd) return nullptr;
  SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
  SetPropW(hwnd, L"NonRudeHWND", (HANDLE)1);
  return hwnd;
}

void PlaceOverlayWindow(HWND hwnd) {
  POINT origin = {0, 0};
  HMONITOR mon = MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
  MONITORINFO mi = {};
  mi.cbSize = sizeof(mi);
  RECT rc = {0, 0, 1920, 1080};
  if (mon && GetMonitorInfoW(mon, &mi)) rc = mi.rcMonitor;
  SetWindowPos(hwnd, HWND_TOPMOST, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, SWP_SHOWWINDOW);
}

void ApplyWindowOptions() {
  if (!g_hwnd) return;
  LONG_PTR ex = GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE);
  if (g_store.ui.hideTaskbar) {
    ex |= WS_EX_TOOLWINDOW;
    ex &= ~WS_EX_APPWINDOW;
  } else {
    ex &= ~WS_EX_TOOLWINDOW;
    ex |= WS_EX_APPWINDOW;
  }
  SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE, ex);
  SetWindowDisplayAffinity(g_hwnd, g_store.ui.hideCapture ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv && argc > 1 && wcscmp(argv[1], L"--selftest") == 0) {
    LocalFree(argv);
    return RunSelfTestMode();
  }
  LocalFree(argv);

  // Single instance: Local\MacrosImGui, bring the existing menu back.
  HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\MacrosImGui");
  if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
    HWND other = FindWindowW(L"InfiniteMacro", nullptr);
    if (other) PostMessageW(other, WM_APP + 2, 0, 0);
    return 0;
  }

  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

  g_hwnd = CreateMainWindow(hInst);
  if (!g_hwnd) {
    MessageBoxW(nullptr, L"Could not create the window.", L"Infinity", MB_ICONERROR);
    return 1;
  }
  PlaceOverlayWindow(g_hwnd);

  std::string baseDir = app::FindConfigDir();
  g_store.init(baseDir);
  g_engine.attach(&g_store.engine);
  ApplyWindowOptions();

  RECT rc = {};
  GetClientRect(g_hwnd, &rc);
  UINT width = (UINT)(rc.right - rc.left), height = (UINT)(rc.bottom - rc.top);
  if (!InitD3D(g_hwnd, width, height)) {
    MessageBoxW(nullptr, L"Could not start Direct3D.", L"Infinity", MB_ICONERROR);
    return 1;
  }

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = "imgui.ini";
  ImGui::StyleColorsDark();
  LoadFonts();
  ImGui_ImplWin32_Init(g_hwnd);
  ImGui_ImplDX11_Init(g_device.Get(), g_ctx.Get());

  CompileAllShaders();

  g_kbHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardProc, hInst, 0);
  g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, MouseProc, hInst, 0);

  LARGE_INTEGER freq = {};
  QueryPerformanceFrequency(&freq);
  LARGE_INTEGER start = {};
  QueryPerformanceCounter(&start);
  LARGE_INTEGER prev = start;

  MSG msg = {};
  bool running = true;
  while (running) {
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) {
        running = false;
        break;
      }
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    if (!running) break;

    if (g_resize) {
      g_resize = false;
      RECT r2 = {};
      GetClientRect(g_hwnd, &r2);
      ResizeD3D((UINT)(r2.right - r2.left), (UINT)(r2.bottom - r2.top));
    }

    LARGE_INTEGER now = {};
    QueryPerformanceCounter(&now);
    double nowSec = (double)(now.QuadPart - start.QuadPart) / (double)freq.QuadPart;
    float dt = (float)((double)(now.QuadPart - prev.QuadPart) / (double)freq.QuadPart);
    prev = now;
    if (dt > 0.1f) dt = 0.1f;
    uint64_t nowUs = (uint64_t)(nowSec * 1000000.0);

    g_engine.tick(nowUs);

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    if (g_ui.showMenu) ui::DrawMenu(g_store, g_engine, g_ui, nowSec, dt);
    ui::DrawOverlay(g_store, g_engine, g_ui, nowSec, dt);

    ImGui::Render();
    const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    g_ctx->OMSetRenderTargets(1, g_rtv.GetAddressOf(), nullptr);
    g_ctx->ClearRenderTargetView(g_rtv.Get(), clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    g_swap->Present(0, 0);
  }

  if (g_kbHook) UnhookWindowsHookEx(g_kbHook);
  if (g_mouseHook) UnhookWindowsHookEx(g_mouseHook);
  g_engine.releaseAll();
  g_store.saveAll();

  ImGui_ImplDX11_Shutdown();
  ImGui_ImplWin32_Shutdown();
  ImGui::DestroyContext();
  if (mutex) CloseHandle(mutex);
  return 0;
}
