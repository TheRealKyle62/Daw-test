// Pictures for checking effect windows: "fx.shot.<type>" builds a small session with that effect, plays it into thin air and opens the window.
// Only there when the program is started with --shot or --run.
#include "ui/fx.h"
#include <windows.h>
#include <cmath>
#include <random>
namespace daw::fx {
static bool g_run = false;
static void scene(App& app, const std::string& type) {
  const double sr = 48000; const int n = int(sr) * 8; std::vector<float> x(size_t(n) * 2); std::mt19937 g(7); std::uniform_real_distribution<float> U(-1, 1); float lp = 0, body = 0;
  for (int i = 0; i < n; ++i) { // a beat with bass, chords and air
    double t = i / sr, b = std::fmod(t, .5), h = std::fmod(t, .125), sn = std::fmod(t + .5, 1.); float nz = U(g); lp += .3f * (nz - lp); body += .004f * (nz - body);
    double k = std::exp(-b * 14) * std::sin(2 * M_PI * (48 * b + 9 * (1 - std::exp(-b * 40)))) * .75, s = std::exp(-sn * 18) * (.32 * nz + .3 * std::sin(2 * M_PI * 190 * sn)), c = 0; for (double f : {110., 220., 277.2, 329.6, 440., 659.3}) c += .035 * (std::sin(2 * M_PI * f * t) + .4 * std::sin(4 * M_PI * f * t + 1) + .2 * std::sin(6 * M_PI * f * t));
    float ht = float(std::exp(-h * 60) * .12) * (nz - lp); x[size_t(i) * 2] = float(k + s + c * (1 + .3 * std::sin(t))) + ht + body; x[size_t(i) * 2 + 1] = float(k + s * .9 + c * (1 + .3 * std::cos(t * 1.3))) + .7f * ht - body;
  }
  auto s = std::make_shared<Session>(); app.pool.clear(); auto m = std::make_shared<Media>(); m->id = s->newId(); m->name = "Beat"; m->channels = 2; m->frames = n; s->media.push_back(m); app.pool.put(m->id, makePcm(std::move(x), 2, sr)); Track ma; ma.name = "Master"; ma.kind = TrackKind::Master; s->add(ma);
  Track k; k.name = "Kick"; s->add(k); Track t; t.name = "Drums"; Clip c; c.id = s->newId(); c.media = m->id; c.len = n; t.clips().push_back(c); Insert i; i.id = s->newId(); i.type = type; Id id = i.id; t.inserts.push_back(i); s->add(t); app.doc.reset(s); app.engine->setLoop(true, 0, n); app.engine->play(); g_run = true; app.settings.set("fxTarget", id); app.run("fx.open");
}
REGISTER_FEATURE(fxShots) {
  std::wstring cl = GetCommandLineW(); if (cl.find(L"--shot") == cl.npos && cl.find(L"--run") == cl.npos) return;
  for (auto* p : ProcRegistry::get().all()) { std::string t = p->type; app.add(Command{"fx.shot." + t, "Test picture: " + p->name, "", "", [&app, t] { scene(app, t); }, {}, {}}); }
  app.perFrame.push_back([&app] { if (!g_run) return; ImGui::GetIO().MousePos = {-9999, -9999}; static std::vector<float> l(4096), r(4096); float* o[] = {l.data(), r.data()}; for (int k = 0; k < 8; ++k) app.engine->process(nullptr, 0, o, 2, 4096); });
}
} // namespace daw::fx
