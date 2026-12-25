#pragma once
// Bringing audio into a session: decode once, convert to the session's rate, keep as a 32-bit float WAV that plays straight from disk.
#include "core/model.h"
#include "engine/pcm.h"
#include "io/audio_file.h"
namespace daw {
struct ImportOptions { std::string folder; double rate = 48000; std::string name; }; // folder: where the converted file goes; name: instead of the file's own
struct Imported { Media media; PcmPtr pcm; std::string note; };                      // media has no id yet. note: worth telling the user. media.stamp is -1 when the file had no position
bool importAudio(const std::string& path, const ImportOptions& o, Imported& out, std::string* err = nullptr, const std::function<bool(double)>& progress = {});
// Audio made inside the program (recordings, consolidated clips, freezes): writes it to the folder and returns it ready to use.
bool storeAudio(const std::string& folder, const std::string& name, const float* interleaved, int channels, int64_t frames, double rate, Imported& out, std::string* err = nullptr, const AudioMeta& meta = {});
Id addMedia(Session& s, MediaPool& pool, const Imported& i);  // gives it an id, puts the audio in the pool
} // namespace daw
