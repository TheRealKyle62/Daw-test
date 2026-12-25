// FLAC encoder: fixed and linear prediction, mid/side stereo, partitioned Rice coding, MD5 of the audio.
#include "io/audio_file.h"
#include "io/bytes.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <numbers>
namespace daw {
namespace {
constexpr int kBlockLen = 4096, kOrder = 12, kPrec = 14;
struct Md5 {
  uint32_t s[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476}; uint64_t n = 0; uint8_t b[64];
  void turn(const uint8_t* p) {
    static const auto K = [] { std::array<uint32_t, 64> k; for (int i = 0; i < 64; ++i) k[size_t(i)] = uint32_t(std::floor(std::fabs(std::sin(double(i + 1))) * 4294967296.0)); return k; }(); static const int R[16] = {7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21};
    uint32_t w[16], a = s[0], e = s[1], c = s[2], d = s[3]; memcpy(w, p, 64); for (int i = 0; i < 64; ++i) { uint32_t f; int g; if (i < 16) { f = (e & c) | (~e & d); g = i; } else if (i < 32) { f = (d & e) | (~d & c); g = (5 * i + 1) & 15; } else if (i < 48) { f = e ^ c ^ d; g = (3 * i + 5) & 15; } else { f = c ^ (e | ~d); g = (7 * i) & 15; } uint32_t t = d; d = c; c = e; e += std::rotl(a + f + K[size_t(i)] + w[g], R[i / 16 * 4 + i % 4]); a = t; } s[0] += a; s[1] += e; s[2] += c; s[3] += d;
  }
  void add(const uint8_t* p, size_t k) { size_t h = n & 63; n += k; if (h) { size_t m = std::min(k, 64 - h); memcpy(b + h, p, m); p += m; k -= m; if (h + m < 64) return; turn(b); } for (; k >= 64; p += 64, k -= 64) turn(p); if (k) memcpy(b, p, k); }
  std::string done() { uint64_t bits = n * 8; uint8_t z[72] = {0x80}; add(z, (n & 63) < 56 ? 56 - (n & 63) : 120 - (n & 63)); add(reinterpret_cast<uint8_t*>(&bits), 8); return {reinterpret_cast<char*>(s), 16}; }
};
struct Bits {
  std::vector<uint8_t> b; uint64_t a = 0; int n = 0;
  void put(uint64_t v, int k) { if (k > 32) { put(v >> 32, k - 32); k = 32; } v &= (uint64_t(1) << k) - 1; a = a << k | v; n += k; while (n >= 8) { n -= 8; b.push_back(uint8_t(a >> n)); } }
  void zeros(uint32_t k) { while (k > 32) { put(0, 32); k -= 32; } put(0, int(k)); } void align() { if (n) put(0, 8 - n); }
};
uint8_t crc8(const uint8_t* p, size_t n) { uint8_t c = 0; while (n--) { c ^= *p++; for (int k = 0; k < 8; ++k) c = uint8_t(c & 0x80 ? c << 1 ^ 7 : c << 1); } return c; }
uint16_t crc16(const uint8_t* p, size_t n) { static const auto t = [] { std::array<uint16_t, 256> a; for (int k = 0; k < 256; ++k) { uint16_t c = uint16_t(k << 8); for (int i = 0; i < 8; ++i) c = uint16_t(c & 0x8000 ? c << 1 ^ 0x8005 : c << 1); a[size_t(k)] = c; } return a; }(); uint16_t c = 0; while (n--) c = uint16_t(c << 8 ^ t[(c >> 8 ^ *p++) & 255]); return c; }
struct Rice { int part = 0; bool wide = false; std::array<uint8_t, 64> k{}; uint64_t bits = 0; };
struct Sub { int kind = 0, order = 0, shift = 0; int32_t q[kOrder]{}; int64_t value = 0; std::vector<int32_t> res; Rice rice; uint64_t bits = ~0ull; }; // kind: 0 constant, 1 as is, 2 fixed, 3 predicted
Rice riceFor(const std::vector<int32_t>& r, int n, int order) {
  Rice best; best.bits = ~0ull; int most = 0; while (most < 6 && !(n >> most & 1) && (n >> (most + 1)) > order) ++most; std::array<uint64_t, 64> sum{}; int parts = 1 << most, len = n >> most;
  for (int p = 0, at = order; p < parts; ++p) { uint64_t s = 0; for (int e = (p + 1) * len; at < e; ++at) s += uint32_t(r[size_t(at)] << 1 ^ r[size_t(at)] >> 31); sum[size_t(p)] = s; }
  for (int o = most; o >= 0; --o) {
    Rice c; c.part = o; uint64_t bits = 0; for (int p = 0; p < 1 << o; ++p) { uint64_t m = uint64_t((n >> o) - (p ? 0 : order)), s = sum[size_t(p)]; int k = m && s > m ? std::min(30, int(std::bit_width(s / m)) - 1) : 0; auto cost = [&](int q) { return m * uint64_t(q + 1) + (s >> q); }; while (k < 30 && cost(k + 1) < cost(k)) ++k; c.k[size_t(p)] = uint8_t(k); c.wide |= k > 14; bits += cost(k); }
    c.bits = bits + uint64_t(1 << o) * (c.wide ? 5 : 4) + 6; if (c.bits < best.bits) best = c; for (int p = 0; p < 1 << o >> 1; ++p) sum[size_t(p)] = sum[size_t(2 * p)] + sum[size_t(2 * p + 1)];
  }
  return best;
}
Sub plan(const int64_t* x, int n, int bps, const std::vector<float>& win) {
  Sub best; bool flat = true; for (int i = 1; i < n && flat; ++i) flat = x[i] == x[0]; if (flat) { best.kind = 0; best.value = x[0]; best.bits = uint64_t(bps) + 8; return best; }
  best.kind = 1; best.bits = uint64_t(n) * uint64_t(bps) + 8; auto fits = [](int64_t v) { return v > -(int64_t(1) << 30) && v < int64_t(1) << 30; };
  { uint64_t sum[5]{}; int64_t p[5]{}; for (int i = 0; i < n; ++i) { int64_t e = x[i]; for (int o = 0; o < 5; ++o) { if (i >= 4) sum[o] += uint64_t(e < 0 ? -e : e); int64_t t = p[o]; p[o] = e; e -= t; } } int o = 0; for (int k = 1; k < 5; ++k) if (sum[k] < sum[o]) o = k; o = std::min(o, n - 1);
    Sub s; s.kind = 2; s.order = o; s.res.resize(size_t(n)); bool ok = true; static const int c[5][4] = {{}, {1}, {2, -1}, {3, -3, 1}, {4, -6, 4, -1}}; for (int i = o; i < n && ok; ++i) { int64_t e = x[i]; for (int j = 0; j < o; ++j) e -= c[o][j] * x[i - 1 - j]; ok = fits(e); s.res[size_t(i)] = int32_t(e); } if (ok) { s.rice = riceFor(s.res, n, o); s.bits = s.rice.bits + uint64_t(o * bps) + 8; if (s.bits < best.bits) best = std::move(s); } }
  if (n > 4 * kOrder) {
    std::vector<double> w(static_cast<size_t>(n)); for (int i = 0; i < n; ++i) w[size_t(i)] = double(x[i]) * (size_t(n) == win.size() ? win[size_t(i)] : .5 - .5 * std::cos(2 * std::numbers::pi * i / n)); double r[kOrder + 1]; for (int j = 0; j <= kOrder; ++j) { double s = 0; for (int i = j; i < n; ++i) s += w[size_t(i)] * w[size_t(i - j)]; r[j] = s; }
    double a[kOrder + 1]{}, e = r[0] * (1 + 1e-9); a[0] = 1; double kept[kOrder + 1][kOrder + 1]; double err[kOrder + 1]; for (int i = 1; i <= kOrder && e > 0; ++i) { double k = r[i]; for (int j = 1; j < i; ++j) k += a[j] * r[i - j]; k = -k / e; double b[kOrder + 1]; memcpy(b, a, sizeof b); for (int j = 1; j < i; ++j) a[j] = b[j] + k * b[i - j]; a[i] = k; e *= 1 - k * k; memcpy(kept[i], a, sizeof a); err[i] = e; if (!(e > 0)) err[i] = 0; }
    int pick[2] = {8, kOrder}; if (e > 0 && r[0] > 0) for (int o : pick) {
      (void)err; double top = 0; for (int j = 1; j <= o; ++j) top = std::max(top, std::fabs(kept[o][j])); if (!(top > 0) || !std::isfinite(top)) continue; int ex; std::frexp(top, &ex); int sh = std::clamp(kPrec - 1 - ex, 0, 15); Sub s; s.kind = 3; s.order = o; s.shift = sh; double carry = 0; for (int j = 0; j < o; ++j) { double v = -kept[o][j + 1] * double(1 << sh) + carry; int32_t q = int32_t(std::clamp(std::floor(v + .5), -8192.0, 8191.0)); carry = std::clamp(v - q, -1.0, 1.0); s.q[j] = q; }
      s.res.resize(size_t(n)); bool ok = true; for (int i = o; i < n && ok; ++i) { int64_t p = 0; for (int j = 0; j < o; ++j) p += int64_t(s.q[j]) * x[i - 1 - j]; int64_t d = x[i] - (p >> sh); ok = fits(d); s.res[size_t(i)] = int32_t(d); } if (!ok) continue; s.rice = riceFor(s.res, n, o); s.bits = s.rice.bits + uint64_t(o * (bps + kPrec)) + 17; if (s.bits < best.bits) best = std::move(s);
    }
  }
  return best;
}
void emit(Bits& b, const Sub& s, const int64_t* x, int n, int bps) {
  static const int type[] = {0, 1, 8, 31}; b.put(uint64_t(type[s.kind] + (s.kind == 2 ? s.order : s.kind == 3 ? s.order : 0)) << 1, 8); if (s.kind == 0) { b.put(uint64_t(s.value), bps); return; } if (s.kind == 1) { for (int i = 0; i < n; ++i) b.put(uint64_t(x[i]), bps); return; }
  for (int i = 0; i < s.order; ++i) b.put(uint64_t(x[i]), bps); if (s.kind == 3) { b.put(kPrec - 1, 4); b.put(uint64_t(s.shift), 5); for (int j = 0; j < s.order; ++j) b.put(uint64_t(int64_t(s.q[j])), kPrec); }
  b.put(s.rice.wide ? 1 : 0, 2); b.put(uint64_t(s.rice.part), 4); int len = n >> s.rice.part; for (int p = 0, i = s.order; p < 1 << s.rice.part; ++p) { int k = s.rice.k[size_t(p)]; b.put(uint64_t(k), s.rice.wide ? 5 : 4); for (int e = (p + 1) * len; i < e; ++i) { uint32_t v = uint32_t(s.res[size_t(i)] << 1 ^ s.res[size_t(i)] >> 31); b.zeros(v >> k); b.put(1, 1); if (k) b.put(v, k); } }
}
class FlacWriter final : public AudioWriter {
public:
  File f; WriteSpec s; std::string part; Quantiser q; Md5 md; std::vector<int32_t> buf; int fill = 0; int64_t frames = 0; uint32_t block = 0, least = ~0u, most = 0; std::vector<float> win; std::vector<uint8_t> raw;
  explicit FlacWriter(const WriteSpec& w) : s(w), part(w.path + ".part"), q(w.bits, w.channels, w.rate, w.dither, w.seed), buf(size_t(kBlockLen * w.channels)), win(kBlockLen) { for (int i = 0; i < kBlockLen; ++i) { double t = double(std::min(i, kBlockLen - 1 - i)) / (kBlockLen / 4.0); win[size_t(i)] = float(t < 1 ? .5 - .5 * std::cos(std::numbers::pi * t) : 1); } }
  ~FlacWriter() override { if (f) { f.close(); removeFile(part); } }
  std::string streamInfo() { ByteOut o; o.be(kBlockLen, 2).be(kBlockLen, 2).be(least == ~0u ? 0 : least, 3).be(most, 3).be(uint64_t(std::llround(s.rate)) << 44 | uint64_t(s.channels - 1) << 41 | uint64_t(s.bits - 1) << 36 | (uint64_t(frames) & 0xFFFFFFFFFull), 8); Md5 m = md; o.str(m.done()); return o.s; }
  bool start(std::string* err) {
    if (!f.create(part, err)) return false; std::vector<std::pair<int, std::string>> meta; ByteOut v; v.le(3, 4).str("DAW"); auto c = vorbisComments(s.meta); v.le(c.size(), 4); for (auto& t : c) v.le(t.size(), 4).str(t); meta.push_back({4, v.s});
    if (AudioMeta m = s.meta; m.stamp >= 0 || !m.loops.empty() || !m.markers.empty() || !m.scene.empty() || !m.channelNames.empty()) { m.tags.clear(); m.ixml.clear(); meta.push_back({2, "daws" + metaToJson(m, 1, 1).dump()}); }
    if (!s.meta.picture.empty() && s.meta.picture.size() < 16000000) { ByteOut p; auto t = s.meta.pictureType.empty() ? "image/jpeg" : s.meta.pictureType; p.be(3, 4).be(t.size(), 4).str(t).be(0, 4).be(0, 16).be(s.meta.picture.size(), 4).str(s.meta.picture); meta.push_back({6, p.s}); }
    ByteOut o; o.str("fLaC").u8(0).be(34, 3).str(streamInfo()); for (size_t k = 0; k < meta.size(); ++k) o.u8(meta[k].first | (k + 1 == meta.size() ? 0x80 : 0)).be(meta[k].second.size(), 3).str(meta[k].second); if (!f.write(o.s)) { if (err) *err = "The disk is full or the file could not be written."; return false; } return true;
  }
  void encode(int n) {
    if (!n) return; const int C = s.channels, by = s.bits / 8; raw.resize(size_t(n * C * by)); for (int i = 0; i < n * C; ++i) for (int k = 0; k < by; ++k) raw[size_t(i * by + k)] = uint8_t(uint32_t(buf[size_t(i)]) >> (8 * k)); md.add(raw.data(), raw.size());
    std::vector<std::vector<int64_t>> x(size_t(C == 2 ? 4 : C), std::vector<int64_t>(size_t(n))); for (int c = 0; c < C; ++c) for (int i = 0; i < n; ++i) x[size_t(c)][size_t(i)] = buf[size_t(i * C + c)]; std::vector<Sub> sub; std::vector<int> use; int mode = C - 1;
    if (C == 2) { for (int i = 0; i < n; ++i) { int64_t l = x[0][size_t(i)], r = x[1][size_t(i)]; x[2][size_t(i)] = (l + r) >> 1; x[3][size_t(i)] = l - r; } }
    for (size_t c = 0; c < x.size(); ++c) sub.push_back(plan(x[c].data(), n, s.bits + (c == 3 ? 1 : 0), win)); for (int c = 0; c < C; ++c) use.push_back(c);
    if (C == 2) { uint64_t best = sub[0].bits + sub[1].bits; auto t = [&](int a, int b, int m) { if (sub[size_t(a)].bits + sub[size_t(b)].bits < best) { best = sub[size_t(a)].bits + sub[size_t(b)].bits; use = {a, b}; mode = m; } }; t(0, 3, 8); t(3, 1, 9); t(2, 3, 10); }
    Bits b; b.put(0x3FFE, 14); b.put(0, 2); b.put(n == kBlockLen ? 12 : 7, 4); int rt = int(std::llround(s.rate)); static const int known[] = {0, 88200, 176400, 192000, 8000, 16000, 22050, 24000, 32000, 44100, 48000, 96000}; int rc = 0; for (int k = 1; k < 12; ++k) if (known[k] == rt) rc = k; b.put(uint64_t(rc), 4); b.put(uint64_t(mode), 4); b.put(s.bits == 16 ? 4 : 6, 3); b.put(0, 1);
    uint32_t no = block++; if (no < 128) b.put(no, 8); else { int k = no < 0x800 ? 1 : no < 0x10000 ? 2 : no < 0x200000 ? 3 : no < 0x4000000 ? 4 : 5; b.put((0xFFu << (7 - k) & 0xFF) | (no >> (6 * k)), 8); while (k--) b.put(0x80 | (no >> (6 * k) & 63), 8); } if (n != kBlockLen) b.put(uint64_t(n - 1), 16); b.put(crc8(b.b.data(), b.b.size()), 8);
    for (int c : use) emit(b, sub[size_t(c)], x[size_t(c)].data(), n, s.bits + (C == 2 && c == 3 ? 1 : 0)); b.align(); b.put(crc16(b.b.data(), b.b.size()), 16); f.write(b.b.data(), b.b.size()); least = std::min(least, uint32_t(b.b.size())); most = std::max(most, uint32_t(b.b.size())); frames += n;
  }
  bool write(const float* x, int64_t n) override { while (n > 0) { int m = int(std::min<int64_t>(n, kBlockLen - fill)); q.run(x, m, buf.data() + fill * s.channels); fill += m; x += m * s.channels; n -= m; if (fill == kBlockLen) { encode(fill); fill = 0; } } return f.ok(); }
  bool finish(std::string* err) override { encode(fill); fill = 0; f.seek(8); f.write(streamInfo()); bool ok = f.flush(); ok &= f.close(); if (!ok) { removeFile(part); if (err) *err = "The disk is full or the file could not be written."; return false; } if (!moveFile(part, s.path, err)) { removeFile(part); return false; } return true; }
};
} // namespace
std::unique_ptr<AudioWriter> makeFlacWriter(const WriteSpec& in, std::string* err) {
  WriteSpec s = in; if (s.bits != 16) s.bits = 24; if (s.channels > 8) { if (err) *err = "FLAC holds at most 8 channels. Choose WAV instead."; return nullptr; } if (s.rate > 655350) { if (err) *err = "FLAC does not support this sample rate."; return nullptr; } auto w = std::make_unique<FlacWriter>(s); if (!w->start(err)) return nullptr; return w;
}
} // namespace daw
