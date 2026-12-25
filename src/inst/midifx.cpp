// MIDI effects: arpeggiator, chords, scale, humanise and note repeat. They rewrite the block's event list before the instrument sees it.
// Every note they start is counted, so stop, locate, loop and "all notes off" always let go of all of them.
#include "dsp/fx_util.h"
#include "dsp/presets.h"
namespace daw::inst {
using namespace fxu;
class MidiFx : public Processor {
public:
  explicit MidiFx(const ProcInfo& i) : Processor(i) {}
  void prepare(double rate, int ch) override { rate_ = rate; ready(rate, ch); reset(); }
  void reset() override { std::memset(cnt_, 0, sizeof cnt_); pn_ = 0; now_ = 0; jump_.reset(); rng_.s = 0x1234567u; forget(); }
  void process(Block& b) override {
    if (!b.midi) return; auto& t = transport(b); auto& l = *b.midi; in_.n = l.n; std::memcpy(in_.e, l.e, sizeof(Event) * size_t(l.n)); l.clear(); out_ = &l; frame_ = 0; n_ = b.frames; tr_ = &t; inc_ = bpmOf(t) / 60 / rate_; // quarter notes a sample
    jumped_ = jump_.step(t, n_); if (jumped_) { drop(); forget(); }
    int ev = 0; int at = 0; tick(0); while (at < n_ || ev < in_.n) { // input, waiting notes and steps, in order of time
      int next = n_; if (ev < in_.n) next = std::min(next, std::clamp(in_.e[ev].frame, at, n_ - 1)); for (int k = 0; k < pn_; ++k) next = int(std::min<int64_t>(next, std::max<int64_t>(at, pend_[k].at - now_))); int s = nextStep(at); next = std::min(next, std::max(at, s)); if (next >= n_ && ev >= in_.n) break; at = std::min(next, n_ - 1); frame_ = at;
      for (int pass = 0; pass < 2; ++pass) for (int k = 0; k < pn_;) if (pend_[k].at - now_ <= at && (pend_[k].e.kind == Event::Off) == !pass) { Pend p = pend_[k]; pend_[k] = pend_[--pn_]; if (p.e.kind == Event::Off) off(p.e.ch, p.e.num); else if (p.e.kind == Event::On) { on(p.e.ch, p.e.num, p.e.v); played(p.src, p.e); } else out_->add(at_(p.e)); } else ++k;
      while (ev < in_.n && in_.e[ev].frame <= at) { Event e = in_.e[ev++]; if (e.kind == Event::On && e.v <= 0) e.kind = Event::Off; if (e.kind == Event::AllOff || (e.kind == Event::CC && (e.num == 120 || e.num == 123))) { drop(); forget(); out_->add(at_(e)); } else take(e); }
      if (s <= at) step();
    }
    now_ += n_; after(b);
  }
protected:
  struct Pend { int64_t at; Event e; int src; };
  virtual void ready(double, int) {} virtual void forget() = 0; virtual void take(const Event& e) = 0; virtual void tick(int) {} virtual void played(int, const Event&) {} virtual void after(Block&) {}
  virtual int nextStep(int from) { return 1 << 30; } virtual void step() {}
  Event at_(Event e) const { e.frame = frame_; return e; }
  void on(int ch, int key, float v) { if (key < 0 || key > 127) return; auto& c = cnt_[ch & 15][key]; if (c) out_->add({frame_, Event::Off, uint8_t(ch), uint8_t(key), .5f}); if (c < 250) ++c; out_->add({frame_, Event::On, uint8_t(ch), uint8_t(key), std::clamp(v, .008f, 1.f)}); }
  void off(int ch, int key) { if (key < 0 || key > 127) return; auto& c = cnt_[ch & 15][key]; if (c && --c == 0) out_->add({frame_, Event::Off, uint8_t(ch), uint8_t(key), .5f}); }
  void later(double samples, Event e, int src = -1) { if (pn_ < int(std::size(pend_))) pend_[pn_++] = {now_ + frame_ + std::max<int64_t>(0, int64_t(samples + .5)), e, src}; else if (e.kind == Event::Off) off(e.ch, e.num); }
  int cancel(int src) { int n = 0; for (int k = 0; k < pn_;) if (pend_[k].src == src && pend_[k].e.kind == Event::On) { pend_[k] = pend_[--pn_]; ++n; } else ++k; return n; }
  void drop() { pn_ = 0; for (int c = 0; c < 16; ++c) for (int k = 0; k < 128; ++k) if (cnt_[c][k]) { cnt_[c][k] = 0; out_->add({frame_, Event::Off, uint8_t(c), uint8_t(k), .5f}); } }
  double beat(int frame) const { return tr_->beat + frame * inc_; }
  double rate_ = 48000, inc_ = 0; int frame_ = 0, n_ = 0; int64_t now_ = 0; bool jumped_ = false; const Transport* tr_ = nullptr; EventList* out_ = nullptr; Rng rng_; Pend pend_[512]; int pn_ = 0;
private:
  uint8_t cnt_[16][128]{}; JumpWatch jump_; EventList in_;
};
// Steps on the grid of the song while it plays, and from the first key when it does not.
struct Clock {
  int64_t last = 0; double own = 0; bool run = false, set = false; int64_t k = 0;
  void reset() { run = set = false; }
  static double place(int64_t k, double div, double swing) { return (double(k) + (k & 1 ? swing : 0)) * div; }
};

class Arp final : public MidiFx {
public:
  enum { Mode, Rate, Octaves, Gate, Swing, Hold, VelMode, Chance, Repeat };
  static const ProcInfo& describe() { static const ProcInfo i{"midi.arp", "Arpeggiator", "MIDI effects", Kind::MidiEffect, {{"mode", "Order", "", 0, 6, 0, Scale::Choice, {"Up", "Down", "Up and down", "Down and up", "As played", "Random", "All together"}, "Pattern"}, {"rate", "Note", "", 0, kDivs - 1, Div16, Scale::Choice, divNames(), "Pattern"}, {"octaves", "Octaves", "", 1, 4, 1, Scale::Int, {}, "Pattern"}, {"gate", "Length", "%", 5, 200, 70, Scale::Linear, {}, "Pattern"}, {"swing", "Swing", "%", 0, 75, 0, Scale::Linear, {}, "Pattern"}, {"hold", "Hold after letting go", "", 0, 1, 0, Scale::Toggle, {}, "Pattern"}, {"velmode", "Velocity", "", 0, 2, 0, Scale::Choice, {"As played", "Even", "Accents"}, "Pattern"}, {"chance", "Chance", "%", 0, 100, 100, Scale::Linear, {}, "Pattern"}, {"repeat", "Play each note", "", 1, 4, 1, Scale::Int, {}, "Pattern"}}, false, "Plays the keys you hold one after another, in time with the song."}; return i; }
  Arp() : MidiFx(describe()) {}
protected:
  struct Key { uint8_t key, ch; float vel; bool down; };
  void forget() override { n_keys_ = 0; idx_ = 0; clk_.reset(); }
  void take(const Event& e) override {
    if (e.kind == Event::On) { bool any = false; for (int k = 0; k < n_keys_; ++k) any |= keys_[k].down; if (!any && Processor::on(Hold)) n_keys_ = 0; for (int k = 0; k < n_keys_; ++k) if (keys_[k].key == e.num && keys_[k].ch == e.ch) { remove(k); break; } if (!n_keys_) { idx_ = 0; if (!tr_->playing) { clk_.own = 0; clk_.run = true; clk_.k = 0; own0_ = now_ + frame_; } } if (n_keys_ < 64) keys_[n_keys_++] = {e.num, e.ch, e.v, true}; }
    else if (e.kind == Event::Off) { for (int k = 0; k < n_keys_; ++k) if (keys_[k].key == e.num && keys_[k].ch == e.ch) { if (Processor::on(Hold)) keys_[k].down = false; else remove(k); break; } } else out_->add(at_(e));
  }
  void tick(int) override { if (!Processor::on(Hold)) for (int k = 0; k < n_keys_;) { if (!keys_[k].down) remove(k); else ++k; }
    if (jumped_ || !clk_.set || tr_->playing != was_) { double d = divBeats(choice(Rate), *tr_); clk_.k = tr_->playing ? int64_t(std::ceil(tr_->beat / d - 1.0 - 1e-6)) : 0; while (tr_->playing && Clock::place(clk_.k, d, swing()) < tr_->beat - 1e-7) ++clk_.k; clk_.set = true; was_ = tr_->playing; own0_ = now_; div_ = choice(Rate); } if (choice(Rate) != div_) { div_ = choice(Rate); double d = divBeats(div_, *tr_); if (tr_->playing) { clk_.k = int64_t(std::ceil(tr_->beat / d - 1e-6)); } else { clk_.k = 0; own0_ = now_; } } }
  double swing() const { return get(Swing) * (2. / 300); }
  int nextStep(int from) override { double d = divBeats(choice(Rate), *tr_), p = Clock::place(clk_.k, d, swing()); double f = tr_->playing ? (p - tr_->beat) / inc_ : p / inc_ - double(now_ - own0_); return !tr_->playing && !n_keys_ ? 1 << 30 : f >= n_ ? 1 << 30 : std::max(from, int(std::ceil(f - 1e-4))); }
  void step() override {
    double d = divBeats(choice(Rate), *tr_); int64_t k = clk_.k++; if (!n_keys_) { idx_ = 0; return; } int oct = choice(Octaves), mode = choice(Mode), rep = choice(Repeat), n = n_keys_ * oct; Key s[64]; std::copy(keys_, keys_ + n_keys_, s); if (mode != 4) std::sort(s, s + n_keys_, [](auto& a, auto& b) { return a.key < b.key; });
    double span = (Clock::place(k + 1, d, swing()) - Clock::place(k, d, swing())) / inc_, len = std::max(1., span * get(Gate) * .01); int64_t i = idx_++ / rep; if (get(Chance) < 100 && 50 + 50 * rng_.bipolar() >= get(Chance)) return; float acc = choice(VelMode) == 2 ? (k % 4 == 0 ? 1.f : k % 2 == 0 ? .72f : .52f) : 0;
    auto play = [&](int q) { auto& a = s[q % n_keys_]; int key = a.key + 12 * (q / n_keys_); if (key > 127) return; float v = choice(VelMode) == 0 ? a.vel : choice(VelMode) == 1 ? .75f : acc; on(a.ch, key, v); later(len, {0, Event::Off, a.ch, uint8_t(key), .5f}); };
    if (mode == 6) { for (int q = 0; q < n_keys_; ++q) play(q + n_keys_ * int(i % oct)); return; } int64_t turn = std::max(1, 2 * n - 2); switch (mode) { case 1: play(n - 1 - int(i % n)); break; case 2: case 3: { int q = int(i % turn); if (q >= n) q = int(turn) - q; play(mode == 2 ? q : n - 1 - q); break; } case 5: play(int(rng_.next() % uint32_t(n))); break; default: play(int(i % n)); }
  }
private:
  void remove(int k) { for (; k + 1 < n_keys_; ++k) keys_[k] = keys_[k + 1]; --n_keys_; }
  Key keys_[64]; int n_keys_ = 0, div_ = -1; int64_t idx_ = 0, own0_ = 0; Clock clk_; bool was_ = false;
};
REGISTER_PROC(Arp)
class Chord final : public MidiFx {
public:
  enum { Kind_, Own, Turn = Own + 5, Open, Strum, Soft };
  static const ProcInfo& describe() { static const ProcInfo i = [] { ProcInfo p{"midi.chord", "Chords", "MIDI effects", Kind::MidiEffect, {{"chord", "Chord", "", 0, 13, 0, Scale::Choice, {"Major", "Minor", "Suspended 2", "Suspended 4", "Major 7", "Minor 7", "Seventh", "Minor 9", "Major 9", "Diminished", "Augmented", "Fifth", "Octave", "Your own"}, "Chord"}}, false, "One key plays a whole chord. Turn it upside down, open it out, or strum it."}; for (int k = 1; k <= 5; ++k) p.params.push_back({"n" + std::to_string(k), "Your own, note " + std::to_string(k + 1), "st", -24, 24, k == 1 ? 7.f : k == 2 ? 12.f : 0.f, Scale::Int, {}, "Your own"}); for (auto& x : std::vector<ParamInfo>{{"turn", "Turn upwards", "", 0, 3, 0, Scale::Int, {}, "Chord"}, {"open", "Open it out", "", 0, 1, 0, Scale::Toggle, {}, "Chord"}, {"strum", "Strum", "ms", 0, 250, 0, Scale::Linear, {}, "Chord"}, {"soft", "Level of added notes", "%", 10, 100, 85, Scale::Linear, {}, "Chord"}}) p.params.push_back(x); return p; }(); return i; }
  Chord() : MidiFx(describe()) {}
protected:
  void forget() override { std::memset(held_, 0, sizeof held_); }
  void take(const Event& e) override {
    if (e.kind != Event::On && e.kind != Event::Off) { out_->add(at_(e)); return; } auto& h = held_[e.ch & 15][e.num & 127]; int id = (e.ch & 15) * 128 + (e.num & 127); if (h.n || e.kind == Event::Off) { cancel(id); for (int k = 0; k < h.n; ++k) if (h.on >> k & 1) off(e.ch, h.key[k]); h = {}; } if (e.kind == Event::Off) return;
    static const int8_t iv[13][5] = {{4, 7}, {3, 7}, {2, 7}, {5, 7}, {4, 7, 11}, {3, 7, 10}, {4, 7, 10}, {3, 7, 10, 14}, {4, 7, 11, 14}, {3, 6}, {4, 8}, {7}, {12}}; int n[6]{0}, c = 1, t = choice(Kind_); if (t == 13) { for (int k = 0; k < 5; ++k) if (int v = int(std::lround(get(Own + k)))) n[c++] = v; } else for (int k = 0; k < 5 && iv[t][k]; ++k) n[c++] = iv[t][k];
    for (int k = 0; k < choice(Turn) && k < c; ++k) n[k] += 12; if (Processor::on(Open) && c > 2) n[1] += 12; std::sort(n, n + c); for (int k = 0; k < c; ++k) { int key = e.num + n[k]; if (key < 0 || key > 127) continue; float v = e.v * (n[k] % 12 ? get(Soft) * .01f : 1.f); int q = h.n++; h.key[q] = uint8_t(key); double d = double(get(Strum)) * .001 * rate_ * k / std::max(1, c - 1); if (d < 1) { on(e.ch, key, v); h.on |= uint8_t(1 << q); } else later(d, {0, Event::On, e.ch, uint8_t(key), v}, id); }
  }
  void played(int src, const Event& e) override { if (src < 0) return; auto& h = held_[src / 128][src % 128]; for (int k = 0; k < h.n; ++k) if (h.key[k] == e.num && !(h.on >> k & 1)) { h.on |= uint8_t(1 << k); return; } }
private:
  struct Held { uint8_t n, on, key[6]; }; Held held_[16][128];
};
REGISTER_PROC(Chord)
class ScaleFx final : public MidiFx {
public:
  enum { Root, Type, How, Shift };
  static const ProcInfo& describe() { static const ProcInfo i{"midi.scale", "Scale", "MIDI effects", Kind::MidiEffect, {{"root", "Key", "", 0, 11, 0, Scale::Choice, {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, "Scale"}, {"type", "Scale", "", 0, 11, 0, Scale::Choice, {"Major", "Minor", "Harmonic minor", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Major pentatonic", "Minor pentatonic", "Blues", "Whole tone", "Diminished"}, "Scale"}, {"how", "Wrong notes", "", 0, 3, 0, Scale::Choice, {"Move to the nearest", "Move up", "Move down", "Leave out"}, "Scale"}, {"shift", "Transpose after", "st", -24, 24, 0, Scale::Int, {}, "Scale"}}, false, "Keeps every note in the scale you choose."}; return i; }
  ScaleFx() : MidiFx(describe()) {}
  static bool in(int key, int root, int type) { static const uint16_t m[12] = {0xAB5, 0x5AD, 0x9AD, 0x6AD, 0x5AB, 0xAD5, 0x6B5, 0x295, 0x4A9, 0x4E9, 0x555, 0xB6D}; return m[type] >> ((key - root + 120) % 12) & 1; }
protected:
  void forget() override { std::memset(map_, 0, sizeof map_); }
  void take(const Event& e) override {
    if (e.kind != Event::On && e.kind != Event::Off && e.kind != Event::PolyPressure) { out_->add(at_(e)); return; } auto& m = map_[e.ch & 15][e.num & 127]; if (e.kind == Event::PolyPressure) { if (m) { Event x = at_(e); x.num = uint8_t(m - 1); out_->add(x); } return; } if (m) { off(e.ch, m - 1); m = 0; } if (e.kind == Event::Off) return;
    int k = e.num, r = choice(Root), t = choice(Type), h = choice(How); if (!in(k, r, t)) { if (h == 3) return; int up = k, dn = k; while (!in(up, r, t)) ++up; while (!in(dn, r, t)) --dn; k = h == 1 ? up : h == 2 ? dn : up - k < k - dn ? up : dn; } k += int(std::lround(get(Shift))); if (k < 0 || k > 127) return; on(e.ch, k, e.v); m = uint8_t(k + 1);
  }
private:
  uint8_t map_[16][128];
};
REGISTER_PROC(ScaleFx)
class Human final : public MidiFx {
public:
  enum { Timing, Vel, Length, Lean };
  static const ProcInfo& describe() { static const ProcInfo i{"midi.human", "Humanise", "MIDI effects", Kind::MidiEffect, {{"timing", "Timing", "ms", 0, 40, 8, Scale::Linear, {}, "Humanise"}, {"vel", "Velocity", "%", 0, 100, 12, Scale::Linear, {}, "Humanise"}, {"length", "Length", "%", 0, 80, 10, Scale::Linear, {}, "Humanise"}, {"lean", "Ahead or behind", "%", -100, 100, 0, Scale::Linear, {}, "Humanise"}}, false, "Moves notes a little early or late and changes how hard they are played. The same place in the song always gets the same changes. To play some notes early it holds everything back by the timing amount, which is made up for during playback."}; return i; }
  Human() : MidiFx(describe()) {}
  int latency() const override { return int(get(Timing) * .001 * rate_ + .5); }
protected:
  void ready(double r, int c) override { ch_ = std::min(c, kMaxCh); for (int k = 0; k < ch_; ++k) wait_[k].prepare(int(r * .045)); }
  void forget() override { std::memset(shift_, 0, sizeof shift_); if (now_ == 0) for (int k = 0; k < ch_; ++k) wait_[k].clear(); }
  void take(const Event& e) override {
    int L = latency(); if (e.kind != Event::On && e.kind != Event::Off) { if (L) later(L, at_(e)); else out_->add(at_(e)); return; } auto& s = shift_[e.ch & 15][e.num & 127];
    if (e.kind == Event::On) { int64_t p = tr_->playing ? tr_->pos + frame_ : now_ + frame_; auto r = [&](int k) { return .5f * (hashRandom(uint32_t(p) * 31u + e.num * 977u + uint32_t(k)) + hashRandom(uint32_t(p) * 57u + e.num * 131u + uint32_t(k) * 7u)); }; double d = L + L * std::clamp(double(r(1)) * 1.2 + get(Lean) * .006, -1., 1.); s = {int32_t(d + .5), true, p + 0, r(3)}; Event x = at_(e); x.v = std::clamp(e.v * (1 + r(2) * get(Vel) * .012f), .02f, 1.f); start_[e.ch & 15][e.num & 127] = now_ + frame_; if (s.d) later(s.d, x); else on(x.ch, x.num, x.v); }
    else if (s.on) { double len = double(now_ + frame_ - start_[e.ch & 15][e.num & 127]), end = s.d + len * s.len * get(Length) * .01; s.on = false; later(std::max(end, s.d - len + 1), at_(e)); }
  }
  void after(Block& b) override { int L = latency(); for (int c = 0; c < std::min(b.channels, ch_); ++c) { wait_[c].push(b.ch[c], b.frames); wait_[c].read(b.frames + L, b.ch[c], b.frames); } }
private:
  struct S { int32_t d; bool on; int64_t p; float len; }; S shift_[16][128]; int64_t start_[16][128]{}; Line wait_[kMaxCh]; int ch_ = 0;
};
REGISTER_PROC(Human)
class Repeat final : public MidiFx {
public:
  enum { Rate, Gate, Times, Fade, Step, Chance, Beat };
  static const ProcInfo& describe() { static const ProcInfo i{"midi.repeat", "Note repeat", "MIDI effects", Kind::MidiEffect, {{"rate", "Note", "", 0, kDivs - 1, Div16, Scale::Choice, divNames(), "Repeat"}, {"gate", "Length", "%", 5, 100, 60, Scale::Linear, {}, "Repeat"}, {"times", "Most repeats (0: no end)", "", 0, 64, 0, Scale::Int, {}, "Repeat"}, {"fade", "Level each time", "%", -30, 30, 0, Scale::Linear, {}, "Repeat"}, {"step", "Pitch each time", "st", -12, 12, 0, Scale::Int, {}, "Repeat"}, {"chance", "Chance", "%", 0, 100, 100, Scale::Linear, {}, "Repeat"}, {"beat", "Line up with the beat", "", 0, 1, 1, Scale::Toggle, {}, "Repeat"}}, false, "Plays a held key again and again in time, for hi-hat rolls, stutters and falling echoes."}; return i; }
  Repeat() : MidiFx(describe()) {}
protected:
  struct K { uint8_t key, ch; float vel; int n; int64_t at; }; // at: when it sounds next, in samples
  void forget() override { kn_ = 0; }
  double samples() const { return divBeats(choice(Rate), *tr_) / inc_; }
  void hit(K& k) { int key = k.key + k.n * int(std::lround(get(Step))); float v = k.vel * std::pow(1 + get(Fade) * .01f, float(k.n)); double d = samples(); if (key >= 0 && key < 128 && v > .02f && (!k.n || get(Chance) >= 100 || 50 + 50 * rng_.bipolar() < get(Chance))) { on(k.ch, key, v); later(std::max(1., d * get(Gate) * .01), {0, Event::Off, k.ch, uint8_t(key), .5f}); } ++k.n; int64_t t = now_ + frame_; if (Processor::on(Beat) && tr_->playing) { double b = beat(frame_), q = divBeats(choice(Rate), *tr_), nx = (std::floor(b / q + 1e-6) + 1) * q; if (k.n == 1 && nx - b < q * .3) nx += q; k.at = t + std::max<int64_t>(1, int64_t(std::ceil((nx - b) / inc_ - 1e-4))); } else k.at = t + std::max<int64_t>(1, int64_t(d + .5)); }
  void take(const Event& e) override {
    if (e.kind == Event::On) { drop1(e); if (kn_ < 64) { keys_[kn_] = {e.num, e.ch, e.v, 0, 0}; hit(keys_[kn_++]); } } else if (e.kind == Event::Off) drop1(e); else out_->add(at_(e)); }
  void drop1(const Event& e) { for (int k = 0; k < kn_; ++k) if (keys_[k].key == e.num && keys_[k].ch == e.ch) { keys_[k] = keys_[--kn_]; return; } }
  int nextStep(int from) override { int64_t s = int64_t(1) << 40; int most = choice(Times); for (int k = 0; k < kn_; ++k) if (!most || keys_[k].n <= most) s = std::min(s, keys_[k].at - now_); return s >= n_ ? 1 << 30 : std::max(from, int(s)); }
  void step() override { int most = choice(Times); for (int k = 0; k < kn_; ++k) if (keys_[k].at - now_ <= frame_ && (!most || keys_[k].n <= most)) hit(keys_[k]); }
private:
  K keys_[64]; int kn_ = 0;
};
REGISTER_PROC(Repeat)
static std::vector<Preset> arpP() { return {{"Straight sixteenths", {"up"}, {}, {}}, {"Rolling octaves", {"up", "wide"}, {{"mode", 2}, {"octaves", 3}, {"gate", 90}}, {}}, {"Swung eighths", {"swing"}, {{"rate", Div8}, {"swing", 50}, {"velmode", 2}}, {}}, {"Random sparks", {"random"}, {{"mode", 5}, {"octaves", 4}, {"chance", 60}, {"gate", 30}}, {}}, {"Chord pulse", {"chords"}, {{"mode", 6}, {"rate", Div8}, {"gate", 40}, {"velmode", 2}}, {}}, {"Held triplets", {"hold"}, {{"rate", Div8t}, {"hold", 1}, {"mode", 4}}, {}}, {"Doubles", {"rhythm"}, {{"repeat", 2}, {"rate", Div32}, {"gate", 50}, {"octaves", 2}}, {}}}; }
static std::vector<Preset> chordP() { return {{"Major", {"simple"}, {}, {}}, {"Minor seventh", {"jazz"}, {{"chord", 5}}, {}}, {"Wide ninth", {"jazz", "wide"}, {{"chord", 8}, {"open", 1}}, {}}, {"Strummed suspended", {"guitar"}, {{"chord", 3}, {"strum", 60}}, {}}, {"Power", {"rock"}, {{"chord", 13}, {"n1", 7}, {"n2", 12}}, {}}, {"House stack", {"dance"}, {{"chord", 7}, {"turn", 1}}, {}}, {"Slow roll", {"harp"}, {{"chord", 4}, {"strum", 220}}, {}}}; }
static std::vector<Preset> scaleP() { return {{"C major", {"major"}, {}, {}}, {"A minor", {"minor"}, {{"root", 9}, {"type", 1}}, {}}, {"D dorian", {"modal"}, {{"root", 2}, {"type", 3}}, {}}, {"Only good notes", {"pentatonic"}, {{"root", 9}, {"type", 8}}, {}}, {"E blues", {"blues"}, {{"root", 4}, {"type", 9}}, {}}, {"Dream sequence", {"strange"}, {{"type", 10}}, {}}, {"Strict C minor", {"minor"}, {{"type", 1}, {"how", 3}}, {}}}; }
static std::vector<Preset> humanP() { return {{"A good player", {"subtle"}, {}, {}}, {"Barely there", {"subtle"}, {{"timing", 3}, {"vel", 6}, {"length", 4}}, {}}, {"Loose", {"strong"}, {{"timing", 20}, {"vel", 30}, {"length", 25}}, {}}, {"Laid back", {"late"}, {{"timing", 18}, {"lean", 70}}, {}}, {"Rushing", {"early"}, {{"timing", 14}, {"lean", -70}}, {}}, {"Only velocity", {"velocity"}, {{"timing", 0}, {"vel", 35}, {"length", 0}}, {}}}; }
static std::vector<Preset> repeatP() { return {{"Sixteenth roll", {"drums"}, {}, {}}, {"Thirty-second build", {"drums", "build"}, {{"rate", Div32}, {"fade", 8}}, {}}, {"Falling echo", {"echo"}, {{"rate", Div8d}, {"fade", -20}, {"times", 8}, {"gate", 90}, {"beat", 0}}, {}}, {"Climbing stairs", {"melody"}, {{"step", 2}, {"times", 7}, {"rate", Div8}}, {}}, {"Triplet hats", {"drums"}, {{"rate", Div16t}, {"gate", 30}}, {}}, {"Glitch", {"random"}, {{"rate", Div64}, {"chance", 55}, {"gate", 50}}, {}}}; }
REGISTER_PRESETS("midi.arp", arpP) REGISTER_PRESETS("midi.chord", chordP) REGISTER_PRESETS("midi.scale", scaleP) REGISTER_PRESETS("midi.human", humanP) REGISTER_PRESETS("midi.repeat", repeatP)
} // namespace daw::inst
