#include "inst/synth.h"
namespace daw::inst {
EnvK EnvK::make(float a, float d, float s, float r, float c) { auto k = [&](float sec, float shape) { return 1 - std::exp(-c * shape / std::max(1e-4f, sec)); }; return {k(std::max(a, .0004f), 1.4663f), k(d, 5), s, k(std::max(r, .002f), 7.5f), c / .004f}; }
static std::vector<int> targets(const std::vector<std::string>* nm) { std::vector<int> o{DstOff, DstPitch}; for (int k = DstP1; k < kDst; ++k) if (!nm || k >= DstCutoff || !(*nm)[size_t(k - DstP1)].empty()) o.push_back(k); return o; }
std::map<std::string, float> patch(std::map<std::string, float> p, const std::vector<Mod>& m, const std::vector<std::string>* nm) { int k = 1; auto t = targets(nm); for (auto& x : m) { std::string id = "m" + std::to_string(k++); p[id + "src"] = float(x.src); p[id + "dst"] = float(std::find(t.begin(), t.end(), x.dst) - t.begin()); p[id + "amt"] = x.amt; } return p; }
std::vector<ParamInfo> commonParams(const std::vector<std::string>& nm) {
  std::vector<ParamInfo> v{{"volume", "Volume", "dB", -60, 12, -9, Scale::Db, {}, "Output"}, {"width", "Width", "%", 0, 150, 100, Scale::Linear, {}, "Output"}, {"voices", "Voices", "", 1, 32, 16, Scale::Int, {}, "Voice"}, {"mode", "Play", "", 0, 2, 0, Scale::Choice, {"Chords", "One note", "One note, tied"}, "Voice"}, {"glide", "Glide", "ms", 0, 2000, 0, Scale::Linear, {}, "Voice"}, {"bend", "Bend range", "st", 0, 48, 2, Scale::Int, {}, "Voice"}, {"mpe", "Expression per note", "", 0, 1, 0, Scale::Toggle, {}, "Voice"}, {"velo", "Velocity", "%", 0, 100, 60, Scale::Linear, {}, "Voice"}, {"drift", "Drift", "%", 0, 100, 10, Scale::Linear, {}, "Voice"},
    {"filter", "Filter", "", 0, 6, 0, Scale::Choice, {"Low-pass 24", "Low-pass 12", "Band-pass", "High-pass", "Notch", "Peak", "Off"}, "Filter"}, {"cutoff", "Cutoff", "Hz", 20, 20000, 8000, Scale::Log, {}, "Filter"}, {"res", "Resonance", "%", 0, 100, 10, Scale::Linear, {}, "Filter"}, {"fdrive", "Drive", "dB", 0, 30, 0, Scale::Linear, {}, "Filter"}, {"ftrack", "Follow keys", "%", 0, 100, 30, Scale::Linear, {}, "Filter"}, {"fenv", "Envelope", "oct", -8, 8, 0, Scale::Linear, {}, "Filter"}, {"hp", "Low cut", "Hz", 10, 2000, 10, Scale::Log, {}, "Filter"}};
  static const char* en[3][2] = {{"amp", "Level envelope"}, {"fil", "Filter envelope"}, {"env", "Spare envelope"}}; static const float ed[3][4] = {{3, 300, 80, 150}, {3, 400, 30, 200}, {10, 600, 0, 300}};
  for (int k = 0; k < 3; ++k) { std::string i = en[k][0], s = en[k][1]; v.push_back({i + "a", "Attack", "ms", .4f, 10000, ed[k][0], Scale::Log, {}, s}); v.push_back({i + "d", "Decay", "ms", 1, 20000, ed[k][1], Scale::Log, {}, s}); v.push_back({i + "s", "Sustain", "%", 0, 100, ed[k][2], Scale::Linear, {}, s}); v.push_back({i + "r", "Release", "ms", 2, 20000, ed[k][3], Scale::Log, {}, s}); }
  for (int k = 1; k <= 2; ++k) { std::string i = "lfo" + std::to_string(k), s = "LFO " + std::to_string(k); v.push_back({i + "wave", "Shape", "", 0, kWaves - 1, 0, Scale::Choice, waveNames(), s}); v.push_back({i + "rate", "Speed", "Hz", .02f, 60, k == 1 ? 5.f : .5f, Scale::Log, {}, s}); v.push_back({i + "sync", "Follow tempo", "", 0, 1, 0, Scale::Toggle, {}, s}); v.push_back({i + "div", "Note", "", 0, kDivs - 1, Div4, Scale::Choice, divNames(), s}); v.push_back({i + "restart", "Restart on each note", "", 0, 1, 1, Scale::Toggle, {}, s}); v.push_back({i + "fade", "Fade in", "ms", 0, 5000, 0, Scale::Linear, {}, s}); }
  static const std::vector<std::string> src{"Off", "Velocity", "Key", "Mod wheel", "Pressure", "Slide", "Filter envelope", "Spare envelope", "LFO 1", "LFO 2", "Random", "Pitch bend"}; std::vector<std::string> dst{"Off", "Pitch"}; for (auto& x : nm) if (!x.empty()) dst.push_back(x); for (auto* x : {"Cutoff", "Resonance", "Level", "Side", "LFO 1 speed"}) dst.push_back(x);
  for (int k = 1; k <= 8; ++k) { std::string i = "m" + std::to_string(k), s = "Modulation"; bool w = k == 1; v.push_back({i + "src", "Source " + std::to_string(k), "", 0, kSrc - 1, w ? float(SrcLfo1) : 0, Scale::Choice, src, s}); v.push_back({i + "dst", "Target " + std::to_string(k), "", 0, float(dst.size() - 1), 0, Scale::Choice, dst, s}); v.push_back({i + "amt", "Amount " + std::to_string(k), "%", -100, 100, 0, Scale::Linear, {}, s}); }
  return v;
}
Synth::Synth(const ProcInfo& i, bool twice, const std::vector<std::string>* nm) : Processor(i), wantTwice_(twice), soft_(i.params.size()), latched_(i.params.size()), dst_(targets(nm)) {}
void Synth::prepare(double rate, int) {
  rate_ = rate; os_ = wantTwice_ && rate < 70000 ? 2 : 1; inner_ = float(rate * os_); cell_ = rate > 140000 ? 64 : rate > 70000 ? 32 : 16; cellSec_ = float(cell_ / rate); for (auto& h : half_) h.prepare(16); vol_.prepare(rate, 20); wid_.prepare(rate, 20); gate_.prepare(rate, 4); gate_.jump(1); reset();
}
void Synth::reset() {
  for (int k = 0; k < kSlots; ++k) { if (slots_[k].on) ended(k); slots_[k] = {}; } for (auto& f : free_) f.reset(); free_[1].seed = 2; for (auto& h : half_) h.reset(); std::fill(bend_, bend_ + 16, 0.f); std::fill(press_, press_ + 16, 0.f); std::fill(slide_, slide_ + 16, .5f); wheel_ = 0; pedal_ = false; held_ = 0; at_ = 0; age_ = 0; fresh_ = true; jump_.reset(); rng_.s = 0x6C078965u; newest_ = 0;
  for (int g = 0; g < kGroups; ++g) { cut_[g] = res_[g] = drv_[g] = ampL_[g] = ampR_[g] = low_[g] = {}; drv_[g].v = f8(1); for (auto& a : f_[g]) for (auto& b : a) b = zero8(); pitch_[g] = f8(60); for (auto& m : mod_[g]) m = zero8(); }
}
float Synth::bendOf(int ch) const { bool mpe = on(Mpe); float r = get(BendRange); return mpe && ch ? bend_[ch] * std::max(48.f, r) + bend_[0] * r : bend_[ch] * r; }
void Synth::release(int s) { auto& x = slots_[s]; x.held = false; if (!x.pedal) released(s); if (holds(s)) return; if (pedal_) x.pedal = true; else for (auto& e : x.e) e.off(); }
void Synth::quiet(bool now) { held_ = 0; pedal_ = false; for (auto& s : slots_) if (s.on) { s.held = s.pedal = false; for (auto& e : s.e) if (now) e.kill(); else e.off(); } }
void Synth::place(int s, int ch, int key, float vel, bool fresh, int layer) {
  auto& x = slots_[s]; if (fresh && x.on) ended(s); x.layer = layer; float from = slots_[newest_].age ? slots_[newest_].to : float(key); x.key = uint8_t(key); x.ch = uint8_t(ch); x.vel = vel; x.to = float(key); x.held = true; x.pedal = false; x.age = ++age_; newest_ = s;
  if (fresh) { x.on = true; x.note = get(Glide) > 0 ? from : float(key); x.poly = 0; x.rnd = rng_.bipolar(); x.since = 0; for (int k = 0; k < 2; ++k) { x.l[k].reset(); x.l[k].seed = uint32_t(rng_.next() >> 8); } for (auto& e : x.e) e.on(true); for (auto& c : f_[s / 8]) for (auto& f : c) f = _mm256_blendv_ps(f, zero8(), _mm256_castsi256_ps(_mm256_cmpeq_epi32(_mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7), _mm256_set1_epi32(s % 8)))); begin(s); controls(s / 8, 1u << (s % 8), cell_ - at_ % cell_, true); }
}
void Synth::noteOn(int ch, int key, float vel) { int n = layers(ch, key, vel); if (choice(Mode)) n = std::min(n, 1); for (int k = 0; k < kSlots; ++k) { auto& s = slots_[k]; if (!choice(Mode) && s.on && s.key == key && s.ch == ch && (s.held || s.pedal) && !holds(k)) { s.held = s.pedal = false; for (auto& e : s.e) e.off(); } } for (int k = 0; k < n; ++k) start(ch, key, vel, k); }
void Synth::start(int ch, int key, float vel, int layer) {
  int mode = choice(Mode); if (mode) { // one voice, with a memory of the keys still down
    for (int k = 0; k < held_; ++k) if (stack_[k] == key && stackCh_[k] == ch) { for (int j = k; j + 1 < held_; ++j) { stack_[j] = stack_[j + 1]; stackCh_[j] = stackCh_[j + 1]; } --held_; break; }
    if (held_ < 128) { stack_[held_] = uint8_t(key); stackCh_[held_++] = uint8_t(ch); } auto& x = slots_[newest_];
    if (x.on && x.e[0].st && x.e[0].st < 4) { bool tied = mode == 2 && x.held; place(newest_, ch, key, vel, false); if (!tied) for (auto& e : x.e) e.on(false); return; }
  }
  int most = mode ? 1 : choice(Voices), n = 0; for (auto& s : slots_) n += s.on && s.e[0].st && s.e[0].st < 4;
  while (n-- >= most) { int w = -1; float best = 1e9f; for (int k = 0; k < kSlots; ++k) { auto& s = slots_[k]; if (!s.on || !s.e[0].st || s.e[0].st == 4) continue; float q = (s.held || s.pedal ? 100.f + float(s.age - age_ + 100000) * 1e-3f : s.e[0].v); if (q < best) { best = q; w = k; } } if (w < 0) break; for (auto& e : slots_[w].e) e.kill(); slots_[w].held = false; }
  int at = -1; int use[kGroups]{}; for (int k = 0; k < kSlots; ++k) use[k / 8] += slots_[k].on; int bestG = -1; for (int k = 0; k < kSlots; ++k) if (!slots_[k].on && use[k / 8] > bestG) { bestG = use[k / 8]; at = k; } // fill groups that are running already
  if (at < 0) { float q = 1e9f; at = 0; for (int k = 0; k < kSlots; ++k) if (slots_[k].e[0].v < q) { q = slots_[k].e[0].v; at = k; } }
  place(at, ch, key, vel, true, layer);
}
void Synth::noteOff(int ch, int key) {
  if (choice(Mode)) { int k = 0; for (; k < held_; ++k) if (stack_[k] == key && stackCh_[k] == ch) break; if (k == held_) return; bool top = k == held_ - 1; for (int j = k; j + 1 < held_; ++j) { stack_[j] = stack_[j + 1]; stackCh_[j] = stackCh_[j + 1]; } --held_; if (!top) return; if (held_) place(newest_, stackCh_[held_ - 1], stack_[held_ - 1], slots_[newest_].vel, false); else release(newest_); return; }
  for (int k = 0; k < kSlots; ++k) if (slots_[k].on && slots_[k].held && slots_[k].key == key && slots_[k].ch == ch) release(k);
}
void Synth::handle(const Event& e) {
  int c = e.ch & 15; switch (e.kind) {
  case Event::On: if (e.v > 0) noteOn(c, e.num & 127, std::min(e.v, 1.f)); else noteOff(c, e.num & 127); break; case Event::Off: noteOff(c, e.num & 127); break;
  case Event::Bend: bend_[c] = std::clamp(finite(e.v), -1.f, 1.f); break; case Event::Pressure: press_[c] = std::clamp(finite(e.v), 0.f, 1.f); break; case Event::PolyPressure: for (auto& s : slots_) if (s.on && s.key == e.num && s.ch == c) s.poly = std::clamp(finite(e.v), 0.f, 1.f); break;
  case Event::CC: { float v = std::clamp(finite(e.v), 0.f, 1.f); if (e.num == 1) wheel_ = v; else if (e.num == 74) slide_[c] = v; else if (e.num == 64) { bool d = v >= .5f; if (pedal_ && !d) for (auto& s : slots_) if (s.pedal) { s.pedal = false; for (auto& x : s.e) x.off(); } pedal_ = d; } else if (e.num == 120) quiet(true); else if (e.num == 123) quiet(false); break; }
  case Event::AllOff: quiet(false); break; default: break; }
}
void Synth::controls(int g, unsigned lanes, int left, bool start) {
  alignas(32) float src[kSrc][8]{}, note[8]{}, amp[8]{}, e2[8]{}; alignas(32) uint32_t m[8]{}; float part = float(left) / float(cell_), gl = get(Glide) > 0 ? 1 - std::exp(-cellSec_ * part * 4000 / get(Glide)) : 1; bool any = false;
  for (int k = 0; k < 8; ++k) if (lanes >> k & 1) {
    auto& s = slots_[g * 8 + k]; if (!s.on) continue; if (!start && !alive(g * 8 + k)) { s.on = false; ended(g * 8 + k); continue; } any = true; m[k] = ~0u; if (!start) s.note += (s.to - s.note) * gl; s.since += cellSec_ * part; note[k] = s.note + bendOf(s.ch) + s.rnd * p(Drift) * .0012f;
    const EnvK* own = envelope(g * 8 + k); amp[k] = s.e[0].step(own ? *own : ek_[0], part); e2[k] = s.e[1].step(ek_[1], part); src[SrcVelocity][k] = s.vel; src[SrcKey][k] = (s.note - 60) / 48; src[SrcWheel][k] = wheel_; src[SrcPressure][k] = std::max({s.poly, press_[s.ch], on(Mpe) ? press_[0] : 0.f}); src[SrcSlide][k] = slide_[s.ch] * 2 - 1; src[SrcEnv2][k] = e2[k]; src[SrcEnv3][k] = s.e[2].step(ek_[2], part); src[SrcRandom][k] = hashRandom(s.age * 7u + 3u); src[SrcBend][k] = bend_[s.ch];
    for (int q = 0; q < 2; ++q) { bool each = on(L1 + 6 * q + 4); float f = get(L1 + 6 * q + 5) * .001f; if (each) s.l[q].step(lfoInc_[q] * part * (q ? 1.f : m1_[g * 8 + k])); src[SrcLfo1 + q][k] = (each ? s.l[q] : free_[q]).at(choice(L1 + 6 * q)) * (f > 0 ? std::min(1.f, s.since / f) : 1.f); }
  }
  F8 mask = _mm256_castsi256_ps(_mm256_load_si256(reinterpret_cast<const I8*>(m))), full = mask; if (!any) { ampL_[g] = ampR_[g] = {}; return; }
  F8 d[kDst]; for (auto& x : d) x = zero8(); for (int k = 0; k < 8; ++k) { int s = choice(M1 + 3 * k), t = choice(M1 + 3 * k + 1); if (s && t) d[dst_[size_t(t)]] = fma(f8(p(M1 + 3 * k + 2) * .01f), _mm256_load_ps(src[s]), d[dst_[size_t(t)]]); }
  for (int k = 0; k < kDst; ++k) mod_[g][k] = sel(mask, d[k], mod_[g][k]); alignas(32) float ls[8]; _mm256_store_ps(ls, fastExp2(d[DstLfo1] * f8(4))); for (int k = 0; k < 8; ++k) if (lanes >> k & 1) m1_[g * 8 + k] = ls[k];
  pitch_[g] = sel(mask, _mm256_load_ps(note) + d[DstPitch] * f8(24), pitch_[g]); F8 inv = f8(1.f / float(left * os_));
  F8 oct = d[DstCutoff] * f8(8) + _mm256_load_ps(e2) * f8(p(FEnv)) + (_mm256_load_ps(note) - f8(60)) * f8(p(FTrack) * .01f / 12), fc = min8(fastExp2(oct) * f8(p(Cutoff) / inner_), f8(std::min(.45f, 21000 / inner_)));
  cut_[g].to(fastTanPi(max8(fc, f8(8 / inner_))), full, inv, start); res_[g].to(clamp8(f8(p(Reso) * .01f) + d[DstReso], 0, 1), full, inv, start); drv_[g].to(f8(fastDbToGain(p(FDrive))), full, inv, start); low_[g].to(f8(fastTanPi(p(LowCutHz) / inner_)), full, inv, start);
  F8 vs = f8(p(Velo) * .01f), vel = _mm256_load_ps(src[SrcVelocity]), a = _mm256_load_ps(amp) * (f8(1) - vs + vs * vel * vel) * clamp8(f8(1) + d[DstLevel], 0, 2), pn = clamp8(d[DstPan], -1, 1), l = a * min8(f8(1), f8(1) - pn), r = a * min8(f8(1), f8(1) + pn);
  if (start) { ampL_[g].v = sel(mask, zero8(), ampL_[g].v); ampR_[g].v = sel(mask, zero8(), ampR_[g].v); } else for (auto* q : {&ampL_[g], &ampR_[g]}) { q->v = _mm256_and_ps(q->v, mask); q->d = _mm256_and_ps(q->d, mask); }
  ampL_[g].to(l, full, inv, false); ampR_[g].to(r, full, inv, false); control(g, full, inv, start, part);
}
static inline F8 bend8(F8 x) { return x / _mm256_sqrt_ps(fma(x, x, f8(1))); }
template <int T> void Synth::filter(int g, int n, F8* l, F8* r) {
  Glider c = cut_[g], q = res_[g], d = drv_[g]; F8 one = f8(1), s[2][4]; for (int e = 0; e < 2; ++e) for (int k = 0; k < 4; ++k) s[e][k] = f_[g][e][k]; F8* io[2] = {l, r};
  for (int i = 0; i < n; ++i) {
    F8 gg = c.next(), rs = q.next(), dr = d.next();
    if constexpr (T == 0) { // four poles with the resonance fed back through a soft limit, solved without a delay in the loop
      F8 h = one / (one + gg), G = gg * h, k = rs * f8(4.15f), G2 = G * G, den = one / fma(k, G2 * G2, one), up = dr * fma(k, f8(.45f), one), back = one / _mm256_sqrt_ps(dr);
      for (int e = 0; e < 2; ++e) { F8* z = s[e]; F8 S = fma(fma(fma(z[0], G, z[1]), G, z[2]), G, z[3]) * h, u = bend8((io[e][i] * up - k * S) * den * f8(.7f)) * f8(1 / .7f); for (int j = 0; j < 4; ++j) { F8 v = (u - z[j]) * G; u = v + z[j]; z[j] = u + v; } io[e][i] = u * back; }
    } else {
      F8 k = f8(2) - rs * f8(1.96f), a1 = one / fma(gg, gg + k, one), a2 = gg * a1, a3 = gg * a2, back = one / _mm256_sqrt_ps(dr);
      for (int e = 0; e < 2; ++e) { F8* z = s[e]; F8 x = bend8(io[e][i] * dr * f8(.5f)) * f8(2), v3 = x - z[1], v1 = a1 * z[0] + a2 * v3, v2 = z[1] + a2 * z[0] + a3 * v3; z[0] = bend8((f8(2) * v1 - z[0]) * f8(.25f)) * f8(4); z[1] = f8(2) * v2 - z[1]; F8 y; if constexpr (T == 1) y = v2; else if constexpr (T == 2) y = v1 * k * f8(1.2f); else if constexpr (T == 3) y = x - k * v1 - v2; else if constexpr (T == 4) y = x - k * v1; else y = x + v1 * rs * f8(2); io[e][i] = y * back; }
    }
  }
  cut_[g] = c; res_[g] = q; drv_[g] = d; for (int e = 0; e < 2; ++e) for (int k = 0; k < 4; ++k) f_[g][e][k] = s[e][k];
}
void Synth::output(int g, int n, const F8* l, const F8* r) {
  Glider a = ampL_[g], b = ampR_[g], w = low_[g]; F8 z[4] = {f_[g][0][4], f_[g][0][5], f_[g][1][4], f_[g][1][5]}, one = f8(1), k = f8(1.41421356f);
  for (int i = 0; i < n; ++i) { F8 gg = w.next(), a1 = one / fma(gg, gg + k, one), a2 = gg * a1, a3 = gg * a2; F8 o[2]; for (int e = 0; e < 2; ++e) { F8 x = e ? r[i] : l[i]; F8 &s1 = z[2 * e], &s2 = z[2 * e + 1]; F8 v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3; s1 = v1 + v1 - s1; s2 = v2 + v2 - s2; o[e] = x - k * v1 - v2; } sum_[0][done_ + i] += sum8(o[0] * a.next()); sum_[1][done_ + i] += sum8(o[1] * b.next()); }
  ampL_[g] = a; ampR_[g] = b; low_[g] = w; f_[g][0][4] = z[0]; f_[g][0][5] = z[1]; f_[g][1][4] = z[2]; f_[g][1][5] = z[3];
}
void Synth::render(int n) {
  int m = n * os_; for (int g = 0; g < kGroups; ++g) { bool any = false; for (int k = 0; k < 8; ++k) any |= slots_[g * 8 + k].on; if (!any) continue; F8 l[kSpan], r[kSpan]; osc(g, m, l, r); switch (pick(FType)) { case 0: filter<0>(g, m, l, r); break; case 1: filter<1>(g, m, l, r); break; case 2: filter<2>(g, m, l, r); break; case 3: filter<3>(g, m, l, r); break; case 4: filter<4>(g, m, l, r); break; case 5: filter<5>(g, m, l, r); break; default: break; } output(g, m, l, r); }
}
void Synth::process(Block& b) {
  auto& t = transport(b); int n = b.frames; if (jump_.step(t, n) && !t.jumped && t.playing) quiet(false); // a loop went round: notes cut off by its end would never hear their release
  block(t); vol_.set(fastDbToGain(get(Volume))); wid_.set(get(Width) * .01f); if (fresh_) { vol_.jump(vol_.to); wid_.jump(wid_.to); std::fill(m1_, m1_ + kSlots, 1.f); }
  std::memset(sum_[0], 0, sizeof(float) * size_t(n * os_)); std::memset(sum_[1], 0, sizeof(float) * size_t(n * os_)); done_ = 0; int ev = 0, evs = b.midi ? b.midi->n : 0;
  auto refresh = [&] {
    for (size_t k = 0; k < soft_.size(); ++k) { float w = get(int(k)), &s = soft_[k]; s += (w - s) * (fresh_ ? 1.f : .09f); if (std::fabs(w - s) < 1e-4f * (std::fabs(w) + .01f)) s = w; }
    for (int k = 0; k < 3; ++k) { float q[4]; for (int j = 0; j < 4; ++j) q[j] = p(E1 + 4 * k + j); if (std::memcmp(q, ekey_[k], sizeof q) || fresh_) { std::memcpy(ekey_[k], q, sizeof q); ek_[k] = EnvK::make(q[0] * .001f, q[1] * .001f, q[2] * .01f, q[3] * .001f, cellSec_); } }
    for (int q = 0; q < 2; ++q) { int o = L1 + 6 * q; bool sy = on(o + 2); double f = sy ? 1 / divSeconds(choice(o + 3), t) : double(p(o + 1)); lfoInc_[q] = float(f * cellSec_); if (sy && t.playing) free_[q].place((t.beat + double(done_ / os_) / rate_ * bpmOf(t) / 60) / divBeats(choice(o + 3), t)); else free_[q].step(lfoInc_[q]); }
    bool diff = wantsDip(); for (size_t k = 0; k < latched_.size(); ++k) if (choice(int(k)) != latched_[k]) { if (fresh_ || !hard(int(k))) latched_[k] = choice(int(k)); else diff = true; }
    if (diff) { gate_.set(0); if (gate_.still() || shownNone()) { for (size_t k = 0; k < latched_.size(); ++k) latched_[k] = choice(int(k)); dipped(); } } else gate_.set(1);
    fresh_ = false;
  };
  float gt[kBlock]; for (int at = 0; at < n;) {
    if (at_ == 0) { refresh(); for (int g = 0; g < kGroups; ++g) { unsigned on = 0; for (int k = 0; k < 8; ++k) on |= unsigned(slots_[g * 8 + k].on) << k; if (on) controls(g, on, cell_, false); } }
    while (ev < evs && b.midi->e[ev].frame <= at) handle(b.midi->e[ev++]);
    int m = std::min(n - at, cell_ - at_); if (ev < evs) m = std::min(m, b.midi->e[ev].frame - at); m = std::min(m, kSpan / os_); render(m); for (int i = 0; i < m; ++i) gt[at + i] = gate_.next(); at += m; done_ += m * os_; at_ = (at_ + m) % cell_;
  }
  alignas(32) float o[2][kBlock]; for (int c = 0; c < 2; ++c) { if (os_ == 2) half_[c].run(sum_[c], o[c], n); else std::memcpy(o[c], sum_[c], sizeof(float) * size_t(n)); } done();
  int ch = b.channels; for (int i = 0; i < n; ++i) { float v = vol_.next() * gt[i], w = wid_.next(), m = .5f * (o[0][i] + o[1][i]), s = .5f * (o[0][i] - o[1][i]) * w; if (ch == 1) b.ch[0][i] += m * v; else { b.ch[0][i] += (m + s) * v; b.ch[1][i] += (m - s) * v; } }
  int cnt = 0; for (auto& s : slots_) cnt += s.on; shown_.store(cnt, std::memory_order_relaxed); for (int k = 0; k < 3; ++k) envShown_[k].store(slots_[newest_].on ? slots_[newest_].e[k].v : 0, std::memory_order_relaxed);
}
} // namespace daw::inst
