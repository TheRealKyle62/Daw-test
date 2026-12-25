#pragma once
// Runs any processor the way the engine does, and measures what comes out.
#include "dsp/common/fft.h"
#include "dsp/fx_util.h"
#include "dsp/presets.h"
#include "engine/pcm.h"
#include "test.h"
#include <chrono>
#include <map>
#include <random>
namespace rig {
using namespace daw;
using Audio = std::vector<std::vector<float>>; // one vector per channel
struct Timed { int64_t at; Event e; };
struct Rig {
  std::string type; std::map<std::string, float> params; double rate = 48000; int ch = 2; Json state; std::vector<Timed> ev; Audio side; double bpm = 120; bool playing = true, offline = true; int64_t pos0 = 0; std::vector<int> cuts{128};
  int64_t loopA = 0, loopB = 0; std::function<void(Processor&, int64_t)> each; std::function<void(EventList&, int64_t)> seen; // each: before every block. seen: the events after the processor
  std::unique_ptr<Processor> p; int64_t done = 0, pos = 0; bool started = false; size_t cut = 0;
  explicit Rig(std::string t, std::map<std::string, float> q = {}, double r = 48000, int c = 2) : type(std::move(t)), params(std::move(q)), rate(r), ch(c) {}
  void make() { p = ProcRegistry::get().make(type); if (!p) { CHECK(!"known type"); return; } if (!state.isNull()) p->loadState(state); for (auto& [k, v] : params) { int x = p->find(k); if (x < 0) { ++g_fails; printf("  FAIL no parameter %s in %s\n", k.c_str(), type.c_str()); } else p->set(x, v); } p->prepare(rate, ch); p->reset(); done = 0; pos = pos0; started = false; }
  Rig& note(double sec, double len, int key, float vel = .8f, int c = 0) { ev.push_back({int64_t(sec * rate), {0, Event::On, uint8_t(c), uint8_t(key), vel}}); ev.push_back({int64_t((sec + len) * rate), {0, Event::Off, uint8_t(c), uint8_t(key), .5f}}); return *this; }
  Rig& event(double sec, Event e) { ev.push_back({int64_t(sec * rate), e}); return *this; }
  Audio run(Audio a) { // carries on where the last call stopped
    if (!p) make(); if (!p) return a; int64_t n = int64_t(a[0].size()); a.resize(size_t(ch), std::vector<float>(size_t(n), 0.f)); static thread_local EventList list; float* c[kMaxCh]; const float* s[kMaxCh];
    std::stable_sort(ev.begin(), ev.end(), [](auto& x, auto& y) { return x.at < y.at; });
    for (int64_t i = 0; i < n;) {
      int m = int(std::min<int64_t>(cuts[cut++ % cuts.size()], n - i)); if (loopB > 0 && playing) m = int(std::min<int64_t>(m, loopB - pos)); Transport t; t.playing = playing; t.offline = offline; t.jumped = !started && playing; started = true; t.pos = pos; t.rate = rate; t.bpm = bpm; t.beat = double(pos) / rate * bpm / 60;
      list.clear(); for (auto& e : ev) if (e.at >= done && e.at < done + m) { Event x = e.e; x.frame = int(e.at - done); list.add(x); }
      for (int q = 0; q < ch; ++q) c[q] = a[size_t(q)].data() + i; Block b{c, ch, m, nullptr, 0, &list, &t}; if (!side.empty()) { for (size_t q = 0; q < side.size(); ++q) s[q] = side[q].data() + i; b.side = s; b.sideChannels = int(side.size()); }
      if (each) each(*p, done); p->process(b); if (seen) seen(list, done); i += m; done += m; if (playing) { pos += m; if (loopB > 0 && pos >= loopB) pos = loopA; }
    }
    return a;
  }
  Audio run(double sec) { return run(Audio(size_t(ch), std::vector<float>(size_t(sec * rate), 0.f))); }
};
inline Audio stereo(std::vector<float> x) { Audio a{x, std::move(x)}; return a; }
inline std::vector<float> sine(double sec, double hz, double rate = 48000, float amp = .5f) { std::vector<float> v(size_t(sec * rate)); for (size_t i = 0; i < v.size(); ++i) v[i] = amp * float(std::sin(6.283185307179586 * hz * double(i) / rate)); return v; }
inline std::vector<float> noise(double sec, unsigned seed = 1, double rate = 48000, float amp = .25f) { std::mt19937 g(seed); std::normal_distribution<float> d(0, amp); std::vector<float> v(size_t(sec * rate)); for (auto& x : v) x = d(g); return v; }
inline std::vector<float> click(double sec, int at = 0, double rate = 48000, float amp = 1) { std::vector<float> v(size_t(sec * rate)); v[size_t(at)] = amp; return v; }
inline double db(double x) { return 20 * std::log10(std::max(x, 1e-12)); }
inline double rms(const std::vector<float>& x, size_t a = 0, size_t z = ~size_t(0)) { z = std::min(z, x.size()); double s = 0; for (size_t i = a; i < z; ++i) s += double(x[i]) * x[i]; return z > a ? std::sqrt(s / double(z - a)) : 0; }
inline double rmsDb(const std::vector<float>& x, size_t a = 0, size_t z = ~size_t(0)) { return db(rms(x, a, z)); }
inline double peak(const std::vector<float>& x, size_t a = 0, size_t z = ~size_t(0)) { z = std::min(z, x.size()); double m = 0; for (size_t i = a; i < z; ++i) m = std::max(m, double(std::fabs(x[i]))); return m; }
inline double diff(const std::vector<float>& a, const std::vector<float>& b, size_t from = 0, size_t lag = 0) { double m = 0; for (size_t i = from; i + lag < a.size() && i < b.size(); ++i) m = std::max(m, std::fabs(double(a[i + lag]) - b[i])); return m; } // a is lag samples behind b
inline double diff(const Audio& a, const Audio& b, size_t from = 0, size_t lag = 0) { double m = 0; for (size_t c = 0; c < std::min(a.size(), b.size()); ++c) m = std::max(m, diff(a[c], b[c], from, lag)); return m; }
// Level of one frequency as the peak of a sine, measured with a wide clean window.
inline double tone(const std::vector<float>& x, double hz, double rate, size_t a = 0, size_t z = ~size_t(0)) {
  z = std::min(z, x.size()); double n = double(z - a), re = 0, im = 0, ws = 0; for (size_t i = a; i < z; ++i) { double w = dsp::windowAt(dsp::Window::BlackmanHarris, (double(i - a) + .5) / n), p = 6.283185307179586 * hz * double(i - a) / rate; re += w * x[i] * std::cos(p); im += w * x[i] * std::sin(p); ws += w; } return 2 * std::sqrt(re * re + im * im) / ws;
}
struct Spectrum { std::vector<double> mag; double binHz = 0; }; // peak of a sine at each bin
inline Spectrum spectrum(const std::vector<float>& x, double rate, size_t a = 0, int n = 65536) {
  std::vector<float> w(size_t(n), 0.f), re(size_t(n / 2 + 1)), im(size_t(n / 2 + 1)); double ws = 0; int m = int(std::min<size_t>(size_t(n), x.size() - a)); for (int i = 0; i < m; ++i) { double q = dsp::windowAt(dsp::Window::BlackmanHarris, (i + .5) / m); w[size_t(i)] = float(q * x[a + size_t(i)]); ws += q; }
  dsp::RealFft f(n); f.forward(w.data(), re.data(), im.data()); Spectrum s; s.binHz = rate / n; for (size_t k = 0; k < re.size(); ++k) s.mag.push_back(2 * std::hypot(double(re[k]), double(im[k])) / ws); return s;
}
inline double loudestHz(const std::vector<float>& x, double rate, size_t a = 0, double lo = 20, double hi = 1e9, int n = 65536) { // to a small part of a bin
  auto s = spectrum(x, rate, a, n); size_t k = size_t(std::max(1., lo / s.binHz)), best = k; for (; k + 1 < s.mag.size() && double(k) * s.binHz < hi; ++k) if (s.mag[k] > s.mag[best]) best = k; double l = std::log(s.mag[best - 1] + 1e-15), c = std::log(s.mag[best] + 1e-15), r = std::log(s.mag[best + 1] + 1e-15); return (double(best) + .5 * (l - r) / (l - 2 * c + r + 1e-15)) * s.binHz;
}
// Everything that is not a multiple of f0: how loud it is compared with the loudest partial, in dB. Looks below top Hz.
inline double junkDb(const std::vector<float>& x, double f0, double rate, size_t a, double top = 20000, int n = 65536) {
  auto s = spectrum(x, rate, a, n); double best = 0, junk = 0; for (size_t k = 4; double(k) * s.binHz < top; ++k) { double h = double(k) * s.binHz / f0, off = std::fabs(h - std::round(h)) * f0 / s.binHz; if (off < 6) best = std::max(best, s.mag[k]); else junk = std::max(junk, s.mag[k]); } return db(junk / best);
}
inline bool sane(const Audio& a, double limit = 1e4) { for (auto& c : a) for (float x : c) if (!(std::fabs(x) < limit)) return false; return true; }
inline double speed(const std::function<void()>& f, double sec) { auto t = std::chrono::steady_clock::now(); f(); return sec / std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); }
inline void keep(const std::string& name, const Audio& a, double rate = 48000) { // writes a WAV to look at when DAW_KEEP names a folder
  const char* d = getenv("DAW_KEEP"); if (!d) return; std::vector<float> v(a.size() * a[0].size()); for (size_t c = 0; c < a.size(); ++c) for (size_t i = 0; i < a[c].size(); ++i) v[i * a.size() + c] = a[c][i]; writeFloatWav(std::string(d) + "/" + name + ".wav", v.data(), int(a.size()), int64_t(a[0].size()), rate);
}
} // namespace rig
