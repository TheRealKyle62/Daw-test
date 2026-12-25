#include "core/edit_audio.h"
#include "engine/engine.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <immintrin.h>
namespace daw {
static std::filesystem::path u8(const std::string& p) { return std::filesystem::path(reinterpret_cast<const char8_t*>(p.c_str())); }
static FILE* openFile(const std::string& p, const char* mode) {
#ifdef _WIN32
  std::wstring m(mode, mode + strlen(mode)); return _wfopen(u8(p).c_str(), m.c_str());
#else
  return fopen(p.c_str(), mode);
#endif
}
// ---- Overview
static void range(const float* x, int64_t n, int ch, float* lo, float* hi) { // lowest and highest per channel of n frames
  if (ch <= 2 && n >= 16) { // eight values at a time; stereo separates at the end
    __m256 a = _mm256_loadu_ps(x), b = a; int64_t total = n * ch, i = 8; for (; i + 8 <= total; i += 8) { __m256 v = _mm256_loadu_ps(x + i); a = _mm256_min_ps(a, v); b = _mm256_max_ps(b, v); } alignas(32) float l[8], h[8]; _mm256_store_ps(l, a); _mm256_store_ps(h, b);
    for (int c = 0; c < ch; ++c) { lo[c] = l[c]; hi[c] = h[c]; } for (int k = 0; k < 8; ++k) { lo[k % ch] = std::min(lo[k % ch], l[k]); hi[k % ch] = std::max(hi[k % ch], h[k]); } for (; i < total; ++i) { lo[i % ch] = std::min(lo[i % ch], x[i]); hi[i % ch] = std::max(hi[i % ch], x[i]); } return;
  }
  for (int c = 0; c < ch; ++c) lo[c] = hi[c] = x[c]; for (int64_t i = 1; i < n; ++i) for (int c = 0; c < ch; ++c) { float v = x[i * ch + c]; lo[c] = std::min(lo[c], v); hi[c] = std::max(hi[c], v); }
}
static constexpr float kFull = 8191; // room for peaks up to +12 dB
static int16_t pack(float v, bool up) { if (!(v == v)) return 0; v *= kFull; return int16_t(std::clamp(up ? std::ceil(v) : std::floor(v), -32767.f, 32767.f)); }
std::shared_ptr<Peaks> buildPeaks(const Pcm& p, const std::function<bool(double)>& progress) {
  auto o = std::make_shared<Peaks>(); o->channels = p.channels; o->frames = p.frames; if (p.channels < 1 || p.frames < 1) return o; int ch = p.channels; size_t bins = size_t((p.frames + Peaks::kBase - 1) / Peaks::kBase); o->levels.emplace_back(bins * size_t(ch)); std::vector<float> lo(size_t(ch), 0.f), hi(size_t(ch), 0.f);
  for (size_t k = 0; k < bins; ++k) { int64_t at = int64_t(k) * Peaks::kBase; range(p.data + at * ch, std::min<int64_t>(Peaks::kBase, p.frames - at), ch, lo.data(), hi.data()); for (int c = 0; c < ch; ++c) o->levels[0][k * size_t(ch) + size_t(c)] = {pack(lo[size_t(c)], false), pack(hi[size_t(c)], true)}; if (progress && k % 16384 == 0 && !progress(double(k) / double(bins))) return nullptr; }
  while (bins > 1) { size_t n = (bins + Peaks::kStep - 1) / Peaks::kStep; std::vector<Peaks::Bin> v(n * size_t(ch)); auto& f = o->levels.back(); for (size_t k = 0; k < n; ++k) for (size_t c = 0; c < size_t(ch); ++c) { auto b = f[k * Peaks::kStep * size_t(ch) + c]; for (size_t j = k * Peaks::kStep + 1; j < std::min(bins, (k + 1) * Peaks::kStep); ++j) { auto x = f[j * size_t(ch) + c]; b.lo = std::min(b.lo, x.lo); b.hi = std::max(b.hi, x.hi); } v[k * size_t(ch) + c] = b; } o->levels.push_back(std::move(v)); bins = n; }
  return o;
}
void Peaks::columns(const Pcm* pcm, int c, double from, double per, int n, float* lo, float* hi) const {
  int64_t size = kBase; size_t lv = 0; while (lv + 1 < levels.size() && double(size * kStep) <= per) { size *= kStep; ++lv; } bool raw = pcm && per < kBase; int c0 = std::clamp(c, 0, std::max(0, channels - 1)), c1 = c < 0 ? channels : c0 + 1; if (c < 0) c0 = 0;
  for (int k = 0; k < n; ++k) {
    int64_t a = int64_t(std::floor(from + k * per)), b = std::max(a + 1, int64_t(std::floor(from + (k + 1) * per))); a = std::max<int64_t>(0, a); b = std::min(frames, b); if (a >= b) { lo[k] = hi[k] = 0; continue; } float l = 1e9f, h = -1e9f;
    if (raw) { for (int64_t i = a; i < b; ++i) for (int q = c0; q < c1; ++q) { float v = pcm->data[i * channels + q]; l = std::min(l, v); h = std::max(h, v); } }
    else if (levels.empty()) l = h = 0; else { auto& v = levels[lv]; int64_t x = a / size, y = std::min((b + size - 1) / size, int64_t(v.size()) / channels); int il = 32767, ih = -32767; for (int64_t i = x; i < y; ++i) for (int q = c0; q < c1; ++q) { auto& bin = v[size_t(i * channels + q)]; il = std::min<int>(il, bin.lo); ih = std::max<int>(ih, bin.hi); } l = float(il) / kFull; h = float(ih) / kFull; }
    lo[k] = l; hi[k] = h;
  }
}
struct PeakHead { char magic[8] = {'D', 'A', 'W', 'P', 'E', 'A', 'K', '2'}; uint64_t stamp = 0; int64_t frames = 0; int32_t channels = 0, levels = 0; };
bool savePeaks(const Peaks& p, const std::string& path, uint64_t stamp) {
  std::string tmp = path + ".new"; FILE* f = openFile(tmp, "wb"); if (!f) return false; PeakHead h; h.stamp = stamp; h.frames = p.frames; h.channels = p.channels; h.levels = int32_t(p.levels.size()); bool ok = fwrite(&h, sizeof h, 1, f) == 1; for (auto& l : p.levels) ok = ok && fwrite(l.data(), sizeof(Peaks::Bin), l.size(), f) == l.size(); ok &= fclose(f) == 0; std::error_code ec; if (ok) std::filesystem::rename(u8(tmp), u8(path), ec); if (!ok || ec) std::filesystem::remove(u8(tmp), ec); return ok && !ec;
}
std::shared_ptr<Peaks> loadPeaks(const std::string& path, uint64_t stamp) {
  FILE* f = openFile(path, "rb"); if (!f) return nullptr; PeakHead h, want; auto o = std::make_shared<Peaks>(); bool ok = fread(&h, sizeof h, 1, f) == 1 && !memcmp(h.magic, want.magic, 8) && h.stamp == stamp && h.channels > 0 && h.channels <= 64 && h.frames > 0 && h.frames < (int64_t(1) << 40) && h.levels > 0 && h.levels < 40;
  if (ok) { std::error_code ec; auto size = std::filesystem::file_size(u8(path), ec); o->channels = h.channels; o->frames = h.frames; uint64_t bins = uint64_t((h.frames + Peaks::kBase - 1) / Peaks::kBase), need = sizeof h; std::vector<uint64_t> n; for (int k = 0; k < h.levels; ++k) { n.push_back(bins * uint64_t(h.channels)); need += n.back() * sizeof(Peaks::Bin); if (bins == 1 && k + 1 < h.levels) ok = false; bins = (bins + Peaks::kStep - 1) / Peaks::kStep; } ok = ok && !ec && size == need; if (ok) for (auto x : n) { o->levels.emplace_back(size_t(x)); ok = ok && fread(o->levels.back().data(), sizeof(Peaks::Bin), size_t(x), f) == x; } }
  fclose(f); return ok ? o : nullptr;
}

// ---- Transients: a jump in brightness-weighted energy against the recent past, then a walk back to where the attack leaves the floor.
std::vector<int64_t> findTransients(const Pcm& p, int64_t from, int64_t to, float sens) {
  std::vector<int64_t> out; from = std::max<int64_t>(0, from); to = std::min(to, p.frames); const int hop = std::max(32, int(p.rate / 750)); int64_t n = (to - from) / hop; if (n < 4) return out; int ch = p.channels; std::vector<float> e(size_t(n), 0.f);
  auto mono = [&](int64_t i) { float s = 0; for (int c = 0; c < ch; ++c) s += p.data[i * ch + c]; return s / float(ch); }; float prev = from ? mono(from - 1) : 0;
  for (int64_t k = 0; k < n; ++k) { float sum = 0; for (int64_t i = from + k * hop; i < from + (k + 1) * hop; ++i) { float x = mono(i), d = x - prev; prev = x; sum += d * d + .02f * x * x; } e[size_t(k)] = std::log10(sum / float(hop) + 1e-9f); }
  float jump = 1.6f - 1.3f * std::clamp(sens, 0.f, 1.f); int64_t gap = int64_t(p.rate * .04 / hop), last = -gap; float floor0 = -7.5f;
  for (int64_t k = 0; k < n; ++k) {
    float past = -9, m = 0; int cnt = 0; for (int64_t j = std::max<int64_t>(0, k - 8); j < k; ++j) { past = std::max(past, e[size_t(j)]); m += e[size_t(j)]; ++cnt; } float ref = cnt ? .5f * past + .5f * m / float(cnt) : -9; if (e[size_t(k)] < floor0 || e[size_t(k)] - ref < jump || k - last < gap) continue; if (k < 2) continue; // a file that starts loud has nothing before it to jump from
   
    int64_t a = std::max(from, from + (k - 1) * hop), z = std::min(to, from + (k + 2) * hop); float before = 0, peak = 0; for (int64_t i = std::max(from, a - 4 * hop); i < a; ++i) before = std::max(before, std::fabs(mono(i))); for (int64_t i = a; i < z; ++i) peak = std::max(peak, std::fabs(mono(i))); float lim = std::max(peak * .12f, std::min(before * 1.2f, peak * .8f)); int64_t at = a; while (at < z && std::fabs(mono(at)) < lim) ++at;
    float s = mono(std::min(at, to - 1)); for (int q = 0; q < hop && at > a; ++q) { float x = mono(at - 1); if (x * s <= 0 || std::fabs(x) < peak * .004f) break; --at; } // back to the zero crossing before it
    if (out.empty() || at - out.back() > int64_t(p.rate * .03)) out.push_back(at); last = k;
  }
  return out;
}
std::vector<Span> soundSpans(const Pcm& p, int64_t from, int64_t to, const SilenceOpts& o) {
  std::vector<Span> v; from = std::max<int64_t>(0, from); to = std::min(to, p.frames); float g = dbToGain(o.thresholdDb); int ch = p.channels; std::vector<float> lo(size_t(ch), 0.f), hi(size_t(ch), 0.f); int64_t gap = std::max<int64_t>(1, o.minGap); auto loud = [&](int64_t i) { for (int c = 0; c < ch; ++c) if (std::fabs(p.data[i * ch + c]) >= g) return true; return false; };
  for (int64_t a = from; a < to; a += 64) { int64_t n = std::min<int64_t>(64, to - a); range(p.data + a * ch, n, ch, lo.data(), hi.data()); bool on = false; for (int c = 0; c < ch; ++c) on |= hi[size_t(c)] >= g || -lo[size_t(c)] >= g; if (!on) continue; int64_t x = a, y = a + n; while (!loud(x)) ++x; while (!loud(y - 1)) --y; if (!v.empty() && x - v.back().b < gap) v.back().b = y; else v.push_back({x, y}); }
  std::vector<Span> w; for (auto s : v) { s.a = std::max(from, s.a - o.padStart); s.b = std::min(to, s.b + o.padEnd); if (!w.empty() && s.a <= w.back().b) w.back().b = s.b; else w.push_back(s); } return w;
}
// Turns places in the file into places on the timeline, round by round for loops.
static void onTimeline(const Clip& c, const std::function<void(int64_t start, int64_t from, int64_t len)>& f) {
  if (c.loopLen <= 0) { f(c.start, c.offset, c.len); return; } int64_t p = loopPhase(c); for (int64_t a = c.start; a < c.end();) { int64_t n = std::min(c.loopLen - p, c.end() - a); f(a, c.reverse ? c.offset + c.loopLen - p - n : c.offset + p, n); a += n; p = 0; }
}
std::vector<Span> clipSound(const Session&, const MediaPool& pool, const Clip& c, const SilenceOpts& o) {
  std::vector<Span> v; auto p = pool.get(c.media); if (!p || c.midi) return v; onTimeline(c, [&](int64_t at, int64_t from, int64_t n) { auto s = soundSpans(*p, from, from + n, o); if (c.reverse) { std::reverse(s.begin(), s.end()); for (auto& x : s) { int64_t a = from + n - x.b, b = from + n - x.a; x = {a + from, b + from}; } } for (auto& x : s) { Span y{at + x.a - from, at + x.b - from}; if (!v.empty() && y.a <= v.back().b) v.back().b = std::max(v.back().b, y.b); else v.push_back(y); } }); return v;
}
std::vector<int64_t> clipTransients(const MediaPool& pool, const Clip& c, float sens) { std::vector<int64_t> v; auto p = pool.get(c.media); if (!p || c.midi) return v; onTimeline(c, [&](int64_t at, int64_t from, int64_t n) { for (int64_t t : findTransients(*p, from, from + n, sens)) v.push_back(c.reverse ? at + from + n - t : at + t - from); }); std::sort(v.begin(), v.end()); return v; }
bool stripSilence(Edit& e, const MediaPool& pool, const SilenceOpts& o, bool keepSilence, bool onlyCut) {
  bool any = false; std::set<Id> made; int64_t a0 = e.sel.a, b0 = std::max(e.sel.b, a0 + 1); std::vector<std::pair<Id, Id>> todo; for (auto& t : e.s.tracks) for (auto& c : t->clips()) if (!c.lock && !c.midi && (e.sel.clips.empty() ? e.sel.tracks.count(t->id) && c.start < b0 && c.end() > a0 : e.sel.clips.count(c.id) > 0)) todo.push_back({t->id, c.id});
  for (auto& [t, id] : todo) { auto& v = e.own(t)->clips(); size_t k = 0; while (k < v.size() && v[k].id != id) ++k; if (k == v.size()) continue; Clip c = v[k]; auto s = clipSound(e.s, pool, c, o); std::vector<Span> keep; if (onlyCut) { int64_t x = c.start; for (auto& p : s) { if (p.a > x) keep.push_back({x, p.a}); keep.push_back(p); x = p.b; } if (x < c.end()) keep.push_back({x, c.end()}); } else if (keepSilence) { int64_t x = c.start; for (auto& p : s) { if (p.a > x) keep.push_back({x, p.a}); x = p.b; } if (x < c.end()) keep.push_back({x, c.end()}); } else keep = s;
    if (keep.size() == 1 && keep[0].a <= c.start && keep[0].b >= c.end()) continue; std::vector<Clip> o2; for (auto& p : keep) { Clip x = sliceClip(e.s, c, p.a, p.b); if (x.len < 1) continue; if (!o2.empty()) x.id = e.s.newId(); made.insert(x.id); o2.push_back(x); } v.erase(v.begin() + long(k)); v.insert(v.end(), o2.begin(), o2.end()); sortClips(v); any = true; }
  if (any) selectClips(e.s, e.sel, made); else e.msg = todo.empty() ? "Select one or more audio clips first." : "Nothing to strip: no part of these clips stays under the threshold for that long."; return any;
}

// ---- Files
WavOut::~WavOut() { if (f_) fclose(f_); }
static bool header(FILE* f, int ch, double rate, int64_t frames) {
  uint64_t n = uint64_t(frames) * uint64_t(ch) * 4; bool big = n + 72 > 0xFFFFFFF0ull; uint8_t h[80]{}; auto p32 = [&](int at, uint32_t v) { memcpy(h + at, &v, 4); }; auto p16 = [&](int at, uint16_t v) { memcpy(h + at, &v, 2); }; auto p64 = [&](int at, uint64_t v) { memcpy(h + at, &v, 8); }; memcpy(h, big ? "RF64" : "RIFF", 4); p32(4, big ? ~0u : uint32_t(n + 72)); memcpy(h + 8, "WAVE", 4); memcpy(h + 12, big ? "ds64" : "JUNK", 4); p32(16, 28); if (big) { p64(20, n + 72); p64(28, n); p64(36, uint64_t(frames)); }
  memcpy(h + 48, "fmt ", 4); p32(52, 16); p16(56, 3); p16(58, uint16_t(ch)); p32(60, uint32_t(rate)); p32(64, uint32_t(rate * ch * 4)); p16(68, uint16_t(ch * 4)); p16(70, 32); memcpy(h + 72, "data", 4); p32(76, big ? ~0u : uint32_t(n)); return fseek(f, 0, SEEK_SET) == 0 && fwrite(h, 1, 80, f) == 80;
}
bool WavOut::open(const std::string& path, int ch, double rate) { ch_ = ch; rate_ = rate; n_ = 0; std::error_code ec; auto dir = u8(path).parent_path(); if (!dir.empty()) std::filesystem::create_directories(dir, ec); f_ = openFile(path, "wb"); return ok_ = f_ && header(f_, ch, rate, 0); }
bool WavOut::write(const float* x, int64_t n) { if (ok_) ok_ = fwrite(x, sizeof(float) * size_t(ch_), size_t(n), f_) == size_t(n); n_ += n; return ok_; }
bool WavOut::close() { if (!f_) return false; ok_ = ok_ && fflush(f_) == 0 && header(f_, ch_, rate_, n_); ok_ &= fclose(f_) == 0; f_ = nullptr; return ok_; }
static bool full(std::string* err) { if (err) *err = "The file could not be written. Check that the disk has space."; return false; }
bool renderRange(const Session& s, const MediaPool& pool, Id track, int64_t a, int64_t b, const std::string& path, const Progress& pr, std::string* err) {
  auto* t = s.track(track); if (!t || b <= a) { if (err) *err = "There is nothing there to render."; return false; } auto one = std::make_shared<Session>(); one->rate = s.rate; one->tempo = s.tempo; one->media = s.media; if (!s.extra["edgeFade"].isNull()) one->extra.set("edgeFade", s.extra["edgeFade"]);
  Track x; x.id = track; x.kind = TrackKind::Audio; x.channels = t->channels; x.lists[0].clips = t->clips(); one->add(std::move(x)); WavOut w; if (!w.open(path, t->channels, s.rate)) return full(err); std::vector<float> v; const int64_t piece = int64_t(s.rate * 20) / 128 * 128;
  for (int64_t p = a; p < b;) { int64_t q = std::min(b, (p / piece + 1) * piece); if (!renderSession(one, pool, {p, q, 0, t->channels, {}}, v, {}, err)) return false; if (!w.write(v.data(), q - p)) return full(err); p = q; if (pr && !pr(double(p - a) / double(b - a))) { if (err) *err = "Cancelled."; return false; } } return w.close() || full(err);
}
bool ClipFx::idle() const { return gainDb == 0 && lowCut <= 0 && highCut <= 0 && low.db == 0 && mid1.db == 0 && mid2.db == 0 && high.db == 0 && !comp && !gate; }
Json clipFxToJson(const ClipFx& f) { auto b = [](const ClipFx::Band& x) { return Json::array().push(x.hz).push(x.db).push(x.q); }; return Json::object().set("gain", f.gainDb).set("lowCut", f.lowCut).set("highCut", f.highCut).set("low", b(f.low)).set("mid1", b(f.mid1)).set("mid2", b(f.mid2)).set("high", b(f.high)).set("comp", f.comp).set("threshold", f.threshold).set("ratio", f.ratio).set("attack", f.attack).set("release", f.release).set("makeup", f.makeup).set("gate", f.gate).set("gateDb", f.gateDb); }
ClipFx clipFxFromJson(const Json& j) { ClipFx f; auto b = [&](const char* k, ClipFx::Band& x) { auto& a = j[k].arr(); if (a.size() >= 3) x = {std::clamp(a[0].f(), 20.f, 20000.f), std::clamp(a[1].f(), -24.f, 24.f), std::clamp(a[2].f(), .1f, 12.f)}; }; f.gainDb = std::clamp(j["gain"].f(), -60.f, 36.f); f.lowCut = j["lowCut"].f(); f.highCut = j["highCut"].f(); b("low", f.low); b("mid1", f.mid1); b("mid2", f.mid2); b("high", f.high); f.comp = j["comp"].b(); f.threshold = j["threshold"].f(-20); f.ratio = std::max(1.f, j["ratio"].f(3)); f.attack = std::max(.05f, j["attack"].f(10)); f.release = std::max(1.f, j["release"].f(120)); f.makeup = j["makeup"].f(); f.gate = j["gate"].b(); f.gateDb = j["gateDb"].f(-50); return f; }
namespace {
struct Biquad { // RBJ cookbook filters, double precision, transposed direct form II
  double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; double z1[kMaxCh]{}, z2[kMaxCh]{}; enum Kind { LowCut, HighCut, LowShelf, Bell, HighShelf };
  void set(Kind k, double hz, double db, double q, double rate) { double w = 2 * M_PI * std::clamp(hz, 10.0, rate * .49) / rate, c = std::cos(w), s = std::sin(w), al = s / (2 * q), A = std::pow(10, db / 40), r = 2 * std::sqrt(A) * al, a0 = 1;
    switch (k) { case LowCut: b0 = (1 + c) / 2; b1 = -(1 + c); b2 = b0; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break; case HighCut: b0 = (1 - c) / 2; b1 = 1 - c; b2 = b0; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break; case Bell: b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * c; a2 = 1 - al / A; break;
      case LowShelf: b0 = A * (A + 1 - (A - 1) * c + r); b1 = 2 * A * (A - 1 - (A + 1) * c); b2 = A * (A + 1 - (A - 1) * c - r); a0 = A + 1 + (A - 1) * c + r; a1 = -2 * (A - 1 + (A + 1) * c); a2 = A + 1 + (A - 1) * c - r; break; case HighShelf: b0 = A * (A + 1 + (A - 1) * c + r); b1 = -2 * A * (A - 1 + (A + 1) * c); b2 = A * (A + 1 + (A - 1) * c - r); a0 = A + 1 - (A - 1) * c + r; a1 = 2 * (A - 1 - (A + 1) * c); a2 = A + 1 - (A - 1) * c - r; break; } b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0; }
  void run(float* x, int n, int ch) { for (int c = 0; c < ch; ++c) { double p = z1[c], q = z2[c]; for (int i = c; i < n * ch; i += ch) { double v = x[i], y = b0 * v + p; p = b1 * v - a1 * y + q; q = b2 * v - a2 * y; x[i] = float(y); } z1[c] = p; z2[c] = q; } }
};
struct FxRun { std::vector<Biquad> f; ClipFx s; double env = 0, gate = 1; double rate, at, re; int hold = 0;
  FxRun(const ClipFx& x, double r) : s(x), rate(r), at(1 - std::exp(-1000 / (x.attack * r))), re(1 - std::exp(-1000 / (x.release * r))) { auto add = [&](Biquad::Kind k, double hz, double db, double q) { f.emplace_back(); f.back().set(k, hz, db, q, r); }; if (x.lowCut > 0) { add(Biquad::LowCut, x.lowCut, 0, .5412); add(Biquad::LowCut, x.lowCut, 0, 1.3066); } if (x.highCut > 0) { add(Biquad::HighCut, x.highCut, 0, .5412); add(Biquad::HighCut, x.highCut, 0, 1.3066); } if (x.low.db != 0) add(Biquad::LowShelf, x.low.hz, x.low.db, x.low.q); if (x.mid1.db != 0) add(Biquad::Bell, x.mid1.hz, x.mid1.db, x.mid1.q); if (x.mid2.db != 0) add(Biquad::Bell, x.mid2.hz, x.mid2.db, x.mid2.q); if (x.high.db != 0) add(Biquad::HighShelf, x.high.hz, x.high.db, x.high.q); }
  void run(float* x, int n, int ch) { for (auto& b : f) b.run(x, n, ch); float g = dbToGain(s.gainDb); double open = dbToGain(s.gateDb), gA = 1 - std::exp(-1 / (.001 * rate)), gR = 1 - std::exp(-1 / (.08 * rate));
    for (int i = 0; i < n; ++i) { double pk = 0; for (int c = 0; c < ch; ++c) pk = std::max(pk, double(std::fabs(x[i * ch + c]))); double k = g; if (s.gate) { if (pk >= open) hold = int(rate * .05); else if (hold) --hold; double want = hold ? 1 : .003; gate += (want - gate) * (want > gate ? gA : gR); k *= gate; }
      if (s.comp) { double db = 20 * std::log10(pk * g + 1e-9), over = db - s.threshold, knee = 6, red = over <= -knee / 2 ? 0 : over < knee / 2 ? (over + knee / 2) * (over + knee / 2) / (2 * knee) : over; red *= 1 - 1 / s.ratio; env += (red - env) * (red > env ? at : re); k *= std::pow(10, (s.makeup - env) / 20); } for (int c = 0; c < ch; ++c) x[i * ch + c] *= float(k); } }
};
}
bool processFile(const Pcm& in, int64_t from, int64_t to, int64_t handles, const ProcessSpec& sp, const std::string& path, int64_t& base, const Progress& pr, std::string* err) {
  from = std::clamp<int64_t>(from, 0, in.frames); to = std::clamp<int64_t>(to, from, in.frames); int64_t a = std::max<int64_t>(0, from - handles), b = std::min(in.frames, to + handles); base = a; int ch = in.channels; if (to <= from || ch < 1 || ch > kMaxCh) { if (err) *err = "This clip has no audio to work on."; return false; }
  double peak = 0; std::vector<double> dc(size_t(ch), 0.0); float gain = 1; if (sp.kind == Process::Normalise || sp.kind == Process::RemoveDc) for (int64_t i = from; i < to; ++i) for (int c = 0; c < ch; ++c) { double v = in.data[i * ch + c]; peak = std::max(peak, std::fabs(v)); dc[size_t(c)] += v; }
  for (auto& d : dc) d /= double(to - from); if (sp.kind == Process::Normalise) { if (peak < 1e-7) { if (err) *err = "This clip is silent, so there is nothing to normalise."; return false; } gain = float(double(dbToGain(sp.targetDb)) / peak); } if (sp.kind == Process::Invert) gain = -1;
  WavOut w; if (!w.open(path, ch, in.rate)) return full(err); FxRun fx(sp.fx, in.rate); std::vector<float> v; const int n = 8192;
  for (int64_t p = a; p < b;) { int m = int(std::min<int64_t>(n, b - p)); v.assign(in.data + p * ch, in.data + (p + m) * ch); switch (sp.kind) { case Process::Invert: case Process::Normalise: for (auto& x : v) x *= gain; break; case Process::RemoveDc: for (int i = 0; i < m; ++i) for (int c = 0; c < ch; ++c) v[size_t(i * ch + c)] -= float(dc[size_t(c)]); break; case Process::Effects: fx.run(v.data(), m, ch); break; case Process::Repair: for (size_t k = 0; k < sp.drawn.size(); ++k) if (int64_t i = sp.at + int64_t(k) - p; i >= 0 && i < m) { if (sp.channel >= 0) v[size_t(i * ch + std::min(sp.channel, ch - 1))] = sp.drawn[k]; else for (int c = 0; c < ch; ++c) v[size_t(i * ch + c)] = sp.drawn[k]; } break; }
    if (!w.write(v.data(), m)) return full(err); p += m; if (pr && !pr(double(p - a) / double(b - a))) { if (err) *err = "Cancelled."; return false; } } return w.close() || full(err);
}
Id addFile(Session& s, const std::string& name, const std::string& path, const Pcm& p) { auto m = std::make_shared<Media>(); m->id = s.newId(); m->name = name; m->path = path; m->channels = p.channels; m->rate = p.rate; m->frames = p.frames; s.media.push_back(m); return m->id; }
bool clipOriginal(const Clip& c, Id& media, int64_t& offset) { auto& j = c.extra["clipFx"]; if (!j.isObj()) { media = c.media; offset = c.offset; return false; } media = Id(j["src"].i()); offset = c.offset + j["base"].i(); return true; }
bool useFile(Edit& e, Id id, Id media, int64_t base, const Json& fx) {
  const Track* t; auto* c = findClip(e.s, id, &t); if (!c) { e.msg = "The clip is gone, so nothing was changed."; return false; } if (c->lock) { e.msg = "This clip is locked."; return false; } Id src; int64_t off; clipOriginal(*c, src, off);
  for (auto& x : e.own(t->id)->clips()) if (x.id == id) { if (fx.isObj()) { x.offset = off - base; x.extra.set("clipFx", Json::object().set("src", src).set("base", base).set("fx", fx)); } else { x.offset -= base; if (auto j = x.extra["clipFx"]; j.isObj()) x.extra = withoutKey(x.extra, "clipFx"); } x.media = media; } return true;
}
bool clearClipFx(Edit& e) { bool any = false; std::vector<Id> tr; for (auto& t : e.s.tracks) tr.push_back(t->id); for (Id t : tr) { std::vector<Id> ids; for (auto& c : e.s.track(t)->clips()) if (!c.lock && c.extra["clipFx"].isObj() && (e.sel.clips.empty() ? e.sel.tracks.count(t) && c.start < std::max(e.sel.b, e.sel.a + 1) && c.end() > e.sel.a : e.sel.clips.count(c.id) > 0)) ids.push_back(c.id); if (!ids.empty()) for (auto& c : e.own(t)->clips()) if (std::count(ids.begin(), ids.end(), c.id)) { Id m; int64_t o; clipOriginal(c, m, o); c.media = m; c.offset = o; c.extra = withoutKey(c.extra, "clipFx"); any = true; } } if (!any) e.msg = "These clips have no clip effects."; return any; }
bool placeRender(Edit& e, Id track, int64_t a, int64_t b, Id media, const std::string& name) { auto* t = e.s.track(track); if (!t) return false; for (auto& c : t->clips()) if (c.lock && c.start < b && c.end() > a) { e.msg = "A locked clip is in the way."; return false; } Clip c; c.id = e.s.newId(); c.name = name; c.media = media; c.start = a; c.len = b - a; auto& v = e.own(track)->clips(); clearRange(e.s, v, a, b); placeClips(e.s, v, {c}); selectClips(e.s, e.sel, {c.id}); return true; }
} // namespace daw
