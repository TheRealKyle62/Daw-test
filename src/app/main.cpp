// Window, Direct3D 11 and the frame loop.
// Test switches: --shot out.bmp [--frames N] [--size WxH] [--run command.id] [--demo], --selftest
#define NOMINMAX
#include "app/app.h"
#include "backends/imgui_impl_dx11.h"
#include "backends/imgui_impl_win32.h"
#include "imgui.h"
#include <d3d11.h>
#include <shellapi.h>
#include <windows.h>
#include <cstdio>
#include <cstring>
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
using namespace daw;
static ID3D11Device* g_dev; static ID3D11DeviceContext* g_ctx; static IDXGISwapChain* g_sc; static ID3D11RenderTargetView* g_rtv; static UINT g_w, g_h;
static void target() { ID3D11Texture2D* b = nullptr; g_sc->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&b)); if (b) { g_dev->CreateRenderTargetView(b, nullptr, &g_rtv); b->Release(); } }
static std::string narrow(const wchar_t* w) { int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr); std::string s(size_t(n), 0); WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr); s.resize(strlen(s.c_str())); return s; }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (ImGui_ImplWin32_WndProcHandler(h, m, w, l)) return 1;
  switch (m) {
  case WM_SIZE: if (w != SIZE_MINIMIZED) { g_w = LOWORD(l); g_h = HIWORD(l); } return 0;
  case WM_SYSCOMMAND: if ((w & 0xfff0) == SC_KEYMENU) return 0; break;
  case WM_DROPFILES: { auto d = HDROP(w); UINT n = DragQueryFileW(d, ~0u, nullptr, 0); wchar_t p[4096]; for (UINT k = 0; k < n; ++k) if (DragQueryFileW(d, k, p, 4096)) { bool ok = false; std::string s = narrow(p); for (auto& f : App::get().importers) if ((ok = f(s, 0, App::get().cursor))) break; if (!ok) App::get().toast("This kind of file cannot be imported: " + s, true); } DragFinish(d); return 0; }
  case WM_CLOSE: if (App::get().run("file.quit")) return 0; if (App::get().doc.dirty()) App::get().ask("Quit without saving?", "Changes since the last save will be lost.", "Quit", [] { App::get().quit = true; }); else App::get().quit = true; return 0;
  case WM_DESTROY: PostQuitMessage(0); return 0;
  }
  return DefWindowProcW(h, m, w, l);
}
static void style(float dpi) {
  auto& s = ImGui::GetStyle(); s.WindowRounding = 6; s.FrameRounding = 4; s.PopupRounding = 6; s.GrabRounding = 4; s.TabRounding = 4; s.ScrollbarRounding = 6; s.WindowBorderSize = 1; s.FramePadding = {8, 5}; s.ItemSpacing = {8, 6}; s.WindowPadding = {10, 10}; s.ScrollbarSize = 13;
  auto c = [&](int i, uint32_t v) { s.Colors[i] = ImVec4(float(v >> 16 & 255) / 255, float(v >> 8 & 255) / 255, float(v & 255) / 255, 1); };
  c(ImGuiCol_WindowBg, 0x1b1d21); c(ImGuiCol_ChildBg, 0x1b1d21); c(ImGuiCol_PopupBg, 0x24272c); c(ImGuiCol_Border, 0x34383f); c(ImGuiCol_FrameBg, 0x2a2e34); c(ImGuiCol_FrameBgHovered, 0x343941); c(ImGuiCol_FrameBgActive, 0x3d434c); c(ImGuiCol_TitleBg, 0x16181b); c(ImGuiCol_TitleBgActive, 0x1f2226); c(ImGuiCol_MenuBarBg, 0x16181b); c(ImGuiCol_Button, 0x2f343b); c(ImGuiCol_ButtonHovered, 0x3b424b); c(ImGuiCol_ButtonActive, 0x4a525d); c(ImGuiCol_Header, 0x33393f); c(ImGuiCol_HeaderHovered, 0x3b434c); c(ImGuiCol_HeaderActive, 0x46505b); c(ImGuiCol_CheckMark, 0xf2b45a); c(ImGuiCol_SliderGrab, 0xd79a45); c(ImGuiCol_SliderGrabActive, 0xf2b45a); c(ImGuiCol_Text, 0xe6e8eb); c(ImGuiCol_TextDisabled, 0x8d949e); c(ImGuiCol_Tab, 0x1f2226); c(ImGuiCol_TabHovered, 0x3b424b); c(ImGuiCol_TabSelected, 0x2f343b); c(ImGuiCol_TabDimmed, 0x1b1d21); c(ImGuiCol_TabDimmedSelected, 0x282c31); c(ImGuiCol_Separator, 0x34383f); c(ImGuiCol_DockingEmptyBg, 0x121316); c(ImGuiCol_NavCursor, 0xf2b45a); c(ImGuiCol_PlotHistogram, 0xd79a45); c(ImGuiCol_TextSelectedBg, 0x5a4a2c);
  s.ScaleAllSizes(dpi);
}
static bool shot(const char* path) {
  ID3D11Texture2D *b = nullptr, *t = nullptr; g_sc->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&b)); if (!b) return false; D3D11_TEXTURE2D_DESC d; b->GetDesc(&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0; if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &t))) return false; g_ctx->CopyResource(t, b); D3D11_MAPPED_SUBRESOURCE m; if (FAILED(g_ctx->Map(t, 0, D3D11_MAP_READ, 0, &m))) return false;
  FILE* f = fopen(path, "wb"); if (!f) return false; uint32_t n = d.Width * d.Height * 4; BITMAPFILEHEADER h{0x4d42, 54 + n, 0, 0, 54}; BITMAPINFOHEADER i{40, LONG(d.Width), -LONG(d.Height), 1, 32, 0, n, 0, 0, 0, 0}; fwrite(&h, 1, 14, f); fwrite(&i, 1, 40, f); std::vector<uint8_t> row(d.Width * 4);
  for (UINT y = 0; y < d.Height; ++y) { auto* s = static_cast<uint8_t*>(m.pData) + y * m.RowPitch; for (UINT x = 0; x < d.Width; ++x) { row[x * 4] = s[x * 4 + 2]; row[x * 4 + 1] = s[x * 4 + 1]; row[x * 4 + 2] = s[x * 4]; row[x * 4 + 3] = 255; } fwrite(row.data(), 1, row.size(), f); } fclose(f); g_ctx->Unmap(t, 0); t->Release(); b->Release(); return true;
}
extern const unsigned char font_ui[], font_bold[], font_mono[]; extern const unsigned font_ui_len, font_bold_len, font_mono_len;
int main(int, char**) {
  int ac; auto** wv = CommandLineToArgvW(GetCommandLineW(), &ac); std::vector<std::string> av; for (int k = 1; k < ac; ++k) av.push_back(narrow(wv[k])); std::string out; int frames = 0, W = 1600, H = 960; std::vector<std::string> run, files;
  for (size_t k = 0; k < av.size(); ++k) { auto next = [&] { return k + 1 < av.size() ? av[++k] : std::string(); }; if (av[k] == "--shot") out = next(); else if (av[k] == "--frames") frames = atoi(next().c_str()); else if (av[k] == "--size") sscanf(next().c_str(), "%dx%d", &W, &H); else if (av[k] == "--run") run.push_back(next()); else if (av[k] == "--demo") run.push_back("help.demo"); else if (av[k] == "--selftest") run.push_back("test.all"); else if (av[k][0] != '-') files.push_back(av[k]); }
  bool test = !out.empty() || !run.empty(); if (test && !frames) frames = 8;
  ImGui_ImplWin32_EnableDpiAwareness(); CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); WNDCLASSEXW c{sizeof c, CS_CLASSDC, proc, 0, 0, GetModuleHandleW(nullptr), LoadIconW(GetModuleHandleW(nullptr), L"APPICON"), LoadCursorW(nullptr, IDC_ARROW), nullptr, nullptr, L"DawNative", nullptr}; RegisterClassExW(&c);
  HWND h = CreateWindowExW(WS_EX_ACCEPTFILES, L"DawNative", L"DAW", WS_OVERLAPPEDWINDOW, 40, 40, W, H, nullptr, nullptr, c.hInstance, nullptr); DXGI_SWAP_CHAIN_DESC sd{}; sd.BufferCount = 2; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.OutputWindow = h; sd.SampleDesc.Count = 1; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  D3D_FEATURE_LEVEL fl; HRESULT hr = E_FAIL; for (auto type : std::initializer_list<D3D_DRIVER_TYPE>{D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) { hr = D3D11CreateDeviceAndSwapChain(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &sd, &g_sc, &g_dev, &fl, &g_ctx); if (SUCCEEDED(hr)) break; }
  if (FAILED(hr)) { MessageBoxW(h, L"This computer's graphics driver does not support Direct3D 11.", L"DAW", MB_ICONERROR); return 1; }
  target(); ShowWindow(h, test ? SW_SHOWNORMAL : SW_SHOWMAXIMIZED); UpdateWindow(h); IMGUI_CHECKVERSION(); ImGui::CreateContext(); auto& io = ImGui::GetIO(); io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard; if (!test) io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable; io.ConfigWindowsMoveFromTitleBarOnly = true;
  float dpi = ImGui_ImplWin32_GetDpiScaleForHwnd(h); style(dpi); ImFontConfig fc; fc.FontDataOwnedByAtlas = false; auto font = [&](const unsigned char* d, unsigned n, float s) { io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(d), int(n), s * dpi, &fc); }; font(font_ui, font_ui_len, 15); font(font_bold, font_bold_len, 15); font(font_mono, font_mono_len, 14);
  ImGui_ImplWin32_Init(h); ImGui_ImplDX11_Init(g_dev, g_ctx); int code = 0; {
    App app; app.hwnd = h; app.d3d = g_dev; std::string ini = app.settingsDir + "/layout.ini"; io.IniFilename = test ? nullptr : ini.c_str(); int n = 0; UINT cw = 0, ch = 0;
    if (!test) { std::string e; auto& s = app.settings; if (!app.device->open(*app.engine, s["output"].s(), s["input"].s(), app.doc.s().rate, int(s["buffer"].i(256)), int(s["outCh"].i(2)), int(s["inCh"].i(0)), s["exclusive"].b(), &e)) app.settings.set("deviceError", e); }
    while (!app.quit) {
      MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); if (m.message == WM_QUIT) app.quit = true; }
      if (g_w && (g_w != cw || g_h != ch)) { cw = g_w; ch = g_h; if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; } g_sc->ResizeBuffers(0, cw, ch, DXGI_FORMAT_UNKNOWN, 0); target(); }
      ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame(); if (n == 2) { for (auto& f : files) for (auto& i : app.importers) if (i(f, 0, 0)) break; for (auto& r : run) if (!app.run(r)) { printf("no such command: %s\n", r.c_str()); code = 2; } } app.tick(); app.frame(); ImGui::Render();
      const float bg[4] = {.07f, .075f, .085f, 1}; if (g_rtv) { g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr); g_ctx->ClearRenderTargetView(g_rtv, bg); ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData()); }
      if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) { ImGui::UpdatePlatformWindows(); ImGui::RenderPlatformWindowsDefault(); }
      ++n; if (test && n >= frames && app.jobs.empty()) { if (!out.empty() && !shot(out.c_str())) { printf("screenshot failed\n"); code = 3; } break; } if (g_sc->Present(test ? 0 : 1, 0) == DXGI_STATUS_OCCLUDED) Sleep(30);
    }
    if (app.settings["testFailed"].b()) code = 4;
  }
  ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext(); fflush(stdout); return code;
}
