#include "io/xml.h"
#include "test.h"
#include <random>
using namespace daw;
TEST("io xml: round trip, entities and odd input") {
  Xml x("a"); x.set("n", 0.1).set("t", "q\"<&>\n\xC3\xA9").set("b", true).set("i", 7); x.add(Xml("k", "1 < 2 & 3")).add(Xml("deep")); x.add(Xml("k", "two")); Xml y; std::string e; CHECK(Xml::parse(x.dump(), y, &e)); CHECK(y.dump() == x.dump()); CHECK(y.num("n") == 0.1 && y.flag("b") && y.attr("t") == "q\"<&>\n\xC3\xA9"); CHECK(y["k"].text == "1 < 2 & 3"); CHECK(y["k"]["deep"].name == "deep" && y["no"]["way"].text.empty());
  CHECK(Xml::parse("\xEF\xBB\xBF<?xml version='1.0'?><!DOCTYPE x [<!ENTITY a 'b'>]><!-- c --><r a='1'><![CDATA[<raw>]]>&#x1F600;&#65;&bogus;</r>", y)); CHECK(y.text == "<raw>\xF0\x9F\x98\x80" "A&bogus;"); CHECK(Xml::parse("<r>caf\xE9</r>", y) && y.text == "caf\xC3\xA9");
  std::string w = "\xFF\xFE"; for (char c : std::string("<r>x</r>")) { w += c; w += '\0'; } CHECK(Xml::parse(w, y) && y.text == "x");
  for (const char* bad : {"", "x", "<", "<a", "<a>", "<a></b>", "<a b></a>", "<a b=\"1></a>", "<a><!-- </a>", "<a><b></a></b>"}) { e.clear(); CHECK(!Xml::parse(bad, y, &e)); CHECK(!e.empty()); }
  std::string deep; for (int k = 0; k < 5000; ++k) deep += "<a>"; CHECK(!Xml::parse(deep, y)); double v; CHECK(toNumber(" +1.5e3 ", v) && v == 1500); CHECK(!toNumber("1.5x", v) && !toNumber("inf", v) && !toNumber("", v)); CHECK(fromNumber(0.1) == "0.1" && fromNumber(120) == "120");
}
TEST("io xml: damaged text never breaks it") {
  Xml x("Project"); for (int k = 0; k < 40; ++k) x.add(Xml("Track", "&amp;")).set("id", k).add(Xml("Note")).set("time", k * .25); std::string good = x.dump(); std::mt19937 g(2); int ok = 0;
  for (int k = 0; k < 4000; ++k) { std::string s = good; if (k & 1) s.resize(g() % s.size()); else for (int i = 0; i < 1 + int(g() % 6); ++i) s[g() % s.size()] = char(g()); Xml y; ok += Xml::parse(s, y); } CHECK(ok < 4000);
}
