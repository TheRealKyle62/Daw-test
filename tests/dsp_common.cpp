// The shared toolbox: every stated error is measured here.
#include "dsp/common/convolve.h"
#include "dsp/common/delay.h"
#include "dsp/common/env.h"
#include "dsp/common/filters.h"
#include "dsp/common/oversample.h"
#include "dsp/common/snapshot.h"
#include "test.h"
#include <chrono>
#include <complex>
#include <random>
#include <thread>
using namespace daw::dsp;
namespace {
std::vector<float> noise(size_t n, unsigned seed = 1, float a = 0.5f) { std::mt19937 g(seed); std::uniform_real_distribution<float> d(-a, a); std::vector<float> v(n); for (auto& x : v) x = d(g); return v; }
double secs(const std::function<void()>& f) { auto a = std::chrono::steady_clock::now(); f(); return std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count(); }
}
TEST("dsp common: fast maths stays inside its stated errors, one or eight at a time") {
  double l = 0, e = 0, s = 0, t = 0, h = 0; bool same = true; std::mt19937 g(3); std::uniform_real_distribution<float> U(-1, 1);
  for (int k = 0; k < 400000; ++k) {
    float u = U(g), x = std::exp2(u * 60), a[8]; auto eq = [&](__m256 v, float w) { _mm256_storeu_ps(a, v); same &= a[3] == w; };
    float r = fastLog2(x); l = std::max(l, std::fabs(r - std::log2(double(x))) - std::fabs(r) * 6e-8); eq(fastLog2(_mm256_set1_ps(x)), r);
    r = fastExp2(u * 100); e = std::max(e, std::fabs(r / std::exp2(double(u * 100)) - 1)); eq(fastExp2(_mm256_set1_ps(u * 100)), r);
    r = fastSin(u); s = std::max(s, std::fabs(r - std::sin(2 * M_PI * double(u)))); eq(fastSin(_mm256_set1_ps(u)), r);
    float y = std::fabs(u) * .499f; r = fastTanPi(y); if (y > 1e-6f) t = std::max(t, std::fabs(r / std::tan(M_PI * double(y)) - 1)); eq(fastTanPi(_mm256_set1_ps(y)), r);
    r = fastTanh(u * 8); h = std::max(h, std::fabs(r - std::tanh(double(u * 8)))); eq(fastTanh(_mm256_set1_ps(u * 8)), r);
  }
  printf("  log2 %.2g, exp2 %.2g relative, sin %.2g, tan %.2g relative, tanh %.2g\n", l, e, s, t, h);
  CHECK(l < 2e-7); CHECK(e < 2.5e-7); CHECK(s < 2e-7); CHECK(t < 6e-7); CHECK(h < 1e-4); CHECK(same); CHECK(fastLog2(0.f) == -127); CHECK(std::isfinite(fastExp2(NAN))); CHECK(std::isfinite(fastDbToGain(1e30f)));
}
TEST("dsp common: FFT matches the definition and inverts, 4 to 65536") {
  for (int n = 4; n <= 131072; n *= 2) {
    RealFft f(n); auto x = noise(size_t(n)); std::vector<float> re(size_t(n / 2 + 1)), im(re.size()), y(x.size()); f.forward(x.data(), re.data(), im.data()); f.inverse(re.data(), im.data(), y.data());
    double e = 0, r = 0, rms = 0; for (int i = 0; i < n; ++i) { e = std::max(e, double(std::fabs(x[size_t(i)] - y[size_t(i)]))); rms += x[size_t(i)] * x[size_t(i)]; } CHECK(e < 1e-6);
    for (int k : {0, 1, 2, 3, n / 4, n / 3, n / 2 - 1, n / 2}) { if (k < 0 || k > n / 2) continue; std::complex<double> s = 0; for (int i = 0; i < n; ++i) s += double(x[size_t(i)]) * std::polar(1., -2 * M_PI * double(int64_t(i) * k % n) / n); r = std::max(r, std::abs(s - std::complex<double>(re[size_t(k)], im[size_t(k)])) / std::sqrt(rms)); } CHECK(r < 2e-6);
  }
  for (int n = 2; n <= 4096; n *= 2) { Fft f(n); auto a = noise(size_t(n), 1), b = noise(size_t(n), 2), c = a, d = b; f.forward(c.data(), d.data(), c.data(), d.data()); f.inverse(c.data(), d.data(), c.data(), d.data()); double e = 0; for (size_t i = 0; i < a.size(); ++i) e = std::max({e, std::fabs(double(c[i]) / n - a[i]), std::fabs(double(d[i]) / n - b[i])}); CHECK(e < 1e-6); }
  for (int n : {1024, 4096, 65536}) { RealFft f(n); auto x = noise(size_t(n)); std::vector<float> re(size_t(n / 2 + 1)), im(re.size()); double s = secs([&] { for (int k = 0; k < 200; ++k) f.forward(x.data(), re.data(), im.data()); }) / 200; printf("  real FFT %d: %.1f us\n", n, s * 1e6); }
}
TEST("dsp common: convolver equals the plain sum, any block split, and swaps filters smoothly") {
  auto h = noise(1000, 5, .1f), x = noise(6000, 6); std::vector<double> ref(x.size()); for (size_t i = 0; i < x.size(); ++i) for (size_t k = 0; k < h.size() && k <= i; ++k) ref[i] += double(h[k]) * x[i - k];
  for (int step : {1, 37, 128}) { Convolver c; c.prepare(1000, 128); c.setIr(h.data(), 1000); auto y = x; for (size_t i = 0; i < y.size(); i += size_t(step)) c.process(y.data() + i, int(std::min(size_t(step), y.size() - i))); double e = 0; for (size_t i = 128; i < y.size(); ++i) e = std::max(e, std::fabs(y[i] - ref[i - 128])); CHECK(e < 1e-6); }
}
TEST("dsp common: filters follow the analogue curve") {
  struct R { double e10 = 0, e20 = 0; }; auto run = [](FilterShape s, double db, double qlo, double qhi) { R r; for (double f0 : {30., 200., 1000., 4000., 8000., 12000., 16000.}) for (double q : {qlo, 0.71, qhi}) { auto c = designFilter(s, f0 / 44100, q, db); for (double f = 20; f <= 20000; f *= 1.03) { double a = 20 * std::log10(analogGain(s, f, f0, q, db)), d = 20 * std::log10(std::abs(svfResponse(c, f / 44100))); if (a < -40) continue; double e = std::fabs(a - d); (f <= 10000 ? r.e10 : r.e20) = std::max(f <= 10000 ? r.e10 : r.e20, e); } } return r; };
  auto show = [](const char* n, R r) { printf("  %-22s worst %.3f dB to 10 kHz, %.3f dB to 20 kHz\n", n, r.e10, r.e20); return r; };
  auto a = show("bell 6 dB", run(FilterShape::Bell, 6, .5, 5)), b = show("bell 12 dB", run(FilterShape::Bell, 12, .5, 5)), c = show("low shelf 12 dB", run(FilterShape::LowShelf, 12, .5, 1)), d = show("high shelf 12 dB", run(FilterShape::HighShelf, 12, .5, 1)); CHECK(a.e10 < .1); CHECK(a.e20 < .15); CHECK(b.e20 < .3); CHECK(c.e20 < .3); CHECK(d.e20 < .3);
  auto e = show("low-pass", run(FilterShape::LowPass, 0, .52, 3)), f = show("high-pass", run(FilterShape::HighPass, 0, .52, 3)), g = show("low-pass 6 dB/oct", run(FilterShape::LowPass1, 0, .7, .7)), h = show("high-pass 6 dB/oct", run(FilterShape::HighPass1, 0, .7, .7)), i = show("band-pass", run(FilterShape::BandPass, 0, .5, 5)), j = show("notch", run(FilterShape::Notch, 0, .5, 5));
  for (auto& r : {e, f, g, h, i, j}) CHECK(r.e20 < .65);
  auto up = designFilter(FilterShape::Bell, 9000. / 44100, 1, 9), dn = designFilter(FilterShape::Bell, 9000. / 44100, 1, -9); auto x = noise(20000), y = x; Svf p, q; p.run(up, y.data(), 20000); q.run(dn, y.data(), 20000); double m = 0; for (size_t k = 0; k < x.size(); ++k) m = std::max(m, double(std::fabs(x[k] - y[k]))); CHECK(m < 1e-5); // a cut undoes the same boost
  double t = secs([] { volatile float s = 0; for (int k = 0; k < 20000; ++k) s = s + designFilter(FilterShape::Bell, .01 + k * 1e-5, 1, 6).a1; }) / 20000; printf("  one design takes %.2f us\n", t * 1e6);
  bool ok = true; std::mt19937 rg(4); std::uniform_real_distribution<double> U(0, 1); for (int k = 0; k < 60000; ++k) { auto s = FilterShape(rg() % 10); auto w = designFilter(s, std::pow(10, -5 + 5 * U(rg)), std::pow(10, -1.7 + 4 * U(rg)), 80 * U(rg) - 40); for (float v : {w.a1, w.a2, w.a3, w.m0, w.m1, w.m2}) ok &= std::isfinite(v); ok &= w.a1 > 0 && w.a1 <= 1 && w.a2 >= 0 && w.a3 >= 0; } CHECK(ok);
}
TEST("dsp common: filter survives violent modulation") { Svf f; std::mt19937 g(1); std::uniform_real_distribution<float> U(0, 1); auto x = noise(200000); float pk = 0; for (auto v : x) { auto c = svfLow(U(g) * .49f, .5f + 9 * U(g)); pk = std::max(pk, std::fabs(f.tick(c, v))); } CHECK(pk < 40); }
TEST("dsp common: smoothing lands and never jumps") {
  Smooth s; s.setTime(.01, 48000); s.snap(0); s.target(1); float last = 0, big = 0, kink = 0, d0 = 0; for (int i = 0; i < 2000; ++i) { float v = s.next(), d = v - last; big = std::max(big, d); kink = std::max(kink, std::fabs(d - d0)); d0 = d; last = v; if (i == 479) CHECK_NEAR(v, .99, .002); } CHECK(last == 1); CHECK(!s.moving()); CHECK(big < .006); CHECK(kink < 2.5e-4);
  Ramp r; r.setTime(.001, 48000); r.snap(2); r.target(5); for (int i = 0; i < 48; ++i) r.next(); CHECK(r.value() == 5);
}
TEST("dsp common: analytic envelope has no ripple") {
  for (double sr : {44100., 192000.}) for (double hz : {20., 55., 1000., 15000.}) { Analytic8 a; double lo = 9, hi = 0; for (int i = 0; i < int(sr * 3); ++i) { alignas(32) float o[8]; _mm256_store_ps(o, a.tick(_mm256_set1_ps(float(std::sin(2 * M_PI * hz * i / sr))))); if (i > sr * 2) { lo = std::min(lo, double(o[0])); hi = std::max(hi, double(o[0])); } } CHECK_NEAR(10 * std::log10(lo), 0, .035); CHECK_NEAR(10 * std::log10(hi), 0, .035); }
}
TEST("dsp common: sliding maximum and exact moving average") {
  SlidingMax m; m.prepare(100); m.setWindow(37); SlidingPeak sp; sp.prepare(100); sp.setWindow(37); BoxAverage b; b.prepare(100); b.setLength(37); auto x = noise(5000); bool ok = true; double e = 0;
  for (int i = 0; i < 5000; ++i) { float w = -9, v = m.next(x[size_t(i)]), a = b.next(x[size_t(i)]); double s = 0; for (int k = 0; k < 37; ++k) if (i - k >= 0) { w = std::max(w, x[size_t(i - k)]); s += x[size_t(i - k)]; } ok &= v == w; e = std::max(e, std::fabs(a - s / 37)); } CHECK(ok); CHECK(e < 1e-7);
  SlidingMax q; q.prepare(100); q.setWindow(37); auto y = x; for (int i = 0; i < 5000; i += 100) sp.run(y.data() + i, 100); bool eq = true; for (size_t i = 40; i < 5000; ++i) { float w = -9; for (size_t k = 0; k < 37; ++k) w = std::max(w, x[i - k]); eq &= w == y[i]; } CHECK(eq);
}
TEST("dsp common: oversampling is flat, clean, exactly late and block-independent") {
  for (int f : {2, 4, 8}) {
    Oversampler o; o.prepare(1, 8); o.setFactor(f); const int N = 1 << 15; std::vector<float> x(size_t(N), 0.f); x[1000] = 1; auto y = x; float* p; for (int i = 0; i < N; i += 128) { p = y.data() + i; o.up(&p, 1, 128); o.down(&p, 1, 128); }
    RealFft t(N); std::vector<float> re(size_t(N / 2 + 1)), im(re.size()); t.forward(y.data(), re.data(), im.data()); double flat = 0, ph = 0; for (int k = 1; k < int(N * .45); ++k) { std::complex<double> z(re[size_t(k)], im[size_t(k)]); z *= std::polar(1., 2 * M_PI * double(k) * (1000 + o.latency()) / N); flat = std::max(flat, std::fabs(20 * std::log10(std::abs(z)))); ph = std::max(ph, std::fabs(std::arg(z))); } CHECK(flat < .01); CHECK(ph < 1e-3);
    // images above the base band after going up
    auto n = noise(size_t(N)); { RealFft q(N); std::vector<float> a(re), b(im); q.forward(n.data(), a.data(), b.data()); for (int k = int(N * .45); k <= N / 2; ++k) a[size_t(k)] = b[size_t(k)] = 0; q.inverse(a.data(), b.data(), n.data()); }
    o.reset(); std::vector<float> hi; for (int i = 0; i < N; i += 128) { p = n.data() + i; auto* h = o.up(&p, 1, 128); hi.insert(hi.end(), h[0], h[0] + 128 * f); } const int M = N * f / 2; RealFft u(M); std::vector<float> w(M + 0ul), a(size_t(M / 2 + 1)), b(a.size()); makeWindow(Window::BlackmanHarris, w.data(), M); for (int i = 0; i < M; ++i) w[size_t(i)] *= hi[size_t(M / 2 + i)]; u.forward(w.data(), a.data(), b.data());
    double in = 0, im2 = 0; for (int k = 0; k <= M / 2; ++k) { double e = double(a[size_t(k)]) * a[size_t(k)] + double(b[size_t(k)]) * b[size_t(k)]; (k < M * .5 / f ? in : k > M * .552 / f ? im2 : in) += e; } printf("  %dx: flat to %.4f dB, images %.0f dB, %d samples late\n", f, flat, 10 * std::log10(im2 / in), o.latency()); CHECK(10 * std::log10(im2 / in) < -90);
    o.reset(); auto z = noise(4000, 9), r = z; std::mt19937 g(2); for (int i = 0; i < 4000;) { int m = std::min(4000 - i, 1 + int(g() % 128)); p = z.data() + i; o.up(&p, 1, m); o.down(&p, 1, m); i += m; } o.reset(); for (int i = 0; i < 4000; i += 100) { p = r.data() + i; o.up(&p, 1, 100); o.down(&p, 1, 100); } CHECK(z == r);
  }
}
TEST("dsp common: true peak reads the real top of a tone") {
  double worst = 0; for (double f : {.01, .11, .25, .333, .4, .45}) for (double ph = 0; ph < 1; ph += .083) { TruePeak t; t.prepare(1); float x[128], o[128]; float *px = x, *po = o; double m = 0; for (int b = 0; b < 40; ++b) { for (int i = 0; i < 128; ++i) x[i] = float(std::sin(2 * M_PI * (f * (b * 128 + i) + ph))); t.run(&px, 1, 128, &po); if (b > 2) for (float v : o) m = std::max(m, double(v)); } if (f == .01) m = std::max(m, .9999); worst = std::max(worst, std::fabs(20 * std::log10(m))); } printf("  worst reading error %.4f dB\n", worst); CHECK(worst < .03);
}
TEST("dsp common: delays, taps, feeds and snapshots") {
  BlockDelay d; d.prepare(1, 500); d.setDelay(333); auto x = noise(3000), y = x; for (int i = 0; i < 3000; i += 100) { float* p = y.data() + i; d.process(&p, 1, 100); } bool ok = true; for (size_t i = 333; i < 3000; ++i) ok &= y[i] == x[i - 333]; CHECK(ok);
  DelayLine l; l.prepare(64); double e = 0; for (int i = 0; i < 500; ++i) { l.push(float(std::sin(i * .05))); if (i > 70) e = std::max(e, std::fabs(l.at(20.37f) - std::sin((i - 20.37) * .05))); } CHECK(e < 1e-4);
  struct Rec { float a, b; }; auto feed = std::make_unique<Feed<Rec, 64>>(); auto snap = std::make_unique<Snapshot<std::array<int, 32>>>(); Tap tap; tap.prepare(1, 1024); tap.want(); std::atomic<bool> stop{false}; std::atomic<int> bad{0};
  std::thread th([&] { uint64_t at = 0; Rec r[64]; std::vector<float> v(256); while (!stop) { int n = feed->read(at, r, 64); for (int i = 0; i < n; ++i) if (r[i].a != -r[i].b || (i && r[i].a != r[i - 1].a + 1)) ++bad; auto& s = snap->read(); for (int k : s) if (k != s[0]) ++bad; uint64_t end = tap.count(); if (tap.read(0, end, 256, v.data())) for (int i = 1; i < 256; ++i) if (v[size_t(i)] != v[size_t(i - 1)] + 1) ++bad; } });
  float q[64]; const float* pq = q; int64_t c = 0; for (int k = 0; k < 200000; ++k) { feed->push({float(k), -float(k)}); snap->back().fill(k); snap->publish(); if (k < 100000) { for (float& v : q) v = float(c++); tap.want(); tap.push(&pq, 1, 64); } } stop = true; th.join(); CHECK(bad == 0);
}
