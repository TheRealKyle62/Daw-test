#include "engine/pcm.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#include <memoryapi.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
namespace daw {
namespace {
struct RamPcm final : Pcm { std::vector<float> v; };
struct MapPcm final : Pcm {
  const uint8_t* base = nullptr; size_t size = 0;
#ifdef _WIN32
  HANDLE f = INVALID_HANDLE_VALUE, m = nullptr;
  ~MapPcm() override { if (base) UnmapViewOfFile(base); if (m) CloseHandle(m); if (f != INVALID_HANDLE_VALUE) CloseHandle(f); }
#else
  int fd = -1;
  ~MapPcm() override { if (base) munmap(const_cast<uint8_t*>(base), size); if (fd >= 0) close(fd); }
#endif
  void want(int64_t from, int64_t count) const override {
    from = std::max<int64_t>(0, from); count = std::min(count, frames - from); if (count <= 0) return;
    auto* p = reinterpret_cast<const uint8_t*>(data + from * channels); size_t n = size_t(count * channels) * 4;
#ifdef _WIN32
    WIN32_MEMORY_RANGE_ENTRY r{const_cast<uint8_t*>(p), n}; PrefetchVirtualMemory(GetCurrentProcess(), 1, &r, 0);
#endif
    volatile uint8_t sink = 0; for (size_t k = 0; k < n; k += 4096) sink = p[k]; (void)sink; // really resident, not only requested
  }
};
template <class T> T rd(const uint8_t* p) { T v; memcpy(&v, p, sizeof v); return v; }
} // namespace
PcmPtr makePcm(std::vector<float> v, int ch, double rate) { auto p = std::make_shared<RamPcm>(); p->v = std::move(v); p->channels = ch; p->rate = rate; p->frames = int64_t(p->v.size()) / std::max(1, ch); p->data = p->v.data(); return p; }
PcmPtr mapPcm(const std::string& path, std::string* err) {
  auto bad = [&](const char* m) { if (err) *err = m; return PcmPtr(); };
  auto p = std::make_shared<MapPcm>();
#ifdef _WIN32
  std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0)), 0); MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, w.data(), int(w.size()));
  p->f = CreateFileW(w.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
  if (p->f == INVALID_HANDLE_VALUE) return bad("The file could not be opened.");
  LARGE_INTEGER sz; if (!GetFileSizeEx(p->f, &sz) || sz.QuadPart < 44) return bad("The file is too short."); p->size = size_t(sz.QuadPart);
  p->m = CreateFileMappingW(p->f, nullptr, PAGE_READONLY, 0, 0, nullptr); if (p->m) p->base = static_cast<const uint8_t*>(MapViewOfFile(p->m, FILE_MAP_READ, 0, 0, 0));
#else
  p->fd = open(path.c_str(), O_RDONLY | O_CLOEXEC); if (p->fd < 0) return bad("The file could not be opened.");
  struct stat st; if (fstat(p->fd, &st) || st.st_size < 44) return bad("The file is too short."); p->size = size_t(st.st_size);
  void* m = mmap(nullptr, p->size, PROT_READ, MAP_SHARED, p->fd, 0); if (m != MAP_FAILED) p->base = static_cast<const uint8_t*>(m);
#endif
  if (!p->base) return bad("The file could not be mapped.");
  const uint8_t* b = p->base; bool rf = !memcmp(b, "RF64", 4); if ((!rf && memcmp(b, "RIFF", 4)) || memcmp(b + 8, "WAVE", 4)) return bad("This is not a WAV file.");
  uint64_t big = 0; size_t at = 12;
  while (at + 8 <= p->size) {
    uint64_t n = rd<uint32_t>(b + at + 4); const uint8_t* c = b + at + 8; size_t left = p->size - at - 8;
    if (!memcmp(b + at, "ds64", 4) && left >= 16) big = rd<uint64_t>(c + 8);
    else if (!memcmp(b + at, "fmt ", 4) && left >= 16) {
      int tag = rd<uint16_t>(c); if (tag == 0xFFFE && n >= 26 && left >= 26) tag = rd<uint16_t>(c + 24);
      if (tag != 3 || rd<uint16_t>(c + 14) != 32) return bad("This WAV is not 32-bit float.");
      p->channels = rd<uint16_t>(c + 2); p->rate = rd<uint32_t>(c + 4);
    } else if (!memcmp(b + at, "data", 4)) {
      if (rf && n == 0xFFFFFFFF) n = big;
      if (!p->channels) return bad("The WAV has no format block.");
      if ((at + 8) % 4) return bad("The audio is not aligned.");
      p->data = reinterpret_cast<const float*>(c); p->frames = int64_t(std::min<uint64_t>(n, left) / size_t(4 * p->channels)); return p;
    }
    at += 8 + size_t(n + (n & 1));
  }
  return bad("The WAV has no audio in it.");
}
bool writeFloatWav(const std::string& path, const float* x, int ch, int64_t frames, double rate, std::string* err) {
#ifdef _WIN32
  std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0)), 0); MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, w.data(), int(w.size())); FILE* f = _wfopen(w.c_str(), L"wb");
#else
  FILE* f = fopen(path.c_str(), "wb");
#endif
  if (!f) { if (err) *err = "The file could not be created."; return false; }
  uint64_t n = uint64_t(frames) * uint64_t(ch) * 4; bool big = n + 72 > 0xFFFFFFF0ull; uint8_t h[80]{}; // room for ds64 is always kept, so both kinds are the same length
  auto w32 = [&](int at, uint32_t v) { memcpy(h + at, &v, 4); }; auto w16 = [&](int at, uint16_t v) { memcpy(h + at, &v, 2); }; auto w64 = [&](int at, uint64_t v) { memcpy(h + at, &v, 8); };
  memcpy(h, big ? "RF64" : "RIFF", 4); w32(4, big ? 0xFFFFFFFF : uint32_t(n + 72)); memcpy(h + 8, "WAVE", 4); memcpy(h + 12, big ? "ds64" : "JUNK", 4); w32(16, 28);
  if (big) { w64(20, n + 72); w64(28, n); w64(36, uint64_t(frames)); }
  memcpy(h + 48, "fmt ", 4); w32(52, 16); w16(56, 3); w16(58, uint16_t(ch)); w32(60, uint32_t(rate)); w32(64, uint32_t(rate * ch * 4)); w16(68, uint16_t(ch * 4)); w16(70, 32); memcpy(h + 72, "data", 4); w32(76, big ? 0xFFFFFFFF : uint32_t(n));
  bool ok = fwrite(h, 1, 80, f) == 80 && fwrite(x, 4, size_t(frames * ch), f) == size_t(frames * ch); ok &= fclose(f) == 0;
  if (!ok && err) *err = "The disk is full or the file could not be written."; return ok;
}
} // namespace daw
