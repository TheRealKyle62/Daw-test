#include "engine/pcm.h"
#include "io/audio_file.h"
#include "io/bytes.h"
#include "test.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <numbers>
#include <random>
using namespace daw;
namespace {
const std::string kDir = "/tmp/io/audio_test";
std::vector<float> music(int64_t n, int ch, double level = .5) { std::mt19937 g(7); std::vector<float> v(size_t(n * ch)); for (int64_t i = 0; i < n; ++i) for (int c = 0; c < ch; ++c) v[size_t(i * ch + c)] = float(level * (std::sin(double(i) * .031 * (1 + .3 * c)) * .6 + std::sin(double(i) * .2) * .2 + (double(g() >> 8) / 8388608.0 - 1) * .1)); return v; }
std::vector<float> readAll(AudioSource& s) { std::vector<float> v; std::vector<float> b(size_t(4096 * s.info.channels)); while (int64_t n = s.read(b.data(), 4096)) v.insert(v.end(), b.begin(), b.begin() + n * s.info.channels); return v; }
std::string put(WriteSpec s, const std::vector<float>& v) { static int k = 0; if (s.path.empty()) s.path = kDir + "/t" + std::to_string(++k) + (s.format == Format::Wav ? ".wav" : s.format == Format::Aiff ? ".aif" : ".flac"); std::string e; auto w = makeWriter(s, &e); CHECK(w); if (!w) { puts(e.c_str()); return {}; } int64_t n = int64_t(v.size()) / s.channels; for (int64_t at = 0; at < n;) { int64_t m = std::min<int64_t>(n - at, 1 + at % 5000); w->write(v.data() + at * s.channels, m); at += m; } CHECK(w->finish(&e)); return s.path; }
AudioMeta full() { AudioMeta m; m.stamp = 172800123; m.description = "Door, heavy"; m.originator = "Me"; m.date = "2026-03-14"; m.time = "15:09:26"; m.scene = "12A"; m.take = "3"; m.channelNames = {"Boom", "Lav"}; m.tags = {{"title", "D\xC3\xB6or"}, {"artist", "Me"}, {"isrc", "GBXXX2600001"}, {"comment", "Two\nlines"}}; m.loops = {{100, 5000, 0}}; m.markers = {{10, 0, "Hit", "loud"}, {3000, 500, "Tail", ""}}; m.rootKey = 57; return m; }
}
TEST("io audio: lossless formats give back every bit") {
  makeFolder(kDir); for (Format f : {Format::Wav, Format::Aiff, Format::Flac}) for (int bits : {16, 24, 32}) for (int ch : {1, 2, 6}) {
    if (f == Format::Flac && bits == 32) continue; auto v = music(20011, ch); double full = std::ldexp(1.0, bits - 1); if (bits < 32) for (auto& x : v) x = float(std::round(x * full) / full); WriteSpec s; s.format = f; s.bits = bits; s.channels = ch; s.rate = 96000; s.dither = Dither::None; auto p = put(s, v); std::string e; auto r = openAudio(p, &e); CHECK(r); if (!r) { puts(e.c_str()); continue; }
    CHECK(r->info.channels == ch && r->info.rate == 96000 && r->info.frames == 20011 && r->info.bits == bits); auto got = readAll(*r); CHECK(got == v); CHECK(!fileExists(p + ".part"));
  }
}
TEST("io audio: FLAC survives awkward signals") {
  std::mt19937 g(9); for (int kind = 0; kind < 6; ++kind) for (int bits : {16, 24}) { double top = std::ldexp(1.0, bits - 1) - 1; std::vector<float> v(2 * 9001); for (size_t i = 0; i < v.size(); ++i) { double x = kind == 0 ? 0 : kind == 1 ? top : kind == 2 ? (g() & 1 ? top : -top - 1) : kind == 3 ? double(int32_t(g()) >> (32 - bits)) : kind == 4 ? (i % 4000 == 17 ? top : 0) : std::floor(top * std::sin(double(i / 2) * .0005)); v[i] = float(x / (top + 1)); } WriteSpec s; s.format = Format::Flac; s.bits = bits; s.rate = 44100; s.dither = Dither::None; auto p = put(s, v); auto r = openAudio(p); CHECK(r); if (!r) continue; auto got = readAll(*r); CHECK(got.size() == v.size() && !memcmp(got.data(), v.data(), v.size() * 4)); }
  auto v = music(48000 * 20, 2); WriteSpec s; s.format = Format::Flac; s.path = kDir + "/speed.flac"; auto t = std::chrono::steady_clock::now(); put(s, v); double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); printf("  FLAC 24-bit stereo: %.0fx real time, %.0f%% of WAV size\n", 20 / sec, 100.0 * double(fileSize(s.path)) / (48000 * 20 * 6.0));
}
TEST("io audio: facts about the sound travel with it") {
  auto v = music(8000, 2); for (Format f : {Format::Wav, Format::Aiff, Format::Flac}) { WriteSpec s; s.format = f; s.meta = full(); auto r = openAudio(put(s, v)); CHECK(r); if (!r) continue; auto& m = r->meta; CHECK(m.tags["title"] == "D\xC3\xB6or" && m.tags["artist"] == "Me" && m.tags["isrc"] == "GBXXX2600001"); CHECK(m.loops.size() == 1 && m.loops[0].a == 100 && m.loops[0].b == 5000); CHECK(m.markers.size() == 2 && m.markers[1].at == 3000 && m.markers[0].name == "Hit"); if (f == Format::Aiff) continue; CHECK(m.stamp == 172800123 && m.scene == "12A" && m.take == "3" && m.channelNames.size() == 2 && m.channelNames[1] == "Lav"); CHECK(m.date == "2026-03-14" && m.time == "15:09:26" && m.markers[1].len == 500 && m.markers[0].note == "loud"); }
  auto j = metaToJson(full(), 48000, 96000); auto b = metaFromJson(j); CHECK(b.stamp == 345600246 && b.loops[0].b == 10000 && b.markers[1].at == 6000 && b.tags["title"] == "D\xC3\xB6or");
  std::string big = kDir + "/map.wav"; WriteSpec s; s.bits = 32; s.path = big; s.meta = full(); s.meta.description = "x"; put(s, v); auto p = mapPcm(big); CHECK(p && p->frames == 8000 && !memcmp(p->data, v.data(), v.size() * 4));
}
TEST("io audio: dither removes distortion and shaping moves noise away from the ear") {
  const int n = 1 << 16; std::vector<float> x(size_t(n), 0.f); double f = 1000.0 / 48000; for (int i = 0; i < n; ++i) x[size_t(i)] = float(std::sin(2 * std::numbers::pi * f * i) * 1.2 / 32768); // just over one step loud
  auto third = [&](Dither d, double at) { Quantiser q(16, 1, 48000, d); std::vector<int32_t> o(static_cast<size_t>(n)); q.run(x.data(), n, o.data()); double p = 0; for (int k = 0; k < 40; ++k) { double re = 0, im = 0, w0 = 2 * std::numbers::pi * (at + (k - 20) * (at == 3000 ? 0 : 7)) / 48000; for (int i = 0; i < n; ++i) { double w = .5 - .5 * std::cos(2 * std::numbers::pi * i / n); re += w * o[size_t(i)] * std::cos(w0 * i); im += w * o[size_t(i)] * std::sin(w0 * i); } p += re * re + im * im; } return 10 * std::log10(p / 40); };
  double none = third(Dither::None, 3000), tpdf = third(Dither::Tpdf, 3000), flat = third(Dither::Tpdf, 3500), shaped = third(Dither::Shaped, 3500); printf("  third harmonic %.0f dB down with dither; noise near 3.5 kHz %.1f dB lower when shaped\n", none - tpdf, flat - shaped); CHECK(none - tpdf > 15); CHECK(flat - shaped > 8);
  std::vector<float> loud{2.f, -2.f, NAN, 1.f}; std::vector<int32_t> o(4); Quantiser q(16, 1, 48000, Dither::None); q.run(loud.data(), 4, o.data()); CHECK(o[0] == 32767 && o[1] == -32768 && o[2] == 0 && o[3] == 32767); CHECK(q.clipped() == 2);
}
TEST("io audio: damaged files are refused or cut short, never crash") {
  auto v = music(6000, 2); std::mt19937 g(11); int opened = 0; std::string bad = kDir + "/bad.bin", e; std::vector<std::string> good; for (Format f : {Format::Wav, Format::Aiff, Format::Flac}) { WriteSpec s; s.format = f; s.meta = full(); s.meta.picture = std::string(500, 'p'); good.push_back(put(s, v)); }
  if (system("ffmpeg -version > /dev/null 2>&1") == 0) for (const char* k : {"mp3", "ogg"}) { std::string o = kDir + "/made." + k; if (system(("ffmpeg -y -loglevel error -i " + good[0] + " -vn -metadata title=Hey " + (std::string(k) == "ogg" ? "-c:a libvorbis " : "") + o).c_str()) == 0) { auto r = openAudio(o, &e); CHECK(r); if (r) { CHECK(r->meta.tags["title"] == "Hey"); auto w = readAll(*r); CHECK_NEAR(double(w.size()) / 2, 6000, 1); } good.push_back(o); } }
  for (auto& p : good) { std::string d; readFile(p, d); for (int k = 0; k < (fileExt(p) == "ogg" ? 60 : 400); ++k) { std::string s = d; if (k % 3 == 0) s.resize(g() % s.size()); else for (int i = 0; i < 1 + int(g() % 12); ++i) s[k % 3 == 1 ? g() % std::min<size_t>(s.size(), 900) : g() % s.size()] = char(g()); { File f; f.create(bad); f.write(s); } auto r = openAudio(bad, &e); if (!r) { CHECK(!e.empty()); continue; } ++opened; std::vector<float> b(size_t(1000 * r->info.channels)); for (int q = 0; q < 200 && r->read(b.data(), 1000); ++q) for (float x : b) if (!(std::fabs(x) < 1e11f)) { CHECK(!"bad sample"); break; } } }
  printf("  %d damaged files still opened\n", opened); CHECK(!openAudio(kDir + "/none.wav", &e)); CHECK(!openAudio(kDir, &e));
}
