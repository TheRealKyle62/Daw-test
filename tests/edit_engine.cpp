// What a cut leaves behind must sound exactly like the uncut clip: loops, reversed audio and fades included.
#include "engine/engine.h"
#include "test.h"
#include <random>
using namespace daw;
namespace {
struct Cut {
  MediaPool pool; Session s; std::vector<float> src; Id med = 0, trk = 0;
  explicit Cut(int frames = 20000) {
    std::mt19937 g(3); std::uniform_real_distribution<float> d(-.25f, .25f); src.resize(size_t(frames) * 2); for (auto& x : src) x = d(g);
    auto m = std::make_shared<Media>(); med = m->id = s.newId(); m->channels = 2; m->frames = frames; s.media.push_back(m); pool.put(med, makePcm(src, 2, 48000)); trk = s.add(Track{}).id;
  }
  std::vector<float> play(std::vector<Clip> c, int64_t to) { for (auto& x : c) { x.id = s.newId(); x.media = med; } s.edit(trk)->clips() = std::move(c); std::vector<float> o; std::string e; CHECK(renderSession(std::make_shared<Session>(s), pool, {0, to, 0, 2, {}}, o, {}, &e)); return o; }
};
double diff(const std::vector<float>& a, const std::vector<float>& b) { if (a.size() != b.size()) return 99; double m = 0; for (size_t i = 0; i < a.size(); ++i) m = std::max(m, double(std::fabs(a[i] - b[i]))); return m; }
Clip clip(int64_t start, int64_t len, int64_t off) { Clip c; c.start = start; c.len = len; c.offset = off; return c; }
}
TEST("edit engine: a loop cut mid-round carries on bit for bit") {
  Cut r; for (int rev = 0; rev < 2; ++rev) { // seams inside a round, exactly on the wrap, and one sample either side of it
    Clip w = clip(500, 15000, 1200); w.loopLen = 3000; w.reverse = rev; auto whole = r.play({w}, 17000);
    std::vector<Clip> v; int64_t cuts[] = {0, 700, 3000, 6001, 8999, 15000}; for (int k = 0; k < 5; ++k) { Clip c = w; c.start = 500 + cuts[k]; c.len = cuts[k + 1] - cuts[k]; if (cuts[k] % 3000) c.extra.set("phase", cuts[k] % 3000); v.push_back(c); }
    CHECK(diff(r.play(v, 17000), whole) == 0); CHECK(std::fabs(whole[size_t(2 * (500 + 3000 + 77))] - r.src[size_t(2 * (rev ? 1200 + 2999 - 77 : 1200 + 77))]) == 0);
  }
}
TEST("edit engine: a reversed clip cut in pieces is bit for bit the same") {
  Cut r; Clip w = clip(100, 9000, 4000); w.reverse = true; auto whole = r.play({w}, 10000); std::vector<Clip> v; int64_t cuts[] = {0, 64, 4001, 9000}; for (int k = 0; k < 3; ++k) { Clip c = w; c.start = 100 + cuts[k]; c.len = cuts[k + 1] - cuts[k]; c.offset = 4000 + 9000 - cuts[k + 1]; v.push_back(c); }
  CHECK(diff(r.play(v, 10000), whole) == 0);
}
TEST("edit engine: a fade cut in two keeps its curve") {
  Cut r; for (Shape sh : {Shape::Linear, Shape::EqualPower, Shape::SCurve, Shape::Exp, Shape::Log}) {
    Clip w = clip(0, 12000, 3000); w.in = {5000, sh}; w.out = {4000, sh}; auto whole = r.play({w}, 12000); Clip a = w, b = w, c = w, d = w; // cut at 2000 (in the fade in), 5000 and 9500 (in the fade out)
    a.len = 2000; a.in.len = 2000; a.out = {}; a.extra.set("fadeIn", Json::object().set("a", 0.0).set("b", .4)); b.start = 2000; b.offset += 2000; b.len = 3000; b.in.len = 3000; b.out = {}; b.extra.set("fadeIn", Json::object().set("a", .4).set("b", 1.0));
    c.start = 5000; c.offset += 5000; c.len = 4500; c.in = {}; c.out.len = 1500; c.extra.set("fadeOut", Json::object().set("a", .625).set("b", 1.0)); d.start = 9500; d.offset += 9500; d.len = 2500; d.in = {}; d.out.len = 2500; d.extra.set("fadeOut", Json::object().set("a", 0.0).set("b", .625));
    CHECK(diff(r.play({a, b, c, d}, 12000), whole) < 3e-7);
  }
}
TEST("edit engine: own fade curves, and a cut fade left bare does not click") {
  Cut r; std::fill(r.src.begin(), r.src.end(), .5f); r.pool.put(r.med, makePcm(r.src, 2, 48000)); Clip w = clip(0, 8000, 3000); w.in = {4000, Shape::Linear}; w.extra.set("fadeIn", Json::object().set("own", Json::array().push(0.0).push(.9).push(1.0)));
  auto o = r.play({w}, 8000); CHECK_NEAR(o[2000 * 2], .5 * (.9 + .1 * 2 * .5 / 4000), 1e-6); CHECK_NEAR(o[1000 * 2], .5 * .9 * 2 * 1000.5 / 4000, 1e-6); CHECK_NEAR(o[6000 * 2], .5, 1e-6);
  Clip c = clip(0, 2000, 5000); c.in = {2000, Shape::Linear}; c.extra.set("fadeIn", Json::object().set("a", .5).set("b", 1.0)); o = r.play({c}, 3000); CHECK(std::fabs(o[0]) < .01); CHECK_NEAR(o[64 * 2], .5 * (.5 + .5 * 64.5 / 2000), 1e-4); double step = 0; for (size_t i = 2; i < 4100; i += 2) step = std::max(step, double(std::fabs(o[i] - o[i - 2]))); CHECK(step < .02);
  Clip n = clip(0, 2000, 5000); r.s.extra.set("edgeFade", 480); o = r.play({n}, 3000); CHECK_NEAR(o[240 * 2], .5 * 240.5 / 480, 1e-4); r.s.extra.set("edgeFade", 0); o = r.play({n}, 3000); CHECK(o[0] == .5f);
}
