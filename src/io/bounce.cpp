#include "io/bounce.h"
#include "io/resample.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <thread>
namespace daw {
int64_t dayPosition(const Session& s, int64_t at) { int64_t d = std::llround(86400 * s.rate), v = (frameToSamples(s.startFrame, s.rate, s.fps) + at) % d; return v < 0 ? v + d : v; }
bool renderStream(const StreamSpec& o, const MediaPool& pool, const std::function<bool(const float*, int64_t)>& sink, const std::function<bool(double)>& progress, std::string* err) {
  if (o.to <= o.from) { if (err) *err = "There is nothing in that range to export."; return false; } auto n = std::make_shared<Session>(*o.session); int ch = std::clamp(o.channels, 1, kMaxCh);
  if (!o.solo.empty()) { std::set<Id> w(o.solo.begin(), o.solo.end()); for (auto& t : o.session->tracks) if (t->solo != bool(w.count(t->id))) n->edit(t->id)->solo = w.count(t->id); }
  if (o.tail > 0) for (auto& t : o.session->tracks) if (std::any_of(t->clips().begin(), t->clips().end(), [&](auto& c) { return c.end() > o.to; })) { auto& c = n->edit(t->id)->clips(); std::erase_if(c, [&](auto& x) { return x.start >= o.to; }); for (auto& x : c) if (x.end() > o.to) { x.len = o.to - x.start; x.out = {}; } } // nothing new starts while the end rings out
  int64_t lead = std::min<int64_t>(std::max<int64_t>(0, o.from), int64_t(o.realTime ? 0 : n->rate * 4)); Engine e(pool, -1, !o.realTime); e.prepare(n->rate, ch); e.setSession(n); e.locate(o.from - lead); e.play();
  int64_t skip = lead + e.stats.latency, body = o.to - o.from, most = body + int64_t(o.tail * n->rate), done = 0, quiet = 0; std::vector<std::vector<float>> b(size_t(ch), std::vector<float>(2048)); std::vector<float*> p; for (auto& x : b) p.push_back(x.data()); std::vector<float> out(size_t(2048 * ch)), held; auto t0 = std::chrono::steady_clock::now(); int64_t ran = 0;
  while (done < most) {
    e.process(nullptr, 0, p.data(), ch, 2048); ran += 2048; int a = int(std::min<int64_t>(skip, 2048)); skip -= a; int64_t m = std::min<int64_t>(2048 - a, most - done); if (done < body) m = std::min(m, body - done); float pk = 0;
    for (int64_t at = a; m > 0;) { // the block that crosses the end is handed over in two parts
      for (int64_t i = 0; i < m; ++i) for (int c = 0; c < ch; ++c) { float v = b[size_t(c)][size_t(at + i)]; if (!(std::fabs(v) < 1e6f)) v = 0; out[size_t(i * ch + c)] = v; pk = std::max(pk, std::fabs(v)); }
      if (done < body) { if (!sink(out.data(), m)) { if (err) *err = "The disk is full or the file could not be written."; return false; } }
      else { held.insert(held.end(), out.begin(), out.begin() + m * ch); if (pk > 1.5e-5f) { if (!sink(held.data(), int64_t(held.size()) / ch)) { if (err) *err = "The disk is full or the file could not be written."; return false; } held.clear(); quiet = 0; } else quiet += m; }
      done += m; at += m; pk = 0; m = std::min<int64_t>(2048 - at, most - done);
    }
    if (quiet > int64_t(n->rate)) break; if (progress && !progress(std::min(1.0, double(done) / double(body)))) { if (err) *err = "Cancelled."; return false; } if (o.realTime) std::this_thread::sleep_until(t0 + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(double(ran) / n->rate)));
  }
  return true;
}
std::string expandName(const std::string& pat, const NameParts& p) {
  auto two = [](int v, int w) { char b[24]; snprintf(b, sizeof b, "%0*d", w, v); return std::string(b); }; std::string now = nowStamp(), o; for (size_t k = 0; k < pat.size(); ++k) {
    size_t e = pat[k] == '{' ? pat.find('}', k) : pat.npos; if (e == pat.npos) { o += pat[k]; continue; } auto t = pat.substr(k + 1, e - k - 1); std::string v; char b[32]; if (t == "session") v = p.session; else if (t == "name") v = p.name; else if (t == "date") v = now.substr(0, 10); else if (t == "time") v = now.substr(11); else if (t == "number") v = two(p.number, 2); else if (t == "version") v = std::to_string(p.version); else if (t == "rate") { snprintf(b, sizeof b, "%gk", p.rate / 1000); v = b; } else if (t == "bits") v = std::to_string(p.bits); else if (t == "format") v = p.format; else if (t == "start") v = p.start; else { o += pat.substr(k, e - k + 1); k = e; continue; } o += v; k = e;
  }
  std::string r; for (char c : o) if (c != ' ' || (!r.empty() && r.back() != ' ')) r += c; return safeName(r);
}
int nextVersion(const std::string& folder, const std::string& pat, NameParts p, const std::vector<std::string>& exts) { if (pat.find("{version}") == pat.npos) return 1; for (p.version = 1; p.version < 10000; ++p.version) { bool used = false; for (auto& x : exts) used |= fileExists(joinPath(folder, expandName(pat, p) + "." + x)); if (!used) break; } return p.version; }
static const FormatInfo* infoOf(const std::vector<FormatInfo>& v, Format f) { for (auto& x : v) if (x.f == f) return &x; return nullptr; }
// One track with nothing after its own fader: no sends, no buses, and a master that changes nothing.
static SessionPtr aloneSession(const Session& s, Id id, int ch) {
  auto n = std::make_shared<Session>(s); bool side = false; if (auto* t = s.track(id)) for (auto& i : t->inserts) side |= i.side != 0; std::vector<TrackPtr> keep; std::set<Id> need{id}; if (side) for (auto& t : s.tracks) need.insert(t->id); else for (auto& t : s.tracks) if (t->kind == TrackKind::Vca || t->kind == TrackKind::Folder) need.insert(t->id);
  auto* me = s.track(id); std::set<Id> feeds{id}; if (me && me->kind == TrackKind::Aux) for (bool more = true; more;) { more = false; for (auto& t : s.tracks) if (!feeds.count(t->id)) { bool f = feeds.count(t->out); for (Id o : t->outs) f |= feeds.count(o) > 0; for (auto& x : t->sends) f |= feeds.count(x.dest) > 0; if (f) { feeds.insert(t->id); need.insert(t->id); more = true; } } }
  for (auto& t : s.tracks) { if (t->kind == TrackKind::Master) { Track m; m.id = t->id; m.name = t->name; m.kind = TrackKind::Master; m.channels = ch; keep.push_back(std::make_shared<Track>(m)); } else if (need.count(t->id)) { if (t->id == id) { Track x = *t; x.out = 0; x.outs.clear(); x.sends.clear(); x.solo = true; keep.push_back(std::make_shared<Track>(x)); } else if (t->solo) { Track x = *t; x.solo = false; keep.push_back(std::make_shared<Track>(x)); } else keep.push_back(t); } } n->tracks = std::move(keep); return n;
}
bool runBounce(const BounceSpec& s, const MediaPool& pool, BounceReport& r, std::string* err, const std::function<bool(double)>& progress) {
  auto bad = [&](const std::string& m) { if (err) *err = m; return false; }; if (!s.session || s.to <= s.from) return bad("There is nothing in that range to export."); if (s.targets.empty()) return bad("Choose at least one format."); if (s.what != BounceSpec::Mix && s.items.empty()) return bad("Choose at least one track."); if (!makeFolder(s.folder, err)) return false;
  const Session& S = *s.session; auto formats = writableFormats(); std::vector<std::string> exts; for (auto& t : s.targets) { auto* f = infoOf(formats, t.format); if (!f) return bad("That format is not available."); if (!f->why.empty()) return bad(std::string(f->name) + " cannot be written on this computer. " + f->why); exts.push_back(f->ext); }
  struct Clean { std::vector<std::string> f; ~Clean() { for (auto& x : f) removeFile(x); } } clean; // declared before the takes, so their files are let go first
  int64_t h = int64_t(s.handles * S.rate), from = std::max<int64_t>(0, s.from - h), to = s.to + h; struct Take { std::string name, tmp; int ch; std::unique_ptr<AudioWriter> w; LoudnessResult l; PcmPtr pcm; }; std::vector<Take> takes; std::vector<Id> items = s.what == BounceSpec::Mix ? std::vector<Id>{0} : s.items;
  const double parts = double(items.size()) * 1.35; double base = 0; NameParts np; np.session = S.name; np.start = frameToTimecode(S.startFrame + samplesToFrame(from, S.rate, S.fps), S.fps); std::replace(np.start.begin(), np.start.end(), ':', '.'); std::replace(np.start.begin(), np.start.end(), ';', '.');
  for (Id id : items) {
    Take t; auto* tr = S.track(id); if (id && !tr) continue; t.name = tr ? tr->name : ""; t.ch = s.channels; if (s.what == BounceSpec::Tracks && s.monoAsMono && tr->channels == 1) t.ch = 1; StreamSpec st; st.session = s.session; st.from = from; st.to = to; st.tail = s.tail; st.channels = t.ch; st.realTime = s.realTime;
    if (s.what == BounceSpec::Tracks) st.session = aloneSession(S, id, t.ch); else { if (id) st.solo = {id}; if (!s.masterFx) { auto n = std::make_shared<Session>(S); for (auto& x : S.tracks) if (x->kind == TrackKind::Master) n->edit(x->id)->inserts.clear(); st.session = n; } }
    t.tmp = freePath(s.folder, "~bounce", "tmp"); WriteSpec w; w.path = t.tmp; w.bits = 32; w.channels = t.ch; w.rate = S.rate; t.w = makeWriter(w, err); if (!t.w) return false; clean.f.push_back(t.tmp); LoudnessMeter m; m.prepare(S.rate, t.ch);
    if (!renderStream(st, pool, [&](const float* x, int64_t n) { m.addInterleaved(x, n); return t.w->write(x, n); }, [&](double p) { return !progress || progress((base + p) / parts); }, err)) return false; if (!t.w->finish(err)) return false; t.w.reset(); float zero[64 * kMaxCh]{}; t.l = m.result(); m.addInterleaved(zero, 64); t.l.truePeak = m.truePeak(); t.pcm = mapPcm(t.tmp, err); if (!t.pcm) return false; takes.push_back(std::move(t)); base += 1;
  }
  auto want = [&](const LoudnessResult& l) { if (s.level == BounceSpec::Loudness) return loudnessGain(l, s.lufs, s.ceiling); if (s.level == BounceSpec::Peak && l.truePeak > kNoLoudness) return s.ceiling - l.truePeak; return 0.0; }; double shared = 1e9; if (s.together && takes.size() > 1) for (auto& t : takes) if (t.l.truePeak > kNoLoudness) shared = std::min(shared, want(t.l)); if (shared > 1e8) shared = 0;
  double step = double(takes.size()) * .35 / double(std::max<size_t>(1, takes.size() * s.targets.size())); int number = s.number; for (auto& t : takes) {
    double g = s.together && takes.size() > 1 ? shared : want(t.l); float k = float(std::pow(10, g / 20)); np.name = t.name; np.number = number++; NameParts v = np; v.bits = s.targets[0].bits; v.rate = S.rate; v.format = infoOf(formats, s.targets[0].format)->name; np.version = nextVersion(s.folder, s.naming, v, exts); std::string pat = s.naming; if (takes.size() > 1 && pat.find("{name}") == pat.npos && pat.find("{number}") == pat.npos) pat += " {name}";
    for (auto& o : s.targets) {
      auto* f = infoOf(formats, o.format); double rate = o.rate > 0 ? o.rate : S.rate; np.rate = rate; np.bits = o.bits; np.format = f->name; WriteSpec w; w.path = freePath(s.folder, expandName(pat, np), f->ext); w.format = o.format; w.bits = o.bits; w.kbps = o.kbps; w.channels = t.ch; w.rate = rate; w.dither = s.dither; w.meta = s.meta; if (w.meta.tags["title"].empty()) w.meta.tags["title"] = t.name.empty() ? S.name : t.name; if (s.stamp) { w.meta.stamp = std::llround(double(dayPosition(S, from)) * rate / S.rate); if (w.meta.originator.empty()) w.meta.originator = "DAW"; auto n = nowStamp(); w.meta.date = n.substr(0, 10); w.meta.time = n.substr(11); std::replace(w.meta.time.begin(), w.meta.time.end(), '.', ':'); }
      w.frames = Resampler::framesOut(t.pcm->frames, S.rate, rate); auto out = makeWriter(w, err); if (!out) return false; Resampler rs(S.rate, rate, t.ch); std::vector<float> a, b; int64_t over = 0; auto send = [&] { if (o.bits != 32) for (float x : b) over += std::fabs(x) > 1.f; return b.empty() || out->write(b.data(), int64_t(b.size()) / t.ch); };
      for (int64_t at = 0; at < t.pcm->frames;) { int64_t n = std::min<int64_t>(65536, t.pcm->frames - at); a.assign(t.pcm->data + at * t.ch, t.pcm->data + (at + n) * t.ch); if (k != 1) for (float& x : a) x *= k; b.clear(); rs.push(a.data(), n, b); if (!send()) { if (out->finish(err) || (err && err->empty())) bad("The disk is full or the file could not be written."); return false; } at += n; if (progress && !progress((base + step * double(at) / double(t.pcm->frames)) / parts)) return bad("Cancelled."); }
      b.clear(); rs.finish(b); if (!send() || !out->finish(err)) return false; base += step; BounceFile x; x.path = w.path; x.item = t.name; x.heard = t.l; for (double* d : {&x.heard.integrated, &x.heard.momentaryMax, &x.heard.shortMax, &x.heard.truePeak, &x.heard.samplePeak}) if (*d > kNoLoudness) *d += g; x.gainDb = g; x.clipped = over; x.seconds = double(t.pcm->frames) / S.rate; r.files.push_back(x);
      if (over) r.notes.push_back(fileName(w.path) + " clips: " + std::to_string(over) + " samples were too loud and were cut off. Lower the master, or turn on peak or loudness levelling.");
    }
    if (s.level == BounceSpec::Loudness && t.l.integrated > kNoLoudness && t.l.integrated + g < s.lufs - .1) { char m[200]; snprintf(m, sizeof m, "%s reaches %.1f LUFS, not %.1f, because louder would push its true peak over %.1f dB.", t.name.empty() ? "The mix" : t.name.c_str(), t.l.integrated + g, s.lufs, s.ceiling); r.notes.push_back(m); } t.pcm.reset();
  }
  takes.clear(); return true;
}
std::string BounceReport::text(const BounceSpec& s) const {
  std::string o = "Bounce report: " + s.session->name + "\r\nMade " + plainTime(nowSeconds()) + "\r\n\r\n"; char b[256]; auto v = [](double x) { char t[24]; if (x <= kNoLoudness) return std::string("-"); snprintf(t, sizeof t, "%.1f", x); return std::string(t); };
  for (auto& f : files) { snprintf(b, sizeof b, "\r\n  Length %s   Integrated %s LUFS   Range %.1f LU   True peak %s dBTP   Short-term max %s LUFS   Gain applied %+.1f dB\r\n", formatMinSec(f.seconds).c_str(), v(f.heard.integrated).c_str(), f.heard.range, v(f.heard.truePeak).c_str(), v(f.heard.shortMax).c_str(), f.gainDb); o += fileName(f.path) + b; } if (!notes.empty()) o += "\r\nWorth checking\r\n"; for (auto& n : notes) o += "  " + n + "\r\n"; return o;
}
} // namespace daw
