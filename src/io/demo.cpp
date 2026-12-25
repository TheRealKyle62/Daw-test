// Everything heard here is calculated: no samples and no recordings, so there is nothing to license.
#include "io/demo.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
namespace daw {
namespace {
constexpr double kRate = 48000;
constexpr int64_t kBeat = 30000, kBar = 4 * kBeat, kStep = kBeat / 4; // 96 BPM
constexpr float kPi = 3.14159265f;
struct Stereo { std::vector<float> l, r; explicit Stereo(int64_t n) : l(size_t(n)), r(size_t(n)) {} int64_t size() const { return int64_t(l.size()); } };
struct Rand { uint32_t s = 1; uint32_t u() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; } float operator()() { return float(u() >> 8) / 8388608.f - 1; } float unit() { return float(u() >> 8) / 16777216.f; } };
double hz(double note) { return 440 * std::exp2((note - 69) / 12); }
float fall(double sec) { return float(std::exp(-1 / (sec * kRate))); } // factor a sample to fall to 1/e in this time
inline float sn(double turns) { // sine of a phase in turns, good to about 4e-6
  double u = turns - 0.25; u -= std::floor(u + 0.5); float x = float(0.25 - std::fabs(u)) * 6.28318531f, q = x * x;
  return x * (1 + q * (-1.6666667e-1f + q * (8.3333333e-3f + q * (-1.9841270e-4f + q * 2.7557319e-6f))));
}
struct Biquad {
  float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
  float operator()(float x) { float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
  static Biquad low(double f, double q = .707) { return make(f, q, 0); }
  static Biquad high(double f, double q = .707) { return make(f, q, 1); }
  static Biquad band(double f, double q) { return make(f, q, 2); }
  static Biquad make(double f, double q, int kind) {
    double w = 2 * std::numbers::pi * f / kRate, c = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al; Biquad r;
    double b0 = kind == 0 ? (1 - c) / 2 : kind == 1 ? (1 + c) / 2 : al, b1 = kind == 0 ? 1 - c : kind == 1 ? -(1 + c) : 0, b2 = kind == 2 ? -al : b0;
    r.b0 = float(b0 / a0); r.b1 = float(b1 / a0); r.b2 = float(b2 / a0); r.a1 = float(-2 * c / a0); r.a2 = float((1 - al) / a0); return r;
  }
};
void pan(float p, float& l, float& r) { float a = (p + 1) * kPi / 4; l = std::cos(a) * 1.41421356f; r = std::sin(a) * 1.41421356f; }

// A small feedback-delay room baked into the stems, so the demo has air even with every effect switched off.
void room(Stereo& x, float wet, double secs, float bright, int pre = 700) {
  static const int len[8] = {1423, 1669, 1907, 2203, 2557, 2903, 3259, 3623}; static const int apl[4] = {347, 113, 379, 127};
  std::vector<float> d[8], ap[4]; int at[8]{}, aa[4]{}; float g[8], lp[8]{};
  for (int k = 0; k < 8; ++k) { d[k].assign(size_t(len[k]), 0.f); g[k] = float(std::pow(10.0, -3.0 * len[k] / (secs * kRate))); }
  for (int k = 0; k < 4; ++k) ap[k].assign(size_t(apl[k]), 0.f);
  std::vector<float> l = x.l, r = x.r; auto diffuse = [&](int k, float v) { float& s = ap[k][size_t(aa[k])]; float o = s - .6f * v; s = v + .6f * o; if (++aa[k] == apl[k]) aa[k] = 0; return o; };
  for (int64_t n = 0; n < x.size(); ++n) {
    float il = n >= pre ? l[size_t(n - pre)] : 0, ir = n >= pre ? r[size_t(n - pre)] : 0; il = diffuse(1, diffuse(0, il)); ir = diffuse(3, diffuse(2, ir)); float o[8], s = 0;
    for (int k = 0; k < 8; ++k) { o[k] = d[k][size_t(at[k])]; lp[k] += (o[k] - lp[k]) * bright; s += lp[k]; }
    s *= .25f; for (int k = 0; k < 8; ++k) { d[k][size_t(at[k])] = g[k] * (lp[k] - s) + (k & 1 ? ir : il) * .3f; if (++at[k] == len[k]) at[k] = 0; }
    x.l[size_t(n)] += wet * (o[0] - o[2] + o[4] - o[7]); x.r[size_t(n)] += wet * (o[1] - o[3] + o[5] - o[6]);
  }
}
// Struck electric piano: a sine bent by another at the same pitch, with a short high ping.
void keys(Stereo& o, int64_t at, int64_t len, double note, float vel, float pn) {
  double f = hz(note) / kRate, p = 0; float gl, gr; pan(pn, gl, gr); float a = vel * .11f, idx = .34f * vel, body = 1, bite = 1, ping = 1, gate = 1; float fb = fall(2.6 - note * .02), fi = fall(.5), ft = fall(.05), fg = fall(.09);
  for (int64_t n = 0; at + n < o.size() && gate > 1e-3f; ++n) {
    float y = sn(p + sn(p) * idx * bite) * body + sn(p * 7) * ping * .10f * vel + sn(p * 2) * .12f * body * bite; if (n < 60) y *= float(n) / 60;
    o.l[size_t(at + n)] += y * a * gate * gl; o.r[size_t(at + n)] += y * a * gate * gr; body *= fb; bite *= fi; ping *= ft; if (n > len) gate *= fg; p += f; if (p >= 1) p -= 1;
  }
}
// Plucked string: a burst of noise going round a delay one cycle long.
void pluck(Stereo& o, int64_t at, double note, float vel, float pn, Rand& rnd) {
  double per = kRate / hz(note) - .5; int size = int(per) + 4; std::vector<float> d(size_t(size), 0.f); float lp = 0, bright = .25f + .5f * vel, gl, gr; pan(pn, gl, gr); int cyc = int(per), pick = std::max(1, cyc / 5);
  std::vector<float> ex(size_t(cyc), 0.f); for (auto& v : ex) { lp += (rnd() - lp) * bright; v = lp; }
  float last = 0, loss = float(std::pow(10.0, -3.0 / (hz(note) * 2.4)));
  int w = 0; for (int64_t n = 0; at + n < o.size() && n < int64_t(kRate * 2.2); ++n) {
    double rd = w - per; if (rd < 0) rd += size; int i = int(rd); float fr = float(rd - i), y = d[size_t(i)] * (1 - fr) + d[size_t(i + 1 < size ? i + 1 : 0)] * fr;
    float s = loss * .5f * (y + last); last = y; if (n < cyc) s += ex[size_t(n)] - (n >= pick ? ex[size_t(n - pick)] : 0) * .8f;
    d[size_t(w)] = s; if (++w == size) w = 0; float fade = n > int64_t(kRate * 1.8) ? 1 - float(n - int64_t(kRate * 1.8)) / float(kRate * .4) : 1; o.l[size_t(at + n)] += s * vel * .42f * fade * gl; o.r[size_t(at + n)] += s * vel * .42f * fade * gr;
  }
}
void bass(Stereo& o, int64_t at, int64_t len, double note, float vel) {
  double f = hz(note) / kRate, p = 0; float env = 1, tone = 1, gate = 1, fe = fall(1.6), ft = fall(.12), fg = fall(.03);
  for (int64_t n = 0; at + n < o.size() && gate > 1e-3f; ++n) { float y = sn(p) + (.22f + .5f * tone) * sn(p * 2) + .30f * tone * sn(p * 3); y = std::tanh(1.3f * y * env) * .30f * vel; if (n < 160) y *= float(n) / 160; o.l[size_t(at + n)] += y * gate; o.r[size_t(at + n)] += y * gate; env *= fe; tone *= ft; if (n > len) gate *= fg; p += f; if (p >= 1) p -= 1; }
}
// Soft mallet used to double the tune.
void bell(Stereo& o, int64_t at, double note, float vel, float pn) {
  double f = hz(note) / kRate, p = 0; float a = 1, b = 1, c = 1, fa = fall(.9), fb = fall(.25), fc = fall(.03), gl, gr; pan(pn, gl, gr);
  for (int64_t n = 0; at + n < o.size() && n < int64_t(kRate * 3); ++n) { float y = sn(p) * a + .28f * sn(p * 4) * b + .12f * sn(p * 9) * c; if (n < 40) y *= float(n) / 40; y *= vel * .13f; o.l[size_t(at + n)] += y * gl; o.r[size_t(at + n)] += y * gr; a *= fa; b *= fb; c *= fc; p += f; if (p >= 1) p -= 1; }
}
// Slow strings from sine partials. The brightness swells through the chord.
void pad(Stereo& o, int64_t at, int64_t len, const std::vector<int>& notes, Rand& rnd) {
  constexpr int kB = 256; int64_t rel = 36000, total = std::min(len + rel, o.size() - at); std::vector<float> amp(size_t(total / kB + 2));
  for (int nt : notes) for (int v = 0; v < 3; ++v) {
    float gl, gr; pan(v == 0 ? -.8f : v == 1 ? .8f : 0.f, gl, gr); double base = hz(nt + (v - 1) * .07) / kRate;
    for (int h = 1; h <= 7 && base * h < .3; ++h) {
      double f = base * h, ph = rnd.unit();
      for (size_t b = 0; b < amp.size(); ++b) { double t = double(b * kB) / kRate, x = double(b * kB) / double(len); double cut = 700 + 1500 * std::sin(std::min(1.0, x) * std::numbers::pi); double e = std::min(1.0, t / 1.1); e *= x > 1 ? std::max(0.0, 1 - double(int64_t(b * kB) - len) / double(rel)) : 1; double k = f * kRate / cut; amp[b] = float(.021 / h * e * e / (1 + k * k * k)); }
      for (int64_t b = 0; b * kB < total; ++b) { int m = int(std::min<int64_t>(kB, total - b * kB)); float a0 = amp[size_t(b)], da = (amp[size_t(b + 1)] - a0) / kB; double p0 = ph + f * double(b * kB); p0 -= std::floor(p0); float *L = o.l.data() + at + b * kB, *R = o.r.data() + at + b * kB; for (int n = 0; n < m; ++n) { float y = sn(p0 + f * n) * (a0 + da * float(n)); L[n] += y * gl; R[n] += y * gr; } }
    }
  }
}
void kick(Stereo& o, int64_t at, float vel) {
  double p = 0; float sweep = 1, env = 1, fs = fall(.028), fe = fall(.15);
  for (int64_t n = 0; at + n < o.size() && n < 26000; ++n) { float y = std::tanh(1.7f * sn(p) * env) * .62f; if (n < 90) y += .16f * (1 - float(n) / 90) * sn(double(n) * .045); y *= vel; o.l[size_t(at + n)] += y; o.r[size_t(at + n)] += y; p += (47 + 150.0 * sweep) / kRate; if (p >= 1) p -= 1; sweep *= fs; env *= fe; }
}
void snare(Stereo& o, int64_t at, float vel, Rand& rnd) {
  auto hl = Biquad::high(1400), hr = Biquad::high(1400), bl = Biquad::band(3300, .8), br = Biquad::band(3300, .8); double p = 0; float tone = 1, nz = 1, ft = fall(.055), fn = fall(.085);
  for (int64_t n = 0; at + n < o.size() && n < 24000; ++n) { float t = (sn(p) + .5f * sn(p * 1.72)) * tone * .24f, a = hl(rnd()), b = hr(rnd()); a = (a * .35f + bl(a)) * nz * .5f; b = (b * .35f + br(b)) * nz * .5f; o.l[size_t(at + n)] += (t + a) * vel; o.r[size_t(at + n)] += (t + b) * vel; p += (178 + 60 * tone) / kRate; tone *= ft; nz *= fn; }
}
void hat(Stereo& o, int64_t at, float vel, double secs, float pn, Rand& rnd, double freq = 8200) {
  auto h1 = Biquad::high(freq), h2 = Biquad::high(freq * .8); static const double m[6] = {2.0, 3.0, 4.16, 5.43, 6.79, 8.21}; double p[6]{}; float env = 1, fe = fall(secs), gl, gr; pan(pn, gl, gr);
  for (int64_t n = 0; at + n < o.size() && env > 1e-3f; ++n) { float y = rnd() * .55f; for (int k = 0; k < 6; ++k) { y += p[k] < .5 ? .11f : -.11f; p[k] += m[k] * 540 / kRate; if (p[k] >= 1) p[k] -= 1; } y = h2(h1(y)) * env * vel * .34f; o.l[size_t(at + n)] += y * gl; o.r[size_t(at + n)] += y * gr; env *= fe; }
}
void shaker(Stereo& o, int64_t at, float vel, Rand& rnd) {
  auto b = Biquad::band(6200, 1.1); for (int64_t n = 0; at + n < o.size() && n < 6000; ++n) { float t = float(n) / 6000, e = t < .25f ? t * 4 : (1 - t) * 1.3333f; float y = b(rnd()) * e * e * vel * .32f; o.l[size_t(at + n)] += y; o.r[size_t(at + n)] += y; }
}
void block(Stereo& o, int64_t at, double f, float vel) { double p = 0; float e = 1, fe = fall(.03); for (int64_t n = 0; at + n < o.size() && n < 12000; ++n) { float y = (sn(p) + .4f * sn(p * 2.41)) * e * vel * .2f; if (n < 20) y *= float(n) / 20; o.l[size_t(at + n)] += y; o.r[size_t(at + n)] += y; e *= fe; p += f / kRate; } }
Stereo rain(int64_t len, Rand& rnd) { // loops without a seam: the tail is folded over the start
  const int64_t x = 24000; Stereo a(len + x); auto h1 = Biquad::high(900), h2 = Biquad::high(900), l1 = Biquad::low(6500), l2 = Biquad::low(6500);
  for (int64_t n = 0; n < a.size(); ++n) { a.l[size_t(n)] = l1(h1(rnd())) * .030f; a.r[size_t(n)] = l2(h2(rnd())) * .030f; }
  for (int k = 0; k < 420; ++k) { int64_t at = int64_t(rnd.unit() * float(len)); double f = 1800 + 4200 * rnd.unit(), p = 0; float v = .035f * rnd.unit() * rnd.unit(), e = 1, fe = fall(.004 + .006 * rnd.unit()), gl, gr; pan(rnd() * .9f, gl, gr); for (int64_t n = 0; n < 2400 && at + n < a.size(); ++n) { float y = sn(p) * e * v; a.l[size_t(at + n)] += y * gl; a.r[size_t(at + n)] += y * gr; e *= fe; p += f * (1 + .4 * double(n) / 2400) / kRate; } }
  Stereo o(len); for (int64_t n = 0; n < len; ++n) { float w = n < x ? float(n) / float(x) : 1, in = std::sin(w * kPi / 2), out = n < x ? std::cos(w * kPi / 2) : 0; o.l[size_t(n)] = a.l[size_t(n)] * in + (n < x ? a.l[size_t(len + n)] * out : 0); o.r[size_t(n)] = a.r[size_t(n)] * in + (n < x ? a.r[size_t(len + n)] * out : 0); }
  return o;
}

struct Chord { int root; std::vector<int> notes; };
const std::vector<Chord> kVerse{{38, {54, 57, 61, 64}}, {35, {54, 57, 59, 62}}, {31, {54, 57, 59, 62}}, {33, {52, 55, 59, 62}}}; // Dmaj9, Bm7, Gmaj9, A9sus
const std::vector<Chord> kLift{{31, {55, 59, 62, 66}}, {30, {57, 61, 64, 66}}, {28, {55, 59, 62, 66}}, {33, {55, 59, 62, 66}}};   // Gmaj7, F#m7, Em9, A13sus
struct Tune { double beat, len; int note, vel; };
const std::vector<Tune> kTune{{0, 1.5, 71, 92}, {1.5, .5, 69, 78}, {2, 2, 78, 104}, {4, 1.5, 76, 96}, {5.5, .5, 73, 80}, {6, 2, 69, 88}, {8, .5, 67, 76}, {8.5, .5, 71, 82}, {9, 1, 74, 92}, {10, 1.5, 78, 104}, {11.5, .5, 76, 88}, {12, 2, 76, 94}, {14, 1, 74, 84}, {15, 1, 71, 78},
  {16, 1, 71, 90}, {17, .5, 74, 88}, {17.5, 1, 78, 100}, {18.5, 1.5, 81, 112}, {20, 1, 76, 96}, {21, 1, 73, 86}, {22, 1, 69, 80}, {23, 1, 71, 84}, {24, 1.5, 74, 94}, {25.5, .5, 76, 88}, {26, 1, 78, 102}, {27, 1, 79, 104}, {28, 1, 78, 98}, {29, 1, 76, 90}, {30, 2, 74, 86}};
} // namespace

Session makeDemoSession(MediaPool& pool) {
  Session s; s.name = "Demo"; s.rate = kRate; s.bits = 24; s.fps = {25, 1}; s.tempo = std::make_shared<TempoMap>(std::vector<TempoPoint>{{0, 96, false}}, std::vector<MeterPoint>{{0, 4, 4}}, kRate); Rand rnd{20231};
  auto put = [&](const std::string& name, const Stereo& a, bool mono = false) {
    auto m = std::make_shared<Media>(); m->id = s.newId(); m->name = name; m->channels = mono ? 1 : 2; m->rate = kRate; m->frames = a.size(); std::vector<float> v(size_t(a.size() * m->channels));
    if (mono) for (size_t n = 0; n < a.l.size(); ++n) v[n] = .5f * (a.l[n] + a.r[n]); else for (size_t n = 0; n < a.l.size(); ++n) { v[2 * n] = a.l[n]; v[2 * n + 1] = a.r[n]; }
    pool.put(m->id, makePcm(std::move(v), m->channels, kRate)); s.media.push_back(m); return m->id;
  };
  // Sounds
  Stereo beat(2 * kBar), beatB(2 * kBar), hats(kBar), perc(2 * kBar);
  for (int b = 0; b < 2; ++b) { int64_t o = b * kBar; for (auto [st, v] : {std::pair{0, 1.f}, {7, .72f}, {10, .9f}}) kick(beat, o + st * kStep, v); for (auto [st, v] : {std::pair{4, .9f}, {12, .95f}, {15, b ? .3f : .16f}}) snare(beat, o + st * kStep, v, rnd); }
  for (int b = 0; b < 2; ++b) { int64_t o = b * kBar; for (auto [st, v] : {std::pair{0, 1.f}, {3, .6f}, {6, .8f}, {10, .92f}}) kick(beatB, o + st * kStep, v); for (auto [st, v] : {std::pair{4, .95f}, {12, 1.f}, {9, .18f}, {15, .34f}}) snare(beatB, o + st * kStep, v, rnd); if (b) for (int k = 13; k < 16; ++k) snare(beatB, o + k * kStep, .3f + .15f * float(k - 13), rnd); }
  room(beat, .16f, .45, .55f, 200); room(beatB, .16f, .45, .55f, 200);
  for (int k = 0; k < 16; ++k) if (k != 14) hat(hats, k * kStep + (k & 1 ? 900 : 0), k % 4 == 2 ? .85f : k & 1 ? .32f : .55f, .028, .25f, rnd); hat(hats, 14 * kStep, .6f, .16, .25f, rnd);
  for (int k = 0; k < 32; ++k) shaker(perc, k * kStep + (k & 1 ? 700 : 0), k % 4 == 0 ? .5f : k & 1 ? .9f : .6f, rnd); for (int k : {3, 6, 14, 19, 22, 27, 30}) block(perc, k * kStep, k % 3 ? 1180 : 1570, .6f);
  auto lines = [&](const std::vector<Chord>& c, Stereo& o) { for (int b = 0; b < 4; ++b) { int64_t t = b * kBar; int r = c[size_t(b)].root; bass(o, t, kStep * 5, r, 1); bass(o, t + 6 * kStep, kStep * 3, r, .8f); bass(o, t + 10 * kStep, kStep * 3, r + (b & 1 ? 7 : 12), .8f); bass(o, t + 14 * kStep, kStep, r + (b == 3 ? 5 : 7), .7f); } };
  Stereo bassA(4 * kBar), bassB(4 * kBar); lines(kVerse, bassA); lines(kLift, bassB);
  auto chords = [&](const std::vector<Chord>& c, Stereo& o, bool busy) { for (int b = 0; b < 4; ++b) { int64_t t = b * kBar; auto& n = c[size_t(b)].notes; float p = -.35f; for (size_t k = 0; k < n.size(); ++k, p += .23f) { keys(o, t + int64_t(k) * 420, kBeat * 2, n[k], .8f, p); if (busy) { keys(o, t + 6 * kStep, kBeat, n[k], .5f, p); keys(o, t + 11 * kStep, kBeat, n[k], .62f, p); } else if (k) keys(o, t + 10 * kStep + int64_t(k) * 300, kBeat, n[k], .42f, p); } keys(o, t, kBeat * 3, c[size_t(b)].root + 12, .6f, -.3f); } };
  Stereo keysA(4 * kBar + kBeat), keysB(4 * kBar + kBeat); chords(kVerse, keysA, false); chords(kLift, keysB, true); room(keysA, .13f, 1.3, .35f); room(keysB, .13f, 1.3, .35f);
  auto arp = [&](const std::vector<Chord>& c, Stereo& o, const std::vector<int>& pat, float v) { for (int b = 0; b < 4; ++b) for (size_t k = 0; k < pat.size(); ++k) if (pat[k] >= 0) { auto& n = c[size_t(b)].notes; int i = pat[k] % int(n.size()), oc = 12 * (1 + pat[k] / int(n.size())); pluck(o, b * kBar + int64_t(k) * kBar / int64_t(pat.size()), n[size_t(i)] + oc, v * (k % 4 == 0 ? .85f : .6f), k & 1 ? .4f : -.35f, rnd); } };
  Stereo gtrA(4 * kBar + kBeat), gtrB(4 * kBar + kBeat), gtrC(4 * kBar + kBeat); arp(kVerse, gtrA, {0, 2, 1, 3, 2, 4, 3, 1}, .8f); arp(kVerse, gtrB, {0, -1, 3, 2, -1, 1, 4, -1, 3, -1, 2, 1, -1, 4, 3, -1}, .85f); arp(kLift, gtrC, {0, 1, 2, 3, 4, 3, 2, 1, 0, 1, 2, 3, 5, 4, 3, 2}, .8f); for (auto* g : {&gtrA, &gtrB, &gtrC}) room(*g, .16f, 1.6, .4f);
  Stereo padA(4 * kBar + 36000), padB(4 * kBar + 36000); for (int b = 0; b < 4; ++b) { auto v = kVerse[size_t(b)].notes; v.push_back(kVerse[size_t(b)].root + 12); pad(padA, b * kBar, kBar, v, rnd); v = kLift[size_t(b)].notes; v.push_back(kLift[size_t(b)].root + 12); pad(padB, b * kBar, kBar, v, rnd); }
  room(padA, .22f, 2.6, .3f); room(padB, .22f, 2.6, .3f);
  Stereo bells(8 * kBar + 2 * kBeat); for (auto& n : kTune) bell(bells, int64_t(n.beat * double(kBeat)), n.note, float(n.vel) / 127, n.note > 74 ? .3f : -.2f); room(bells, .25f, 2.2, .4f);
  Stereo end(4 * kBar); for (int k = 0; k < 6; ++k) keys(end, k * 2600, 3 * kBar, std::vector<int>{38, 50, 57, 61, 64, 69}[size_t(k)], .8f - .05f * float(k), -.4f + .16f * float(k)); room(end, .2f, 2.6, .35f);
  Id mBeat = put("Beat A", beat), mBeatB = put("Beat B", beatB), mHats = put("Hats", hats), mPerc = put("Shaker and blocks", perc, true), mBassA = put("Bass verse", bassA, true), mBassB = put("Bass lift", bassB, true), mKeysA = put("Keys verse", keysA), mKeysB = put("Keys lift", keysB), mGtrA = put("Guitar take 1", gtrA), mGtrB = put("Guitar take 2", gtrB), mGtrC = put("Guitar lift", gtrC), mPadA = put("Strings verse", padA), mPadB = put("Strings lift", padB), mBells = put("Mallets", bells), mEnd = put("Last chord", end), mRain = put("Rain on glass", rain(4 * kBar, rnd));

  // Tracks
  auto bar = [](double b) { return int64_t(std::llround((b - 1) * double(kBar))); }; // bars as shown, from 1
  auto clip = [&](Id m, double at, double bars, double from = 0, int64_t loop = 0) { Clip c; c.id = s.newId(); c.media = m; c.name = s.findMedia(m)->name; c.start = bar(at); c.offset = int64_t(from * double(kBar)); c.len = int64_t(bars * double(kBar)); c.loopLen = loop; return c; };
  auto track = [&](const char* name, uint32_t color, TrackKind k = TrackKind::Audio) { Track t; t.id = s.newId(); t.name = name; t.color = color; t.kind = k; return t; };
  Track master = track("Master", 0xffc9ced6, TrackKind::Master), music = track("Music Bus", 0xff7a8fd0, TrackKind::Aux), drumBus = track("Drum Bus", 0xffd0785a, TrackKind::Aux), verb = track("Room", 0xff5fae9b, TrackKind::Aux), echo = track("Echo", 0xff5fae9b, TrackKind::Aux);
  auto fx = [&](Track& t, const char* type, const char* name, std::map<std::string, float> p = {}) { Insert i; i.id = s.newId(); i.type = type; i.name = name; i.params = std::move(p); t.inserts.push_back(std::move(i)); };
  auto send = [&](Track& t, const Track& to, float db, bool pre = false) { t.sends.push_back({s.newId(), to.id, db, 0, pre, false}); return t.sends.back().id; };
  fx(verb, "reverb", "Reverb"); fx(echo, "delay", "Delay"); fx(drumBus, "buscomp", "Bus Compressor"); fx(master, "limiter", "Limiter");
  Track folder = track("Drums", 0xffd0785a, TrackKind::Folder);
  Track tBeat = track("Kick and snare", 0xffd0785a); tBeat.folder = folder.id; tBeat.out = drumBus.id; tBeat.volDb = -3;
  for (int k = 0; k < 4; ++k) tBeat.clips().push_back(clip(k == 3 ? mBeatB : mBeat, 5 + 2 * k, 2)); for (int k = 0; k < 4; ++k) tBeat.clips().push_back(clip(k & 1 ? mBeatB : mBeat, 13 + 2 * k, 2));
  Track tHats = track("Hats", 0xffd99a62); tHats.folder = folder.id; tHats.out = drumBus.id; tHats.volDb = -2; tHats.clips().push_back(clip(mHats, 5, 8, 0, kBar)); tHats.clips().push_back(clip(mHats, 13, 8, 0, kBar)); tHats.clips()[0].in = {kBar, Shape::Linear};
  Track tPerc = track("Percussion", 0xffd9b562); tPerc.channels = 1; tPerc.folder = folder.id; tPerc.out = drumBus.id; tPerc.volDb = -5; tPerc.clips().push_back(clip(mPerc, 9, 4, 0, 2 * kBar)); tPerc.clips().push_back(clip(mPerc, 13, 8, 0, 2 * kBar));
  { AutoLane l; l.target = "pan"; for (int k = 0; k <= 6; ++k) l.pts.push_back({bar(9) + k * 2 * kBar, k & 1 ? .6f : -.6f, Shape::SCurve}); tPerc.autos.push_back(l); }
  drumBus.folder = folder.id; drumBus.volDb = -1;
  Track tBass = track("Bass", 0xffb06a8a); tBass.channels = 1; tBass.volDb = -4; fx(tBass, "comp", "Compressor"); for (int k = 0; k < 2; ++k) tBass.clips().push_back(clip(mBassA, 5 + 4 * k, 4)); for (int k = 0; k < 2; ++k) tBass.clips().push_back(clip(mBassB, 13 + 4 * k, 4)); tBass.clips()[1].gain = {{0, 0, Shape::Linear}, {3 * kBar, 0, Shape::SCurve}, {4 * kBar, 2.5f, Shape::Linear}};
  Track tKeys = track("Keys", 0xff6a9fb5); tKeys.out = music.id; tKeys.volDb = -4; fx(tKeys, "eq", "EQ");
  auto overlap = [&](Track& t, Id m, double at, bool first) { Clip c = clip(m, at, 4); int64_t x = kBeat / 2; c.len += x; c.out = {x, Shape::EqualPower}; if (!first) c.in = {x, Shape::EqualPower}; t.clips().push_back(c); };
  for (int k = 0; k < 3; ++k) overlap(tKeys, mKeysA, 1 + 4 * k, !k); for (int k = 0; k < 2; ++k) overlap(tKeys, mKeysB, 13 + 4 * k, false); { Clip c = clip(mEnd, 21, 4); c.out = {2 * kBar, Shape::Log}; tKeys.clips().push_back(c); }
  Id kv = send(tKeys, verb, -15); { AutoLane l; l.target = "send:" + std::to_string(kv) + ":vol"; l.pts = {{0, -8}, {bar(4.5), -8, Shape::SCurve}, {bar(5), -18}, {bar(12.5), -18, Shape::SCurve}, {bar(13), -12}, {bar(20.5), -12, Shape::SCurve}, {bar(21), -5}}; tKeys.autos.push_back(l); }
  Track tGtr = track("Guitar", 0xff79ad74); tGtr.out = music.id; tGtr.volDb = -5; tGtr.pan = -.15f; send(tGtr, echo, -14); send(tGtr, verb, -16); tGtr.lists[0].name = "Guitar comp"; tGtr.clips().push_back(clip(mGtrA, 5, 4)); tGtr.clips().push_back(clip(mGtrB, 9, 4)); for (int k = 0; k < 2; ++k) tGtr.clips().push_back(clip(mGtrC, 13 + 4 * k, 4));
  for (int take = 0; take < 2; ++take) { Playlist p; p.name = "Guitar take " + std::to_string(take + 1); p.rating = 3 + take; for (int k = 0; k < 2; ++k) p.clips.push_back(clip(take ? mGtrB : mGtrA, 5 + 4 * k, 4)); tGtr.lists.push_back(p); }
  Track tPad = track("Strings", 0xff8f7fc4); tPad.out = music.id; tPad.volDb = -6; send(tPad, verb, -18);
  { auto lay = [&](Id m, double at, bool in, bool out) { Clip c = clip(m, at, 4); c.len += 36000; if (in) c.in = {kBar, Shape::EqualPower}; if (out) c.out = {36000, Shape::EqualPower}; else c.out = {36000, Shape::Linear}; tPad.clips().push_back(c); }; lay(mPadA, 1, true, false); lay(mPadA, 5, false, false); lay(mPadA, 9, false, false); lay(mPadB, 13, false, false); lay(mPadB, 17, false, true);
    AutoLane l; l.target = "vol"; l.show = true; l.pts = {{0, -14, Shape::SCurve}, {bar(4), -4, Shape::SCurve}, {bar(5), -10}, {bar(11), -10, Shape::SCurve}, {bar(13), -4}, {bar(20), -4, Shape::SCurve}, {bar(21.5), -12}}; tPad.autos.push_back(l); }
  Track tBell = track("Mallets", 0xff62b0a8); tBell.out = music.id; tBell.volDb = -7; send(tBell, echo, -12); send(tBell, verb, -12); tBell.clips().push_back(clip(mBells, 13, 8.5));
  Track tRain = track("Rain", 0xff8a93a3); tRain.volDb = -4; { Clip c = clip(mRain, 1, 24, 0, 4 * kBar); c.in = {2 * kBar, Shape::EqualPower}; c.out = {2 * kBar, Shape::EqualPower}; tRain.clips().push_back(c); }
  // Notes, for the instruments
  auto notes = [&](Track& t, const char* name, double at, double bars, MidiData d) { Clip c; c.id = s.newId(); c.name = name; c.start = bar(at); c.len = int64_t(bars * double(kBar)); std::stable_sort(d.notes.begin(), d.notes.end(), [](auto& a, auto& b) { return a.beat < b.beat; }); c.midi = std::make_shared<MidiData>(std::move(d)); t.clips().push_back(c); };
  Track tLead = track("Lead synth", 0xffd38bb0, TrackKind::Instrument); tLead.out = music.id; tLead.volDb = -14; fx(tLead, "synth.sub", "Synth"); send(tLead, echo, -14);
  { MidiData a, b; for (auto& n : kTune) { Note x; x.beat = n.beat < 16 ? n.beat : n.beat - 16; x.len = n.len * .95; x.pitch = uint8_t(n.note); x.vel = uint8_t(n.vel); (n.beat < 16 ? a : b).notes.push_back(x); } for (int k = 0; k <= 32; ++k) { float v = .5f - .5f * std::cos(float(k) / 32 * 2 * kPi); a.ctl.push_back({k * .5, 0, 1, 0, v * .7f}); b.ctl.push_back({k * .5, 0, 1, 0, v}); } for (int k = 0; k <= 8; ++k) b.ctl.push_back({2 + k * .0625, 1, 0, 0, -.5f + .5f * float(k) / 8}); std::stable_sort(b.ctl.begin(), b.ctl.end(), [](auto& p, auto& q) { return p.beat < q.beat; }); notes(tLead, "Lead one", 13, 4, a); notes(tLead, "Lead two", 17, 4, b); }
  Track tSoft = track("Soft chords", 0xff9b8bd3, TrackKind::Instrument); tSoft.out = music.id; tSoft.volDb = -18; fx(tSoft, "synth.sub", "Synth"); send(tSoft, verb, -12);
  for (int part = 0; part < 2; ++part) { MidiData d; for (int b = 0; b < 4; ++b) for (int n : (part ? kLift : kVerse)[size_t(b)].notes) d.notes.push_back({b * 4.0, 3.9, uint8_t(n + 12), uint8_t(62 + (n % 5) * 3)}); notes(tSoft, part ? "Chords lift" : "Chords verse", part ? 13 : 9, 4, d); if (part) notes(tSoft, "Chords lift", 17, 4, d); }
  Track tDrum = track("Drum machine", 0xffd9825f, TrackKind::Instrument); tDrum.folder = folder.id; tDrum.out = drumBus.id; tDrum.volDb = -14; fx(tDrum, "drums", "Drums");
  { MidiData d; for (int b = 0; b < 2; ++b) { for (int k = 0; k < 8; ++k) d.notes.push_back({b * 4 + k * .5 + (k & 1 ? .03 : 0), .2, 42, uint8_t(k & 1 ? 58 : 84)}); for (double t : {1., 3.}) d.notes.push_back({b * 4 + t, .25, 39, 96}); d.notes.push_back({b * 4 + 3.5, .25, 46, 74}); } Note r{7.75, .2, 38, 60}; r.prob = .5f; d.notes.push_back(r); notes(tDrum, "Claps and hats", 13, 8, d); tDrum.clips()[0].loopLen = 2 * kBar; }
  Track vca = track("Band level", 0xffb8b06a, TrackKind::Vca); for (auto* t : {&tBeat, &tHats, &tPerc, &tDrum, &tBass}) t->vca = vca.id;
  tBeat.comment = "Generated kick and snare, with a little room."; tGtr.comment = "Two takes and a comp. Try the other playlists.";
  for (auto* t : {&folder, &tBeat, &tHats, &tPerc, &tDrum, &drumBus, &tBass, &tKeys, &tGtr, &tPad, &tBell, &tLead, &tSoft, &tRain, &music, &verb, &echo, &vca, &master}) s.add(std::move(*t));
  auto mark = [&](const char* name, double at, uint32_t col, int no, double bars = 0, const char* note = "") { Marker m; m.id = s.newId(); m.name = name; m.t = bar(at); m.len = int64_t(bars * double(kBar)); m.color = col; m.number = no; m.note = note; s.markers.push_back(m); };
  mark("Intro", 1, 0xff6a9fb5, 1); mark("Groove", 5, 0xff79ad74, 2); mark("Lift", 13, 0xffd3a05b, 3); mark("Ending", 21, 0xffb06a8a, 4); mark("Fill to check", 12, 0xffd0785a, 5, 1, "Is the snare fill too loud against the guitar?");
  s.extra = Json::object().set("notes", "A minute of original music made entirely in code. Change anything you like: nothing here needs keeping.").set("demo", true);
  return s;
}
} // namespace daw
