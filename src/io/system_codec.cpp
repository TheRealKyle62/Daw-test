#include "io/audio_file.h"
namespace daw {
#ifndef _WIN32
std::unique_ptr<AudioSource> openSystemCodec(const std::string&, std::string* err) { if (err) *err = "AAC, M4A and WMA files need Windows' own decoder."; return nullptr; }
std::unique_ptr<AudioWriter> makeSystemWriter(const WriteSpec&, std::string* err) { if (err) *err = "This format needs Windows' own encoder."; return nullptr; }
std::string systemCanWrite(Format) { return "Needs Windows' own encoder."; }
#endif
} // namespace daw
