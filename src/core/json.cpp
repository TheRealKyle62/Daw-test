#include "core/json.h"
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
namespace daw {
static const Json kNull;
int64_t Json::i(int64_t def) const {
  if (t_ == Type::Int) return u_.i;
  if (t_ == Type::Num && std::isfinite(u_.d) && std::fabs(u_.d) < 9.2e18) return int64_t(std::llround(u_.d));
  return def;
}
const Json& Json::operator[](std::string_view k) const {
  for (auto& [n, v] : o_) if (n == k) return v;
  return kNull;
}
Json& Json::set(std::string k, Json v) {
  t_ = Type::Obj;
  for (auto& [n, o] : o_) if (n == k) { o = std::move(v); return *this; }
  o_.emplace_back(std::move(k), std::move(v));
  return *this;
}
Json& Json::push(Json v) { t_ = Type::Arr; a_.push_back(std::move(v)); return *this; }
static void quote(std::string& o, const std::string& s) {
  o += '"';
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += char(c); }
    else if (c == '\n') o += "\\n";
    else if (c == '\t') o += "\\t";
    else if (c == '\r') o += "\\r";
    else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
    else o += char(c);
  }
  o += '"';
}
void Json::write(std::string& o, int ind, int depth) const {
  auto nl = [&](int d) { if (ind) { o += '\n'; o.append(size_t(d * ind), ' '); } };
  switch (t_) {
  case Type::Null: o += "null"; break;
  case Type::Bool: o += u_.b ? "true" : "false"; break;
  case Type::Int: o += std::to_string(u_.i); break;
  case Type::Num: {
    if (!std::isfinite(u_.d)) { o += "null"; break; }
    char b[40]; auto r = std::to_chars(b, b + sizeof b, u_.d);
    std::string_view v(b, size_t(r.ptr - b)); o += v;
    if (v.find_first_of(".e") == v.npos) o += ".0"; // keep number kind on reload
    break;
  }
  case Type::Str: quote(o, s_); break;
  case Type::Arr:
    o += '[';
    for (size_t k = 0; k < a_.size(); ++k) { if (k) o += ','; nl(depth + 1); a_[k].write(o, ind, depth + 1); }
    if (!a_.empty()) nl(depth);
    o += ']'; break;
  case Type::Obj:
    o += '{';
    for (size_t k = 0; k < o_.size(); ++k) {
      if (k) o += ','; nl(depth + 1); quote(o, o_[k].first); o += ind ? ": " : ":"; o_[k].second.write(o, ind, depth + 1);
    }
    if (!o_.empty()) nl(depth);
    o += '}'; break;
  }
}
std::string Json::dump(int indent) const { std::string o; write(o, indent, 0); return o; }
namespace {
struct Parser {
  std::string_view s; size_t p = 0; std::string err;
  void ws() { while (p < s.size() && (s[p] == ' ' || s[p] == '\n' || s[p] == '\t' || s[p] == '\r')) ++p; }
  bool fail(const char* m) { if (err.empty()) err = std::string(m) + " at byte " + std::to_string(p); return false; }
  bool lit(std::string_view w) { if (s.substr(p, w.size()) != w) return fail("unexpected text"); p += w.size(); return true; }
  static void utf8(std::string& o, uint32_t c) {
    if (c < 0x80) o += char(c);
    else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); }
    else { o += char(0xF0 | c >> 18); o += char(0x80 | (c >> 12 & 63)); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); }
  }
  bool hex(uint32_t& v) {
    if (p + 4 > s.size()) return fail("short escape");
    auto r = std::from_chars(s.data() + p, s.data() + p + 4, v, 16);
    if (r.ptr != s.data() + p + 4) return fail("bad escape");
    p += 4; return true;
  }
  bool str(std::string& o) {
    ++p;
    while (p < s.size()) {
      char c = s[p++];
      if (c == '"') return true;
      if (c != '\\') { o += c; continue; }
      if (p >= s.size()) break;
      switch (c = s[p++]) {
      case 'n': o += '\n'; break; case 't': o += '\t'; break; case 'r': o += '\r'; break;
      case 'b': o += '\b'; break; case 'f': o += '\f'; break;
      case 'u': {
        uint32_t u = 0, l = 0; if (!hex(u)) return false;
        if (u >= 0xD800 && u < 0xDC00 && s.substr(p, 2) == "\\u") { p += 2; if (!hex(l)) return false; u = 0x10000 + ((u - 0xD800) << 10) + (l - 0xDC00); }
        utf8(o, u); break;
      }
      default: o += c;
      }
    }
    return fail("unfinished string");
  }
  bool val(Json& o, int depth) {
    if (depth > 200) return fail("nested too deep");
    ws(); if (p >= s.size()) return fail("unexpected end");
    char c = s[p];
    if (c == '{') {
      ++p; o = Json::object(); ws();
      if (p < s.size() && s[p] == '}') { ++p; return true; }
      Json::Object items;
      for (;;) {
        ws(); if (p >= s.size() || s[p] != '"') return fail("expected a key");
        std::string k; if (!str(k)) return false;
        ws(); if (p >= s.size() || s[p] != ':') return fail("expected ':'");
        ++p; Json v; if (!val(v, depth + 1)) return false;
        o.set(std::move(k), std::move(v)); ws();
        if (p < s.size() && s[p] == ',') { ++p; continue; }
        if (p < s.size() && s[p] == '}') { ++p; return true; }
        return fail("expected ',' or '}'");
      }
    }
    if (c == '[') {
      ++p; o = Json::array(); ws();
      if (p < s.size() && s[p] == ']') { ++p; return true; }
      for (;;) {
        Json v; if (!val(v, depth + 1)) return false;
        o.push(std::move(v)); ws();
        if (p < s.size() && s[p] == ',') { ++p; continue; }
        if (p < s.size() && s[p] == ']') { ++p; return true; }
        return fail("expected ',' or ']'");
      }
    }
    if (c == '"') { std::string t; if (!str(t)) return false; o = Json(std::move(t)); return true; }
    if (c == 't') { o = Json(true); return lit("true"); }
    if (c == 'f') { o = Json(false); return lit("false"); }
    if (c == 'n') { o = Json(); return lit("null"); }
    size_t e = p; bool real = false;
    while (e < s.size() && (isdigit((unsigned char)s[e]) || strchr("+-.eE", s[e]))) { real |= s[e] == '.' || s[e] == 'e' || s[e] == 'E'; ++e; }
    if (e == p) return fail("unexpected character");
    const char *a = s.data() + p, *z = s.data() + e;
    if (!real) { int64_t v; auto r = std::from_chars(a, z, v); if (r.ec == std::errc() && r.ptr == z) { o = Json(v); p = e; return true; } }
    double d; auto r = std::from_chars(a, z, d);
    if (r.ec != std::errc() || r.ptr != z) return fail("bad number");
    o = Json(d); p = e; return true;
  }
};
} // namespace
bool Json::parse(std::string_view text, Json& out, std::string* err) {
  Parser q{text}; Json v; bool ok = q.val(v, 0);
  if (ok) { q.ws(); if (q.p != text.size()) ok = q.fail("text after the end"); }
  if (ok) out = std::move(v); else if (err) *err = q.err;
  return ok;
}
} // namespace daw
