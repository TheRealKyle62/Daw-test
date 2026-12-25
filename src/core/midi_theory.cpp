#include "core/midi_theory.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
namespace daw {
static constexpr uint16_t mk(std::initializer_list<int> v) { uint16_t m = 0; for (int x : v) m = uint16_t(m | 1 << x % 12); return m; }
const std::vector<ScaleDef>& scales() {
  static const std::vector<ScaleDef> v{
    {"Major", mk({0, 2, 4, 5, 7, 9, 11}), 0}, {"Minor", mk({0, 2, 3, 5, 7, 8, 10}), 3}, {"Harmonic minor", mk({0, 2, 3, 5, 7, 8, 11}), 3}, {"Melodic minor", mk({0, 2, 3, 5, 7, 9, 11}), 3},
    {"Dorian", mk({0, 2, 3, 5, 7, 9, 10}), 10}, {"Phrygian", mk({0, 1, 3, 5, 7, 8, 10}), 8}, {"Lydian", mk({0, 2, 4, 6, 7, 9, 11}), 7}, {"Mixolydian", mk({0, 2, 4, 5, 7, 9, 10}), 5}, {"Locrian", mk({0, 1, 3, 5, 6, 8, 10}), 1},
    {"Major pentatonic", mk({0, 2, 4, 7, 9}), 0}, {"Minor pentatonic", mk({0, 3, 5, 7, 10}), 3}, {"Blues", mk({0, 3, 5, 6, 7, 10}), 3}, {"Phrygian dominant", mk({0, 1, 4, 5, 7, 8, 10}), 8}, {"Hungarian minor", mk({0, 2, 3, 6, 7, 8, 11}), 3},
    {"Double harmonic", mk({0, 1, 4, 5, 7, 8, 11}), 0}, {"Whole tone", mk({0, 2, 4, 6, 8, 10}), 0}, {"Diminished, half-whole", mk({0, 1, 3, 4, 6, 7, 9, 10}), 0}, {"Diminished, whole-half", mk({0, 2, 3, 5, 6, 8, 9, 11}), 3}, {"In sen", mk({0, 1, 5, 7, 10}), 8}, {"Hirajoshi", mk({0, 2, 3, 7, 8}), 3}, {"Chromatic", 0xfff, 0}};
  return v;
}
int findScale(const std::string& n) { auto& v = scales(); for (size_t k = 0; k < v.size(); ++k) if (n == v[k].name) return int(k); return -1; }
int keyFifths(const Key& k) { int maj = (k.root + scales()[size_t(k.scale)].majorFrom) % 12, f = maj * 7 % 12; return f > 6 ? f - 12 : f; }
bool keyFlats(const Key& k) { return keyFifths(k) < 0; }
std::string keyName(const Key& k) { return pitchClassName(k.root, keyFlats(k)) + " " + scales()[size_t(k.scale)].name; }

int& middleC() { static int o = 3; return o; }
std::string pitchClassName(int pc, bool flats) { static const char *s[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, *f[] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"}; pc = (pc % 12 + 12) % 12; return flats ? f[pc] : s[pc]; }
std::string pitchName(int p, bool flats) { return pitchClassName(p, flats) + std::to_string(p / 12 - 5 + middleC()); }
static bool parseClass(const char*& s, int& pc) {
  static const int base[] = {9, 11, 0, 2, 4, 5, 7}; char c = *s; if (c >= 'a' && c <= 'g') c = char(c - 32); if (c < 'A' || c > 'G') return false; pc = base[c - 'A']; ++s; while (*s == '#') { ++pc; ++s; } while (*s == 'b') { --pc; ++s; } pc = (pc % 12 + 12) % 12; return true;
}
bool parsePitch(const std::string& t, int& out) {
  const char* s = t.c_str(); while (*s == ' ') ++s; char* e; if ((*s >= '0' && *s <= '9')) { long v = strtol(s, &e, 10); while (*e == ' ') ++e; if (*e || v > 127) return false; out = int(v); return true; }
  const char* q = s; int pc; if (!parseClass(q, pc)) return false; int letter = 0; { const char* r = s; char one[2] = {*r, 0}; const char* o = one; parseClass(o, letter); } int acc = pc - letter; if (acc > 6) acc -= 12; if (acc < -6) acc += 12;
  if (!*q) return false; long oct = strtol(q, &e, 10); if (e == q) return false; while (*e == ' ') ++e; if (*e) return false; long v = (oct + 5 - middleC()) * 12 + letter + acc; if (v < 0 || v > 127) return false; out = int(v); return true;
}
const std::vector<ChordDef>& chordTypes() {
  static const std::vector<ChordDef> v{
    {"", mk({0, 4, 7}), "Major"}, {"m", mk({0, 3, 7}), "Minor"}, {"7", mk({0, 4, 7, 10}), "Seventh"}, {"maj7", mk({0, 4, 7, 11}), "Major seventh"}, {"m7", mk({0, 3, 7, 10}), "Minor seventh"}, {"dim", mk({0, 3, 6}), "Diminished"}, {"dim7", mk({0, 3, 6, 9}), "Diminished seventh"}, {"m7b5", mk({0, 3, 6, 10}), "Half-diminished"},
    {"aug", mk({0, 4, 8}), "Augmented"}, {"sus2", mk({0, 2, 7}), "Suspended second"}, {"sus4", mk({0, 5, 7}), "Suspended fourth"}, {"7sus4", mk({0, 5, 7, 10}), "Seventh suspended"}, {"6", mk({0, 4, 7, 9}), "Sixth"}, {"m6", mk({0, 3, 7, 9}), "Minor sixth"}, {"add9", mk({0, 2, 4, 7}), "Added ninth"}, {"madd9", mk({0, 2, 3, 7}), "Minor added ninth"},
    {"9", mk({0, 2, 4, 7, 10}), "Ninth"}, {"maj9", mk({0, 2, 4, 7, 11}), "Major ninth"}, {"m9", mk({0, 2, 3, 7, 10}), "Minor ninth"}, {"69", mk({0, 2, 4, 7, 9}), "Six-nine"}, {"mMaj7", mk({0, 3, 7, 11}), "Minor, major seventh"}, {"7b5", mk({0, 4, 6, 10}), "Seventh, flat five"}, {"7#5", mk({0, 4, 8, 10}), "Seventh, sharp five"},
    {"7b9", mk({0, 1, 4, 7, 10}), "Seventh, flat nine"}, {"7#9", mk({0, 3, 4, 7, 10}), "Seventh, sharp nine"}, {"11", mk({0, 2, 4, 5, 7, 10}), "Eleventh"}, {"m11", mk({0, 2, 3, 5, 7, 10}), "Minor eleventh"}, {"13", mk({0, 2, 4, 7, 9, 10}), "Thirteenth"}, {"maj7#11", mk({0, 4, 6, 7, 11}), "Major seventh, sharp eleven"}, {"5", mk({0, 7}), "Power chord"}};
  return v;
}
std::string chordName(const Chord& c, bool flats) { if (c.none()) return "N.C."; auto s = pitchClassName(c.root, flats) + chordTypes()[size_t(c.type)].suffix; if (c.bass >= 0 && c.bass != c.root) s += "/" + pitchClassName(c.bass, flats); return s; }
bool parseChord(const std::string& t, Chord& c) {
  std::string x; for (char ch : t) if (ch != ' ') x += ch; double beat = c.beat; c = {}; c.beat = beat; if (x.empty()) return false; if (x == "N.C." || x == "NC" || x == "nc" || x == "-") return true;
  const char* s = x.c_str(); if (!parseClass(s, c.root)) return false; std::string rest = s; auto sl = rest.rfind('/'); if (sl != std::string::npos) { const char* b = rest.c_str() + sl + 1; int pc; if (!parseClass(b, pc) || *b) return false; c.bass = pc; rest.resize(sl); }
  static const std::pair<const char*, const char*> same[] = {{"min", "m"}, {"-", "m"}, {"maj", ""}, {"M", ""}, {"M7", "maj7"}, {"min7", "m7"}, {"-7", "m7"}, {"o", "dim"}, {"o7", "dim7"}, {"+", "aug"}, {"sus", "sus4"}, {"6/9", "69"}, {"minmaj7", "mMaj7"}, {"mM7", "mMaj7"}, {"M9", "maj9"}, {"min9", "m9"}, {"min6", "m6"}};
  for (auto& [a, b] : same) if (rest == a) { rest = b; break; } auto& v = chordTypes(); for (size_t k = 0; k < v.size(); ++k) if (rest == v[k].suffix) { c.type = int(k); return true; } return false;
}
static uint16_t turn(uint16_t m, int by) { by = (by % 12 + 12) % 12; return uint16_t((m << by | m >> (12 - by)) & 0xfff); }
uint16_t chordMask(const Chord& c) { if (c.none()) return 0; auto m = turn(chordTypes()[size_t(c.type)].mask, c.root); if (c.bass >= 0) m = uint16_t(m | 1 << c.bass); return m; }
std::vector<int> chordNotes(const Chord& c, int around) {
  std::vector<int> v; if (c.none()) return v; auto m = chordTypes()[size_t(c.type)].mask; int root = around + (c.root - around % 12); if (root > around + 6) root -= 12; if (root < around - 5) root += 12;
  for (int k = 0; k < 12; ++k) if (m >> k & 1) v.push_back(root + k); int b = c.bass >= 0 ? c.bass : c.root, low = root - 12 + ((b - c.root) % 12 + 12) % 12; if (low >= root) low -= 12; v.insert(v.begin(), low); std::erase_if(v, [](int x) { return x < 0 || x > 127; }); return v;
}
bool detectChord(const std::vector<int>& p, Chord& c) {
  uint16_t m = 0; int low = 128; for (int x : p) { m = uint16_t(m | 1 << x % 12); low = std::min(low, x); } if (!m || !(m & (m - 1))) return false; int bass = low % 12, best = -1; double beat = c.beat;
  auto& types = chordTypes(); for (int r = 0; r < 12; ++r) if (m >> r & 1) for (size_t k = 0; k < types.size(); ++k) {
    uint16_t want = turn(types[k].mask, r); int miss = __builtin_popcount(unsigned(want & ~m)), extra = __builtin_popcount(unsigned(m & ~want)); if (extra) continue; if (miss > 1 || (miss && (want & ~m) != 1 << (r + 7) % 12)) continue; // the fifth may be left out, nothing else
    if (miss && __builtin_popcount(unsigned(want)) < 4) continue; int score = 1000 - miss * 60 - int(k) + (r == bass ? 200 : 0) - 10 * __builtin_popcount(unsigned(want)); if (score > best) { best = score; c = {beat, r, int(k), r == bass ? -1 : bass}; }
  }
  if (best >= 0) return true;
  if (uint16_t up = uint16_t(m & ~(1 << bass)); up & (up - 1)) for (int r = 0; r < 12; ++r) for (size_t k = 0; k < types.size(); ++k) if (up == turn(types[k].mask, r) && __builtin_popcount(unsigned(up)) >= 3) { c = {beat, r, int(k), bass}; return true; } // a plain chord over a foreign bass note
  return false;
}
Key guessKey(const std::vector<Note>& notes) {
  static const double maj[] = {6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88}, mn[] = {6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17}; // how strongly listeners feel each note in a key (Krumhansl and Kessler)
  double h[12] = {}; for (auto& n : notes) if (!n.mute) h[n.pitch % 12] += std::min(n.len, 4.0); double sum = 0; for (double x : h) sum += x; Key k; if (sum <= 0) return k;
  auto fit = [&](const double* pr, int r) { double mh = sum / 12, mp = 0; for (int i = 0; i < 12; ++i) mp += pr[i] / 12; double a = 0, b = 0, c = 0; for (int i = 0; i < 12; ++i) { double x = h[(i + r) % 12] - mh, y = pr[i] - mp; a += x * y; b += x * x; c += y * y; } return b > 0 ? a / std::sqrt(b * c) : 0; };
  double best = -9; for (int r = 0; r < 12; ++r) { if (double f = fit(maj, r); f > best) { best = f; k = {0, r, 0}; } if (double f = fit(mn, r); f > best) { best = f; k = {0, r, 1}; } } return k;
}
std::vector<Chord> chordsFromNotes(const std::vector<Note>& notes, const TempoMap& t, double step) {
  std::vector<Chord> out; if (notes.empty() || step <= 0) return out; double end = 0; for (auto& n : notes) end = std::max(end, n.beat + n.len); auto v = notes; std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.beat < b.beat; }); double longest = 0; for (auto& n : v) longest = std::max(longest, n.len);
  for (double a = v.front().beat; a < end - 1e-6;) {
    int bar = t.barAt(a + 1e-7); double z = std::min(a + step, t.barStart(bar + 1)); if (z <= a + 1e-6) z = a + step; double w[128] = {}; auto it = std::lower_bound(v.begin(), v.end(), a - longest, [](auto& n, double b) { return n.beat < b; });
    for (; it != v.end() && it->beat < z; ++it) if (!it->mute) w[it->pitch] += std::max(0.0, std::min(z, it->beat + it->len) - std::max(a, it->beat)); std::vector<int> p; for (int k = 0; k < 128; ++k) if (w[k] > (z - a) * .2) p.push_back(k); // passing notes do not count
    Chord c; c.beat = a; if (detectChord(p, c)) { if (out.empty() || out.back().root != c.root || out.back().type != c.type || out.back().bass != c.bass) out.push_back(c); } a = z;
  }
  return out;
}

std::vector<Key> keyTrack(const Session& s) {
  std::vector<Key> v; for (auto& j : s.extra["keyTrack"].arr()) if (j.size() >= 3) { int sc = findScale(j.arr()[2].s()); if (sc >= 0) v.push_back({j.arr()[0].d(), int((j.arr()[1].i() % 12 + 12) % 12), sc}); } std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.beat < b.beat; }); return v;
}
void setKeyTrack(Session& s, std::vector<Key> v) { std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.beat < b.beat; }); Json a = Json::array(); for (auto& k : v) a.push(Json::array().push(k.beat).push(k.root).push(scales()[size_t(k.scale)].name)); s.extra.set("keyTrack", a); }
std::vector<Chord> chordTrack(const Session& s) { std::vector<Chord> v; for (auto& j : s.extra["chordTrack"].arr()) if (j.size() >= 2) { Chord c; c.beat = j.arr()[0].d(); if (parseChord(j.arr()[1].s(), c)) v.push_back(c); } std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.beat < b.beat; }); return v; }
void setChordTrack(Session& s, std::vector<Chord> v) { std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.beat < b.beat; }); Json a = Json::array(); for (auto& c : v) a.push(Json::array().push(c.beat).push(chordName(c))); s.extra.set("chordTrack", a); }
template <class T> static const T* lastBefore(const std::vector<T>& v, double b) { auto it = std::upper_bound(v.begin(), v.end(), b + 1e-6, [](double x, const T& k) { return x < k.beat; }); return it == v.begin() ? nullptr : &it[-1]; }
const Key* keyAt(const std::vector<Key>& v, double b) { return lastBefore(v, b); }
const Chord* chordAt(const std::vector<Chord>& v, double b) { auto* c = lastBefore(v, b); return c && c->none() ? nullptr : c; }
void perKey(MidiData& d, Picks& p, const std::vector<Key>& keys, double beat0, const std::function<void(MidiData&, Picks&, const ScaleRef&)>& f) {
  p.resize(d.notes.size()); std::vector<const Key*> at(p.size()); for (size_t k = 0; k < p.size(); ++k) at[k] = p[k] ? keyAt(keys, beat0 + d.notes[k].beat) : nullptr; std::vector<const Key*> seen;
  for (size_t k = 0; k < p.size(); ++k) if (p[k] && std::find(seen.begin(), seen.end(), at[k]) == seen.end()) { seen.push_back(at[k]); Picks q(p.size(), 0); for (size_t i = k; i < p.size(); ++i) q[i] = p[i] && at[i] == at[k]; f(d, q, at[k] ? at[k]->ref() : ScaleRef{}); } // f must keep note order (pitch and velocity edits do)
}
void fitToChords(MidiData& d, Picks& p, const std::vector<Chord>& v, double beat0) { p.resize(d.notes.size()); for (size_t k = 0; k < p.size(); ++k) if (p[k]) if (auto* c = chordAt(v, beat0 + d.notes[k].beat)) d.notes[k].pitch = uint8_t(snapPitch(d.notes[k].pitch, {0, chordMask(*c)})); }
} // namespace daw
