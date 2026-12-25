#include "core/midi_sync.h"
#include <algorithm>
#include <cmath>
namespace daw {
void clockBetween(const TempoMap& t, int64_t a, int64_t b, std::vector<SyncMsg>& out) { for (int64_t k = int64_t(std::floor(t.samplesToBeats(a) * 24)) - 1; ; ++k) { int64_t at = t.beatsToSamples(double(k) / 24); if (at >= b) break; if (at >= a) out.push_back({at, {0xF8}, 1}); } }
void clockStart(const TempoMap& t, int64_t at, std::vector<SyncMsg>& out) {
  if (at <= 0) { out.push_back({0, {0xFA}, 1}); return; }
  int64_t k = std::clamp<int64_t>(int64_t(std::ceil(t.samplesToBeats(at) * 4 - 1e-6)), 0, 16383); out.push_back({at, {0xF2, uint8_t(k & 127), uint8_t(k >> 7)}, 3}); out.push_back({std::max(at, t.beatsToSamples(double(k) / 4)), {0xFB}, 1});
}
MtcRate mtcRate(FrameRate f) {
  int n = f.nominal(); bool half = n > 30; FrameRate r = f; if (half) { r.den *= 2; if (r.num % 2 == 0 && r.den % 2 == 0) { r.num /= 2; r.den /= 2; } } n = r.nominal(); return {n <= 24 ? 0 : n == 25 ? 1 : f.drop ? 2 : 3, r, half ? 2 : 1};
}
static std::array<int, 4> fields(int64_t fr, FrameRate f) { int64_t day = int64_t(f.nominal()) * 86400; if (f.drop) day -= 2592 * (f.nominal() / 30); fr = (fr % day + day) % day; int h = 0, m = 0, s = 0, x = 0; auto tc = frameToTimecode(fr, f); sscanf(tc.c_str(), "%d%*[:;]%d%*[:;]%d%*[:;]%d", &h, &m, &s, &x); return {h % 24, m, s, x}; }
void mtcBetween(const Session& s, int64_t a, int64_t b, std::vector<SyncMsg>& out) {
  auto r = mtcRate(s.fps); FrameRate q = r.rate; q.num *= 4; int64_t start = s.startFrame / r.half; // quarter frames counted from sample zero
  for (int64_t k = samplesToFrame(a, s.rate, q); ; ++k) {
    int64_t at = frameToSamples(k, s.rate, q); if (at >= b) break; if (at < a) continue; int64_t f = start + (k >= 0 ? k / 4 : -((-k + 3) / 4)); int part = int(((start & 1) * 4 + k) % 8 + 8) % 8; if (part >= 4) f -= 1; // eight messages spell the frame on which the first was sent
    auto v = fields(f, r.rate); int d = 0; switch (part) { case 0: d = v[3] & 15; break; case 1: d = v[3] >> 4; break; case 2: d = v[2] & 15; break; case 3: d = v[2] >> 4; break; case 4: d = v[1] & 15; break; case 5: d = v[1] >> 4; break; case 6: d = v[0] & 15; break; default: d = v[0] >> 4 | r.code << 1; }
    out.push_back({at, {0xF1, uint8_t(part << 4 | d)}, 2});
  }
}
SyncMsg mtcFull(const Session& s, int64_t at) { auto r = mtcRate(s.fps); auto v = fields((s.startFrame + samplesToFrame(at, s.rate, s.fps)) / r.half, r.rate); return {at, {0xF0, 0x7F, 0x7F, 1, 1, uint8_t(v[0] | r.code << 5), uint8_t(v[1]), uint8_t(v[2]), uint8_t(v[3]), 0xF7}, 10}; }
FrameRate MtcReader::rate() const { static const FrameRate r[] = {{24, 1}, {25, 1}, {30000, 1001, true}, {30, 1}}; return r[code_ & 3]; }
void MtcReader::decode(int h, int m, int s, int f) { code_ = h >> 5 & 3; char b[40]; auto r = rate(); snprintf(b, sizeof b, "%02d:%02d:%02d%c%02d", h & 31, m, s, r.drop ? ';' : ':', f); int64_t x; if (timecodeToFrame(b, r, x)) { frame_ = x; got_ = true; } }
bool MtcReader::quarter(uint8_t d, double host) {
  int part = d >> 4 & 7; if (host - last_ > .2) next_ = 0; last_ = host; if (part == 0) first_ = host; else if (part != next_) { next_ = 0; return false; } q_[part] = d & 15; next_ = part + 1; if (part != 7) return false; next_ = 0;
  decode(q_[6] | (q_[7] << 4), q_[4] | q_[5] << 4, q_[2] | q_[3] << 4, q_[0] | (q_[1] & 1) << 4); host_ = first_; return got_; // the position was true when the first part was sent
}
bool MtcReader::full(const uint8_t* b, int n) { if (n < 10 || b[0] != 0xF0 || b[1] != 0x7F || b[3] != 1 || b[4] != 1) return false; decode(b[5], b[6], b[7], b[8]); next_ = 0; return got_; }
void ClockReader::pulse(double h) { if (n_ && h - at_[size_t((n_ - 1) % 97)] > .5) n_ = 0; at_[size_t(n_++ % 97)] = h; }
double ClockReader::bpm() const { int64_t k = std::min<int64_t>(n_ - 1, 96); if (k < 6) return 0; double d = at_[size_t((n_ - 1) % 97)] - at_[size_t((n_ - 1 - k) % 97)]; return d > 0 ? 60.0 * double(k) / 24 / d : 0; }
} // namespace daw
