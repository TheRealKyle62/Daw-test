#pragma once
// Reading and writing audio files. One reader for every format, one writer for every format, one set of facts about a file.
#include "core/json.h"
#include "io/file.h"
#include <map>
#include <memory>
namespace daw {
struct FileMarker { int64_t at = 0, len = 0; std::string name, note; };
struct FileLoop { int64_t a = 0, b = 0; int kind = 0; };        // b is one past the last frame; kind: 0 forward, 1 back and forth, 2 backward
struct AudioMeta {                                             // positions are frames at the file's own rate
  int64_t stamp = -1;                                          // samples since midnight (broadcast WAV), -1 when the file has none
  std::string description, originator, originatorRef, date, time, history, umid; // broadcast data. date "2026-03-14", time "15:09:26"
  std::string ixml; std::string project, scene, take, tape, note; std::vector<std::string> channelNames;
  std::map<std::string, std::string> tags;                     // title artist album genre date track comment copyright isrc composer software
  std::vector<FileLoop> loops; std::vector<FileMarker> markers; int rootKey = -1; double tempo = 0;
  std::string picture, pictureType;                            // cover image bytes and "image/jpeg"
};
Json metaToJson(const AudioMeta& m, double fromRate, double toRate); // for Media::meta, positions converted; leaves the picture out
AudioMeta metaFromJson(const Json& j);

struct AudioInfo { int channels = 0; double rate = 0; int64_t frames = 0; int bits = 0; bool isFloat = false; std::string kind; }; // frames: 0 when only decoding will tell; kind: "WAV", "MP3"
class AudioSource {
public:
  virtual ~AudioSource() = default;
  AudioInfo info; AudioMeta meta; std::string warning;         // warning: opened, but something was wrong ("The file is cut short.")
  virtual int64_t read(float* interleaved, int64_t frames) = 0; // fewer than asked only at the end
};
// Looks at the contents, not the name. Null and a plain reason when it cannot be read.
std::unique_ptr<AudioSource> openAudio(const std::string& path, std::string* err = nullptr);
bool looksLikeAudio(const std::string& path);                  // by extension, for file lists

enum class Format : uint8_t { Wav, Aiff, Flac, Mp3, Aac, Opus };
enum class Dither : uint8_t { None, Tpdf, Shaped };
struct FormatInfo { Format f; const char *name, *ext; bool lossless; std::string why; }; // why: empty when this computer can write it
std::vector<FormatInfo> writableFormats();
struct WriteSpec {
  std::string path; Format format = Format::Wav; int channels = 2; double rate = 48000;
  int bits = 24;                                               // 16, 24, or 32 for float. Lossless formats only
  int kbps = 256; Dither dither = Dither::Tpdf; AudioMeta meta; int64_t frames = 0; // frames: how many are coming if known
  uint32_t seed = 1;                                           // of the dither noise, so a bounce can be repeated exactly
};
class AudioWriter { // writes under a temporary name; the real file appears only when finish() says yes
public:
  virtual ~AudioWriter() = default;
  virtual bool write(const float* interleaved, int64_t frames) = 0;
  virtual bool finish(std::string* err = nullptr) = 0;
};
std::unique_ptr<AudioWriter> makeWriter(const WriteSpec& s, std::string* err = nullptr);

// Turns float into whole numbers of `bits` bits. Carries dither and noise shaping from block to block.
class Quantiser {
public:
  Quantiser(int bits, int channels, double rate, Dither d, uint32_t seed = 1);
  void run(const float* interleaved, int64_t frames, int32_t* out);
  int64_t clipped() const { return clipped_; }
private:
  int bits_, ch_; Dither d_; uint64_t r_; std::vector<double> fir_, err_; int at_ = 0; int64_t clipped_ = 0;
};
// Parts shared by the formats
struct Bytes; void readId3(Bytes b, AudioMeta& m); std::string makeId3(const AudioMeta& m);
void readVorbisComment(const std::string& line, AudioMeta& m); std::vector<std::string> vorbisComments(const AudioMeta& m);
void readIxml(const std::string& xml, AudioMeta& m); std::string makeIxml(const AudioMeta& m, double rate, int channels);
std::unique_ptr<AudioSource> openWav(const std::string& path, std::string* err); std::unique_ptr<AudioSource> openAiff(const std::string& path, std::string* err);
std::unique_ptr<AudioSource> openSystemCodec(const std::string& path, std::string* err); // Windows' own decoders: AAC, M4A, WMA
std::unique_ptr<AudioWriter> makeFlacWriter(const WriteSpec& s, std::string* err);
std::unique_ptr<AudioWriter> makeSystemWriter(const WriteSpec& s, std::string* err); std::string systemCanWrite(Format f); // empty when it can, else why not
} // namespace daw
