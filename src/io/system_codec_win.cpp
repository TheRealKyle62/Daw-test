// Windows' own codecs through Media Foundation: reads AAC, M4A, WMA and the sound in video files, writes MP3 and AAC.
#ifdef _WIN32
#include "io/audio_file.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <initguid.h>
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <mfreadwrite.h>
namespace daw {
namespace {
template <class T> struct Com { // releases itself
  T* p = nullptr; Com() = default; ~Com() { if (p) p->Release(); } Com(const Com&) = delete; Com& operator=(const Com&) = delete;
  T* operator->() const { return p; } T** out() { if (p) p->Release(); p = nullptr; return &p; } explicit operator bool() const { return p; }
};
bool startMf() { // COM is per thread, Media Foundation once for the program
  thread_local HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED); (void)com; // already started another way is fine
  static HRESULT mf = MFStartup(MF_VERSION, MFSTARTUP_LITE); return SUCCEEDED(mf);
}
constexpr DWORD kAudio = DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
class MfSource final : public AudioSource {
public:
  Com<IMFSourceReader> r; std::vector<float> fifo; size_t at = 0; bool ended = false;
  bool open(const std::string& path, std::string* err) {
    auto bad = [&](const char* m) { if (err) *err = m; return false; }; if (!startMf()) return bad("Windows' media system is not available on this computer.");
    if (FAILED(MFCreateSourceReaderFromURL(osPath(path).c_str(), nullptr, r.out()))) return bad("Windows could not open this file. It may be damaged, protected, or need a codec that is not installed.");
    r->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS), FALSE); if (FAILED(r->SetStreamSelection(kAudio, TRUE))) return bad("There is no sound in this file.");
    Com<IMFMediaType> nat; GUID sub{}; if (SUCCEEDED(r->GetNativeMediaType(kAudio, 0, nat.out()))) nat->GetGUID(MF_MT_SUBTYPE, &sub);
    Com<IMFMediaType> want; if (FAILED(MFCreateMediaType(want.out()))) return bad("Windows ran out of memory."); want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); want->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float); want->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 32);
    if (FAILED(r->SetCurrentMediaType(kAudio, nullptr, want.p))) return bad("Windows has no decoder for the sound in this file."); if (!format()) return bad("The sound in this file has a format that cannot be used.");
    info.bits = 32; info.isFloat = true; info.kind = sub == MFAudioFormat_AAC ? "AAC" : sub == MFAudioFormat_MP3 ? "MP3" : sub == MFAudioFormat_WMAudioV8 || sub == MFAudioFormat_WMAudioV9 || sub == MFAudioFormat_WMAudio_Lossless ? "WMA" : "Windows media";
    return true; // frames stays 0: compressed files only give an estimate
  }
  bool format() { Com<IMFMediaType> t; UINT32 c = 0, s = 0; if (FAILED(r->GetCurrentMediaType(kAudio, t.out()))) return false; t->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &c); t->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &s); if (!c || c > 64 || s < 1000 || s > 768000) return false; if (info.channels && (info.channels != int(c) || info.rate != double(s))) return false; info.channels = int(c); info.rate = s; return true; }
  void more() {
    DWORD fl = 0; Com<IMFSample> s; if (FAILED(r->ReadSample(kAudio, 0, nullptr, &fl, nullptr, s.out()))) { ended = true; warning = "The file is damaged part-way, so only the start could be read."; return; }
    if (fl & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) ended = true; if ((fl & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) && !format()) { ended = true; warning = "The sound changes format part-way, so only the start could be read."; return; }
    if (!s) return; Com<IMFMediaBuffer> b; if (FAILED(s->ConvertToContiguousBuffer(b.out()))) return; BYTE* d = nullptr; DWORD n = 0; if (FAILED(b->Lock(&d, nullptr, &n))) return;
    if (at) { fifo.erase(fifo.begin(), fifo.begin() + long(at)); at = 0; } size_t old = fifo.size(), k = n / 4; fifo.resize(old + k); memcpy(fifo.data() + old, d, k * 4); b->Unlock(); for (size_t i = old; i < fifo.size(); ++i) if (!std::isfinite(fifo[i])) fifo[i] = 0;
  }
  int64_t read(float* o, int64_t frames) override {
    int64_t got = 0; const auto ch = size_t(info.channels);
    while (got < frames) { size_t have = (fifo.size() - at) / ch; if (!have) { if (ended) break; more(); continue; } auto n = std::min<int64_t>(int64_t(have), frames - got); memcpy(o + size_t(got) * ch, fifo.data() + at, size_t(n) * ch * 4); at += size_t(n) * ch; got += n; }
    return got;
  }
};
// Wine stops a program that asks for its encoder list, because it has none.
bool underWine() { static const bool w = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr; return w; }
GUID subtypeOf(Format f) { return f == Format::Mp3 ? MFAudioFormat_MP3 : MFAudioFormat_AAC; }
// The encoder's own list is the only truth about what it can do; this takes the entry closest to the bit rate asked for.
bool chooseType(Format f, int ch, double rate, int kbps, Com<IMFMediaType>& best) {
  Com<IMFCollection> all; if (underWine() || !startMf() || FAILED(MFTranscodeGetAudioOutputAvailableTypes(subtypeOf(f), MFT_ENUM_FLAG_ALL, nullptr, all.out()))) return false;
  DWORD n = 0; all->GetElementCount(&n); double score = 1e18;
  for (DWORD k = 0; k < n; ++k) {
    Com<IUnknown> u; Com<IMFMediaType> t; if (FAILED(all->GetElement(k, u.out())) || FAILED(u->QueryInterface(IID_IMFMediaType, reinterpret_cast<void**>(t.out())))) continue;
    UINT32 c = 0, s = 0, b = 0, pay = 0; t->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &c); t->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &s); t->GetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, &b); t->GetUINT32(MF_MT_AAC_PAYLOAD_TYPE, &pay);
    if (int(c) != ch || double(s) != rate || pay) continue; if (double d = std::fabs(b * 8 / 1000.0 - kbps); d < score) { score = d; if (best.p) best.p->Release(); best.p = t.p; t.p = nullptr; }
  }
  return bool(best);
}
class MfWriter final : public AudioWriter {
public:
  WriteSpec s; std::string part; Com<IMFSinkWriter> w; DWORD stream = 0; int64_t done = 0; Quantiser q; std::vector<int32_t> tmp; bool bad = false, closed = false;
  explicit MfWriter(const WriteSpec& x) : s(x), q(16, x.channels, x.rate, x.dither, x.seed) {}
  ~MfWriter() override { if (!closed) { if (w.p) { w.p->Release(); w.p = nullptr; } removeFile(part); } }
  bool open(std::string* err) {
    auto no = [&](const std::string& m) { if (err) *err = m; return false; }; const char* name = s.format == Format::Mp3 ? "MP3" : "AAC"; Com<IMFMediaType> out;
    if (!chooseType(s.format, s.channels, s.rate, s.kbps, out)) return no(std::string("Windows cannot write ") + name + " with these settings. Use 44.1 or 48 kHz, mono or stereo.");
    part = joinPath(parentPath(s.path), "." + fileStem(s.path) + ".part." + (s.format == Format::Mp3 ? "mp3" : "m4a")); // the ending picks the container
    if (FAILED(MFCreateSinkWriterFromURL(osPath(part).c_str(), nullptr, nullptr, w.out()))) return no("The file could not be created."); if (FAILED(w->AddStream(out.p, &stream))) return no(std::string("Windows would not start its ") + name + " encoder.");
    Com<IMFMediaType> in; if (FAILED(MFCreateMediaType(in.out()))) return no("Windows ran out of memory."); auto c = UINT32(s.channels), r = UINT32(s.rate); in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); in->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM); in->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16); in->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, c); in->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, r); in->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, c * 2); in->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, r * c * 2); in->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
    if (FAILED(w->SetInputMediaType(stream, in.p, nullptr)) || FAILED(w->BeginWriting())) return no(std::string("Windows would not start its ") + name + " encoder."); return true;
  }
  bool write(const float* x, int64_t frames) override {
    while (frames > 0 && !bad) {
      auto n = std::min<int64_t>(frames, 8192); size_t k = size_t(n * s.channels); tmp.resize(k); q.run(x, n, tmp.data()); Com<IMFMediaBuffer> b; Com<IMFSample> m; BYTE* d = nullptr;
      if (FAILED(MFCreateMemoryBuffer(DWORD(k * 2), b.out())) || FAILED(MFCreateSample(m.out())) || FAILED(b->Lock(&d, nullptr, nullptr))) { bad = true; break; }
      auto* o = reinterpret_cast<int16_t*>(d); for (size_t i = 0; i < k; ++i) o[i] = int16_t(tmp[i]); b->Unlock(); b->SetCurrentLength(DWORD(k * 2)); m->AddBuffer(b.p); auto at = [&](int64_t f) { return LONGLONG(double(f) * 1e7 / s.rate + .5); }; m->SetSampleTime(at(done)); m->SetSampleDuration(at(done + n) - at(done));
      if (FAILED(w->WriteSample(stream, m.p))) bad = true; done += n; x += k; frames -= n;
    }
    return !bad;
  }
  bool finish(std::string* err) override {
    bool ok = !bad && done > 0 && SUCCEEDED(w->Finalize()); if (w.p) { w.p->Release(); w.p = nullptr; } closed = true;
    if (!ok) { removeFile(part); if (err) *err = done ? "The disk is full or the encoder stopped." : "There was no audio to write."; return false; }
    if (s.format == Format::Mp3) if (std::string tag = makeId3(s.meta); !tag.empty()) { File in, out; std::string two = part + "2", e; bool good = in.open(part) && out.create(two) && out.write(tag); std::vector<char> buf(1 << 20); for (size_t n; good && (n = in.read(buf.data(), buf.size()));) good = out.write(buf.data(), n); in.close(); good = out.close() && good; if (good) good = moveFile(two, part); if (!good) removeFile(two); }
    if (!moveFile(part, s.path, err)) { removeFile(part); return false; } return true;
  }
};
} // namespace
std::unique_ptr<AudioSource> openSystemCodec(const std::string& path, std::string* err) { auto s = std::make_unique<MfSource>(); if (!s->open(path, err)) return nullptr; return s; }
std::unique_ptr<AudioWriter> makeSystemWriter(const WriteSpec& s, std::string* err) {
  if (s.format != Format::Mp3 && s.format != Format::Aac) { if (err) *err = "This format cannot be written yet."; return nullptr; }
  auto w = std::make_unique<MfWriter>(s); if (!w->open(err)) return nullptr; return w;
}
std::string systemCanWrite(Format f) { Com<IMFMediaType> t; if (f != Format::Mp3 && f != Format::Aac) return "Not available yet."; return chooseType(f, 2, 48000, 256, t) ? "" : "Windows' own encoder is missing on this computer. On Windows N editions, install the Media Feature Pack."; }
} // namespace daw
#endif
