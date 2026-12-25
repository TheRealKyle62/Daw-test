#include "io/xml.h"
#include "io/bytes.h"
#include <charconv>
#include <cmath>
namespace daw {
static const Xml kNone;
const Xml* Xml::child(std::string_view n) const { for (auto& k : kids) if (k.name == n) return &k; return nullptr; }
const Xml& Xml::operator[](std::string_view n) const { auto* k = child(n); return k ? *k : kNone; }
std::string Xml::attr(std::string_view n, std::string def) const { for (auto& [k, v] : attrs) if (k == n) return v; return def; }
bool Xml::has(std::string_view n) const { for (auto& a : attrs) if (a.first == n) return true; return false; }
double Xml::num(std::string_view n, double def) const { double v; for (auto& [k, t] : attrs) if (k == n && toNumber(t, v)) return v; return def; }
bool Xml::flag(std::string_view n, bool def) const { auto v = attr(n); return v == "true" || v == "1" ? true : v == "false" || v == "0" ? false : def; }
Xml& Xml::set(std::string n, std::string v) { for (auto& a : attrs) if (a.first == n) { a.second = std::move(v); return *this; } attrs.emplace_back(std::move(n), std::move(v)); return *this; }
Xml& Xml::set(std::string n, double v) { return set(std::move(n), fromNumber(v)); }
bool toNumber(std::string_view s, double& v) {
  while (!s.empty() && uint8_t(s.front()) <= 32) s.remove_prefix(1); while (!s.empty() && uint8_t(s.back()) <= 32) s.remove_suffix(1); if (!s.empty() && s.front() == '+') s.remove_prefix(1);
  auto r = std::from_chars(s.data(), s.data() + s.size(), v); return !s.empty() && r.ec == std::errc() && r.ptr == s.data() + s.size() && std::isfinite(v);
}
std::string fromNumber(double v) { if (!std::isfinite(v)) v = 0; char b[40]; auto r = std::to_chars(b, b + sizeof b, v); std::string s(b, r.ptr); return s; }
std::string trimmed(std::string_view s) { while (!s.empty() && uint8_t(s.front()) <= 32) s.remove_prefix(1); while (!s.empty() && uint8_t(s.back()) <= 32) s.remove_suffix(1); return std::string(s); }
static void escape(std::string& o, const std::string& s, bool attr) {
  for (char c : s) switch (c) { case '&': o += "&amp;"; break; case '<': o += "&lt;"; break; case '>': o += "&gt;"; break; case '"': if (attr) o += "&quot;"; else o += c; break; case '\n': if (attr) o += "&#10;"; else o += c; break; case '\t': if (attr) o += "&#9;"; else o += c; break; default: if (uint8_t(c) >= 32 || c == '\r') o += c; } // other control characters are not allowed in XML at all
}
static void write(std::string& o, const Xml& x, int d) {
  o.append(size_t(d) * 2, ' '); o += '<'; o += x.name; for (auto& [k, v] : x.attrs) { o += ' '; o += k; o += "=\""; escape(o, v, true); o += '"'; }
  if (x.kids.empty() && x.text.empty()) { o += "/>\n"; return; } o += '>'; escape(o, x.text, false);
  if (!x.kids.empty()) { o += '\n'; for (auto& k : x.kids) write(o, k, d + 1); o.append(size_t(d) * 2, ' '); } o += "</"; o += x.name; o += ">\n";
}
std::string Xml::dump() const { std::string o = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"; write(o, *this, 0); return o; }
namespace {
struct Reader {
  std::string_view s; size_t p = 0; std::string err; size_t nodes = 0;
  bool fail(const char* m) { if (err.empty()) { size_t line = 1; for (size_t k = 0; k < p && k < s.size(); ++k) line += s[k] == '\n'; err = std::string(m) + " on line " + std::to_string(line); } return false; }
  bool at(std::string_view t) const { return s.substr(p, t.size()) == t; }
  void ws() { while (p < s.size() && uint8_t(s[p]) <= 32) ++p; }
  static bool nameChar(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == ':' || uint8_t(c) >= 128; }
  std::string name() { size_t a = p; while (p < s.size() && nameChar(s[p])) ++p; return std::string(s.substr(a, p - a)); }
  bool past(std::string_view t) { size_t k = s.find(t, p); if (k == s.npos) { p = s.size(); return fail("Unfinished section"); } p = k + t.size(); return true; }
  void decode(std::string& o, std::string_view t) {
    for (size_t i = 0; i < t.size(); ++i) {
      if (t[i] == '\r') { o += '\n'; if (i + 1 < t.size() && t[i + 1] == '\n') ++i; continue; } if (t[i] != '&') { o += t[i]; continue; }
      size_t e = t.find(';', i); if (e == t.npos || e - i > 12) { o += '&'; continue; } auto n = t.substr(i + 1, e - i - 1);
      if (n == "amp") o += '&'; else if (n == "lt") o += '<'; else if (n == "gt") o += '>'; else if (n == "quot") o += '"'; else if (n == "apos") o += '\'';
      else if (n.size() > 1 && n[0] == '#') { uint32_t c = 0; bool hex = n[1] == 'x' || n[1] == 'X'; auto d = n.substr(hex ? 2 : 1); auto r = std::from_chars(d.data(), d.data() + d.size(), c, hex ? 16 : 10); if (r.ec != std::errc() || r.ptr != d.data() + d.size() || !c || c > 0x10FFFF) { o += '&'; continue; } uint8_t w[4]; int k = 0; if (c >= 0x10000) { uint32_t v = c - 0x10000; uint32_t a = 0xD800 | v >> 10, b = 0xDC00 | (v & 0x3FF); w[k++] = uint8_t(a); w[k++] = uint8_t(a >> 8); w[k++] = uint8_t(b); w[k++] = uint8_t(b >> 8); } else { w[k++] = uint8_t(c); w[k++] = uint8_t(c >> 8); } o += utf16ToUtf8(w, size_t(k), false); }
      else { o += '&'; continue; }
      i = e;
    }
  }
  bool skipMisc() { for (;;) { ws(); if (at("<?")) { if (!past("?>")) return false; } else if (at("<!--")) { p += 4; if (!past("-->")) return false; } else if (at("<!DOCTYPE")) { int d = 0; for (; p < s.size(); ++p) { if (s[p] == '[') ++d; else if (s[p] == ']') --d; else if (s[p] == '>' && d <= 0) break; } if (p >= s.size()) return fail("Unfinished section"); ++p; } else return true; } }
  bool element(Xml& x, int depth) {
    if (depth > 100) return fail("Nested too deep"); if (++nodes > 5000000) return fail("Too many elements"); ++p; x.name = name(); if (x.name.empty()) return fail("Expected a name");
    for (;;) {
      ws(); if (p >= s.size()) return fail("Unfinished tag"); if (at("/>")) { p += 2; return true; } if (s[p] == '>') { ++p; break; }
      std::string k = name(); ws(); if (k.empty() || p >= s.size() || s[p] != '=') return fail("Damaged attribute"); ++p; ws(); if (p >= s.size() || (s[p] != '"' && s[p] != '\'')) return fail("Damaged attribute");
      char q = s[p++]; size_t e = s.find(q, p); if (e == s.npos) return fail("Unfinished attribute"); std::string v; decode(v, s.substr(p, e - p)); p = e + 1; x.attrs.emplace_back(std::move(k), std::move(v));
    }
    std::string t; for (;;) {
      size_t e = s.find('<', p); if (e == s.npos) return fail("Missing end tag"); decode(t, s.substr(p, e - p)); p = e;
      if (at("</")) { p += 2; std::string n = name(); ws(); if (n != x.name || p >= s.size() || s[p] != '>') return fail("Tags do not match"); ++p; x.text = trimmed(t); return true; }
      if (at("<!--")) { p += 4; if (!past("-->")) return false; } else if (at("<![CDATA[")) { p += 9; size_t z = s.find("]]>", p); if (z == s.npos) return fail("Unfinished section"); t += s.substr(p, z - p); p = z + 3; } else if (at("<?")) { if (!past("?>")) return false; }
      else { x.kids.emplace_back(); if (!element(x.kids.back(), depth + 1)) return false; }
    }
  }
};
} // namespace
bool Xml::parse(std::string_view in, Xml& root, std::string* err) {
  std::string own; if (in.size() >= 2 && ((uint8_t(in[0]) == 0xFF && uint8_t(in[1]) == 0xFE) || (uint8_t(in[0]) == 0xFE && uint8_t(in[1]) == 0xFF))) { own = utf16ToUtf8(reinterpret_cast<const uint8_t*>(in.data()) + 2, in.size() - 2, uint8_t(in[0]) == 0xFE); in = own; }
  else if (in.size() >= 3 && in.substr(0, 3) == "\xEF\xBB\xBF") in.remove_prefix(3); if (!validUtf8(in)) { own = latin1ToUtf8(in); in = own; }
  Reader r{in, 0, {}, 0}; Xml x; bool ok = r.skipMisc() && (r.at("<") || r.fail("This is not XML")) && r.element(x, 0); if (ok) root = std::move(x); else if (err) *err = r.err; return ok;
}
} // namespace daw
