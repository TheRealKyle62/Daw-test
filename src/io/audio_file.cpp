// Works out what a file is and opens it. FLAC, MP3 and Ogg Vorbis decoding is dr_libs and stb_vorbis (public domain).
#include "io/audio_file.h"
#include "io/bytes.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#include "dr_libs/dr_flac.h"
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#define DR_MP3_FLOAT_OUTPUT
#include "dr_libs/dr_mp3.h"
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb/stb_vorbis.c"
#undef L
#undef R
#undef C
#pragma GCC diagnostic pop
namespace daw {
std::unique_ptr<AudioWriter> makeWavWriter(const WriteSpec& s, std::string* err); std::unique_ptr<AudioWriter> makeAiffWriter(const WriteSpec& s, std::string* err);
namespace {
size_t onRead(void* u, void* p, size_t n) { return static_cast<File*>(u)->read(p, n); }
bool seekBy(void* u, int off, int origin) { auto& f = *static_cast<File*>(u); int64_t base = origin == 0 ? 0 : origin == 1 ? f.tell() : f.size(); return f.seek(base + off); }
void clean(float* x, int64_t n) { for (int64_t i = 0; i < n; ++i) if (!(std::fabs(x[i]) < 1e6f)) x[i] = 0; }
class FlacSource final : public AudioSource {
public:
  File f; drflac* d = nullptr; int64_t got = 0; ~FlacSource() override { if (d) drflac_close(d); }
  bool finish(std::string* err) { if (!d || !d->channels || d->channels > 8 || !d->sampleRate) { if (err) *err = "The FLAC file is damaged or cut short at the start."; return false; } info = {int(d->channels), double(d->sampleRate), int64_t(d->totalPCMFrameCount), int(d->bitsPerSample), false, "FLAC"}; return true; }
  static void onMeta(void* u, drflac_metadata* m) {
    auto& s = *static_cast<FlacSource*>(static_cast<Shim*>(u)->self);
    if (m->type == DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT) { Bytes b(m->pRawData, m->rawDataSize); b.skip(b.le32()); uint32_t n = b.le32(); for (uint32_t k = 0; k < n && !b.bad; ++k) { uint32_t l = b.le32(); auto t = b.str(l); if (!b.bad) readVorbisComment(t, s.meta); } }
    else if (m->type == DRFLAC_METADATA_BLOCK_TYPE_PICTURE) { Bytes b(m->pRawData, m->rawDataSize); b.be32(); uint32_t k = b.be32(); auto mime = b.str(k); k = b.be32(); b.skip(k); b.skip(16); k = b.be32(); if (!b.bad && k <= b.left() && s.meta.picture.empty()) { s.meta.pictureType = mime; s.meta.picture = b.str(k); } }
    else if (m->type == DRFLAC_METADATA_BLOCK_TYPE_APPLICATION && m->data.application.id == 0x64617773) { AudioMeta x; Json j; if (Json::parse({static_cast<const char*>(m->data.application.pData), m->data.application.dataSize}, j)) { x = metaFromJson(j); x.tags = s.meta.tags; x.picture = s.meta.picture; x.pictureType = s.meta.pictureType; s.meta = x; } }
  }
  struct Shim { File* f; FlacSource* self; };
  int64_t read(float* x, int64_t n) override { int64_t g = int64_t(drflac_read_pcm_frames_f32(d, drflac_uint64(n), x)); got += g; if (g < n && info.frames && got < info.frames) warning = "The file is cut short or damaged, so only the first part was read."; return g; }
};
class Mp3Source final : public AudioSource {
public:
  File f; drmp3 d; bool ok = false; ~Mp3Source() override { if (ok) drmp3_uninit(&d); }
  bool open(const std::string& path, std::string* err) {
    if (!f.open(path, err)) return false; uint8_t h[10]; if (f.read(h, 10) == 10 && !memcmp(h, "ID3", 3)) { size_t n = 10 + (size_t(h[6] & 127) << 21 | size_t(h[7] & 127) << 14 | size_t(h[8] & 127) << 7 | size_t(h[9] & 127)); if (n < (64u << 20)) { std::string t(n, 0); f.seek(0); t.resize(f.read(t.data(), n)); readId3(Bytes(std::string_view(t)), meta); } } f.seek(0);
    ok = drmp3_init(&d, onRead, [](void* u, int o, drmp3_seek_origin w) -> drmp3_bool32 { return seekBy(u, o, int(w)); }, [](void* u, drmp3_int64* p) -> drmp3_bool32 { *p = static_cast<File*>(u)->tell(); return 1; }, nullptr, &f, nullptr); if (!ok || !d.channels || !d.sampleRate) { if (err) *err = "No MP3 audio was found in the file."; return false; } info = {int(d.channels), double(d.sampleRate), 0, 16, false, "MP3"}; return true;
  }
  int64_t read(float* x, int64_t n) override { int64_t g = int64_t(drmp3_read_pcm_frames_f32(&d, drmp3_uint64(n), x)); clean(x, g * info.channels); return g; }
};
class OggSource final : public AudioSource {
public:
  stb_vorbis* v = nullptr; ~OggSource() override { if (v) stb_vorbis_close(v); }
  bool open(const std::string& path, std::string* err) {
    File f; if (!f.open(path, err)) return false; int e = 0; v = stb_vorbis_open_file(f.release(), 1, &e, nullptr); if (!v) { if (err) *err = "The Ogg file is damaged or holds something other than Vorbis audio."; return false; } auto i = stb_vorbis_get_info(v); if (i.channels < 1 || i.channels > 16 || i.sample_rate < 100) { if (err) *err = "The Ogg file is damaged."; return false; }
    info = {i.channels, double(i.sample_rate), 0, 16, false, "Ogg Vorbis"}; auto c = stb_vorbis_get_comment(v); for (int k = 0; k < c.comment_list_length; ++k) if (c.comment_list[k]) readVorbisComment(c.comment_list[k], meta); int64_t n = int64_t(stb_vorbis_stream_length_in_samples64(v)); if (n > 0 && n < (int64_t(1) << 40)) info.frames = n; return true;
  }
  int64_t read(float* x, int64_t n) override { int64_t g = 0; while (g < n) { int m = int(std::min<int64_t>(n - g, 4096)); int k = stb_vorbis_get_samples_float_interleaved(v, info.channels, x + g * info.channels, m * info.channels); if (k <= 0) break; g += k; } clean(x, g * info.channels); return g; }
};
// dr_flac passes one pointer for both file and metadata callbacks.
std::unique_ptr<AudioSource> openFlac(const std::string& path, std::string* err) {
  struct Both final : AudioSource { FlacSource s; FlacSource::Shim shim{}; int64_t read(float* x, int64_t n) override { int64_t g = s.read(x, n); warning = s.warning; return g; } };
  auto b = std::make_unique<Both>(); if (!b->s.f.open(path, err)) return nullptr; b->shim = {&b->s.f, &b->s};
  b->s.d = drflac_open_with_metadata([](void* u, void* p, size_t n) { return onRead(static_cast<FlacSource::Shim*>(u)->f, p, n); }, [](void* u, int o, drflac_seek_origin w) -> drflac_bool32 { return seekBy(static_cast<FlacSource::Shim*>(u)->f, o, int(w)); }, [](void* u, drflac_int64* p) -> drflac_bool32 { *p = static_cast<FlacSource::Shim*>(u)->f->tell(); return 1; }, FlacSource::onMeta, &b->shim, nullptr);
  if (!b->s.finish(err)) return nullptr; b->info = b->s.info; b->meta = b->s.meta; return b;
}
template <class T> std::unique_ptr<AudioSource> openWith(const std::string& p, std::string* err) { auto s = std::make_unique<T>(); if (!s->open(p, err)) return nullptr; return s; }
} // namespace
std::unique_ptr<AudioSource> openAudio(const std::string& path, std::string* err) {
  File f; if (!f.open(path, err)) return nullptr; uint8_t h[16]{}; size_t n = f.read(h, 16); f.close(); if (n < 4) { if (err) *err = fileName(path) + " is empty."; return nullptr; } auto is = [&](const char* t, size_t at = 0) { return !memcmp(h + at, t, strlen(t)); }; std::string ext = fileExt(path);
  std::unique_ptr<AudioSource> s; std::string e; if (is("RIFF") || is("RF64") || is("BW64")) s = openWav(path, &e); else if (is("FORM")) s = openAiff(path, &e); else if (is("fLaC")) s = openFlac(path, &e); else if (is("OggS")) { s = openWith<OggSource>(path, &e); }
  else if (is("ID3") && ext == "flac") s = openFlac(path, &e);
  else if (is("ftyp", 4) || is("moov", 4) || is("mdat", 4) || is("\x30\x26\xB2\x75") || is("\x1A\x45\xDF\xA3") || (h[0] == 0xFF && (h[1] & 0xF6) == 0xF0)) s = openSystemCodec(path, &e); // MP4 family, Windows Media, WebM, bare AAC
  else if (is("ID3") || (h[0] == 0xFF && (h[1] & 0xE0) == 0xE0) || ext == "mp3") s = openWith<Mp3Source>(path, &e);
  else e = "This kind of file cannot be read. Try WAV, AIFF, FLAC, MP3, M4A or Ogg.";
  if (!s && err) *err = e; return s;
}
bool looksLikeAudio(const std::string& p) { static const char* k[] = {"wav", "wave", "bwf", "rf64", "w64", "aif", "aiff", "aifc", "flac", "mp3", "ogg", "oga", "m4a", "aac", "wma"}; auto e = fileExt(p); for (auto* x : k) if (e == x) return true; return false; }
std::vector<FormatInfo> writableFormats() { static const std::vector<FormatInfo> all{{Format::Wav, "WAV", "wav", true, ""}, {Format::Aiff, "AIFF", "aif", true, ""}, {Format::Flac, "FLAC", "flac", true, ""}, {Format::Mp3, "MP3", "mp3", false, systemCanWrite(Format::Mp3)}, {Format::Aac, "AAC", "m4a", false, systemCanWrite(Format::Aac)}}; return all; }
std::unique_ptr<AudioWriter> makeWriter(const WriteSpec& s, std::string* err) {
  auto bad = [&](const char* m) { if (err) *err = m; return nullptr; }; if (s.channels < 1 || s.channels > 64) return bad("That number of channels cannot be written."); bool plain = s.format == Format::Wav || s.format == Format::Aiff; if (plain && s.bits != 16 && s.bits != 24 && s.bits != 32) return bad("Choose 16-bit, 24-bit or 32-bit float.");
  if (!makeFolder(parentPath(s.path), err)) return nullptr; switch (s.format) { case Format::Wav: return makeWavWriter(s, err); case Format::Aiff: return makeAiffWriter(s, err); case Format::Flac: return makeFlacWriter(s, err); default: return makeSystemWriter(s, err); }
}
} // namespace daw
