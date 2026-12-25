#include "io/file.h"
#include "io/bytes.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
namespace fs = std::filesystem;
namespace daw {
fs::path osPath(const std::string& u) { return fs::path(std::u8string(reinterpret_cast<const char8_t*>(u.data()), u.size())); }
std::string utf8Path(const fs::path& p) { auto s = p.generic_u8string(); return {reinterpret_cast<const char*>(s.data()), s.size()}; }
static size_t lastSlash(const std::string& p) { return p.find_last_of("/\\"); }
std::string joinPath(const std::string& a, const std::string& b) { if (a.empty()) return b; if (b.empty()) return a; char c = a.back(); return c == '/' || c == '\\' ? a + b : a + "/" + b; }
std::string fileName(const std::string& p) { size_t k = lastSlash(p); return k == p.npos ? p : p.substr(k + 1); }
std::string fileStem(const std::string& p) { auto n = fileName(p); size_t k = n.rfind('.'); return k == n.npos || k == 0 ? n : n.substr(0, k); }
std::string fileExt(const std::string& p) { auto n = fileName(p); size_t k = n.rfind('.'); if (k == n.npos || k == 0) return {}; n = n.substr(k + 1); for (char& c : n) if (c >= 'A' && c <= 'Z') c = char(c + 32); return n; }
std::string parentPath(const std::string& p) { size_t k = lastSlash(p); if (k == p.npos) return {}; if (k == 0) return "/"; return p.substr(0, k == 2 && p[1] == ':' ? 3 : k); }
bool fileExists(const std::string& p) { std::error_code e; return fs::is_regular_file(osPath(p), e); }
bool folderExists(const std::string& p) { std::error_code e; return !p.empty() && fs::is_directory(osPath(p), e); }
bool makeFolder(const std::string& p, std::string* err) { std::error_code e; fs::create_directories(osPath(p), e); if (folderExists(p)) return true; if (err) *err = "The folder could not be made: " + p; return false; }
int64_t fileSize(const std::string& p) { std::error_code e; auto n = fs::file_size(osPath(p), e); return e ? -1 : int64_t(n); }
int64_t folderBytes(const std::string& p) {
  int64_t n = 0; std::error_code e; for (fs::recursive_directory_iterator i(osPath(p), fs::directory_options::skip_permission_denied, e), z; !e && i != z; i.increment(e)) { std::error_code q; if (i->is_regular_file(q)) { auto s = i->file_size(q); if (!q) n += int64_t(s); } } return n;
}
int64_t freeBytes(const std::string& p) { std::error_code e; std::string at = p; while (!at.empty() && !folderExists(at)) { auto up = parentPath(at); if (up == at) break; at = up; } auto s = fs::space(osPath(at.empty() ? "." : at), e); return e || s.available == uintmax_t(-1) ? -1 : int64_t(s.available); }
int64_t fileTime(const std::string& p) { std::error_code e; auto t = fs::last_write_time(osPath(p), e); if (e) return 0; return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::file_clock::to_sys(t).time_since_epoch()).count(); }
bool removeFile(const std::string& p) { std::error_code e; return fs::remove(osPath(p), e) && !e; }
bool removeFolder(const std::string& p) { if (p.empty() || p == "/") return false; std::error_code e; fs::remove_all(osPath(p), e); return !e; }
bool moveFile(const std::string& from, const std::string& to, std::string* err) {
#ifdef _WIN32
  for (int k = 0;; ++k) { // a virus scanner may hold a new file for a moment
    if (MoveFileExW(osPath(from).c_str(), osPath(to).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DWORD e = GetLastError(); if (e == ERROR_NOT_SAME_DEVICE) break; if ((e != ERROR_SHARING_VIOLATION && e != ERROR_ACCESS_DENIED && e != ERROR_LOCK_VIOLATION && e != ERROR_USER_MAPPED_FILE) || k > 20) { if (err) *err = fileName(to) + " could not be written. Another program may have it open."; return false; }
    Sleep(DWORD(10 + 10 * k));
  }
#else
  if (!rename(osPath(from).c_str(), osPath(to).c_str())) return true;
#endif
  if (!copyFile(from, to, err)) return false; removeFile(from); return true;
}
bool copyFile(const std::string& from, const std::string& to, std::string* err, const std::function<bool(double)>& progress) {
  File a, b; if (!a.open(from, err)) return false; std::string part = to + ".part"; if (!b.create(part, err)) return false;
  std::vector<char> buf(1 << 20); int64_t total = std::max<int64_t>(1, a.size()), done = 0; bool stop = false;
  for (size_t n; !stop && b.ok() && (n = a.read(buf.data(), buf.size())) > 0;) { b.write(buf.data(), n); done += int64_t(n); stop = progress && !progress(std::min(1.0, double(done) / double(total))); }
  bool good = !stop && !ferror(a.handle()) && b.flush() && b.close(); if (!good) { b.close(); removeFile(part); if (err) *err = stop ? "Cancelled." : fileName(from) + " could not be copied. The disk may be full."; return false; }
  return moveFile(part, to, err);
}
bool naturalLess(const std::string& a, const std::string& b) {
  auto low = [](char c) { return c >= 'A' && c <= 'Z' ? int(c) + 32 : int(uint8_t(c)); }; auto dig = [](char c) { return c >= '0' && c <= '9'; }; size_t i = 0, j = 0;
  while (i < a.size() && j < b.size()) {
    if (dig(a[i]) && dig(b[j])) {
      while (i < a.size() && a[i] == '0') ++i; while (j < b.size() && b[j] == '0') ++j; size_t p = i, q = j; while (p < a.size() && dig(a[p])) ++p; while (q < b.size() && dig(b[q])) ++q;
      if (p - i != q - j) return p - i < q - j; if (int c = a.compare(i, p - i, b, j, q - j)) return c < 0; i = p; j = q;
    } else { int x = low(a[i]), y = low(b[j]); if (x != y) return x < y; ++i; ++j; }
  }
  if (a.size() - i != b.size() - j) return a.size() - i < b.size() - j; return a < b;
}
std::vector<std::string> listFolder(const std::string& p, bool folders, bool files) {
  std::vector<std::string> v; std::error_code e; for (fs::directory_iterator i(osPath(p), fs::directory_options::skip_permission_denied, e), z; !e && i != z; i.increment(e)) { std::error_code q; bool d = i->is_directory(q); if (d ? folders : files && i->is_regular_file(q)) v.push_back(utf8Path(i->path().filename())); }
  std::sort(v.begin(), v.end(), naturalLess); return v;
}
std::string safeName(std::string s) {
  if (!validUtf8(s)) s = latin1ToUtf8(s); std::string o; for (char c : s) { if (uint8_t(c) < 32 || c == 127 || strchr("*?\"<>|", c)) continue; o += c == '/' || c == '\\' || c == ':' ? '-' : c; }
  while (!o.empty() && (o.back() == '.' || o.back() == ' ')) o.pop_back(); while (!o.empty() && o.front() == ' ') o.erase(0, 1);
  if (o.size() > 120) { size_t k = 120; while (k && (uint8_t(o[k]) & 0xC0) == 0x80) --k; o.resize(k); while (!o.empty() && (o.back() == '.' || o.back() == ' ')) o.pop_back(); }
  std::string up = o.substr(0, o.find('.')); for (char& c : up) if (c >= 'a' && c <= 'z') c = char(c - 32);
  static const char* taken[] = {"CON", "PRN", "AUX", "NUL"}; bool bad = up.size() == 4 && (up.compare(0, 3, "COM") == 0 || up.compare(0, 3, "LPT") == 0) && up[3] >= '0' && up[3] <= '9'; for (auto* t : taken) bad |= up == t;
  if (bad) o = "_" + o; return o.empty() ? "Untitled" : o;
}
std::string freePath(const std::string& folder, const std::string& stem, const std::string& ext) {
  std::string e = ext.empty() ? "" : "." + ext; std::error_code q; for (int k = 1;; ++k) { std::string p = joinPath(folder, stem + (k > 1 ? " " + std::to_string(k) : "") + e); if (!fs::exists(osPath(p), q) || k > 99999) return p; }
}
static std::string slashes(std::string s) { std::replace(s.begin(), s.end(), '\\', '/'); while (s.size() > 1 && s.back() == '/' && !(s.size() == 3 && s[1] == ':')) s.pop_back(); return s; }
std::string relativeTo(const std::string& folder, const std::string& path) {
  std::string f = slashes(folder), p = slashes(path); if (f.empty() || p.size() <= f.size() + 1) return p; std::string head = p.substr(0, f.size());
#ifdef _WIN32
  if (_stricmp(head.c_str(), f.c_str())) return p;
#else
  if (head != f) return p;
#endif
  if (f.back() == '/') return p.substr(f.size()); return p[f.size()] == '/' ? p.substr(f.size() + 1) : p;
}
std::string resolveIn(const std::string& folder, const std::string& path) { std::string p = slashes(path); if (p.empty() || p[0] == '/' || (p.size() > 1 && p[1] == ':')) return p; return joinPath(slashes(folder), p); }
std::string plainSize(int64_t b) {
  if (b < 0) return "unknown"; char t[32]; double v = double(b); if (b < 1000) { snprintf(t, sizeof t, "%d bytes", int(b)); return t; }
  const char* u[] = {"KB", "MB", "GB", "TB"}; int k = 0; v /= 1000; while (v >= 999.5 && k < 3) { v /= 1000; ++k; } snprintf(t, sizeof t, v < 9.95 && k > 0 ? "%.1f %s" : "%.0f %s", v, u[k]); return t;
}
static inline uint64_t mixIn(uint64_t a, uint64_t k) { k *= 0xC2B2AE3D27D4EB4Full; k = k << 31 | k >> 33; a ^= k * 0x9E3779B185EBCA87ull; return (a << 27 | a >> 37) * 0x9E3779B185EBCA87ull + 0x85EBCA77C2B2AE63ull; }
void Hash64::add(const void* d, size_t len) {
  auto* p = static_cast<const uint8_t*>(d); size_t have = n & 7; n += len;
  if (have) { size_t k = std::min(len, 8 - have); memcpy(rest + have, p, k); p += k; len -= k; if (have + k < 8) return; uint64_t v; memcpy(&v, rest, 8); a = mixIn(a, v); }
  for (; len >= 8; p += 8, len -= 8) { uint64_t v; memcpy(&v, p, 8); a = mixIn(a, v); } if (len) memcpy(rest, p, len);
}
uint64_t Hash64::get() const { uint64_t v = 0; memcpy(&v, rest, n & 7); uint64_t h = mixIn(a, v) ^ n; h ^= h >> 33; h *= 0xff51afd7ed558ccdull; h ^= h >> 33; h *= 0xc4ceb9fe1a85ec53ull; return h ^ h >> 33; }
uint64_t hashBytes(const void* p, size_t n, uint64_t seed) { Hash64 h; h.a ^= seed; h.add(p, n); return h.get(); }
uint32_t crc32(const void* d, size_t n, uint32_t crc) {
  static const auto t = [] { std::array<std::array<uint32_t, 256>, 8> a{}; for (uint32_t k = 0; k < 256; ++k) { uint32_t c = k; for (int i = 0; i < 8; ++i) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; a[0][k] = c; } for (size_t j = 1; j < 8; ++j) for (size_t k = 0; k < 256; ++k) a[j][k] = a[j - 1][k] >> 8 ^ a[0][a[j - 1][k] & 255]; return a; }();
  auto* p = static_cast<const uint8_t*>(d); crc = ~crc; for (; n >= 8; p += 8, n -= 8) { uint32_t a, b; memcpy(&a, p, 4); memcpy(&b, p + 4, 4); a ^= crc; crc = t[7][a & 255] ^ t[6][a >> 8 & 255] ^ t[5][a >> 16 & 255] ^ t[4][a >> 24] ^ t[3][b & 255] ^ t[2][b >> 8 & 255] ^ t[1][b >> 16 & 255] ^ t[0][b >> 24]; }
  while (n--) crc = crc >> 8 ^ t[0][(crc ^ *p++) & 255]; return ~crc;
}
static FILE* openAs(const std::string& p, const char* mode) {
#ifdef _WIN32
  wchar_t m[8]{}; for (int k = 0; mode[k] && k < 7; ++k) m[k] = wchar_t(mode[k]); FILE* f = _wfopen(osPath(p).c_str(), m);
#else
  std::error_code e; if (fs::is_directory(osPath(p), e)) return nullptr; FILE* f = fopen(p.c_str(), mode);
#endif
  if (f) setvbuf(f, nullptr, _IOFBF, 1 << 18); return f;
}
bool File::open(const std::string& p, std::string* err) { close(); bad_ = false; f_ = openAs(p, "rb"); if (!f_ && err) *err = fileExists(p) ? fileName(p) + " could not be opened. Another program may be using it." : fileName(p) + " could not be found."; return f_; }
bool File::create(const std::string& p, std::string* err) { close(); bad_ = false; f_ = openAs(p, "w+b"); if (!f_ && err) *err = fileName(p) + " could not be created. Check that the folder exists and is not read-only."; return f_; }
bool File::append(const std::string& p, std::string* err) { close(); bad_ = false; f_ = openAs(p, "ab"); if (!f_ && err) *err = fileName(p) + " could not be written."; return f_; }
bool File::seek(int64_t at) {
  if (!f_ || at < 0) return false;
#ifdef _WIN32
  return _fseeki64(f_, at, SEEK_SET) == 0;
#else
  return fseeko(f_, off_t(at), SEEK_SET) == 0;
#endif
}
int64_t File::tell() const {
#ifdef _WIN32
  return f_ ? _ftelli64(f_) : 0;
#else
  return f_ ? int64_t(ftello(f_)) : 0;
#endif
}
int64_t File::size() {
  if (!f_) return 0; int64_t at = tell(), n;
#ifdef _WIN32
  _fseeki64(f_, 0, SEEK_END); n = _ftelli64(f_);
#else
  fseeko(f_, 0, SEEK_END); n = int64_t(ftello(f_));
#endif
  seek(at); return n;
}
bool File::flush() {
  if (!f_ || fflush(f_)) return bad_ = true, false;
#ifdef _WIN32
  if (!FlushFileBuffers(HANDLE(_get_osfhandle(_fileno(f_))))) bad_ = true;
#else
  if (fsync(fileno(f_))) bad_ = true;
#endif
  return !bad_;
}
bool File::close() { if (f_ && fclose(f_)) bad_ = true; f_ = nullptr; return !bad_; }
bool readFile(const std::string& p, std::string& out, std::string* err, int64_t most) {
  File f; if (!f.open(p, err)) return false; int64_t n = f.size(); if (n > most) { if (err) *err = fileName(p) + " is too large to be this kind of file."; return false; }
  out.resize(size_t(std::max<int64_t>(0, n))); size_t got = f.read(out.data(), out.size()); if (ferror(f.handle())) { if (err) *err = fileName(p) + " could not be read. The disk may be damaged or unplugged."; return false; } out.resize(got); return true;
}
bool saveFile(const std::string& p, std::string_view data, std::string* err) {
  std::string tmp = p + ".new"; File f; if (!f.create(tmp, err)) return false; f.write(data); bool ok = f.flush(); ok &= f.close();
  if (!ok) { removeFile(tmp); if (err) *err = fileName(p) + " could not be written. The disk may be full."; return false; }
  if (!moveFile(tmp, p, err)) { removeFile(tmp); return false; }
#ifndef _WIN32
  if (int d = ::open(parentPath(p).empty() ? "." : parentPath(p).c_str(), O_RDONLY); d >= 0) { fsync(d); ::close(d); }
#endif
  return true;
}
static std::tm localTime(int64_t t) { std::tm r{}; time_t v = time_t(t);
#ifdef _WIN32
  localtime_s(&r, &v);
#else
  localtime_r(&v, &r);
#endif
  return r; }
int64_t nowSeconds() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
std::string nowStamp() { auto t = localTime(nowSeconds()); char b[64]; snprintf(b, sizeof b, "%04d-%02d-%02d %02d.%02d.%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec); return b; }
std::string plainTime(int64_t s) { if (s <= 0) return "unknown"; auto t = localTime(s); static const char* m[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"}; char b[64]; snprintf(b, sizeof b, "%d %s %d, %02d:%02d", t.tm_mday, m[std::clamp(t.tm_mon, 0, 11)], t.tm_year + 1900, t.tm_hour, t.tm_min); return b; }
std::string agoText(int64_t s) {
  if (s <= 0) return "unknown"; int64_t now = nowSeconds(), d = now - s; char b[64]; auto a = localTime(s), n = localTime(now);
  if (d < 0) return plainTime(s); if (d < 60) return "Just now"; if (d < 3600) { snprintf(b, sizeof b, "%d minute%s ago", int(d / 60), d < 120 ? "" : "s"); return b; }
  if (a.tm_yday == n.tm_yday && a.tm_year == n.tm_year) { snprintf(b, sizeof b, "Today, %02d:%02d", a.tm_hour, a.tm_min); return b; }
  auto y = localTime(now - 86400); if (a.tm_yday == y.tm_yday && a.tm_year == y.tm_year) { snprintf(b, sizeof b, "Yesterday, %02d:%02d", a.tm_hour, a.tm_min); return b; } return plainTime(s);
}

bool validUtf8(std::string_view s) {
  for (size_t i = 0; i < s.size();) { uint8_t c = uint8_t(s[i]); int k = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1; if (k < 0 || i + size_t(k) >= s.size() + (k == 0)) return false; for (int j = 1; j <= k; ++j) if ((uint8_t(s[i + size_t(j)]) & 0xC0) != 0x80) return false; if ((c == 0xE0 && uint8_t(s[i + 1]) < 0xA0) || (c == 0xED && uint8_t(s[i + 1]) > 0x9F) || (c == 0xF0 && uint8_t(s[i + 1]) < 0x90) || (c == 0xF4 && uint8_t(s[i + 1]) > 0x8F)) return false; i += size_t(k) + 1; }
  return true;
}
static void putUtf8(std::string& o, uint32_t c) { if (c < 0x80) o += char(c); else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); } else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); } else { o += char(0xF0 | c >> 18); o += char(0x80 | (c >> 12 & 63)); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); } }
std::string latin1ToUtf8(std::string_view s) { if (validUtf8(s)) return std::string(s); std::string o; for (char c : s) putUtf8(o, uint8_t(c)); return o; }
std::string utf16ToUtf8(const uint8_t* p, size_t n, bool be) {
  std::string o; auto at = [&](size_t i) { return uint32_t(be ? p[i] << 8 | p[i + 1] : p[i + 1] << 8 | p[i]); };
  for (size_t i = 0; i + 1 < n; i += 2) { uint32_t c = at(i); if (!c) break; if (c >= 0xD800 && c < 0xDC00 && i + 3 < n) { uint32_t l = at(i + 2); if (l >= 0xDC00 && l < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (l - 0xDC00); i += 2; } } if (c >= 0xD800 && c < 0xE000) c = 0xFFFD; putUtf8(o, c); }
  return o;
}
} // namespace daw
