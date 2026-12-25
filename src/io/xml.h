#pragma once
// Just enough XML for iXML, DAWproject and friends. No outside entities, no schemas, a depth limit, and it never throws.
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace daw {
struct Xml {
  std::string name, text;                                    // text: all character data directly inside, trimmed
  std::vector<std::pair<std::string, std::string>> attrs; std::vector<Xml> kids;
  Xml() = default; explicit Xml(std::string n, std::string t = {}) : name(std::move(n)), text(std::move(t)) {}
  const Xml* child(std::string_view n) const;                // first with this name, or null
  const Xml& operator[](std::string_view n) const;           // the same, but an empty element when missing, so paths can be chained
  std::string attr(std::string_view n, std::string def = {}) const; bool has(std::string_view n) const;
  double num(std::string_view n, double def = 0) const;      // attribute as a number
  bool flag(std::string_view n, bool def = false) const;
  Xml& set(std::string n, std::string v); Xml& set(std::string n, const char* v) { return set(std::move(n), std::string(v)); } Xml& set(std::string n, double v); Xml& set(std::string n, int v) { return set(std::move(n), std::to_string(v)); } Xml& set(std::string n, int64_t v) { return set(std::move(n), std::to_string(v)); } Xml& set(std::string n, bool v) { return set(std::move(n), std::string(v ? "true" : "false")); }
  Xml& add(Xml k) { kids.push_back(std::move(k)); return kids.back(); }
  std::string dump() const;                                  // with the declaration line, indented
  static bool parse(std::string_view s, Xml& root, std::string* err = nullptr);
};
bool toNumber(std::string_view s, double& v);                // the whole text must be a finite number; decimal point only
std::string fromNumber(double v);                            // shortest text that reads back as the same number
std::string trimmed(std::string_view s);
} // namespace daw
