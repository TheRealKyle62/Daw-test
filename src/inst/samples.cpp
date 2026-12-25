#include "inst/samples.h"
#include "dsp/common/fft.h"
#include "dsp/fx_util.h"
#include "dsp/presets.h"
#include "io/audio_file.h"
#include <condition_variable>
#include <deque>
#include <sstream>
#include <thread>
namespace daw::inst {
namespace {
std::mutex g_m; SampleHook g_hook; std::string g_folder; std::unordered_map<std::string, std::weak_ptr<const Sound>> g_sounds;
struct Worker { std::mutex m; std::condition_variable cv; std::deque<std::function<void()>> q; bool stop = false; std::thread th; ~Worker() { { std::lock_guard l(m); stop = true; } cv.notify_all(); if (th.joinable()) th.join(); }
  void add(std::function<void()> f) { { std::lock_guard l(m); q.push_back(std::move(f)); if (!th.joinable()) th = std::thread([this] { for (;;) { std::function<void()> w; { std::unique_lock k(m); cv.wait(k, [&] { return stop || !q.empty(); }); if (stop) return; w = std::move(q.front()); q.pop_front(); } w(); } }); } cv.notify_one(); } };
PcmPtr played(const std::string& s, SampleFacts* f, std::string* err) { // type/preset/key/seconds
  std::vector<std::string> a; std::stringstream ss(s); std::string x; while (std::getline(ss, x, '/')) a.push_back(x); a.resize(4); int key = a[2].empty() ? 60 : std::clamp(atoi(a[2].c_str()), 0, 127); double sec = a[3].empty() ? 3 : std::clamp(atof(a[3].c_str()), .1, 20.); auto p = ProcRegistry::get().make(a[0]);
  if (!p || p->info().kind != Kind::Instrument) { if (err) *err = "This built-in sound is not part of this version."; return nullptr; }
  for (auto& q : presetsFor(a[0])) if (q.name == a[1]) { if (!q.state.isNull()) p->loadState(q.state); for (auto& [k, v] : q.params) if (int i = p->find(k); i >= 0) p->set(i, v); }
  p->prepare(48000, 2); p->reset(); int64_t n = int64_t(sec * 48000), lat = p->latency(); std::vector<float> o(size_t(n) * 2); float l[kBlock], r[kBlock]; float* c[2] = {l, r}; auto ev = std::make_unique<EventList>(); Transport t; t.offline = true;
  for (int64_t at = -lat; at < n; at += kBlock) { std::memset(l, 0, sizeof l); std::memset(r, 0, sizeof r); ev->clear(); if (at == -lat) ev->add({0, Event::On, 0, uint8_t(key), .8f}); int64_t off = int64_t(double(n) * .7); if (at <= off && at + kBlock > off) ev->add({0, Event::Off, 0, uint8_t(key), .5f}); Block b{c, 2, kBlock, nullptr, 0, ev.get(), &t}; p->process(b); for (int i = 0; i < kBlock; ++i) if (int64_t w = at + i; w >= 0 && w < n) { float g = std::min(1.f, float(n - w) / 480); o[size_t(w) * 2] = l[i] * g; o[size_t(w) * 2 + 1] = r[i] * g; } }
  float pk = 1e-6f; for (float v : o) pk = std::max(pk, std::fabs(v)); for (float& v : o) v *= .7f / pk; if (f) f->rootKey = key; return makePcm(std::move(o), 2, 48000);
}
}
void setSampleHook(SampleHook h) { std::lock_guard l(g_m); g_hook = std::move(h); }
void setSampleFolder(const std::string& f) { std::lock_guard l(g_m); g_folder = f; }
void background(std::function<void()> w) { static Worker k; k.add(std::move(w)); }
PcmPtr readSample(const std::string& ref, SampleFacts* facts, std::string* err) {
  SampleFacts local; if (!facts) facts = &local; if (ref.empty()) { if (err) *err = "No sample has been chosen."; return nullptr; } if (ref.rfind("gen:", 0) == 0) return played(ref.substr(4), facts, err);
  SampleHook h; std::string dir; { std::lock_guard l(g_m); h = g_hook; dir = g_folder; } if (h) { std::string e; if (auto p = h(ref, *facts, &e)) return p; if (!e.empty()) { if (err) *err = e; return nullptr; } }
  if (ref.rfind("media:", 0) == 0) { if (err) *err = "That recording is no longer in the session."; return nullptr; }
  std::string path = ref; if (!dir.empty() && !fileExists(path)) path = joinPath(dir, ref); auto s = openAudio(path, err); if (!s) return nullptr; int ch = std::max(1, s->info.channels); std::vector<float> v, b(size_t(ch) * 65536);
  for (;;) { int64_t n = s->read(b.data(), 65536); if (n <= 0) break; v.insert(v.end(), b.begin(), b.begin() + long(n * ch)); if (v.size() > size_t(1) << 29) { if (err) *err = "This file is too long to use as an instrument sample."; return nullptr; } if (n < 65536) break; }
  if (v.empty()) { if (err) *err = "The file has no audio in it."; return nullptr; } facts->rootKey = s->meta.rootKey; if (!s->meta.loops.empty()) { facts->loopA = s->meta.loops[0].a; facts->loopB = s->meta.loops[0].b; } return makePcm(std::move(v), ch, s->info.rate);
}
SoundPtr makeSound(const Pcm& p, int64_t la, int64_t lb, int64_t fade) {
  auto s = std::make_shared<Sound>(); s->channels = std::clamp(p.channels, 1, 2); s->rate = p.rate; lb = std::min(lb, p.frames); bool loop = lb > la + 8 && la >= 0; s->frames = loop ? lb : p.frames; fade = loop ? std::clamp<int64_t>(fade, 0, std::min(la, lb - la)) : 0;
  constexpr int S = Sound::kSpare; int64_t extra = loop ? 2048 : 0, n = s->frames + extra;
  for (int c = 0; c < s->channels; ++c) {
    auto& v = s->p_[0][c]; v.assign(size_t(n + 2 * S), 0.f); float* x = v.data() + S; for (int64_t i = 0; i < s->frames; ++i) x[i] = fxu::finite(p.data[i * p.channels + c]);
    for (int64_t i = 0; i < fade; ++i) { float t = (float(i) + .5f) / float(fade), a = std::cos(t * 1.5707963f), b = std::sin(t * 1.5707963f), k = std::fabs(a * a + b * b); int64_t at = lb - fade + i; x[at] = (x[at] * a * a + fxu::finite(p.data[(la - fade + i) * p.channels + c]) * b * b) / k; }
    if (loop) for (int64_t i = s->frames; i < n + S; ++i) x[i] = x[i - (lb - la)];
    static const auto h = [] { std::vector<float> t(47); double sum = 0; for (int k = -23; k <= 23; ++k) { double w = .47 * dsp::sinc(.47 * k) * dsp::kaiserAt(k / 24., 8); t[size_t(k + 23)] = float(w); sum += w; } for (auto& w : t) w = float(w / sum); return t; }();
    int64_t len = n; for (int m = 1; m < Sound::kMips; ++m) { auto& from = s->p_[m - 1][c]; auto& to = s->p_[m][c]; int64_t half = (len + 1) / 2; to.assign(size_t(half + 2 * S), 0.f); for (int64_t i = -16; i < half + 24; ++i) { float a = 0; for (int k = 0; k < 47; ++k) { int64_t q = 2 * i + k - 23 + S; if (q >= 0 && q < int64_t(from.size())) a += h[size_t(k)] * from[size_t(q)]; } to[size_t(i + S)] = a; } len = half; }
  }
  return s;
}
SoundPtr loadSound(const std::string& ref, int64_t la, int64_t lb, int64_t fade, std::string* err) {
  std::string key = ref + "|" + std::to_string(la) + "|" + std::to_string(lb) + "|" + std::to_string(fade); { std::lock_guard l(g_m); if (auto it = g_sounds.find(key); it != g_sounds.end()) if (auto s = it->second.lock()) return s; }
  SampleFacts f; auto p = readSample(ref, &f, err); if (!p) return nullptr; auto s = std::const_pointer_cast<Sound>(makeSound(*p, la, lb, fade)); s->facts = f; std::lock_guard l(g_m); std::erase_if(g_sounds, [](auto& x) { return x.second.expired(); }); g_sounds[key] = s; return s;
}
std::vector<int64_t> evenSlices(int64_t frames, int count) { std::vector<int64_t> v; count = std::max(1, count); for (int k = 0; k < count; ++k) v.push_back(frames * k / count); return v; }
std::vector<int64_t> findSlices(const Pcm& p, float sens, double shortest) {
  std::vector<int64_t> out{0}; constexpr int N = 1024, H = 128; if (p.frames < N) return out; dsp::RealFft f(N); std::vector<float> w(N), x(N), re(N / 2 + 1), im(N / 2 + 1), last(N / 2 + 1, 0.f), flux; dsp::makeWindow(dsp::Window::Hann, w.data(), N); auto mono = [&](int64_t i) { float s = 0; if (i < 0 || i >= p.frames) return s; for (int c = 0; c < p.channels; ++c) s += p.data[i * p.channels + c]; return s / float(p.channels); };
  float pk = 1e-6f; for (int64_t i = 0; i < p.frames; ++i) pk = std::max(pk, std::fabs(mono(i))); float k = 100 / pk / N * 4;
  for (int64_t t = 0; t < p.frames; t += H) { for (int i = 0; i < N; ++i) x[size_t(i)] = mono(t - N / 2 + i) * w[size_t(i)]; f.forward(x.data(), re.data(), im.data()); float s = 0; for (int b = 2; b <= N / 2; ++b) { float m = std::log1p(k * std::hypot(re[size_t(b)], im[size_t(b)])); s += std::max(0.f, m - last[size_t(b)]); last[size_t(b)] = m; } flux.push_back(t ? s / (N / 2) : 0); }
  float need = .02f + .25f * (1 - std::clamp(sens, 0.f, 1.f)) * (1 - std::clamp(sens, 0.f, 1.f)); int gap = std::max(1, int(shortest * p.rate / H)), n = int(flux.size()); int64_t prev = -int64_t(shortest * p.rate);
  for (int i = 1; i < n; ++i) {
    bool top = true; for (int j = std::max(0, i - gap / 2 - 2); j <= std::min(n - 1, i + gap / 2 + 2) && top; ++j) if (flux[size_t(j)] > flux[size_t(i)] || (j < i && flux[size_t(j)] == flux[size_t(i)])) top = false; if (!top) continue; float mean = 0; int cnt = 0; for (int j = std::max(0, i - 40); j <= std::min(n - 1, i + 20); ++j) { mean += flux[size_t(j)]; ++cnt; } if (flux[size_t(i)] < mean / float(cnt) * 1.5f + need) continue;
    int64_t c = int64_t(i) * H, best = c; float big = 0; for (int64_t q = c - N / 2; q < c + N / 2; ++q) big = std::max(big, std::fabs(mono(q))); float noise = 0; for (int64_t q = c - N; q < c - N / 2; ++q) noise = std::max(noise, std::fabs(mono(q))); float lim = std::max(big * .08f, std::min(noise * 1.4f, big * .6f)); for (int64_t q = c - N / 2; q < c + N / 2; ++q) if (std::fabs(mono(q)) > lim) { best = q; break; } // the first sample that rises out of what came before
    for (int q = 0; q < 96 && best > 0 && (mono(best) > 0) == (mono(best - 1) > 0); ++q) --best; if (best - prev >= int64_t(shortest * p.rate) && best > int64_t(shortest * p.rate * .5)) { out.push_back(best); prev = best; }
  }
  return out;
}
} // namespace daw::inst
