#pragma once
// Tools for measuring processors.
#include "dsp/common/buffer.h"
#include "dsp/common/fft.h"
#include "dsp/processor.h"
#include "test.h"
#include <algorithm>
#include <chrono>
#include <complex>
#include <map>
#include <random>
namespace rig {
using Audio = std::vector<std::vector<float>>; // [channel][sample]
using Params = std::map<std::string, float>;
inline std::unique_ptr<daw::Processor> make(const std::string& type, const Params& p = {}, double rate = 48000, int ch = 2) { auto x = daw::ProcRegistry::get().make(type); if (!x) { printf("  no processor %s\n", type.c_str()); ++g_fails; return x; } for (auto& [k, v] : p) { int i = x->find(k); if (i < 0) { printf("  %s has no parameter %s\n", type.c_str(), k.c_str()); ++g_fails; } else x->set(i, v); } x->prepare(rate, ch); x->reset(); return x; }
struct Opt { const Audio* side = nullptr; int block = 128; unsigned random = 0; double rate = 48000; bool playing = true, offline = false; int64_t pos = 0; std::function<void(daw::Processor&, int64_t)> each; }; // random: seed for random block sizes
inline void run(daw::Processor& p, Audio& a, const Opt& o = {}) {
  std::mt19937 g(o.random); int64_t n = int64_t(a[0].size()); static daw::EventList midi; const float* sp[daw::kMaxCh]; float* cp[daw::kMaxCh]; unsigned csr = _mm_getcsr(); _mm_setcsr(csr | 0x8040);
  for (int64_t i = 0; i < n;) {
    int m = o.random ? 1 + int(g() % 128) : o.block; m = int(std::min<int64_t>(m, n - i)); if (o.each) { m = int(std::min<int64_t>(m, 128 - i % 128)); if (i % 128 == 0) o.each(p, i); } for (size_t c = 0; c < a.size(); ++c) cp[c] = a[c].data() + i;
    daw::Transport t; t.playing = o.playing; t.offline = o.offline; t.pos = o.pos + i; t.rate = o.rate; t.beat = double(t.pos) / o.rate * 2; daw::Block b{cp, int(a.size()), m, nullptr, 0, &midi, &t}; if (o.side) { for (size_t c = 0; c < o.side->size(); ++c) sp[c] = (*o.side)[c].data() + i; b.side = sp; b.sideChannels = int(o.side->size()); } midi.clear(); p.process(b); i += m;
  }
  _mm_setcsr(csr);
}
inline Audio silence(int ch, int64_t n) { return Audio(size_t(ch), std::vector<float>(size_t(n), 0.f)); }
inline Audio tone(double hz, double db, int64_t n, int ch = 2, double rate = 48000) { Audio a = silence(ch, n); double g = std::pow(10, db / 20); for (auto& c : a) for (int64_t i = 0; i < n; ++i) c[size_t(i)] = float(g * std::sin(2 * M_PI * hz * double(i) / rate)); return a; }
inline Audio noise(int64_t n, float amp = .25f, int ch = 2, unsigned seed = 1) { Audio a = silence(ch, n); std::mt19937 g(seed); std::uniform_real_distribution<float> d(-amp, amp); for (auto& c : a) for (auto& x : c) x = d(g); return a; }
inline double peak(const std::vector<float>& x, size_t from = 0, size_t to = ~size_t(0)) { double m = 0; for (size_t i = from; i < std::min(to, x.size()); ++i) m = std::max(m, double(std::fabs(x[i]))); return m; }
inline double rms(const std::vector<float>& x, size_t from = 0, size_t to = ~size_t(0)) { double s = 0; to = std::min(to, x.size()); for (size_t i = from; i < to; ++i) s += double(x[i]) * x[i]; return std::sqrt(s / double(std::max<size_t>(1, to - from))); }
inline double db(double g) { return 20 * std::log10(std::max(g, 1e-15)); }
inline double sineDb(const std::vector<float>& x, size_t from, size_t to = ~size_t(0)) { return db(rms(x, from, to) * std::sqrt(2.)); } // peak level of a steady sine
inline double diff(const Audio& a, const Audio& b, size_t from = 0) { double m = 0; for (size_t c = 0; c < a.size(); ++c) for (size_t i = from; i < a[c].size(); ++i) m = std::max(m, double(std::fabs(a[c][i] - b[c][i]))); return m; }
inline bool finite(const Audio& a, float limit = 1e9f) { for (auto& c : a) for (float x : c) if (!(std::fabs(x) < limit)) return false; return true; }
// Complex amplitude of a frequency over [from, from + n), Hann weighted (reads the peak of a sine).
inline std::complex<double> bin(const std::vector<float>& x, double hz, size_t from, size_t n, double rate = 48000) { std::complex<double> s = 0; double w = 0; for (size_t i = 0; i < n; ++i) { double h = .5 - .5 * std::cos(2 * M_PI * double(i) / double(n)); s += h * double(x[from + i]) * std::polar(1., -2 * M_PI * hz * double(i) / rate); w += h; } return s * 2. / w; }
// Magnitude in dB of the response to an impulse at sample `at`.
struct Response { std::vector<float> re, im; int n; double rate; double operator()(double hz) const { double k = hz / rate * n; int i = int(k); double f = k - i; auto m = [&](int j) { return std::hypot(double(re[size_t(j)]), double(im[size_t(j)])); }; return db(m(i) * (1 - f) + m(i + 1) * f); } };
inline Response response(const std::vector<float>& ir, double rate = 48000) { int n = 1; while (n < int(ir.size())) n *= 2; n = std::min(n, 131072); std::vector<float> x(ir); x.resize(size_t(n), 0.f); daw::dsp::RealFft f(n); Response r{std::vector<float>(size_t(n / 2 + 2)), std::vector<float>(size_t(n / 2 + 2)), n, rate}; f.forward(x.data(), r.re.data(), r.im.data()); return r; }
inline Response impulse(daw::Processor& p, int n = 65536, double rate = 48000, int ch = 2, float amp = .1f) { Audio a = silence(ch, n); for (auto& c : a) c[0] = amp; run(p, a, {.rate = rate}); for (auto& x : a[0]) x /= amp; return response(a[0], rate); }
// The sound a click makes: energy above `hz` in short frames, worst frame, in dB relative to full scale. For tones below 1 kHz.
inline double splatter(const std::vector<float>& x, double hz = 6000, double rate = 48000, size_t from = 0) { const int N = 1024; daw::dsp::RealFft f(N); std::vector<float> w(N), re(N / 2 + 1), im(N / 2 + 1); double worst = 0; for (size_t i = from; i + N <= x.size(); i += N / 2) { for (int k = 0; k < N; ++k) w[size_t(k)] = x[i + size_t(k)] * float(daw::dsp::windowAt(daw::dsp::Window::BlackmanHarris, double(k) / N)); f.forward(w.data(), re.data(), im.data()); double e = 0; for (int b = int(hz / rate * N); b <= N / 2; ++b) e += double(re[size_t(b)]) * re[size_t(b)] + double(im[size_t(b)]) * im[size_t(b)]; worst = std::max(worst, std::sqrt(e) * 2 / N); } return db(worst); }
inline double seconds(const std::function<void()>& f) { auto a = std::chrono::steady_clock::now(); f(); return std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count(); }
} // namespace rig
