#include "engine/engine.h"
#include "io/demo.h"
#include "test.h"
#include <algorithm>
#include <set>
using namespace daw;
TEST("io demo: a minute of music, in time, at a sensible level and never silent") {
  MediaPool pool; Session s = makeDemoSession(pool); CHECK(s.end() >= 60 * 48000 && s.end() < 66 * 48000);
  std::set<Id> ids; auto fresh = [&](Id i) { CHECK(i && ids.insert(i).second); };
  for (auto& m : s.media) { fresh(m->id); auto p = pool.get(m->id); CHECK(p && p->frames == m->frames && p->channels == m->channels); if (p) for (int64_t k = 0; k < p->frames * p->channels; ++k) if (!(std::fabs(p->data[k]) < 1.5f)) { CHECK(!"sample out of range"); break; } }
  for (auto& t : s.tracks) { fresh(t->id); for (auto& i : t->inserts) fresh(i.id); for (auto& x : t->sends) { fresh(x.id); CHECK(s.track(x.dest)); } for (auto& l : t->lists) for (auto& c : l.clips) { fresh(c.id); if (c.media) { auto* m = s.findMedia(c.media); CHECK(m); CHECK(c.offset >= 0 && (c.loopLen ? c.offset + c.loopLen : c.offset + c.len) <= m->frames); } } }
  std::vector<float> o; std::string e; CHECK(renderSession(std::make_shared<Session>(s), pool, {0, s.end(), 0, 2, {}}, o, {}, &e));
  double pk = 0; for (float x : o) pk = std::max(pk, double(std::fabs(x))); CHECK(pk > .3 && pk < 1);
  size_t sec = 48000 * 2, quiet = 0; for (size_t a = 0; a + sec <= size_t(57) * sec; a += sec) { // the last chord fades to nothing after that
    double q = 0; for (size_t k = a; k < a + sec; ++k) q += o[k] * o[k]; quiet += std::sqrt(q / double(sec)) < .002; } CHECK(quiet == 0);
  Json j; CHECK(Json::parse(s.toJson().dump(), j)); Session r; CHECK(Session::fromJson(j, r)); CHECK(r.toJson().dump() == s.toJson().dump());
}
