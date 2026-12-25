// Windows' file and folder windows, and a few controls the file screens share.
#include "imgui_internal.h"
#include "ui/files.h"
#include "ui/settings_theme.h"
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <cstring>
namespace daw {
namespace {
std::wstring wide(const std::string& s) { return osPath(s).wstring(); }
std::wstring wideText(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0); std::wstring w(size_t(n), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n); return w; }
std::string pathFrom(IShellItem* i) { PWSTR p = nullptr; std::string s; if (i && SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) { s = utf8Path(std::filesystem::path(p)); CoTaskMemFree(p); } return s; }
template <class D> void setUp(D* d, const std::string& title, const FileFilter& f, const std::string& folder) {
  d->SetTitle(wideText(title).c_str()); std::vector<std::wstring> t; for (auto& [a, b] : f) { t.push_back(wideText(a)); t.push_back(wideText(b)); } std::vector<COMDLG_FILTERSPEC> s; for (size_t k = 0; k + 1 < t.size(); k += 2) s.push_back({t[k].c_str(), t[k + 1].c_str()}); if (!s.empty()) d->SetFileTypes(UINT(s.size()), s.data());
  if (!folder.empty() && folderExists(folder)) { IShellItem* i = nullptr; std::wstring w = wide(folder); for (auto& c : w) if (c == L'/') c = L'\\'; if (SUCCEEDED(SHCreateItemFromParsingName(w.c_str(), nullptr, __uuidof(IShellItem), reinterpret_cast<void**>(&i)))) { d->SetFolder(i); i->Release(); } }
}
} // namespace
std::vector<std::string> pickFiles(App& app, const std::string& title, const FileFilter& f, bool several, const std::string& folder) {
  std::vector<std::string> out; IFileOpenDialog* d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IFileOpenDialog), reinterpret_cast<void**>(&d)))) return out; setUp(d, title, f, folder); DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | (several ? DWORD(FOS_ALLOWMULTISELECT) : 0));
  if (SUCCEEDED(d->Show(HWND(app.hwnd)))) { IShellItemArray* a = nullptr; DWORD n = 0; if (SUCCEEDED(d->GetResults(&a)) && a) { a->GetCount(&n); for (DWORD k = 0; k < n; ++k) { IShellItem* i = nullptr; if (SUCCEEDED(a->GetItemAt(k, &i))) { if (auto p = pathFrom(i); !p.empty()) out.push_back(p); i->Release(); } } a->Release(); } } d->Release(); return out;
}
std::string pickFolder(App& app, const std::string& title, const std::string& folder) { std::string out; IFileOpenDialog* d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IFileOpenDialog), reinterpret_cast<void**>(&d)))) return out; setUp(d, title, {}, folder); DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_FORCEFILESYSTEM | FOS_PICKFOLDERS); if (SUCCEEDED(d->Show(HWND(app.hwnd)))) { IShellItem* i = nullptr; if (SUCCEEDED(d->GetResult(&i))) { out = pathFrom(i); i->Release(); } } d->Release(); return out; }
std::string pickSave(App& app, const std::string& title, const FileFilter& f, const std::string& name, const std::string& folder) {
  std::string out; IFileSaveDialog* d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IFileSaveDialog), reinterpret_cast<void**>(&d)))) return out; setUp(d, title, f, folder); d->SetFileName(wideText(name).c_str()); if (auto e = fileExt(name); !e.empty()) d->SetDefaultExtension(wideText(e).c_str()); if (SUCCEEDED(d->Show(HWND(app.hwnd)))) { IShellItem* i = nullptr; if (SUCCEEDED(d->GetResult(&i))) { out = pathFrom(i); i->Release(); } } d->Release(); return out;
}
void revealFile(const std::string& p) { std::wstring w = wide(p); for (auto& c : w) if (c == L'/') c = L'\\'; if (folderExists(p)) ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL); else ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"/select,\"" + w + L"\"").c_str(), nullptr, SW_SHOWNORMAL); }
std::string documentsFolder() { PWSTR p = nullptr; std::string s; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &p)) && p) { s = utf8Path(std::filesystem::path(p)); CoTaskMemFree(p); } return s.empty() ? "C:/" : s; }

static int grow(ImGuiInputTextCallbackData* d) { if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) { auto* s = static_cast<std::string*>(d->UserData); s->resize(size_t(d->BufTextLen)); d->Buf = s->data(); } return 0; }
bool textInput(const char* id, std::string& t, const char* hint, bool multi, float h) { if (multi) return ImGui::InputTextMultiline(id, t.data(), t.capacity() + 1, {-FLT_MIN, h}, ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_WordWrap, grow, &t); return ImGui::InputTextWithHint(id, hint ? hint : "", t.data(), t.capacity() + 1, ImGuiInputTextFlags_CallbackResize, grow, &t); }
void quietText(const std::string& t) { ImGui::PushStyleColor(ImGuiCol_Text, ui::theme().dim); ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(t.c_str()); ImGui::PopTextWrapPos(); ImGui::PopStyleColor(); }
void headingText(const std::string& t, float k) { ImGui::PushFont(ui::boldFont(), ImGui::GetStyle().FontSizeBase * k); ImGui::TextUnformatted(t.c_str()); ImGui::PopFont(); }
bool primaryButton(const char* label, bool on, float w) { ImU32 a = ui::theme().accent; ImGui::BeginDisabled(!on); ImGui::PushStyleColor(ImGuiCol_Button, a); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui::mixColour(a, IM_COL32_WHITE, .15f)); ImGui::PushStyleColor(ImGuiCol_ButtonActive, ui::mixColour(a, IM_COL32_BLACK, .15f)); ImGui::PushStyleColor(ImGuiCol_Text, ui::inkOn(a)); bool r = ImGui::Button(label, {w, 0}); ImGui::PopStyleColor(4); ImGui::EndDisabled(); return r; }
} // namespace daw
