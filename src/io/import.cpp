#include "io/import.h"
#include "io/resample.h"
#include <algorithm>
#include <cmath>
namespace daw {
bool importAudio(const std::string& path, const ImportOptions& o, Imported& out, std::string* err, const std::function<bool(double)>& progress) {
  auto bad = [&](const std::string& m) { if (err) *err = m; return false; }; auto src = openAudio(path, err); if (!src) return false; const auto in = src->info;
  if (in.channels > 16) return bad(fileName(path) + " has " + std::to_string(in.channels) + " channels. The most a clip can hold is 16."); if (!makeFolder(o.folder, err)) return false;
  int64_t need = in.frames > 0 ? Resampler::framesOut(in.frames, in.rate, o.rate) * in.channels * 4 : 0; if (int64_t room = freeBytes(o.folder); room >= 0 && need + (50 << 20) > room) return bad("There is not enough room on the disk. This file needs " + plainSize(need) + " and " + plainSize(room) + " is free.");
  std::string name = o.name.empty() ? fileStem(path) : o.name; WriteSpec w; w.path = freePath(o.folder, safeName(name), "wav"); w.bits = 32; w.channels = in.channels; w.rate = o.rate; w.meta = metaFromJson(metaToJson(src->meta, in.rate, o.rate)); auto file = makeWriter(w, err); if (!file) return false;
  Resampler rs(in.rate, o.rate, in.channels); std::vector<float> a(size_t(32768 * in.channels)), b; int64_t got = 0, made = 0; Hash64 h; float peak = 0; auto send = [&] { for (float x : b) peak = std::max(peak, std::fabs(x)); h.add(b.data(), b.size() * 4); made += int64_t(b.size()) / in.channels; return b.empty() || file->write(b.data(), int64_t(b.size()) / in.channels); };
  int64_t size = std::max<int64_t>(1, fileSize(path)), guess = in.frames > 0 ? in.frames : size / 16;
  for (int64_t n; (n = src->read(a.data(), 32768)) > 0;) { got += n; b.clear(); rs.push(a.data(), n, b); if (!send()) return bad("The disk is full or the file could not be written."); if (progress && !progress(in.frames > 0 ? std::min(1.0, double(got) / double(guess)) : double(got) / double(got + guess))) return bad("Cancelled."); }
  b.clear(); rs.finish(b); if (!send()) return bad("The disk is full or the file could not be written."); if (!made) return bad(fileName(path) + " has no audio in it."); if (!file->finish(err)) return false; auto pcm = mapPcm(w.path, err); if (!pcm) return false;
  Media m; m.name = name; m.path = w.path; m.channels = in.channels; m.rate = o.rate; m.frames = pcm->frames; m.meta = metaToJson(src->meta, in.rate, o.rate); if (!m.meta.isObj()) m.meta = Json::object(); m.stamp = m.meta["stamp"].i(-1); char hx[20]; snprintf(hx, sizeof hx, "%016llx", (unsigned long long)h.get());
  m.meta.set("source", Json::object().set("path", path).set("kind", in.kind).set("rate", in.rate).set("bits", in.bits).set("float", in.isFloat).set("bytes", size)).set("print", std::string(hx)).set("peak", peak);
  out.note = src->warning; if (in.rate != o.rate && out.note.empty()) { char t[96]; snprintf(t, sizeof t, "Converted from %g to %g kHz.", in.rate / 1000, o.rate / 1000); out.note = t; } out.media = std::move(m); out.pcm = std::move(pcm); return true;
}
bool storeAudio(const std::string& folder, const std::string& name, const float* x, int ch, int64_t frames, double rate, Imported& out, std::string* err, const AudioMeta& meta) {
  if (!makeFolder(folder, err)) return false; WriteSpec w; w.path = freePath(folder, safeName(name), "wav"); w.bits = 32; w.channels = ch; w.rate = rate; w.meta = meta; auto f = makeWriter(w, err); if (!f) return false; if (!f->write(x, frames) || !f->finish(err)) { if (err && err->empty()) *err = "The disk is full or the file could not be written."; return false; } out.pcm = mapPcm(w.path, err); if (!out.pcm) return false;
  char hx[20]; snprintf(hx, sizeof hx, "%016llx", (unsigned long long)hashBytes(x, size_t(frames * ch) * 4)); Json j = metaToJson(meta, rate, rate); if (!j.isObj()) j = Json::object(); out.media = {}; out.media.name = name; out.media.path = w.path; out.media.channels = ch; out.media.rate = rate; out.media.frames = frames; out.media.stamp = meta.stamp; out.media.meta = j.set("print", std::string(hx)); return true;
}
Id addMedia(Session& s, MediaPool& pool, const Imported& i) { auto m = std::make_shared<Media>(i.media); m->id = s.newId(); Id id = m->id; if (i.pcm) pool.put(id, i.pcm); s.media.push_back(std::move(m)); return id; }
std::vector<Id> placeAudio(Session& s, MediaPool& pool, const std::vector<Imported>& files, const PlaceOptions& o) {
  static const uint32_t colours[] = {0xff6a9fb5, 0xff79ad74, 0xffd3a05b, 0xffb06a8a, 0xff8f7fc4, 0xff5fae9b, 0xffd0785a, 0xffb8b06a}; std::vector<Id> made; Id track = o.track; int64_t at = o.at; const int64_t day = std::llround(86400 * s.rate), zero = frameToSamples(s.startFrame, s.rate, s.fps);
  for (auto& f : files) {
    Id m = addMedia(s, pool, f); if (o.where == PlaceOptions::ListOnly) continue; auto* t = s.track(track); if (o.where == PlaceOptions::NewTracks || !t || t->kind != TrackKind::Audio) { Track n; n.name = f.media.name; n.channels = f.media.channels; n.color = colours[s.tracks.size() % 8]; int before = -1; for (size_t k = 0; k < s.tracks.size(); ++k) if (s.tracks[k]->kind == TrackKind::Master) before = int(k); if (t && s.trackIndex(track) >= 0) before = s.trackIndex(track) + 1; track = s.add(std::move(n), before).id; }
    Clip c; c.id = s.newId(); c.media = m; c.name = f.media.name; c.len = f.media.frames; c.start = o.where == PlaceOptions::OneTrack ? at : o.at; if (o.byStamp && f.media.stamp >= 0) { int64_t p = f.media.stamp - zero % day; if (p < -day / 2) p += day; if (p >= 0) c.start = p; } at = c.end(); auto& clips = s.edit(track)->clips(); clips.push_back(c); sortClips(clips); made.push_back(c.id);
  }
  return made;
}
} // namespace daw
