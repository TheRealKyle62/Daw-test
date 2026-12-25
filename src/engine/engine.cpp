#include "engine/engine.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <immintrin.h>
#include <set>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
namespace daw {
using clk = std::chrono::steady_clock;
static void promoteThread() {
#ifdef _WIN32
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
#endif
}
struct BypassDelay;
struct ProcSlot { std::shared_ptr<Processor> p; std::string type, state; int channels = 0; double rate = 0; std::shared_ptr<BypassDelay> bd; };
struct BypassDelay { std::vector<float> ring; int len = 0, at = 0; };
struct NodeState { std::shared_ptr<Meter> meter = std::make_shared<Meter>(); float vol = 0; bool fresh = true; float sq[kMaxCh]{}; int hold = 0; };
struct EdgeState { // delay line and gain ramp for one connection
  std::vector<float> ring; int len = 0, at = 0, ch = 0; float m[kMaxCh][kMaxCh]{}; bool fresh = true;
};
struct TimedEvent { int64_t t; Event e; };
struct CompiledClip { Clip c; PcmPtr pcm; int64_t fadeIn, fadeOut; FadeCurve in, out; int64_t phase = 0, edgeIn = 0, edgeOut = 0; };
struct ParamAuto { std::shared_ptr<ProcSlot> slot; int param; Curve pts; };
struct Edge { int src = -1; bool pre = false, sidechain = false; int slotSide = -1; int delay = 0; float gain = 1; float pan = 0; Curve volA, panA, muteA; bool useTrackPan = false; std::shared_ptr<EdgeState> st; };
struct GNode {
  TrackPtr t; int ch = 2; std::vector<Edge> in; std::vector<int> outs; std::vector<CompiledClip> clips; std::vector<TimedEvent> ev; std::vector<std::shared_ptr<ProcSlot>> fx; std::vector<bool> byp; std::vector<std::shared_ptr<BypassDelay>> bd; std::vector<int> sideEdge; std::shared_ptr<EdgeState> hw; int hwDelay = 0;
  std::vector<ParamAuto> pa; std::vector<const Curve*> vols, mutes; float baseDb = 0; bool baseMute = false; bool toHw = false; int lat = 0, preLat = 0; bool isInstr = false; int monitorIn = -1;
  std::shared_ptr<NodeState> st; std::atomic<int> pending{0};
  alignas(32) float pre[kMaxCh][kBlock]; alignas(32) float post[kMaxCh][kBlock]; float panEnd = 0;
};
struct Graph { SessionPtr s; std::vector<std::unique_ptr<GNode>> n; std::vector<int> roots; std::vector<TrackPtr> keep; int latency = 0; float law = -3; };

static bool isRouting(const Track& t) { return t.audible() || (t.kind == TrackKind::Folder && t.extra["routing"].b()); }
static Id masterOf(const Session& s) { for (auto& t : s.tracks) if (t->kind == TrackKind::Master) return t->id; return 0; }
static void eachDest(const Session& s, const Track& t, const std::function<void(Id)>& f) {
  if (t.kind != TrackKind::Master) { f(t.out ? t.out : masterOf(s)); for (Id o : t.outs) f(o); }
  else if (t.out) f(t.out);
  for (auto& x : t.sends) f(x.dest);
}
bool wouldFeedBack(const Session& s, Id from, Id to) {
  std::set<Id> seen; std::vector<Id> q{to};
  while (!q.empty()) {
    Id a = q.back(); q.pop_back(); if (!a || !seen.insert(a).second) continue; if (a == from) return true;
    if (auto* t = s.track(a)) eachDest(s, *t, [&](Id d) { q.push_back(d); });
    for (auto& t : s.tracks) for (auto& i : t->inserts) if (i.side == a) q.push_back(t->id);
  }
  return false;
}
void panMatrix(int sc, int dc, float pan, float law, float m[kMaxCh][kMaxCh]) {
  for (int a = 0; a < kMaxCh; ++a) for (int b = 0; b < kMaxCh; ++b) m[a][b] = 0;
  pan = std::clamp(pan, -1.f, 1.f);
  if (dc == 1) { for (int b = 0; b < sc; ++b) m[0][b] = sc == 1 ? 1.f : 0.5f; return; }
  if (sc == 1) { // the exponent makes the centre sit at the chosen law
    float e = -law / 3.0103f, x = (pan + 1) * 0.785398163f; m[0][0] = std::pow(std::max(0.f, std::cos(x)), e); m[1][0] = std::pow(std::max(0.f, std::sin(x)), e); return;
  }
  int k = std::min(sc, dc); for (int a = 0; a < k; ++a) m[a][a] = 1;
  if (pan > 0) m[0][0] = std::cos(pan * 1.57079633f); else if (pan < 0) m[1][1] = std::cos(pan * 1.57079633f); // balance
  if (sc >= 6 && dc == 2) { const float h = 0.70710678f; m[0][2] = m[1][2] = h; m[0][4] = m[1][5] = h; if (sc >= 8) m[0][6] = m[1][7] = h; } // ITU fold-down, LFE left out
}
static void edgeKey(std::string& k, Id a, Id b, int kind, Id which) { char s[96]; snprintf(s, sizeof s, "%llu>%llu:%d:%llu", (unsigned long long)a, (unsigned long long)b, kind, (unsigned long long)which); k = s; }

Engine::Engine(const MediaPool& pool, int threads, bool offline) : pool_(pool), offline_(offline) {
  ready_.reset(new std::atomic<int>[cap_]); left_.reset(new std::atomic<int>[cap_]);
  if (threads < 0) threads = std::clamp(int(std::thread::hardware_concurrency()) - 1, 0, 15);
  for (int k = 0; k < threads; ++k) pool2_.emplace_back([this](std::stop_token st) { helper(st); });
  prepare(48000, 2);
}
Engine::~Engine() {
  for (auto& t : pool2_) t.request_stop();
  wake_.release(int(pool2_.size())); pool2_.clear();
  delete next_.exchange(nullptr); delete cur_; Graph* g; while (trash_.pop(g)) delete g;
}
void Engine::prepare(double rate, int outCh) { rate_ = rate; outCh_ = std::clamp(outCh, 1, kMaxCh); tr_.rate = rate; tr_.offline = offline_; if (last_) setSession(last_->s); }
void Engine::play() { cmds_.push({Cmd::Play, false, 0, 0}); }
void Engine::stop() { cmds_.push({Cmd::Stop, false, 0, 0}); }
void Engine::locate(int64_t p) { cmds_.push({Cmd::Locate, false, p, 0}); }
void Engine::setLoop(bool on, int64_t a, int64_t b) { cmds_.push({Cmd::Loop, on && b - a >= 64, a, b}); }
void Engine::midi(Id t, Event e) { live_.push({t, e}); }
std::shared_ptr<Processor> Engine::processor(Id i) const { auto f = procs_.find(i); return f == procs_.end() ? nullptr : f->second->p; }
std::shared_ptr<Meter> Engine::meter(Id t) const { auto f = nodes_.find(t); return f == nodes_.end() ? nullptr : f->second->meter; }
int Engine::trackLatency(Id t) const { if (last_) for (auto& n : last_->n) if (n->t->id == t) return n->lat; return 0; }

static void flattenMidi(GNode& g, const Session& s) {
  uint64_t rnd = 0x9E3779B97F4A7C15ull;
  for (auto& c : g.t->clips()) {
    if (!c.midi || c.mute || c.len <= 0) continue;
    int64_t reps = c.loopLen > 0 ? (c.len + c.loopLen - 1) / c.loopLen : 1;
    for (int64_t r = 0; r < std::min<int64_t>(reps, 20000); ++r) {
      int64_t base = c.start - c.offset + r * c.loopLen, a = c.start + r * c.loopLen, z = c.loopLen > 0 ? std::min(a + c.loopLen, c.end()) : c.end();
      double b0 = s.tempo->samplesToBeats(base); auto at = [&](double b) { return s.tempo->beatsToSamples(b0 + b); };
      for (auto& n : c.midi->notes) {
        rnd ^= rnd << 13; rnd ^= rnd >> 7; rnd ^= rnd << 17; if (n.mute || (n.prob < 1 && float(rnd >> 40) / float(1 << 24) >= n.prob)) continue;
        int64_t t = at(n.beat); if (t < a || t >= z) continue; int64_t e = std::min(std::max(at(n.beat + n.len), t + 1), z);
        g.ev.push_back({t, {0, Event::On, n.ch, n.pitch, float(n.vel) / 127}}); g.ev.push_back({e, {0, Event::Off, n.ch, n.pitch, float(n.relVel) / 127}});
      }
      static const Event::Kind kinds[] = {Event::CC, Event::Bend, Event::Pressure, Event::PolyPressure, Event::Program};
      for (auto& k : c.midi->ctl) if (k.kind < 5) { int64_t t = at(k.beat); if (t >= a && t < z) g.ev.push_back({t, {0, kinds[k.kind], k.ch, k.num, k.v}}); }
    }
  }
  std::stable_sort(g.ev.begin(), g.ev.end(), [](auto& a, auto& b) { return a.t != b.t ? a.t < b.t : int(a.e.kind == Event::Off) > int(b.e.kind == Event::Off); });
}
void Engine::setSession(SessionPtr s) {
  collect(); problems_.clear();
  auto* G = new Graph; G->s = s; G->keep = s->tracks; G->law = float(s->extra["panLaw"].d(-3)); bool noFx = s->extra["safeMode"].b();
  bool anySolo = false; for (auto& t : s->tracks) anySolo |= t->solo;
  // Which tracks are heard: soloed ones, everything they pass through and everything feeding them.
  std::set<Id> heard; if (anySolo) {
    std::vector<Id> down, up; for (auto& t : s->tracks) { bool so = t->solo; for (Id v = t->vca, k = 0; v && k < 16; ++k) { auto* x = s->track(v); if (!x) break; so |= x->solo; v = x->vca; } for (Id v = t->folder, k = 0; v && k < 16; ++k) { auto* x = s->track(v); if (!x) break; so |= x->solo; v = x->folder; } if (so) { down.push_back(t->id); up.push_back(t->id); } }
    std::set<Id> d, u; while (!down.empty()) { Id a = down.back(); down.pop_back(); if (!d.insert(a).second) continue; if (auto* t = s->track(a)) eachDest(*s, *t, [&](Id x) { if (x) down.push_back(x); }); }
    while (!up.empty()) { Id a = up.back(); up.pop_back(); if (!u.insert(a).second) continue; for (auto& t : s->tracks) if (t->kind != TrackKind::Master) eachDest(*s, *t, [&](Id x) { if (x == a) up.push_back(t->id); }); }
    heard = d; heard.insert(u.begin(), u.end());
  }
  std::unordered_map<Id, int> at; std::unordered_map<Id, std::shared_ptr<ProcSlot>> keepP; std::unordered_map<Id, std::shared_ptr<NodeState>> keepN; std::unordered_map<std::string, std::shared_ptr<EdgeState>> keepE;
  std::vector<std::unique_ptr<GNode>> nodes;
  for (auto& t : s->tracks) {
    if (!t->active || !isRouting(*t)) continue;
    auto n = std::make_unique<GNode>(); n->t = t; n->ch = std::clamp(t->channels, 1, kMaxCh); auto& st = keepN[t->id]; if (auto f = nodes_.find(t->id); f != nodes_.end()) st = f->second; else st = std::make_shared<NodeState>(); n->st = st; st->meter->channels = n->ch;
    n->baseDb = t->volDb; n->baseMute = t->mute || (anySolo && !t->soloSafe && t->kind != TrackKind::Master && !heard.count(t->id));
    auto laneOf = [&](const Track& x, const char* k) -> const Curve* { auto* l = x.lane(k); return l && l->on && x.autoMode != AutoMode::Off && !l->pts.empty() ? &l->pts : nullptr; };
    if (auto* c = laneOf(*t, "vol")) { n->vols.push_back(c); n->baseDb = 0; }
    if (auto* c = laneOf(*t, "mute")) { n->mutes.push_back(c); }
    Id v = t->vca; for (int k = 0; v && k < 16; ++k) { auto* x = s->track(v); if (!x || x->kind != TrackKind::Vca) break; if (auto* c = laneOf(*x, "vol")) n->vols.push_back(c); else n->baseDb += x->volDb; if (auto* c = laneOf(*x, "mute")) n->mutes.push_back(c); n->baseMute |= x->mute; v = x->vca; }
    n->isInstr = t->kind == TrackKind::Instrument; if (n->isInstr) flattenMidi(*n, *s);
    if (t->monitor && t->input.rfind("in:", 0) == 0) n->monitorIn = atoi(t->input.c_str() + 3);
    for (auto& c : t->clips()) {
      if (c.mute || c.midi || !c.media || c.len <= 0) continue; auto pcm = pool_.get(c.media); if (!pcm || !pcm->frames) continue;
      n->clips.push_back({c, pcm, std::min(c.in.len, c.len), std::min(c.out.len, c.len), fadeCurve(c, true), fadeCurve(c, false), loopPhase(c)});
    }
    sort(n->clips.begin(), n->clips.end(), [](auto& a, auto& b) { return a.c.start < b.c.start; });
    for (size_t k = 0; k < n->clips.size(); ++k) { // a bare edge clicks, so it gets a short fade (32 samples unless the session says otherwise) unless the file itself starts or ends there or the next clip carries straight on
      auto& c = n->clips[k]; const Clip& x = c.c; bool l = k && joins(n->clips[k - 1].c, x), r = k + 1 < n->clips.size() && joins(x, n->clips[k + 1].c);
      int64_t e = std::min<int64_t>(std::clamp<int64_t>(s->extra["edgeFade"].i(32), 0, 4800), x.len / 2), span = x.loopLen > 0 ? x.loopLen : x.len, f = x.offset + c.phase, z = x.offset + (x.loopLen > 0 ? (c.phase + x.len - 1) % span : x.len - 1); if (x.reverse) { f = c.pcm->frames - 1 - (2 * x.offset + span - 1 - f); z = c.pcm->frames - 1 - (2 * x.offset + span - 1 - z); }
      if (!l && f > 0 && (!c.fadeIn || c.in.at(0) > 0)) c.edgeIn = e; if (!r && z < c.pcm->frames - 1 && (!c.fadeOut || c.out.at(0) > 0)) c.edgeOut = e;
    }
    for (auto& i : t->inserts) {
      std::shared_ptr<ProcSlot> sl; if (auto f = procs_.find(i.id); f != procs_.end() && f->second->type == i.type && f->second->channels == n->ch && f->second->rate == rate_) sl = f->second;
      std::string st = i.state.isNull() ? "" : i.state.dump();
      if (!sl) {
        auto p = noFx ? nullptr : ProcRegistry::get().make(i.type); if (!p) { if (!noFx) problems_.push_back(t->name + ": the effect \"" + (i.name.empty() ? i.type : i.name) + "\" is not available, so it is passed through."); continue; }
        if (!st.empty()) p->loadState(i.state); for (auto& [k, v] : i.params) if (int x = p->find(k); x >= 0) p->set(x, v);
        p->prepare(rate_, n->ch); p->reset(); sl = std::make_shared<ProcSlot>(); sl->p = std::move(p); sl->type = i.type; sl->channels = n->ch; sl->rate = rate_; sl->state = st;
      } else if (sl->state != st) { sl->p->loadState(i.state); sl->state = st; }
      std::set<std::string> autod; for (auto& l : t->autos) if (l.on && t->autoMode != AutoMode::Off && !l.pts.empty()) { std::string pre = "ins:" + std::to_string(i.id) + ":"; if (l.target.rfind(pre, 0) == 0) { std::string id = l.target.substr(pre.size()); if (int x = sl->p->find(id); x >= 0) { n->pa.push_back({sl, x, l.pts}); autod.insert(id); } } }
      for (size_t k = 0; k < sl->p->info().params.size(); ++k) { auto& pi = sl->p->info().params[k]; if (autod.count(pi.id)) continue; auto f = i.params.find(pi.id); sl->p->set(int(k), f == i.params.end() ? pi.def : f->second); }
      keepP[i.id] = sl; if (int l = sl->p->latency(); l > 0 && (!sl->bd || sl->bd->len != l)) { sl->bd = std::make_shared<BypassDelay>(); sl->bd->len = l; sl->bd->ring.assign(size_t(l * n->ch), 0.f); }
      n->fx.push_back(sl); n->byp.push_back(i.bypass); n->bd.push_back(sl->p->latency() > 0 ? sl->bd : nullptr); n->sideEdge.push_back(-1); if (i.side) n->sideEdge.back() = -2 - int(n->fx.size() - 1);
    }
    at[t->id] = int(nodes.size()); nodes.push_back(std::move(n));
  }
  // Connections
  Id master = masterOf(*s);
  auto link = [&](int a, Id dest, Edge e, int kind, Id which) -> int {
    auto f = at.find(dest); if (f == at.end()) return -1; if (f->second == a) { problems_.push_back(nodes[size_t(a)]->t->name + " feeds itself, so that connection is off."); return -1; }
    std::string k; edgeKey(k, nodes[size_t(a)]->t->id, dest, kind, which); auto& st = keepE[k]; if (auto o = edges_.find(k); o != edges_.end()) st = o->second; else st = std::make_shared<EdgeState>();
    e.src = a; e.st = st; auto& d = *nodes[size_t(f->second)]; d.in.push_back(std::move(e)); return int(d.in.size()) - 1;
  };
  for (size_t a = 0; a < nodes.size(); ++a) {
    auto& t = *nodes[a]->t; const AutoLane* pl = t.lane("pan"); bool pa = pl && pl->on && t.autoMode != AutoMode::Off && !pl->pts.empty();
    auto mainEdge = [&] { Edge e; e.pan = t.pan; e.useTrackPan = true; if (pa) e.panA = pl->pts; return e; };
    if (t.kind == TrackKind::Master && !t.out) nodes[a]->toHw = true;
    else { Id d = t.out ? t.out : master; if (!d || !at.count(d)) nodes[a]->toHw = true; else link(int(a), d, mainEdge(), 0, 0); }
    for (Id o : t.outs) link(int(a), o, mainEdge(), 1, o);
    for (auto& x : t.sends) {
      Edge e; e.pre = x.pre; e.pan = x.pan; e.gain = x.mute ? 0.f : dbToGain(x.db); std::string p = "send:" + std::to_string(x.id) + ":";
      auto get = [&](const char* w, Curve& c) { if (auto* l = t.lane(p + w); l && l->on && t.autoMode != AutoMode::Off) c = l->pts; }; get("vol", e.volA); get("pan", e.panA); get("mute", e.muteA);
      if (!e.volA.empty()) e.gain = 1; link(int(a), x.dest, std::move(e), 2, x.id);
    }
  }
  for (auto& n : nodes) { size_t fx = 0; for (auto& i : n->t->inserts) { if (fx >= n->fx.size() || keepP.find(i.id) == keepP.end() || keepP[i.id] != n->fx[fx]) continue; if (i.side) { int e = -1; if (auto f = at.find(i.side); f != at.end()) { Edge x; x.sidechain = true; e = link(f->second, n->t->id, std::move(x), 3, i.id); } n->sideEdge[fx] = e; } ++fx; } }
  // Order by depth-first sort, cutting any loop.
  std::vector<int> mark(nodes.size(), 0), order; std::function<void(int)> visit = [&](int k) {
    mark[size_t(k)] = 1; auto& n = *nodes[size_t(k)];
    for (size_t e = 0; e < n.in.size(); ++e) { int sr = n.in[e].src; if (sr < 0) continue; if (mark[size_t(sr)] == 1) { problems_.push_back("Feedback loop: " + nodes[size_t(sr)]->t->name + " into " + n.t->name + " is switched off."); n.in[e].src = -1; } else if (!mark[size_t(sr)]) visit(sr); }
    mark[size_t(k)] = 2; order.push_back(k);
  };
  for (size_t k = 0; k < nodes.size(); ++k) if (!mark[k]) visit(int(k));
  // Delay compensation: each input waits for the latest one.
  for (int k : order) {
    auto& n = *nodes[size_t(k)]; int64_t in = 0; auto eff = [&](const Edge& e) { return int64_t(nodes[size_t(e.src)]->lat) - nodes[size_t(e.src)]->t->delay; };
    for (auto& e : n.in) if (e.src >= 0) in = std::max(in, eff(e));
    for (auto& e : n.in) if (e.src >= 0) e.delay = int(std::clamp<int64_t>(in - eff(e), 0, 1 << 22));
    n.preLat = int(in); int l = n.preLat; for (size_t f = 0; f < n.fx.size(); ++f) l += n.fx[f]->p->latency(); // bypassed effects keep their delay so nothing shifts
    n.lat = l; if (n.toHw) G->latency = std::max(G->latency, l);
  }
  std::vector<int> pos(nodes.size()); for (size_t k = 0; k < order.size(); ++k) pos[size_t(order[k])] = int(k);
  G->n.resize(nodes.size()); for (size_t k = 0; k < nodes.size(); ++k) G->n[size_t(pos[k])] = std::move(nodes[k]);
  for (size_t k = 0; k < G->n.size(); ++k) {
    std::set<int> srcs; for (auto& e : G->n[k]->in) if (e.src >= 0) { e.src = pos[size_t(e.src)]; srcs.insert(e.src); int need = (e.delay + kBlock); auto& st = *e.st; int c = G->n[size_t(e.src)]->ch;
        if (st.len != need || st.ch != c) { auto ns = std::make_shared<EdgeState>(); ns->len = need; ns->ch = c; ns->ring.assign(size_t(need * c), 0.f); for (auto& kv : keepE) if (kv.second == e.st) kv.second = ns; e.st = ns; }
      }
    if (auto& n = *G->n[k]; n.toHw) { // outputs line up with each other too
      n.hwDelay = G->latency - n.lat; std::string key; edgeKey(key, n.t->id, 0, 9, 0); auto& st = keepE[key]; if (auto o = edges_.find(key); o != edges_.end() && o->second->len == n.hwDelay && o->second->ch == n.ch) st = o->second; else { st = std::make_shared<EdgeState>(); st->len = n.hwDelay; st->ch = n.ch; st->ring.assign(size_t(n.hwDelay * n.ch), 0.f); } n.hw = st;
    }
    for (int x : srcs) G->n[size_t(x)]->outs.push_back(int(k));
    G->n[k]->pending = int(srcs.size()); if (srcs.empty()) G->roots.push_back(int(k));
  }
  procs_ = std::move(keepP); nodes_ = std::move(keepN); edges_ = std::move(keepE); stats.latency = G->latency; stats.nodes = int(G->n.size());
  // The main thread keeps a light copy for queries; the audio thread owns G.
  auto q = std::make_shared<Graph>(); q->s = s; q->latency = G->latency; for (auto& n : G->n) { auto m = std::make_unique<GNode>(); m->t = n->t; m->lat = n->lat; m->clips = n->clips; q->n.push_back(std::move(m)); } last_ = std::move(q);
  delete next_.exchange(G, std::memory_order_acq_rel); // a graph the audio thread never took can go at once
}
void Engine::collect() {
  Graph* g; while (trash_.pop(g)) delete g;
  if (!last_ || offline_) return; int64_t p = position(), w = int64_t(rate_ * 2);
  for (auto& n : last_->n) for (auto& c : n->clips) if (c.c.end() > p && c.c.start < p + w) { int64_t at = std::max<int64_t>(0, p - c.c.start); if (c.c.loopLen > 0) c.pcm->want(c.c.offset, std::min(c.c.loopLen, w)); else c.pcm->want(c.c.reverse ? c.c.offset + c.c.len - at - w : c.c.offset + at, w); }
}

void Engine::renderClips(Graph& g, int k, float* const* ch, int64_t pos, int frames) {
  auto& n = *g.n[size_t(k)]; int64_t end = pos + frames;
  for (auto& cc : n.clips) {
    const Clip& c = cc.c; if (c.start >= end) break; if (c.end() <= pos) continue;
    int a = int(std::max<int64_t>(0, c.start - pos)), z = int(std::min<int64_t>(frames, c.end() - pos)); int64_t r0 = pos + a - c.start; int len = z - a;
    alignas(32) float gn[kBlock]; float base = dbToGain(c.gainDb);
    for (int i = 0; i < len; ++i) gn[i] = base;
    if (!c.gain.empty()) { // read on the same fixed grid as automation
      for (int i = 0; i < len;) { int64_t t = pos + a + i, t0 = t - ((t % kBlock) + kBlock) % kBlock; int m = int(std::min<int64_t>(len - i, t0 + kBlock - t)); float g0 = dbToGain(curveAt(c.gain, t0 - c.start, 0)), d = (dbToGain(curveAt(c.gain, t0 + kBlock - c.start, 0)) - g0) / kBlock; for (int j = 0; j < m; ++j) gn[i + j] *= g0 + d * float(t - t0 + j); i += m; }
    }
    if (r0 < cc.fadeIn) for (int i = 0; i < len && r0 + i < cc.fadeIn; ++i) gn[i] *= cc.in.at((float(r0 + i) + 0.5f) / float(cc.fadeIn));
    int64_t fo = c.len - cc.fadeOut; if (r0 + len > fo) for (int i = int(std::max<int64_t>(0, fo - r0)); i < len; ++i) gn[i] *= cc.out.at((float(c.len - (r0 + i)) - 0.5f) / float(cc.fadeOut));
    for (int i = 0; i < len && r0 + i < cc.edgeIn; ++i) gn[i] *= (float(r0 + i) + 0.5f) / float(cc.edgeIn);
    for (int i = int(std::max<int64_t>(0, c.len - cc.edgeOut - r0)); i < len; ++i) gn[i] *= (float(c.len - (r0 + i)) - 0.5f) / float(cc.edgeOut);
    const Pcm& p = *cc.pcm; int sc = p.channels;
    auto put = [&](int i, int64_t src, int cnt, int step) { // cnt frames from src
      if (step > 0) { if (src < 0) { int d = int(std::min<int64_t>(cnt, -src)); i += d; src += d; cnt -= d; } if (src + cnt > p.frames) cnt = int(std::max<int64_t>(0, p.frames - src)); }
      else { if (src >= p.frames) { int d = int(std::min<int64_t>(cnt, src - p.frames + 1)); i += d; src -= d; cnt -= d; } if (src - cnt + 1 < 0) cnt = int(src + 1); }
      if (cnt <= 0) return; const float* s = p.data + src * sc; const float* gg = gn + (i - a); int st = sc * step;
      if (sc == n.ch) for (int q = 0; q < sc; ++q) { float* o = ch[q] + i; for (int j = 0; j < cnt; ++j) o[j] += s[j * st + q] * gg[j]; }
      else if (sc == 1) for (int q = 0; q < std::min(n.ch, 2); ++q) { float* o = ch[q] + i; for (int j = 0; j < cnt; ++j) o[j] += s[j * st] * gg[j]; }
      else if (n.ch == 1) for (int j = 0; j < cnt; ++j) { float x = 0; for (int q = 0; q < sc; ++q) x += s[j * st + q]; ch[0][i + j] += x / float(sc) * gg[j]; }
      else for (int q = 0; q < std::min(sc, n.ch); ++q) { float* o = ch[q] + i; for (int j = 0; j < cnt; ++j) o[j] += s[j * st + q] * gg[j]; }
    };
    if (c.loopLen <= 0) { if (!c.reverse) put(a, c.offset + r0, len, 1); else put(a, c.offset + c.len - 1 - r0, len, -1); }
    else for (int i = 0; i < len;) { int64_t in = (r0 + cc.phase + i) % c.loopLen; int m = int(std::min<int64_t>(len - i, c.loopLen - in)); if (!c.reverse) put(a + i, c.offset + in, m, 1); else put(a + i, c.offset + c.loopLen - 1 - in, m, -1); i += m; }
  }
}
void Engine::runNode(int k) {
  Graph& g = *cur_; GNode& n = *g.n[size_t(k)]; const int N = n_; float* ch[kMaxCh]; for (int c = 0; c < n.ch; ++c) { ch[c] = n.pre[c]; memset(ch[c], 0, sizeof(float) * size_t(N)); }
  // Time as heard here: audio arriving late carries earlier automation.
  auto when = [&](int64_t lat) { int64_t p = tr_.pos - lat; if (loop_ && wrapped_ && tr_.playing && loopB_ > loopA_) while (p < loopA_ && tr_.pos >= loopA_) p += loopB_ - loopA_; return p; };
  // Automated values are read on a fixed 128-sample grid and joined by straight lines, so the device's block size can never change a mix.
  const int cell = tr_.playing ? int(tr_.pos % kBlock) : 0; auto grid = [&](int lat, int into, auto&& f) { int64_t g0 = when(lat) - cell; float a = f(g0), z = f(g0 + kBlock); return a + (z - a) * float(cell + into) / float(kBlock); };
  // The timeline stretch this node is playing, in one piece or two when delayed audio crosses the loop point.
  auto spans = [&](int lat, auto&& f) { int64_t p = when(lat); int first = N; if (loop_ && wrapped_ && p < loopB_ && p + N > loopB_ && lat > 0) first = int(loopB_ - p); f(p, 0, first); if (first < N) f(loopA_, first, N - first); };
  alignas(32) float sideBuf[kMaxCh][kBlock]; thread_local EventList midi; midi.clear();
  auto pull = [&](Edge& e, float* const* out, int outCh) {
    GNode& s = *g.n[size_t(e.src)]; EdgeState& st = *e.st; auto* buf = e.pre ? s.pre : s.post; const float* src[kMaxCh]; alignas(32) float dl[kMaxCh][kBlock];
    if (e.delay > 0) { int w = st.at; for (int c = 0; c < s.ch; ++c) { float* r = st.ring.data() + size_t(c) * size_t(st.len); int wi = w, ri = w - e.delay; if (ri < 0) ri += st.len; for (int i = 0; i < N; ++i) { r[wi] = buf[c][i]; dl[c][i] = r[ri]; if (++wi == st.len) wi = 0; if (++ri == st.len) ri = 0; } src[c] = dl[c]; } st.at = (w + N) % st.len; }
    else for (int c = 0; c < s.ch; ++c) src[c] = buf[c];
    if (e.sidechain) { for (int c = 0; c < outCh; ++c) { const float* x = src[std::min(c, s.ch - 1)]; memcpy(out[c], x, sizeof(float) * size_t(N)); } return; }
    float m[kMaxCh][kMaxCh], m0[kMaxCh][kMaxCh]; bool autod = !e.panA.empty() || !e.volA.empty() || !e.muteA.empty();
    auto coef = [&](int into, float o[kMaxCh][kMaxCh]) {
      float pan = e.panA.empty() ? e.pan : grid(s.lat, into, [&](int64_t t) { return curveAt(e.panA, t, 0); }), gn = e.gain;
      if (!e.volA.empty()) gn *= grid(s.lat, into, [&](int64_t t) { return dbToGain(curveAt(e.volA, t, 0)); });
      if (!e.muteA.empty()) gn *= grid(s.lat, into, [&](int64_t t) { return curveAt(e.muteA, t, 0) >= 0.5f ? 0.f : 1.f; });
      panMatrix(s.ch, outCh, pan, g.law, o); if (gn != 1) for (int d = 0; d < outCh; ++d) for (int c = 0; c < s.ch; ++c) o[d][c] *= gn;
    };
    coef(N, m); bool cut = st.fresh || tr_.jumped; if (cut && autod) coef(0, m0);
    for (int d = 0; d < outCh; ++d) for (int c = 0; c < s.ch; ++c) {
      float b = m[d][c], a = cut ? (autod ? m0[d][c] : b) : st.m[d][c]; st.m[d][c] = b; if (a == 0 && b == 0) continue; const float* x = src[c]; float* o = out[d];
      if (a == b) for (int i = 0; i < N; ++i) o[i] += x[i] * b; else { float dd = (b - a) / float(N); for (int i = 0; i < N; ++i) o[i] += x[i] * (a + dd * float(i + 1)); }
    }
    st.fresh = false;
  };
  for (auto& e : n.in) if (e.src >= 0 && !e.sidechain) pull(e, ch, n.ch);
  if (tr_.playing && !n.clips.empty()) { spans(n.preLat, [&](int64_t p, int at, int len) { float* o[kMaxCh]; for (int c = 0; c < n.ch; ++c) o[c] = ch[c] + at; renderClips(g, k, o, p, len); }); if (gateA_ != 1 || gateB_ != 1) for (int c = 0; c < n.ch; ++c) for (int i = 0; i < N; ++i) ch[c][i] *= gateA_ + (gateB_ - gateA_) * float(i) / float(N); }
  if (n.monitorIn >= 0 && in_) for (int c = 0; c < n.ch; ++c) { int s = n.monitorIn + c; if (s < inCh_) for (int i = 0; i < N; ++i) ch[c][i] += in_[s][i]; }
  if (n.isInstr) {
    if (tr_.jumped || !tr_.playing) { if (n.st->hold) { midi.add({0, Event::AllOff, 0, 0, 0}); n.st->hold = 0; } }
    if (tr_.playing) spans(n.preLat, [&](int64_t p, int at, int len) {
      auto it = std::lower_bound(n.ev.begin(), n.ev.end(), p, [](auto& a, int64_t v) { return a.t < v; });
      for (; it != n.ev.end() && it->t < p + len; ++it) { Event e = it->e; e.frame = int(it->t - p) + at; midi.add(e); n.st->hold = 1; }
    });
    if (extraEvents_) for (int i = 0; i < extraEvents_; ++i) if (extra_[size_t(i)].track == n.t->id) { Event e = extra_[size_t(i)].e; e.frame = std::clamp(e.frame, 0, N - 1); midi.add(e); }
  }
  if (tr_.playing) for (auto& a : n.pa) a.slot->p->set(a.param, curveAt(a.pts, when(n.preLat) - cell, 0));
  for (size_t f = 0; f < n.fx.size(); ++f) {
    Processor& p = *n.fx[f]->p; Block b{ch, n.ch, N, nullptr, 0, &midi, &tr_}; const float* sp[kMaxCh];
    if (int se = n.sideEdge[f]; se >= 0 && n.in[size_t(se)].src >= 0) { float* o[kMaxCh]; int sc = std::min(2, n.ch); for (int c = 0; c < sc; ++c) sp[c] = o[c] = sideBuf[c]; pull(n.in[size_t(se)], o, sc); b.side = sp; b.sideChannels = sc; }
    if (n.byp[f]) { // still delayed, so switching bypass never moves the track in time
      if (auto* d = n.bd[f].get()) { int w = d->at; for (int c = 0; c < n.ch; ++c) { float* q = d->ring.data() + size_t(c) * size_t(d->len); w = d->at; for (int i = 0; i < N; ++i) { std::swap(q[w], ch[c][i]); if (++w == d->len) w = 0; } } d->at = w; }
      continue;
    }
    p.process(b);
  }
  // Fader
  auto level = [&](int into) { if (n.baseMute) return 0.f; if (n.vols.empty() && n.mutes.empty()) return dbToGain(n.baseDb); return grid(n.lat, into, [&](int64_t t) { float db = n.baseDb; for (auto* c : n.mutes) if (curveAt(*c, t, 0) >= 0.5f) return 0.f; for (auto* c : n.vols) db += curveAt(*c, t, 0); return dbToGain(db); }); };
  float to = level(N), from = n.st->fresh || tr_.jumped ? level(0) : n.st->vol; n.st->vol = to; n.st->fresh = false; float d = (to - from) / float(N); Meter& mt = *n.st->meter; float kk = std::exp(-float(N) / float(rate_ * 0.3));
  for (int c = 0; c < n.ch; ++c) {
    float pk = 0, sq = 0; const float* x = ch[c]; float* o = n.post[c]; if (from == to) for (int i = 0; i < N; ++i) o[i] = x[i] * to; else for (int i = 0; i < N; ++i) o[i] = x[i] * (from + d * float(i + 1));
    __m256 vp = _mm256_setzero_ps(), vs = _mm256_setzero_ps(), sg = _mm256_set1_ps(-0.f); int i = 0; for (; i + 8 <= N; i += 8) { __m256 v = _mm256_load_ps(o + i); vp = _mm256_max_ps(vp, _mm256_andnot_ps(sg, v)); vs = _mm256_fmadd_ps(v, v, vs); }
    alignas(32) float t1[8], t2[8]; _mm256_store_ps(t1, vp); _mm256_store_ps(t2, vs); for (int j = 0; j < 8; ++j) { pk = std::max(pk, t1[j]); sq += t2[j]; } for (; i < N; ++i) { pk = std::max(pk, std::fabs(o[i])); sq += o[i] * o[i]; }
    if (pk > mt.peak[size_t(c)].load(std::memory_order_relaxed)) mt.peak[size_t(c)].store(pk, std::memory_order_relaxed);
    n.st->sq[c] = sq / float(N) + (n.st->sq[c] - sq / float(N)) * kk; mt.rms[size_t(c)].store(std::sqrt(std::max(0.f, n.st->sq[c])), std::memory_order_relaxed); if (pk > 1.f) mt.clip.store(true, std::memory_order_relaxed);
  }
}
void Engine::work() {
  while (done_.load(std::memory_order_acquire) < total_) {
    int r = rd_.load(std::memory_order_relaxed); if (r >= wr_.load(std::memory_order_acquire)) { _mm_pause(); continue; }
    if (!rd_.compare_exchange_weak(r, r + 1, std::memory_order_acq_rel)) continue;
    int k; while ((k = ready_[size_t(r)].load(std::memory_order_acquire)) < 0) _mm_pause();
    runNode(k);
    for (int o : cur_->n[size_t(k)]->outs) if (left_[size_t(o)].fetch_sub(1, std::memory_order_acq_rel) == 1) { int w = wr_.fetch_add(1, std::memory_order_acq_rel); ready_[size_t(w)].store(o, std::memory_order_release); }
    done_.fetch_add(1, std::memory_order_acq_rel);
  }
}
void Engine::helper(std::stop_token st) {
  _mm_setcsr(_mm_getcsr() | 0x8040); promoteThread();
  while (!st.stop_requested()) { wake_.acquire(); if (st.stop_requested()) return; inside_.fetch_add(1, std::memory_order_seq_cst); if (open_.load(std::memory_order_seq_cst)) work(); inside_.fetch_sub(1, std::memory_order_release); }
}
void Engine::chunk(const float* const* in, int inCh, float* const* out, int outCh, int N) {
  in_ = in; inCh_ = inCh; n_ = N; if (cur_) { tr_.beat = cur_->s->tempo->samplesToBeats(tr_.pos); tr_.bpm = cur_->s->tempo->bpmAt(tr_.beat); auto m = cur_->s->tempo->meterAtBar(cur_->s->tempo->barAt(tr_.beat)); tr_.num = m.num; tr_.den = m.den; }
  extraEvents_ = 0; Live l; while (extraEvents_ < int(extra_.size()) && live_.pop(l)) extra_[size_t(extraEvents_++)] = l;
  if (auto* c = capture_.load(std::memory_order_acquire)) c->block(in, inCh, N, tr_);
  for (int c = 0; c < outCh; ++c) memset(out[c], 0, sizeof(float) * size_t(N)); if (!cur_ || cur_->n.empty()) return; Graph& g = *cur_; total_ = int(g.n.size());
  if (pool2_.empty() || total_ < 4) for (int k = 0; k < total_; ++k) runNode(k);
  else {
    for (int k = 0; k < total_; ++k) { left_[size_t(k)].store(g.n[size_t(k)]->pending.load(std::memory_order_relaxed), std::memory_order_relaxed); ready_[size_t(k)].store(-1, std::memory_order_relaxed); }
    done_ = 0; rd_ = 0; int w = 0; for (int r : g.roots) ready_[size_t(w++)].store(r, std::memory_order_relaxed); wr_.store(w, std::memory_order_release); open_.store(true, std::memory_order_seq_cst);
    int h = std::min(int(pool2_.size()), total_ - 1); wake_.release(h); work(); open_.store(false, std::memory_order_seq_cst); while (inside_.load(std::memory_order_seq_cst) > 0) _mm_pause();
  }
  for (auto& n : g.n) if (n->toHw) {
    if (int l = n->hwDelay; l > 0) { auto& st = *n->hw; int w = st.at; for (int c = 0; c < n->ch; ++c) { float* q = st.ring.data() + size_t(c) * size_t(l); w = st.at; for (int i = 0; i < N; ++i) { std::swap(q[w], n->post[c][i]); if (++w == l) w = 0; } } st.at = w; }
    float m[kMaxCh][kMaxCh]; panMatrix(n->ch, outCh, 0, g.law, m);
    for (int d = 0; d < outCh; ++d) for (int c = 0; c < n->ch; ++c) if (float a = m[d][c]; a != 0) { const float* x = n->post[c]; float* o = out[d]; for (int i = 0; i < N; ++i) o[i] += a * x[i]; }
  }
}
void Engine::process(const float* const* in, int inCh, float* const* out, int outCh, int frames) {
  auto t0 = clk::now(); unsigned old = _mm_getcsr(); _mm_setcsr(old | 0x8040); outCh = std::min(outCh, kMaxCh); inCh = std::min(inCh, 64);
  if (Graph* g = next_.load(std::memory_order_relaxed); g && int(g->n.size()) <= cap_ && (g = next_.exchange(nullptr, std::memory_order_acq_rel))) { if (cur_) trash_.push(cur_); cur_ = g; }
  Cmd c; while (cmds_.pop(c)) switch (c.t) {
    case Cmd::Play: pend_ = true; pendPlay_ = true; break;
    case Cmd::Stop: pend_ = true; pendPlay_ = false; break;
    case Cmd::Locate: if (!pend_) pendPlay_ = tr_.playing; pend_ = true; pendPos_ = std::max<int64_t>(0, c.a); break;
    case Cmd::Loop: loop_ = c.on; loopA_ = c.a; loopB_ = c.b; break; }
  int at = 0; const float* ip[64]; float* op[kMaxCh];
  while (at < frames) {
    int N = std::min(kBlock, frames - at); bool leaving = false;
    if (pend_ && tr_.playing && !offline_) leaving = true; // fade what is playing for one block, then jump
    else if (pend_) { if (pendPos_ >= 0) tr_.pos = pendPos_; tr_.playing = pendPlay_; pendPos_ = -1; pend_ = false; tr_.jumped = true; wrapped_ = false; }
    if (tr_.playing) { N = int(std::min<int64_t>(N, kBlock - tr_.pos % kBlock)); if (loop_ && tr_.pos < loopB_) N = int(std::min<int64_t>(N, loopB_ - tr_.pos)); }
    for (int k = 0; k < inCh; ++k) ip[k] = in[k] + at; for (int k = 0; k < outCh; ++k) op[k] = out[k] + at;
    gateA_ = tr_.jumped && tr_.playing && !offline_ ? 0.f : 1.f; gateB_ = leaving ? 0.f : 1.f; chunk(in ? ip : nullptr, in ? inCh : 0, op, outCh, N); tr_.jumped = false; at += N;
    if (tr_.playing) { tr_.pos += N; if (loop_ && tr_.pos == loopB_) { tr_.pos = loopA_; wrapped_ = true; } }
    if (leaving) { if (pendPos_ >= 0) tr_.pos = pendPos_; tr_.playing = pendPlay_; pendPos_ = -1; pend_ = false; tr_.jumped = true; wrapped_ = false; }
  }
  pos_.store(tr_.pos, std::memory_order_relaxed); playing_.store(tr_.playing, std::memory_order_relaxed); _mm_setcsr(old);
  float ld = float(std::chrono::duration<double>(clk::now() - t0).count() * rate_ / std::max(1, frames)); stats.load.store(stats.load.load() * 0.95f + ld * 0.05f); if (ld > stats.peakLoad.load()) stats.peakLoad = ld; if (ld > 1) stats.overruns.fetch_add(1);
}
bool renderSession(SessionPtr s, const MediaPool& pool, const RenderOptions& o, std::vector<float>& out, const std::function<bool(double)>& progress, std::string* err) {
  if (o.to <= o.from) { if (err) *err = "There is nothing in that range to export."; return false; }
  if (!o.solo.empty()) { auto n = std::make_shared<Session>(*s); std::set<Id> w(o.solo.begin(), o.solo.end()); for (auto& t : s->tracks) if (t->solo != bool(w.count(t->id))) n->edit(t->id)->solo = w.count(t->id); s = n; }
  Engine e(pool, -1, true); e.prepare(s->rate, o.channels); e.setSession(s); e.locate(o.from); e.play(); int ch = std::clamp(o.channels, 1, kMaxCh);
  int64_t skip = e.stats.latency, body = o.to - o.from, most = body + int64_t(o.maxTail * s->rate), done = 0; std::vector<std::vector<float>> b(size_t(ch), std::vector<float>(4096)); std::vector<float*> p; for (auto& x : b) p.push_back(x.data()); out.clear(); out.reserve(size_t(body * ch)); int64_t quiet = 0; bool stopped = false;
  while (done < most) {
    int n = 4096; if (!stopped && done >= body) { e.stop(); stopped = true; }
    if (!stopped) n = int(std::min<int64_t>(n, body - done)); e.process(nullptr, 0, p.data(), ch, n); int a = int(std::min<int64_t>(skip, n)); skip -= a; float pk = 0;
    for (int i = a; i < n && done < most; ++i, ++done) for (int c = 0; c < ch; ++c) { float v = b[size_t(c)][size_t(i)]; pk = std::max(pk, std::fabs(v)); out.push_back(v); }
    if (stopped) { quiet = pk < 1e-5f ? quiet + n : 0; if (quiet > int64_t(s->rate / 2)) break; }
    if (progress && !progress(std::min(1.0, double(done) / double(body)))) { if (err) *err = "Cancelled."; return false; }
  }
  return true;
}
} // namespace daw
