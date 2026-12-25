// WAV, RF64 and BW64: every plain PCM and float layout, broadcast data, iXML, loops, markers and tags.
#include "io/audio_file.h"
#include "io/bytes.h"
#include "io/pcm_codec.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace daw {
namespace {
constexpr size_t kMostMeta = 32 << 20;
class WavSource final : public AudioSource {
public:
  File f; PcmLayout lay; int64_t at = 0, left = 0; std::vector<uint8_t> buf;
  int64_t read(float* x, int64_t n) override {
    int64_t got = 0; const int step = lay.bytes * info.channels; while (got < n && left > 0) { int64_t m = std::min<int64_t>({n - got, left, 16384}); buf.resize(size_t(m * step)); size_t b = f.read(buf.data(), buf.size()); m = int64_t(b) / step; if (m <= 0) { left = 0; break; } pcmToFloat(buf.data(), x + got * info.channels, m * info.channels, lay); got += m; left -= m; } return got;
  }
};
void readBext(Bytes b, AudioMeta& m) {
  m.description = latin1ToUtf8(b.text(256)); m.originator = latin1ToUtf8(b.text(32)); m.originatorRef = latin1ToUtf8(b.text(32)); m.date = latin1ToUtf8(b.text(10)); m.time = latin1ToUtf8(b.text(8)); uint64_t t = b.le64(); if (!b.bad && t < (uint64_t(1) << 50)) m.stamp = int64_t(t);
  for (auto* d : {&m.date, &m.time}) for (char& c : *d) if (c == ':' || c == '_' || c == '/' || c == '.' || c == ' ') c = d == &m.date ? '-' : ':'; else if (d == &m.time && c == '-') c = ':';
  b.le16(); m.umid = b.str(64); if (std::all_of(m.umid.begin(), m.umid.end(), [](char c) { return !c; })) m.umid.clear(); b.skip(190); if (!b.bad) m.history = latin1ToUtf8(b.text(b.left()));
}
}
std::unique_ptr<AudioSource> openWav(const std::string& path, std::string* err) {
  auto s = std::make_unique<WavSource>(); auto bad = [&](const char* m) { if (err) *err = m; return nullptr; }; if (!s->f.open(path, err)) return nullptr; File& f = s->f; const int64_t size = f.size(); uint8_t h[12]; if (f.read(h, 12) != 12) return bad("The file is empty or cut short.");
  bool big = !memcmp(h, "RF64", 4) || !memcmp(h, "BW64", 4); if ((!big && memcmp(h, "RIFF", 4)) || memcmp(h + 8, "WAVE", 4)) return bad("This is not a WAV file.");
  uint64_t data64 = 0; int64_t dataAt = -1, dataLen = 0; auto& m = s->meta; auto& in = s->info; std::map<uint32_t, FileMarker> cues; int blockAlign = 0, tag = 0; bool haveFmt = false;
  for (int64_t at = 12; at + 8 <= size;) {
    if (!f.seek(at) || f.read(h, 8) != 8) break; Bytes c(h + 4, 4); uint64_t n = c.le32(), room = uint64_t(size - at - 8); auto is = [&](const char* t) { return !memcmp(h, t, 4); };
    if (is("data")) { if (big && n == 0xFFFFFFFF) n = data64; if (n == 0 || n == 0xFFFFFFFF || n > room) { if (dataAt < 0) { if (n > room || n == 0xFFFFFFFF) s->warning = "The file is cut short, so only what is there was read."; n = room; } } if (dataAt < 0) { dataAt = at + 8; dataLen = int64_t(std::min(n, room)); } }
    else if (n <= kMostMeta) {
      std::string body(size_t(std::min(n, room)), 0); body.resize(f.read(body.data(), body.size())); Bytes b{std::string_view(body)};
      if (is("ds64")) { b.le64(); data64 = b.le64(); }
      else if (is("fmt ") && !haveFmt) {
        tag = b.le16(); in.channels = b.le16(); in.rate = b.le32(); b.le32(); blockAlign = b.le16(); in.bits = b.le16(); if (b.bad) return bad("The WAV's format block is damaged."); if (tag == 0xFFFE) { b.le16(); int valid = b.le16(); b.le32(); int sub = b.le16(); if (!b.bad) { tag = sub; if (valid > 0 && valid < in.bits) in.bits = valid; } } haveFmt = true;
      } else if (is("bext")) readBext(b, m); else if (is("iXML")) readIxml(body, m); else if (is("id3 ") || is("ID3 ")) readId3(b, m);
      else if (is("smpl")) { b.skip(12); uint32_t key = b.le32(); b.skip(12); uint32_t k = b.le32(); b.le32(); if (!b.bad && key < 128) m.rootKey = int(key); for (uint32_t i = 0; i < k && i < 1000; ++i) { b.le32(); int kind = int(b.le32()); int64_t a = b.le32(), z = b.le32(); b.skip(8); if (b.bad) break; if (z >= a) m.loops.push_back({a, z + 1, std::clamp(kind, 0, 2)}); } }
      else if (is("acid")) { uint32_t fl = b.le32(); uint16_t root = b.le16(); b.skip(6); b.le32(); b.le32(); float t = b.leF(); if (!b.bad && std::isfinite(t) && t > 20 && t < 999 && !(fl & 1)) m.tempo = t; if (!b.bad && fl & 2 && root < 128 && m.rootKey < 0) m.rootKey = root; }
      else if (is("cue ")) { uint32_t k = b.le32(); for (uint32_t i = 0; i < k && i < 100000; ++i) { uint32_t id = b.le32(); b.le32(); b.skip(12); int64_t p = b.le32(); if (b.bad) break; cues[id].at = p; } }
      else if (is("LIST")) {
        bool info = b.is("INFO"), adtl = b.is("adtl"); b.skip(4); while ((info || adtl) && b.left() >= 8) {
          std::string id = b.str(4); uint32_t k = b.le32(); Bytes q = b.sub(k); if (k & 1 && b.left()) b.skip(1);
          if (info) { static const std::pair<const char*, const char*> t[] = {{"INAM", "title"}, {"IART", "artist"}, {"IPRD", "album"}, {"IGNR", "genre"}, {"ICRD", "date"}, {"ITRK", "track"}, {"IPRT", "track"}, {"ICMT", "comment"}, {"ICOP", "copyright"}, {"ISRC", "isrc"}, {"IMUS", "composer"}, {"ISFT", "software"}}; for (auto& [a, name] : t) if (id == a) if (auto v = latin1ToUtf8(q.text(q.left())); !v.empty()) m.tags[name] = v; }
          else { uint32_t cid = q.le32(); if (q.bad) continue; if (id == "labl") cues[cid].name = latin1ToUtf8(q.text(q.left())); else if (id == "note") cues[cid].note = latin1ToUtf8(q.text(q.left())); else if (id == "ltxt") cues[cid].len = q.le32(); }
        }
      }
    }
    if (n > uint64_t(size)) break; at += 8 + int64_t(n + (n & 1));
  }
  if (!haveFmt) return bad("The WAV has no format block, so it cannot be read."); if (dataAt < 0) return bad("The WAV has no audio in it."); if (in.channels < 1 || in.channels > 128 || in.rate < 100 || in.rate > 1e6) return bad("The WAV's format block is damaged.");
  if (tag != 1 && tag != 3 && tag != 6 && tag != 7) return bad(tag == 2 || tag == 17 ? "This WAV uses ADPCM compression, which is not supported. Convert it to plain PCM first." : "This WAV uses a kind of compression that is not supported.");
  int bytes = blockAlign / in.channels; if (bytes * in.channels != blockAlign || bytes < 1) bytes = (in.bits + 7) / 8; if ((tag == 3 && bytes != 4 && bytes != 8) || bytes < 1 || bytes > 8 || (tag == 1 && bytes > 4)) return bad("This WAV has an unusual sample size that is not supported.");
  s->lay = {bytes, false, tag == 3, bytes == 1 && tag == 1, tag == 6 ? 1 : tag == 7 ? 2 : 0}; in.isFloat = tag == 3; if (tag > 3) in.bits = 16; in.kind = "WAV"; in.frames = s->left = dataLen / (bytes * in.channels); for (auto& [id, c] : cues) if (c.at <= in.frames) m.markers.push_back(c); std::stable_sort(m.markers.begin(), m.markers.end(), [](auto& a, auto& b) { return a.at < b.at; });
  std::erase_if(m.loops, [&](auto& l) { return l.a < 0 || l.b > in.frames || l.b <= l.a; }); if (!f.seek(dataAt)) return bad("The file could not be read."); return s;
}
namespace {
class WavWriter final : public AudioWriter {
public:
  File f; WriteSpec s; std::string part; Quantiser q; int64_t dataAt = 0, frames = 0; std::vector<int32_t> ints; std::vector<uint8_t> buf;
  explicit WavWriter(const WriteSpec& w) : s(w), part(w.path + ".part"), q(w.bits, w.channels, w.rate, w.dither, w.seed) {}
  ~WavWriter() override { if (f) { f.close(); removeFile(part); } }
  bool start(std::string* err) {
    if (!f.create(part, err)) return false; ByteOut o; o.str("RIFF").le(0, 4).str("WAVE").str("JUNK").le(28, 4).pad(48); auto chunk = [&](const char* id, const std::string& b) { if (b.empty()) return; o.str(id).le(b.size(), 4).str(b); if (b.size() & 1) o.u8(0); };
    bool ext = s.channels > 2, fl = s.bits == 32; int by = s.bits / 8; ByteOut h; h.le(ext ? 0xFFFE : fl ? 3 : 1, 2).le(uint64_t(s.channels), 2).le(uint64_t(std::llround(s.rate)), 4).le(uint64_t(std::llround(s.rate)) * uint64_t(by * s.channels), 4).le(uint64_t(by * s.channels), 2).le(uint64_t(s.bits), 2);
    if (ext) { static const uint32_t mask[17] = {0, 4, 3, 7, 0x33, 0x37, 0x3F, 0x13F, 0x63F, 0, 0x2D03F, 0, 0x2D63F}; h.le(22, 2).le(uint64_t(s.bits), 2).le(s.channels <= 16 ? mask[s.channels] : 0, 4).le(fl ? 3 : 1, 2).str(std::string_view("\0\0\0\0\x10\0\x80\0\0\xAA\0\x38\x9B\x71", 14)); } chunk("fmt ", h.s);
    const auto& m = s.meta; auto tag = [&](const char* k) { auto i = m.tags.find(k); return i == m.tags.end() ? std::string() : i->second; };
    if (m.stamp >= 0 || !m.originator.empty() || !m.description.empty()) { ByteOut b; b.text(m.description, 256).text(m.originator, 32).text(m.originatorRef, 32).text(m.date, 10).text(m.time, 8).le(uint64_t(std::max<int64_t>(0, m.stamp)), 8).le(1, 2).text(m.umid, 64).pad(602).str(m.history); if (!m.history.empty()) b.u8(0); chunk("bext", b.s); }
    chunk("iXML", makeIxml(m, s.rate, s.channels)); if (!m.tags.empty()) { ByteOut l; l.str("INFO"); for (auto [id, k] : {std::pair{"INAM", "title"}, {"IART", "artist"}, {"IPRD", "album"}, {"IGNR", "genre"}, {"ICRD", "date"}, {"ITRK", "track"}, {"ICMT", "comment"}, {"ICOP", "copyright"}, {"ISRC", "isrc"}, {"IMUS", "composer"}, {"ISFT", "software"}}) if (auto v = tag(k); !v.empty()) { v += '\0'; l.str(id).le(v.size(), 4).str(v); if (v.size() & 1) l.u8(0); } if (l.s.size() > 4) chunk("LIST", l.s); }
    if (!m.markers.empty()) { ByteOut c, l; c.le(m.markers.size(), 4); l.str("adtl"); uint32_t id = 0; for (auto& k : m.markers) { ++id; uint64_t at = uint64_t(std::clamp<int64_t>(k.at, 0, 0xFFFFFFFF)); c.le(id, 4).le(at, 4).str("data").le(0, 8).le(at, 4); auto sub = [&](const char* t, const std::string& b) { l.str(t).le(b.size() + 4, 4).le(id, 4).str(b); if (b.size() & 1) l.u8(0); }; sub("labl", k.name + '\0'); if (!k.note.empty()) sub("note", k.note + '\0'); if (k.len > 0) { ByteOut x; x.le(uint64_t(k.len), 4).str("rgn ").le(0, 8); sub("ltxt", x.s); } } chunk("cue ", c.s); chunk("LIST", l.s); }
    if (!m.loops.empty() || m.rootKey >= 0) { ByteOut b; b.le(0, 8).le(uint64_t(std::llround(1e9 / s.rate)), 4).le(uint64_t(m.rootKey >= 0 ? m.rootKey : 60), 4).le(0, 12).le(m.loops.size(), 4).le(0, 4); int id = 0; for (auto& l : m.loops) b.le(uint64_t(id++), 4).le(uint64_t(l.kind), 4).le(uint64_t(l.a), 4).le(uint64_t(l.b - 1), 4).le(0, 8); chunk("smpl", b.s); }
    if (size_t r = (o.s.size() + 8) % 16; r) { size_t p = 16 - r; while (p < 8) p += 16; o.str("JUNK").le(p - 8, 4).pad(o.s.size() + p - 8); } // the audio starts on a 16-byte edge so it can be mapped
    o.str("data").le(0, 4); dataAt = int64_t(o.s.size()); if (!f.write(o.s)) { if (err) *err = "The disk is full or the file could not be written."; return false; } return true;
  }
  bool write(const float* x, int64_t n) override {
    if (s.bits == 32) f.write(x, size_t(n * s.channels) * 4); else for (int64_t at = 0; at < n;) { int64_t m = std::min<int64_t>(8192, n - at); size_t k = size_t(m * s.channels); ints.resize(k); q.run(x + at * s.channels, m, ints.data()); int by = s.bits / 8; buf.resize(k * size_t(by)); intsToBytes(ints.data(), buf.data(), k, by, false); f.write(buf.data(), buf.size()); at += m; } frames += n; return f.ok();
  }
  bool finish(std::string* err) override {
    uint64_t n = uint64_t(frames) * uint64_t(s.channels * s.bits / 8); if (n & 1) f.write("\0", 1); if (!s.meta.picture.empty()) { auto id3 = makeId3(s.meta); ByteOut o; o.str("id3 ").le(id3.size(), 4).str(id3); if (id3.size() & 1) o.u8(0); f.write(o.s); }
    uint64_t total = uint64_t(f.tell()); ByteOut o; if (total - 8 > 0xFFFFFFF0ull) { o.str("RF64").le(0xFFFFFFFF, 4).str("WAVE").str("ds64").le(28, 4).le(total - 8, 8).le(n, 8).le(uint64_t(frames), 8).le(0, 4); f.seek(0); f.write(o.s); f.seek(dataAt - 4); o.s.clear(); o.le(0xFFFFFFFF, 4); f.write(o.s); }
    else { o.le(total - 8, 4); f.seek(4); f.write(o.s); f.seek(dataAt - 4); o.s.clear(); o.le(n, 4); f.write(o.s); }
    bool ok = f.flush(); ok &= f.close(); if (!ok) { removeFile(part); if (err) *err = "The disk is full or the file could not be written."; return false; } if (!moveFile(part, s.path, err)) { removeFile(part); return false; } return true;
  }
};
} // namespace
std::unique_ptr<AudioWriter> makeWavWriter(const WriteSpec& s, std::string* err) { auto w = std::make_unique<WavWriter>(s); if (!w->start(err)) return nullptr; return w; }
} // namespace daw
