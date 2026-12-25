// Names and notes carried inside audio files: ID3, Vorbis comments, iXML, and the JSON kept with each media item.
#include "io/audio_file.h"
#include "io/bytes.h"
#include "io/xml.h"
#include <algorithm>
#include <cmath>
namespace daw {
static std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }
static std::string upper(std::string s) { for (char& c : s) if (c >= 'a' && c <= 'z') c = char(c - 32); return s; }
static const std::pair<const char*, const char*> kId3[] = {{"TIT2", "title"}, {"TPE1", "artist"}, {"TALB", "album"}, {"TCON", "genre"}, {"TYER", "date"}, {"TDRC", "date"}, {"TRCK", "track"}, {"TCOP", "copyright"}, {"TSRC", "isrc"}, {"TCOM", "composer"}, {"TSSE", "software"}, {"TBPM", "bpm"},
  {"TT2", "title"}, {"TP1", "artist"}, {"TAL", "album"}, {"TCO", "genre"}, {"TYE", "date"}, {"TRK", "track"}, {"TCR", "copyright"}, {"TRC", "isrc"}, {"TCM", "composer"}, {"TSS", "software"}, {"TBP", "bpm"}};
static std::string id3Text(Bytes b, int enc, bool toZero = false) { // toZero: read one string and leave the rest
  const uint8_t* p = b.p + b.at; size_t n = b.left(); if (enc == 1 || enc == 2) { bool be = enc == 2; if (n >= 2 && enc == 1) { be = p[0] == 0xFE && p[1] == 0xFF; if (be || (p[0] == 0xFF && p[1] == 0xFE)) { p += 2; n -= 2; } } return utf16ToUtf8(p, n, be); }
  (void)toZero; size_t k = 0; while (k < n && p[k]) ++k; return latin1ToUtf8({reinterpret_cast<const char*>(p), k});
}
static void skipText(Bytes& b, int enc) { if (enc == 1 || enc == 2) { while (b.left() >= 2) if (!b.le16()) return; b.at = b.n; } else while (!b.end()) if (!b.u8()) return; }
void readId3(Bytes b, AudioMeta& m) {
  if (!b.is("ID3")) return; b.skip(3); int ver = b.u8(); b.u8(); int flags = b.u8(); auto safe = [&](Bytes& x) { uint32_t v = 0; for (int k = 0; k < 4; ++k) v = v << 7 | (x.u8() & 127); return v; };
  uint32_t size = safe(b); Bytes t = b.sub(size); std::string plain; if (ver < 4 && flags & 0x80) { for (size_t k = 0; k < t.n; ++k) { plain += char(t.p[k]); if (t.p[k] == 0xFF && k + 1 < t.n && !t.p[k + 1]) ++k; } t = Bytes(plain); }
  if (ver >= 3 && flags & 0x40) { uint32_t n = ver == 4 ? safe(t) : t.be32(); if (ver == 4) n = n > 4 ? n - 4 : 0; t.skip(n); }
  while (t.left() > (ver == 2 ? 6u : 10u) && t.p[t.at]) {
    std::string id = t.str(ver == 2 ? 3 : 4); uint32_t n = ver == 2 ? uint32_t(t.be(3)) : ver == 4 ? safe(t) : t.be32(); int f2 = 0; if (ver != 2) { t.u8(); f2 = t.u8(); } if (n > t.left()) break; Bytes f = t.sub(n);
    if (ver == 4 && f2 & 1) f.skip(4); if (ver >= 3 && f2 & (ver == 4 ? 0x0C : 0xC0)) continue; // compressed or encrypted
    if (id[0] == 'T' && id != "TXXX" && id != "TXX") { int enc = f.u8(); auto s = id3Text(f, enc); for (auto& [k, v] : kId3) if (id == k && !s.empty()) { if (std::string(v) == "bpm") { double d; if (toNumber(s, d) && d > 0 && d < 1000) m.tempo = d; } else m.tags[v] = s; } }
    else if (id == "COMM" || id == "COM") { int enc = f.u8(); f.skip(3); skipText(f, enc); auto s = id3Text(f, enc); if (!s.empty() && !m.tags.count("comment")) m.tags["comment"] = s; }
    else if (id == "APIC" || id == "PIC") { int enc = f.u8(); std::string mime; if (ver == 2) mime = lower(f.str(3)) == "png" ? "image/png" : "image/jpeg"; else { mime = id3Text(f, 0); skipText(f, 0); } f.u8(); skipText(f, enc); if (f.left() > 16 && m.picture.empty()) { m.picture = f.str(f.left()); m.pictureType = mime; } }
  }
}
std::string makeId3(const AudioMeta& m) {
  ByteOut o; auto utf16 = [](const std::string& s) { std::string r = "\xFF\xFE"; for (size_t i = 0; i < s.size();) { uint8_t c = uint8_t(s[i]); int k = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; uint32_t v = k == 1 ? c : c & (0xFFu >> (k + 1)); for (int j = 1; j < k && i + size_t(j) < s.size(); ++j) v = v << 6 | (uint8_t(s[i + size_t(j)]) & 63); i += size_t(k); auto put = [&](uint32_t x) { r += char(x); r += char(x >> 8); }; if (v >= 0x10000) { v -= 0x10000; put(0xD800 | v >> 10); put(0xDC00 | (v & 0x3FF)); } else put(v); } return r; };
  auto frame = [&](const char* id, const std::string& d) { o.str(id).be(d.size(), 4).be(0, 2).str(d); };
  for (auto& [k, v] : m.tags) for (auto& [id, name] : kId3) if (k == name && id[3] && std::string(id) != "TDRC" && !v.empty()) frame(id, "\x01" + utf16(std::string(id) == "TYER" ? v.substr(0, 4) : v));
  if (m.tempo > 0) frame("TBPM", std::string(1, '\0') + std::to_string(int(std::lround(m.tempo)))); if (auto c = m.tags.find("comment"); c != m.tags.end() && !c->second.empty()) frame("COMM", "\x01" "eng" + utf16("") + std::string(2, '\0') + utf16(c->second));
  if (!m.picture.empty()) frame("APIC", std::string(1, '\0') + (m.pictureType.empty() ? "image/jpeg" : m.pictureType) + std::string(1, '\0') + "\x03" + std::string(1, '\0') + m.picture);
  if (o.s.empty()) return {}; if (o.s.size() & 1) o.u8(0); uint32_t n = uint32_t(o.s.size()); ByteOut h; h.str("ID3").u8(3).u8(0).u8(0); for (int k = 3; k >= 0; --k) h.u8(int(n >> (7 * k) & 127)); return h.s + o.s;
}
void readVorbisComment(const std::string& line, AudioMeta& m) {
  size_t e = line.find('='); if (e == line.npos || e + 1 >= line.size()) return; std::string k = lower(line.substr(0, e)), v = latin1ToUtf8(line.substr(e + 1)); if (k == "tracknumber") k = "track"; if (k == "description") k = "comment"; if (k == "encoder") k = "software"; if (k == "bpm" || k == "tempo") { double d; if (toNumber(v, d) && d > 0 && d < 1000) m.tempo = d; return; }
  for (const char* ok : {"title", "artist", "album", "genre", "date", "track", "comment", "copyright", "isrc", "composer", "software"}) if (k == ok) { auto& t = m.tags[k]; t = t.empty() ? v : t + "; " + v; }
}
std::vector<std::string> vorbisComments(const AudioMeta& m) { std::vector<std::string> v; for (auto& [k, t] : m.tags) if (!t.empty()) v.push_back(upper(k == "track" ? "tracknumber" : k == "software" ? "encoder" : k) + "=" + t); if (m.tempo > 0) v.push_back("BPM=" + fromNumber(m.tempo)); return v; }
void readIxml(const std::string& s, AudioMeta& m) {
  Xml x; if (!Xml::parse(std::string_view(s).substr(0, s.find('\0')), x)) return; m.ixml = trimmed(s.substr(0, s.find('\0'))); m.project = x["PROJECT"].text; m.scene = x["SCENE"].text; m.take = x["TAKE"].text; m.tape = x["TAPE"].text; m.note = x["NOTE"].text;
  for (auto& t : x["TRACK_LIST"].kids) if (t.name == "TRACK") { double i; if (!toNumber(t["INTERLEAVE_INDEX"].text, i) && !toNumber(t["CHANNEL_INDEX"].text, i)) i = double(m.channelNames.size()) + 1; if (i >= 1 && i <= 128) { if (m.channelNames.size() < size_t(i)) m.channelNames.resize(size_t(i)); m.channelNames[size_t(i) - 1] = t["NAME"].text; } }
  if (m.stamp < 0) { double hi, lo; auto& sp = x["SPEED"]; if (toNumber(sp["TIMESTAMP_SAMPLES_SINCE_MIDNIGHT_HI"].text, hi) && toNumber(sp["TIMESTAMP_SAMPLES_SINCE_MIDNIGHT_LO"].text, lo) && hi >= 0 && lo >= 0 && hi < 65536 && lo < 4294967296.0) m.stamp = int64_t(hi) << 32 | int64_t(lo); }
}
std::string makeIxml(const AudioMeta& m, double rate, int ch) {
  if (m.project.empty() && m.scene.empty() && m.take.empty() && m.tape.empty() && m.note.empty() && m.channelNames.empty()) return {};
  Xml x("BWFXML"); x.add(Xml("IXML_VERSION", "2.10")); for (auto [k, v] : {std::pair{"PROJECT", &m.project}, {"SCENE", &m.scene}, {"TAKE", &m.take}, {"TAPE", &m.tape}, {"NOTE", &m.note}}) if (!v->empty()) x.add(Xml(k, *v));
  if (m.stamp >= 0) { auto& s = x.add(Xml("SPEED")); s.add(Xml("FILE_SAMPLE_RATE", std::to_string(int(rate)))); s.add(Xml("TIMESTAMP_SAMPLES_SINCE_MIDNIGHT_HI", std::to_string(m.stamp >> 32))); s.add(Xml("TIMESTAMP_SAMPLES_SINCE_MIDNIGHT_LO", std::to_string(m.stamp & 0xFFFFFFFF))); }
  if (!m.channelNames.empty()) { auto& l = x.add(Xml("TRACK_LIST")); l.add(Xml("TRACK_COUNT", std::to_string(ch))); for (int c = 0; c < ch; ++c) { auto& t = l.add(Xml("TRACK")); t.add(Xml("CHANNEL_INDEX", std::to_string(c + 1))); t.add(Xml("INTERLEAVE_INDEX", std::to_string(c + 1))); t.add(Xml("NAME", size_t(c) < m.channelNames.size() ? m.channelNames[size_t(c)] : "")); } }
  return x.dump();
}
Json metaToJson(const AudioMeta& m, double from, double to) {
  Json j = Json::object(); auto at = [&](int64_t v) { return int64_t(std::llround(double(v) * to / from)); }; if (m.stamp >= 0) j.set("stamp", at(m.stamp));
  for (auto [k, v] : {std::pair{"description", &m.description}, {"originator", &m.originator}, {"originatorRef", &m.originatorRef}, {"date", &m.date}, {"time", &m.time}, {"history", &m.history}, {"project", &m.project}, {"scene", &m.scene}, {"take", &m.take}, {"tape", &m.tape}, {"note", &m.note}, {"ixml", &m.ixml}}) if (!v->empty()) j.set(k, *v);
  if (!m.channelNames.empty()) { Json a = Json::array(); for (auto& c : m.channelNames) a.push(c); j.set("channels", a); } if (!m.tags.empty()) { Json t = Json::object(); for (auto& [k, v] : m.tags) t.set(k, v); j.set("tags", t); }
  if (!m.loops.empty()) { Json a = Json::array(); for (auto& l : m.loops) a.push(Json::array().push(at(l.a)).push(at(l.b)).push(l.kind)); j.set("loops", a); }
  if (!m.markers.empty()) { Json a = Json::array(); for (auto& l : m.markers) a.push(Json::object().set("at", at(l.at)).set("len", at(l.len)).set("name", l.name).set("note", l.note)); j.set("markers", a); }
  if (m.rootKey >= 0) j.set("root", m.rootKey); if (m.tempo > 0) j.set("tempo", m.tempo); return j.size() ? j : Json();
}
AudioMeta metaFromJson(const Json& j) {
  AudioMeta m; m.stamp = j["stamp"].i(-1); m.description = j["description"].s(); m.originator = j["originator"].s(); m.originatorRef = j["originatorRef"].s(); m.date = j["date"].s(); m.time = j["time"].s(); m.history = j["history"].s(); m.project = j["project"].s(); m.scene = j["scene"].s(); m.take = j["take"].s(); m.tape = j["tape"].s(); m.note = j["note"].s(); m.ixml = j["ixml"].s();
  for (auto& c : j["channels"].arr()) m.channelNames.push_back(c.s()); for (auto& [k, v] : j["tags"].obj()) m.tags[k] = v.s(); for (auto& l : j["loops"].arr()) if (l.size() >= 3) m.loops.push_back({l.arr()[0].i(), l.arr()[1].i(), int(l.arr()[2].i())}); for (auto& l : j["markers"].arr()) m.markers.push_back({l["at"].i(), l["len"].i(), l["name"].s(), l["note"].s()});
  m.rootKey = int(j["root"].i(-1)); m.tempo = j["tempo"].d(); return m;
}
} // namespace daw
