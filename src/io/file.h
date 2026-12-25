#pragma once
// Files, the careful way. Paths are UTF-8 and use forward slashes; nothing here throws. Errors come back as plain sentences.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>
namespace daw {
std::filesystem::path osPath(const std::string& utf8);
std::string utf8Path(const std::filesystem::path& p);
std::string joinPath(const std::string& a, const std::string& b);
std::string fileName(const std::string& path);  // "kick.wav"
std::string fileStem(const std::string& path);  // "kick"
std::string fileExt(const std::string& path);   // "wav", lower case, no dot
std::string parentPath(const std::string& path);
bool fileExists(const std::string& path); bool folderExists(const std::string& path); bool makeFolder(const std::string& path, std::string* err = nullptr);
int64_t fileSize(const std::string& path);       // -1 when missing
int64_t folderBytes(const std::string& path);    // everything inside
int64_t freeBytes(const std::string& path);      // room left on that disk, -1 when unknown
int64_t fileTime(const std::string& path);       // last change, seconds since 1970, 0 when missing
bool removeFile(const std::string& path); bool removeFolder(const std::string& path); // removeFolder takes everything inside with it
bool moveFile(const std::string& from, const std::string& to, std::string* err = nullptr); // replaces the target; copies when it is on another disk
bool copyFile(const std::string& from, const std::string& to, std::string* err = nullptr, const std::function<bool(double)>& progress = {}); // through a temporary name, so a half copy never looks finished. progress returns false to stop
std::vector<std::string> listFolder(const std::string& path, bool folders, bool files);    // names only, sorted without regard to case
bool naturalLess(const std::string& a, const std::string& b);                              // "Take 2" before "Take 10", case ignored
std::string safeName(std::string name);          // fit for a Windows file name; never empty
std::string freePath(const std::string& folder, const std::string& stem, const std::string& ext); // "Kick.wav", then "Kick 2.wav"
std::string relativeTo(const std::string& folder, const std::string& path);  // relative when inside the folder, else unchanged
std::string resolveIn(const std::string& folder, const std::string& path);   // the other way round
std::string plainSize(int64_t bytes);            // "1.4 GB"
uint64_t hashBytes(const void* p, size_t n, uint64_t seed = 0);              // fast 64-bit fingerprint, the same on every machine
struct Hash64 { uint64_t a = 0x9E3779B185EBCA87ull; uint64_t n = 0; uint8_t rest[8]{}; void add(const void* p, size_t n); uint64_t get() const; }; // the same in pieces of any size
uint32_t crc32(const void* p, size_t n, uint32_t crc = 0);

class File { // 64-bit positions, large buffers
public:
  File() = default; ~File() { close(); } File(const File&) = delete; File& operator=(const File&) = delete; File(File&& o) noexcept : f_(o.f_), bad_(o.bad_) { o.f_ = nullptr; } File& operator=(File&& o) noexcept { if (this != &o) { close(); f_ = o.f_; bad_ = o.bad_; o.f_ = nullptr; } return *this; }
  bool open(const std::string& path, std::string* err = nullptr);   // to read
  bool create(const std::string& path, std::string* err = nullptr); // to write and read back; replaces what was there
  bool append(const std::string& path, std::string* err = nullptr);
  explicit operator bool() const { return f_; }
  size_t read(void* p, size_t n) { return f_ ? fread(p, 1, n, f_) : 0; }
  bool write(const void* p, size_t n) { if (!f_ || (n && fwrite(p, 1, n, f_) != n)) bad_ = true; return !bad_; }
  bool write(std::string_view s) { return write(s.data(), s.size()); }
  bool seek(int64_t at); int64_t tell() const; int64_t size();
  bool flush();                                    // all the way onto the disk
  bool close();                                    // false when any write failed
  bool ok() const { return f_ && !bad_; } FILE* handle() const { return f_; } FILE* release() { FILE* f = f_; f_ = nullptr; return f; }
private:
  FILE* f_ = nullptr; bool bad_ = false;
};
bool readFile(const std::string& path, std::string& out, std::string* err = nullptr, int64_t most = int64_t(1) << 30);
// Writes to a new file, flushes it onto the disk, then swaps it in, so a crash or power cut leaves either the old file or the new one.
bool saveFile(const std::string& path, std::string_view data, std::string* err = nullptr);
std::string nowStamp();                            // "2026-03-14 15.09.26", sorts by time and is fit for a file name
int64_t nowSeconds();                              // since 1970
std::string plainTime(int64_t sec);                // "14 Mar 2026, 15:09"
std::string agoText(int64_t sec);                  // "5 minutes ago", "Yesterday, 15:09"
} // namespace daw
