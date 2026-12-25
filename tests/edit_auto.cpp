#include "core/edit_auto.h"
#include "test.h"
#include <random>
using namespace daw;
namespace {
Curve randomCurve(std::mt19937& g, int n) { Curve c; for (int k = 0; k < n; ++k) c.push_back({int64_t(g() % 100000), float(g() % 400) / 10 - 30, Shape(g() % 6)}); std::stable_sort(c.begin(), c.end(), [](auto& a, auto& b) { return a.t < b.t; }); for (size_t k = 1; k < c.size(); ++k) if (c[k].t <= c[k - 1].t) c[k].t = c[k - 1].t + 1; return c; }
bool sorted(const Curve& c) { for (size_t k = 1; k < c.size(); ++k) if (c[k].t < c[k - 1].t) return false; return true; }
double worst(const Curve& a, const Curve& b, int64_t from, int64_t to, int64_t shift = 0) { double m = 0; for (int64_t t = from; t < to; t += 37) m = std::max(m, double(std::fabs(curveAt(a, t, 0) - curveAt(b, t + shift, 0)))); return m; }
}
TEST("edit auto: range edits leave everything outside alone") {
  std::mt19937 g(4); const double tol = .03; // bent segments cut in two are kept within 0.02
  for (int k = 0; k < 400; ++k) {
    Curve c = randomCurve(g, 1 + int(g() % 12)); int64_t a = int64_t(g() % 90000), b = a + 1 + int64_t(g() % 20000), len = b - a;
    Curve x = c; anchorCurve(x, a); CHECK(sorted(x)); CHECK(worst(c, x, 0, 120000) < tol);
    Curve p = copyCurve(c, a, b); CHECK(p.front().t == a && p.back().t == b); CHECK(worst(c, p, a, b) < tol);
    x = c; clearCurve(x, a, b); CHECK(sorted(x)); CHECK(worst(c, x, 0, a) < tol); CHECK(worst(c, x, b + 1, 120000) < tol);
    x = c; pasteCurve(x, p, a, b, 0); CHECK(sorted(x)); CHECK(worst(c, x, 0, 120000) < tol * 2);
    x = c; offsetCurve(x, a, b, [](float v) { return v + 5; }, 0); CHECK(worst(c, x, 0, a) < tol); CHECK(worst(c, x, b + 1, 120000) < tol); CHECK_NEAR(curveAt(x, a + len / 2, 0), curveAt(c, a + len / 2, 0) + 5, tol * 2);
    x = c; shiftCurve(x, a, 5000); CHECK(sorted(x)); CHECK(worst(c, x, 0, a) < tol); CHECK(worst(c, x, a, 120000, 5000) < tol);
    x = c; shiftCurve(x, b, -len); CHECK(sorted(x)); CHECK(worst(c, x, 0, a) < tol); CHECK(worst(c, x, b, 120000, -len) < tol);
    x = c; shiftCurve(x, a, 7000); shiftCurve(x, a + 7000, -7000); CHECK(worst(c, x, 0, 120000) < tol * 2);
    if (g_fails > 20) return;
  }
}
TEST("edit auto: thinning removes points and keeps to its limit") {
  Session s; Track t; auto l = laneInfo(s, t, "vol"); Curve c; std::mt19937 g(7); std::uniform_real_distribution<float> n(-.05f, .05f); for (int k = 0; k < 2000; ++k) c.push_back({k * 100, -12 + 10 * std::sin(float(k) / 200) + n(g), Shape::Linear});
  for (float amt : {.005f, .02f, .05f}) { Curve x = c; int gone = thinCurve(x, 0, 200000, l, amt); float m = 0; for (auto& p : c) m = std::max(m, std::fabs(laneToY(l, p.v) - laneToY(l, curveAt(x, p.t, 0)))); CHECK(m <= amt * 1.001f); CHECK(gone > 1900); CHECK(int(x.size()) == 2000 - gone); }
  Curve x = c; thinCurve(x, 50000, 100000, l, .02f); CHECK(worst(c, x, 0, 49900) < 1e-5); CHECK(worst(c, x, 100100, 199000) < 1e-5);
}
TEST("edit auto: lane scales invert, read and write") {
  Session s; Track& t = s.add({}); t.sends.push_back({9, 0, -6, .25f, false, true}); t.inserts.push_back({8, "trim", "", false, {}, 0, {}}); for (auto& l : lanesFor(s, t)) { for (int k = 0; k <= 100; ++k) { float y = float(k) / 100, v = laneFromY(l, y); if (!l.stepped()) { if (k > 1) CHECK_NEAR(laneToY(l, v), y, 2e-3); } float r; CHECK(laneParse(l, laneText(l, v), r)); if (!l.stepped()) CHECK_NEAR(laneToY(l, r), laneToY(l, v), 2e-2); } }
  auto v = laneInfo(s, t, "vol"); CHECK_NEAR(laneToY(v, 0), .75, 1e-6); CHECK(laneInfo(s, t, "send:9:vol").now == -6); CHECK(laneInfo(s, t, "send:9:mute").now == 1); float r; CHECK(laneParse(laneInfo(s, t, "pan"), "25L", r) && r == -.25f); CHECK(!laneParse(v, "loud", r));
}
TEST("edit auto: pencil shapes") {
  std::vector<int64_t> e{1000, 2000, 3000}; auto q = drawCurve(DrawShape::Square, 0, 4000, -6, 0, e, 1, false); CHECK(curveAt(q, 500, 0) == -6 && curveAt(q, 1500, 0) == 0 && curveAt(q, 2500, 0) == -6 && curveAt(q, 3999, 0) == 0);
  auto t = drawCurve(DrawShape::Triangle, 0, 4000, -6, 0, e, 1, false); CHECK_NEAR(curveAt(t, 500, 0), -3, 1e-5); auto r = drawCurve(DrawShape::Random, 0, 4000, -6, 0, e, 1, false); for (auto& p : r) CHECK(p.v >= -6 && p.v <= 0); CHECK(r[0].v != r[1].v); auto l = drawCurve(DrawShape::Line, 4000, 0, -6, 0, {}, 1, false); CHECK(l[0].t == 0 && l[0].v == 0 && l[1].v == -6);
}
