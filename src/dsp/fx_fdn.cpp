#include "dsp/fx_fdn.h"
namespace daw::fxu {
int primeNear(int n) { for (n = std::max(3, n | 1);; n += 2) { bool ok = true; for (int d = 3; d * d <= n; d += 2) if (n % d == 0) { ok = false; break; } if (ok) return n; } }
static float spread(int k, int salt) { return .5f + .5f * hashRandom(uint32_t(k * 131 + salt * 7919 + 17)); }
void Space::prepare(double rate, float maxLine, float maxStep) {
  rate_ = rate; fade_ = int(rate * .06); for (auto& l : line_) l.prepare(int(maxLine * .001 * rate) + 600); for (auto& s : diff_) for (auto& l : s) l.prepare(int(maxStep * .001 * rate) + 600); clear();
}
void Space::clear() { for (auto& l : line_) l.clear(); for (auto& s : diff_) for (auto& l : s) l.clear(); std::fill(s1_, s1_ + kLines, 0.f); std::fill(s2_, s2_ + kLines, 0.f); for (int k = 0; k < kDiff; ++k) { ph_[k] = spread(k, 3); } cell_ = 0; fresh_ = true; }
void Space::shape(const SpaceShape& s, float size, bool jump) {
  float ms = float(rate_) * .001f; for (int k = 0; k < kLines; ++k) { // spaced by equal ratios, then nudged, so no two lines share a rhythm
    float x = (float((k * 13) % kLines) + .8f * spread(k, 1)) / kLines, t = s.lineLo * std::exp2(std::log2(s.lineHi / s.lineLo) * x) * size * ms; int d = primeNear(std::clamp(int(t), 67, line_[k].longest())); if (jump) tap_[k].jump(d); else tap_[k].set(d); }
  for (int q = 0; q < kSteps; ++q) for (int k = 0; k < kDiff; ++k) { float x = (float(k) + spread(k, 20 + q)) / kDiff; int j = (k * (2 * q + 3) + 5 * q) % kDiff, d = std::clamp(int(s.step[q] * size * ms * x), 1, diff_[q][j].longest()); if (jump) dtap_[q][j].jump(d); else dtap_[q][j].set(d); }
}
void Space::decay(float low, float mid, float high, float lowHz, float highHz, bool hold) {
  double e = 0; for (int k = 0; k < kLines; ++k) { float d = float(tap_[k].next) / float(rate_), m = -9.96578f * d; float* g = gt_ + k; if (hold) { g[0] = 1; g[kLines] = g[2 * kLines] = 0; continue; } g[0] = fastExp2(m / mid); g[kLines] = fastExp2(m / low) - g[0]; g[2 * kLines] = fastExp2(m / high) - g[0]; e += double(g[0]) * g[0]; }
  move_ = true; if (fresh_) { std::memcpy(gm_, gt_, sizeof gm_); move_ = false; } e /= kLines; if (!hold) level_ = 4 * std::sqrt(std::max(1e-5f, 1 - float(e)) / std::max(1e-3f, float(e))); k1_ = Pole::gain(lowHz / float(rate_)); k2_ = Pole::gain(std::min(.45f, highHz / float(rate_)));
}
static inline void had8(F8& v) {
  const F8 a = _mm256_setr_ps(1, -1, 1, -1, 1, -1, 1, -1), b = _mm256_setr_ps(1, 1, -1, -1, 1, 1, -1, -1), c = _mm256_setr_ps(1, 1, 1, 1, -1, -1, -1, -1);
  v = fma(_mm256_movehdup_ps(v), a, _mm256_moveldup_ps(v)); v = fma(_mm256_permute_ps(v, 0xEE), b, _mm256_permute_ps(v, 0x44)); v = fma(_mm256_permute2f128_ps(v, v, 0x11), c, _mm256_permute2f128_ps(v, v, 0x00));
}
static inline void flip8(F8* r) { // rows to columns
  F8 a0 = _mm256_unpacklo_ps(r[0], r[1]), a1 = _mm256_unpackhi_ps(r[0], r[1]), a2 = _mm256_unpacklo_ps(r[2], r[3]), a3 = _mm256_unpackhi_ps(r[2], r[3]), a4 = _mm256_unpacklo_ps(r[4], r[5]), a5 = _mm256_unpackhi_ps(r[4], r[5]), a6 = _mm256_unpacklo_ps(r[6], r[7]), a7 = _mm256_unpackhi_ps(r[6], r[7]);
  F8 b0 = _mm256_shuffle_ps(a0, a2, 0x44), b1 = _mm256_shuffle_ps(a0, a2, 0xEE), b2 = _mm256_shuffle_ps(a1, a3, 0x44), b3 = _mm256_shuffle_ps(a1, a3, 0xEE), b4 = _mm256_shuffle_ps(a4, a6, 0x44), b5 = _mm256_shuffle_ps(a4, a6, 0xEE), b6 = _mm256_shuffle_ps(a5, a7, 0x44), b7 = _mm256_shuffle_ps(a5, a7, 0xEE);
  r[0] = _mm256_permute2f128_ps(b0, b4, 0x20); r[1] = _mm256_permute2f128_ps(b1, b5, 0x20); r[2] = _mm256_permute2f128_ps(b2, b6, 0x20); r[3] = _mm256_permute2f128_ps(b3, b7, 0x20); r[4] = _mm256_permute2f128_ps(b0, b4, 0x31); r[5] = _mm256_permute2f128_ps(b1, b5, 0x31); r[6] = _mm256_permute2f128_ps(b2, b6, 0x31); r[7] = _mm256_permute2f128_ps(b3, b7, 0x31);
}
void Space::process(const float* const* in, int ic, float* const* out, int oc, int n, const float* feed) {
  const float* i[kMaxCh]; float* o[kMaxCh]; for (int at = 0; at < n;) { int m = std::min(n - at, kCell - cell_); for (int c = 0; c < ic; ++c) i[c] = in[c] + at; for (int c = 0; c < oc; ++c) o[c] = out[c] + at; chunk(i, ic, o, oc, m, feed ? feed + at : nullptr); at += m; cell_ = (cell_ + m) % kCell; }
}
void Space::chunk(const float* const* in, int ic, float* const* out, int oc, int n, const float* feed) {
  if (cell_ == 0 || fresh_) { // slow controls, on a fixed grid
    float t = .125f * diffTo_, tc = fastCos(t), ts = fastSin(t); if (fresh_) { dc_ = tc; ds_ = ts; } else { dc_ += (tc - dc_) * .05f; ds_ += (ts - ds_) * .05f; float q = 1 / std::sqrt(dc_ * dc_ + ds_ * ds_); dc_ *= q; ds_ *= q; }
    for (int k = 0; k < kDiff; ++k) { float a = .5f * depth_ * fastSin(ph_[k]); if (fresh_) { c_[k] = fastCos(a); s_[k] = fastSin(a); } else { c_[k] = c1_[k]; s_[k] = s1r_[k]; } ph_[k] += hz_ * (.6f + .8f * spread(k, 9)) * kCell / float(rate_); ph_[k] -= std::floor(ph_[k]); a = .5f * depth_ * fastSin(ph_[k]); c1_[k] = fastCos(a); s1r_[k] = fastSin(a); }
    float far = 0; if (move_) for (int k = 0; k < 3 * kLines; ++k) { gm_[k] += gd_[k] * kCell; gd_[k] = 0; float q = gt_[k] - gm_[k]; far = std::max(far, std::fabs(q)); gd_[k] = q * (.08f / kCell); }
    if (move_ && far < 1e-5f) { std::memcpy(gm_, gt_, sizeof gm_); std::memset(gd_, 0, sizeof gd_); move_ = false; }
    fresh_ = false;
  }
  alignas(32) float d[kDiff][kCell + 8], e[kDiff][kCell + 8]; float (*x)[kCell + 8] = d, (*y)[kCell + 8] = e;
  for (int k = 0; k < kDiff; ++k) { const float* s = in[k % ic]; float g = (hashRandom(uint32_t(k + 77)) > 0 ? .35355339f : -.35355339f); if (feed) for (int i = 0; i < n; ++i) x[k][i] = s[i] * g * feed[i]; else for (int i = 0; i < n; ++i) x[k][i] = s[i] * g; }
  const F8 vc = f8(dc_), vs = f8(ds_);
  for (int q = 0; q < kSteps; ++q) {
    for (int k = 0; k < kDiff; ++k) { diff_[q][k].push(x[k], n); dtap_[q][k].read(diff_[q][k], n, y[k], n, fade_); } std::swap(x, y);
    for (int h = 1; h < kDiff; h *= 2) for (int k = 0; k < kDiff; ++k) if (!(k & h)) { float *a = x[k], *b = x[k + h]; for (int i = 0; i < n; i += 8) { F8 u = _mm256_load_ps(a + i), v = _mm256_load_ps(b + i); _mm256_store_ps(a + i, vc * u + vs * v); _mm256_store_ps(b + i, vs * u - vc * v); } }
  }
  // Lines to frames: 32 values that sound together, eight at a time.
  alignas(32) float f[kCell][kLines], b[8][kCell + 8]; F8 r[8];
  for (int v = 0; v < kLines; v += 8) { for (int k = 0; k < 8; ++k) tap_[v + k].read(line_[v + k], 0, b[k], n, fade_); for (int i = 0; i < n; i += 8) { for (int k = 0; k < 8; ++k) r[k] = _mm256_load_ps(b[k] + i); flip8(r); for (int k = 0; k < 8; ++k) _mm256_store_ps(f[i + k] + v, r[k]); } }
  alignas(32) float w[kCell][kDiff]; for (int v = 0; v < kDiff; v += 8) for (int i = 0; i < n; i += 8) { for (int k = 0; k < 8; ++k) r[k] = _mm256_load_ps(x[v + k] + i); flip8(r); for (int k = 0; k < 8; ++k) _mm256_store_ps(w[i + k] + v, r[k]); }
  const F8 k1 = f8(k1_), k2 = f8(k2_), sc = f8(.1767766953f), in1 = f8(.70710678f); F8 s1[4], s2[4]; for (int v = 0; v < 4; ++v) { s1[v] = _mm256_load_ps(s1_ + 8 * v); s2[v] = _mm256_load_ps(s2_ + 8 * v); }
  const F8 c0 = _mm256_load_ps(c_), c8 = _mm256_load_ps(c_ + 8), z0 = _mm256_load_ps(s_), z8 = _mm256_load_ps(s_ + 8), inv = f8(1.f / kCell), dc0 = (_mm256_load_ps(c1_) - c0) * inv, dc8 = (_mm256_load_ps(c1_ + 8) - c8) * inv, dz0 = (_mm256_load_ps(s1r_) - z0) * inv, dz8 = (_mm256_load_ps(s1r_ + 8) - z8) * inv;
  const F8 flipSign = _mm256_setr_ps(1, -1, -1, 1, -1, 1, 1, -1);
  for (int i = 0; i < n; ++i) {
    F8 v[4]; for (int q = 0; q < 4; ++q) {
      F8 a = _mm256_load_ps(f[i] + 8 * q), gm = _mm256_load_ps(gm_ + 8 * q), gl = _mm256_load_ps(gm_ + kLines + 8 * q), gh = _mm256_load_ps(gm_ + 2 * kLines + 8 * q); if (move_) { F8 u = f8(float(cell_ + i)); gm = fma(u, _mm256_load_ps(gd_ + 8 * q), gm); gl = fma(u, _mm256_load_ps(gd_ + kLines + 8 * q), gl); gh = fma(u, _mm256_load_ps(gd_ + 2 * kLines + 8 * q), gh); }
      F8 t = (a - s1[q]) * k1, lo = t + s1[q]; s1[q] = lo + t; t = (a - s2[q]) * k2; F8 l2 = t + s2[q]; s2[q] = l2 + t; // three bands that add up to the input
      v[q] = fma(gm, a, fma(gl, lo, gh * (a - l2))); had8(v[q]);
    }
    F8 p = v[0] + v[1], m = v[0] - v[1], p2 = v[2] + v[3], m2 = v[2] - v[3]; v[0] = (p + p2) * sc; v[1] = (m + m2) * sc; v[2] = (p - p2) * sc; v[3] = (m - m2) * sc;
    F8 t = f8(float(cell_ + i)), ca = fma(t, dc0, c0), sa = fma(t, dz0, z0), cb = fma(t, dc8, c8), sb = fma(t, dz8, z8), a = v[0], b1 = v[2]; v[0] = ca * a + sa * b1; v[2] = ca * b1 - sa * a; a = v[1]; b1 = v[3]; v[1] = cb * a + sb * b1; v[3] = cb * b1 - sb * a;
    for (int q = 0; q < 4; ++q) _mm256_store_ps(f[i] + 8 * q, v[q]);
    for (int c = 0; c < oc; ++c) out[c][i] = f[i][(c * 19 + 6) % kLines];
    F8 w0 = _mm256_load_ps(w[i]) * in1, w1 = _mm256_load_ps(w[i] + 8) * in1; _mm256_store_ps(f[i], v[0] + w0); _mm256_store_ps(f[i] + 8, v[1] + w1); _mm256_store_ps(f[i] + 16, v[2] + w1 * flipSign); _mm256_store_ps(f[i] + 24, v[3] + w0 * flipSign);
  }
  for (int v = 0; v < 4; ++v) { _mm256_store_ps(s1_ + 8 * v, s1[v]); _mm256_store_ps(s2_ + 8 * v, s2[v]); }
  for (int v = 0; v < kLines; v += 8) { for (int i = 0; i < n; i += 8) { for (int k = 0; k < 8; ++k) r[k] = _mm256_load_ps(f[i + k] + v); flip8(r); for (int k = 0; k < 8; ++k) _mm256_store_ps(b[k] + i, r[k]); } for (int k = 0; k < 8; ++k) line_[v + k].push(b[k], n); }
}
} // namespace daw::fxu
