#pragma once
// A window onto bytes that cannot be read past its end. A short read gives zeros and sets `bad`; nothing throws.
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
namespace daw {
struct Bytes {
  const uint8_t* p = nullptr; size_t n = 0, at = 0; bool bad = false;
  Bytes() = default; Bytes(const void* d, size_t len) : p(static_cast<const uint8_t*>(d)), n(len) {} explicit Bytes(std::string_view s) : Bytes(s.data(), s.size()) {}
  size_t left() const { return n - at; } bool end() const { return at >= n; }
  bool need(size_t k) { if (k <= n - at) return true; bad = true; at = n; return false; }
  const uint8_t* take(size_t k) { if (!need(k)) return nullptr; auto* r = p + at; at += k; return r; }
  void skip(size_t k) { take(k); } void seek(size_t to) { if (to > n) { bad = true; to = n; } at = to; }
  uint8_t u8() { auto* q = take(1); return q ? *q : 0; }
  uint64_t le(int k) { auto* q = take(size_t(k)); uint64_t v = 0; if (q) for (int i = k; i--;) v = v << 8 | q[i]; return v; }
  uint64_t be(int k) { auto* q = take(size_t(k)); uint64_t v = 0; if (q) for (int i = 0; i < k; ++i) v = v << 8 | q[i]; return v; }
  uint16_t le16() { return uint16_t(le(2)); } uint32_t le32() { return uint32_t(le(4)); } uint64_t le64() { return le(8); }
  uint16_t be16() { return uint16_t(be(2)); } uint32_t be32() { return uint32_t(be(4)); } uint64_t be64() { return be(8); }
  float leF() { uint32_t v = le32(); float f; std::memcpy(&f, &v, 4); return f; }
  std::string str(size_t k) { if (k > left()) { bad = true; k = left(); } std::string s(reinterpret_cast<const char*>(p + at), k); at += k; return s; }
  std::string text(size_t k) { auto s = str(k); s.resize(std::strlen(s.c_str())); while (!s.empty() && s.back() == ' ') s.pop_back(); return s; } // fixed-width field: up to the first zero
  bool is(const char* tag) { size_t k = std::strlen(tag); return k <= left() && !std::memcmp(p + at, tag, k); }
  Bytes sub(size_t k) { if (k > left()) { bad = true; k = left(); } Bytes b(p + at, k); at += k; return b; } // the next k bytes as their own window
};
struct ByteOut {
  std::string s;
  ByteOut& le(uint64_t v, int k) { for (int i = 0; i < k; ++i) s += char(v >> (8 * i)); return *this; } ByteOut& be(uint64_t v, int k) { for (int i = k; i--;) s += char(v >> (8 * i)); return *this; }
  ByteOut& u8(int v) { s += char(v); return *this; } ByteOut& str(std::string_view v) { s += v; return *this; } ByteOut& pad(size_t to, char c = 0) { if (s.size() < to) s.resize(to, c); return *this; }
  ByteOut& text(std::string_view v, size_t width) { v = v.substr(0, width); size_t at = s.size(); s += v; s.resize(at + width, 0); return *this; }
};
std::string latin1ToUtf8(std::string_view s); // leaves valid UTF-8 alone
std::string utf16ToUtf8(const uint8_t* p, size_t bytes, bool bigEndian);
bool validUtf8(std::string_view s);
} // namespace daw
