// AIFF and AIFF-C: plain PCM in both byte orders, float, A-law and mu-law, with markers, loops and tags.
#include "io/audio_file.h"
#include "io/bytes.h"
#include "io/pcm_codec.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace daw {
namespace {
class AiffSource final : public AudioSource {
public:
  File f; PcmLayout lay; int64_t left = 0; std::vector<uint8_t> buf;
  int64_t read(float* x, int64_t n) override { int64_t got = 0; const int step = lay.bytes * info.channels; while (got < n && left > 0) { int64_t m = std::min<int64_t>({n - got, left, 16384}); buf.resize(size_t(m * step)); m = int64_t(f.read(buf.data(), buf.size())) / step; if (m <= 0) { left = 0; break; } pcmToFloat(buf.data(), x + got * info.channels, m * info.channels, lay); got += m; left -= m; } return got; }
};
double fromExtended(const uint8_t* b) { int e = (b[0] & 127) << 8 | b[1]; uint64_t m = 0; for (int k = 2; k < 10; ++k) m = m << 8 | b[k]; double v = std::ldexp(double(m), e - 16383 - 63); return std::isfinite(v) ? v : 0; }
void toExtended(double v, ByteOut& o) { int e; double m = std::frexp(v, &e); o.be(uint64_t(e + 16382), 2).be(uint64_t(std::ldexp(m, 64)), 8); }
std::string pstring(Bytes& b) { int n = b.u8(); auto s = latin1ToUtf8(b.str(size_t(n))); if (!(n & 1) && b.left()) b.skip(1); return s; }
}
std::unique_ptr<AudioSource> openAiff(const std::string& path, std::string* err) {
  auto s = std::make_unique<AiffSource>(); auto bad = [&](const char* m) { if (err) *err = m; return nullptr; }; if (!s->f.open(path, err)) return nullptr; File& f = s->f; const int64_t size = f.size(); uint8_t h[12]; if (f.read(h, 12) != 12) return bad("The file is empty or cut short."); bool c = !memcmp(h + 8, "AIFC", 4); if (memcmp(h, "FORM", 4) || (!c && memcmp(h + 8, "AIFF", 4))) return bad("This is not an AIFF file.");
  auto& in = s->info; auto& m = s->meta; int64_t dataAt = -1, dataLen = 0, frames = 0; std::map<int, FileMarker> marks; std::string kind = "NONE"; int loopA = 0, loopB = 0, loopMode = 0;
  for (int64_t at = 12; at + 8 <= size;) {
    if (!f.seek(at) || f.read(h, 8) != 8) break; uint32_t n = Bytes(h + 4, 4).be32(); uint64_t room = uint64_t(size - at - 8); auto is = [&](const char* t) { return !memcmp(h, t, 4); };
    if (is("SSND")) { uint8_t o[8]; if (f.read(o, 8) == 8) { int64_t off = Bytes(o, 4).be32(); dataAt = at + 16 + off; dataLen = std::max<int64_t>(0, int64_t(std::min<uint64_t>(n, room)) - 8 - off); if (n > room) s->warning = "The file is cut short, so only what is there was read."; } }
    else if (n <= (32u << 20)) {
      std::string body(size_t(std::min<uint64_t>(n, room)), 0); body.resize(f.read(body.data(), body.size())); Bytes b{std::string_view(body)};
      if (is("COMM")) { in.channels = b.be16(); frames = b.be32(); in.bits = b.be16(); auto* r = b.take(10); if (b.bad) return bad("The AIFF's format block is damaged."); in.rate = fromExtended(r); if (c && b.left() >= 4) kind = b.str(4); }
      else if (is("MARK")) { int k = b.be16(); for (int i = 0; i < k; ++i) { int id = b.be16(); int64_t p = b.be32(); auto name = pstring(b); if (b.bad) break; marks[id] = {p, 0, name, ""}; } }
      else if (is("INST")) { m.rootKey = std::min<int>(127, b.u8()); b.skip(7); loopMode = b.be16(); loopA = b.be16(); loopB = b.be16(); if (b.bad) m.rootKey = -1, loopMode = 0; }
      else if (is("NAME")) m.tags["title"] = latin1ToUtf8(b.text(b.left())); else if (is("AUTH")) m.tags["artist"] = latin1ToUtf8(b.text(b.left())); else if (is("(c) ")) m.tags["copyright"] = latin1ToUtf8(b.text(b.left())); else if (is("ANNO")) m.tags["comment"] = latin1ToUtf8(b.text(b.left())); else if (is("ID3 ")) readId3(b, m);
    }
    at += 8 + int64_t(n) + (n & 1);
  }
  if (in.channels < 1 || in.channels > 128 || !(in.rate >= 100 && in.rate <= 1e6) || in.bits < 1 || in.bits > 64) return bad("The AIFF's format block is missing or damaged."); if (dataAt < 0) return bad("The AIFF has no audio in it.");
  int by = (in.bits + 7) / 8; s->lay = {by, true, false, false, 0}; if (kind == "sowt") s->lay.big = false; else if (kind == "fl32" || kind == "FL32") s->lay = {4, true, true, false, 0}, in.isFloat = true; else if (kind == "fl64" || kind == "FL64") s->lay = {8, true, true, false, 0}, in.isFloat = true; else if (kind == "ulaw" || kind == "ULAW") s->lay = {1, true, false, false, 2}; else if (kind == "alaw" || kind == "ALAW") s->lay = {1, true, false, false, 1}; else if (kind == "raw ") s->lay = {1, true, false, true, 0}; else if (kind == "in24") s->lay.bytes = 3; else if (kind == "in32") s->lay.bytes = 4; else if (kind != "NONE" && kind != "twos") return bad("This AIFF uses a kind of compression that is not supported.");
  if (!in.isFloat && s->lay.bytes > 4) return bad("This AIFF has an unusual sample size that is not supported."); in.kind = "AIFF"; in.frames = s->left = std::min(frames, dataLen / (s->lay.bytes * in.channels));
  if (loopMode && marks.count(loopA) && marks.count(loopB)) { int64_t a = marks[loopA].at, b = marks[loopB].at; if (a < b && b <= in.frames) m.loops.push_back({a, b, loopMode == 2}); marks.erase(loopA); marks.erase(loopB); } for (auto& [id, k] : marks) if (k.at <= in.frames) m.markers.push_back(k); std::stable_sort(m.markers.begin(), m.markers.end(), [](auto& a, auto& b) { return a.at < b.at; });
  if (!f.seek(dataAt)) return bad("The file could not be read."); return s;
}
namespace {
class AiffWriter final : public AudioWriter {
public:
  File f; WriteSpec s; std::string part; Quantiser q; int64_t commAt = 0, ssndAt = 0, frames = 0; std::vector<int32_t> ints; std::vector<uint8_t> buf; bool big = false;
  explicit AiffWriter(const WriteSpec& w) : s(w), part(w.path + ".part"), q(w.bits, w.channels, w.rate, w.dither, w.seed) {}
  ~AiffWriter() override { if (f) { f.close(); removeFile(part); } }
  bool start(std::string* err) {
    if (!f.create(part, err)) return false; bool fl = s.bits == 32; ByteOut o; o.str("FORM").be(0, 4).str(fl ? "AIFC" : "AIFF"); if (fl) o.str("FVER").be(4, 4).be(0xA2805140, 4); auto pstr = [](ByteOut& b, std::string v) { v = v.substr(0, 254); b.u8(int(v.size())).str(v); if (!(v.size() & 1)) b.u8(0); };
    ByteOut c; c.be(uint64_t(s.channels), 2).be(0, 4).be(uint64_t(s.bits), 2); toExtended(s.rate, c); if (fl) { c.str("fl32"); pstr(c, "32-bit float"); } o.str("COMM").be(c.s.size(), 4); commAt = int64_t(o.s.size()); o.str(c.s); auto chunk = [&](const char* id, const std::string& b) { if (b.empty()) return; o.str(id).be(b.size(), 4).str(b); if (b.size() & 1) o.u8(0); };
    const auto& m = s.meta; if (!m.markers.empty() || !m.loops.empty()) { ByteOut k; int id = 0; k.be(m.markers.size() + (m.loops.empty() ? 0 : 2), 2); for (auto& x : m.markers) { k.be(uint64_t(++id), 2).be(uint64_t(x.at), 4); pstr(k, x.name); } if (!m.loops.empty()) { k.be(uint64_t(id + 1), 2).be(uint64_t(m.loops[0].a), 4); pstr(k, "Loop start"); k.be(uint64_t(id + 2), 2).be(uint64_t(m.loops[0].b), 4); pstr(k, "Loop end"); } chunk("MARK", k.s); if (!m.loops.empty()) { ByteOut i; i.u8(m.rootKey >= 0 ? m.rootKey : 60).u8(0).u8(0).u8(127).u8(1).u8(127).be(0, 2).be(m.loops[0].kind == 1 ? 2 : 1, 2).be(uint64_t(id + 1), 2).be(uint64_t(id + 2), 2).be(0, 6); chunk("INST", i.s); } }
    for (auto [id, k] : {std::pair{"NAME", "title"}, {"AUTH", "artist"}, {"(c) ", "copyright"}, {"ANNO", "comment"}}) if (auto i = m.tags.find(k); i != m.tags.end()) chunk(id, i->second); chunk("ID3 ", makeId3(m)); o.str("SSND"); ssndAt = int64_t(o.s.size()); o.be(0, 4).be(0, 8); if (!f.write(o.s)) { if (err) *err = "The disk is full or the file could not be written."; return false; } return true;
  }
  bool write(const float* x, int64_t n) override {
    if ((frames + n) * s.channels * (s.bits / 8) > 0xFFF00000ll) { big = true; return false; }
    for (int64_t at = 0; at < n;) { int64_t m = std::min<int64_t>(8192, n - at); size_t k = size_t(m * s.channels); ints.resize(k); if (s.bits == 32) memcpy(ints.data(), x + at * s.channels, k * 4); else q.run(x + at * s.channels, m, ints.data()); int by = s.bits / 8; buf.resize(k * size_t(by)); intsToBytes(ints.data(), buf.data(), k, by, true); f.write(buf.data(), buf.size()); at += m; } frames += n; return f.ok();
  }
  bool finish(std::string* err) override {
    if (big) { f.close(); removeFile(part); if (err) *err = "AIFF files cannot be larger than 4 GB. Choose WAV instead."; return false; }
    uint64_t n = uint64_t(frames) * uint64_t(s.channels * s.bits / 8); if (n & 1) f.write("\0", 1); uint64_t total = uint64_t(f.tell()); auto put = [&](int64_t at, uint64_t v) { ByteOut o; o.be(v, 4); f.seek(at); f.write(o.s); }; put(4, total - 8); put(commAt + 2, uint64_t(frames)); put(ssndAt, n + 8);
    bool ok = f.flush(); ok &= f.close(); if (!ok) { removeFile(part); if (err) *err = "The disk is full or the file could not be written."; return false; } if (!moveFile(part, s.path, err)) { removeFile(part); return false; } return true;
  }
};
} // namespace
std::unique_ptr<AudioWriter> makeAiffWriter(const WriteSpec& s, std::string* err) { auto w = std::make_unique<AiffWriter>(s); if (!w->start(err)) return nullptr; return w; }
} // namespace daw
