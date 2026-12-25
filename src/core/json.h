#pragma once
// Small JSON value. Object keys keep insertion order so saved sessions diff cleanly.
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace daw {
class Json {
public:
  enum class Type : uint8_t { Null, Bool, Int, Num, Str, Arr, Obj };
  using Array = std::vector<Json>;
  using Object = std::vector<std::pair<std::string, Json>>;
  Json() = default;
  Json(std::nullptr_t) {}
  Json(bool b) : t_(Type::Bool) { u_.b = b; }
  Json(int v) : Json(int64_t(v)) {}
  Json(int64_t v) : t_(Type::Int) { u_.i = v; }
  Json(uint64_t v) : Json(int64_t(v)) {}
  Json(double v) : t_(Type::Num) { u_.d = v; }
  Json(float v) : Json(double(v)) {}
  Json(const char* s) : t_(Type::Str), s_(s) {}
  Json(std::string s) : t_(Type::Str), s_(std::move(s)) {}
  static Json array() { Json j; j.t_ = Type::Arr; return j; }
  static Json object() { Json j; j.t_ = Type::Obj; return j; }
  Type type() const { return t_; }
  bool isNull() const { return t_ == Type::Null; }
  bool isObj() const { return t_ == Type::Obj; }
  bool isArr() const { return t_ == Type::Arr; }
  bool isStr() const { return t_ == Type::Str; }
  bool isNum() const { return t_ == Type::Int || t_ == Type::Num; }
  // Readers never throw: a wrong type gives the default.
  bool b(bool def = false) const { return t_ == Type::Bool ? u_.b : def; }
  int64_t i(int64_t def = 0) const;
  double d(double def = 0) const { return t_ == Type::Num ? u_.d : t_ == Type::Int ? double(u_.i) : def; }
  float f(float def = 0) const { return float(d(def)); }
  std::string s(std::string def = {}) const { return t_ == Type::Str ? s_ : def; }
  const Array& arr() const { return a_; }
  const Object& obj() const { return o_; }
  size_t size() const { return t_ == Type::Arr ? a_.size() : o_.size(); }
  const Json& operator[](std::string_view k) const; // missing key gives a null value
  Json& set(std::string k, Json v);                 // makes this an object
  Json& push(Json v);                               // makes this an array
  std::string dump(int indent = 0) const;
  static bool parse(std::string_view text, Json& out, std::string* err = nullptr);
private:
  void write(std::string& o, int indent, int depth) const;
  Type t_ = Type::Null;
  union { bool b; int64_t i; double d; } u_{};
  std::string s_;
  Array a_;
  Object o_;
};
} // namespace daw
