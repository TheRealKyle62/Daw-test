#include "io/bytes.h"
#include "io/file.h"
#include "test.h"
#include <random>
using namespace daw;
TEST("io file: names, paths and fingerprints") {
  CHECK(safeName("a/b:c*?.") == "a-b-c"); CHECK(safeName("con.txt") == "_con.txt"); CHECK(safeName("LPT3") == "_LPT3"); CHECK(safeName("  ..") == "Untitled"); CHECK(safeName(std::string(300, 'x')).size() == 120); CHECK(validUtf8(safeName(std::string(119, 'x') + "\xE2\x82\xAC")));
  CHECK(fileStem("/a/b.c/kick.01.WAV") == "kick.01"); CHECK(fileExt("/a/b.c/kick.01.WAV") == "wav"); CHECK(fileExt("/a.b/noext").empty()); CHECK(parentPath("C:/x") == "C:/"); CHECK(parentPath("C:\\a\\b") == "C:\\a");
  CHECK(relativeTo("/s/One", "/s/One/Audio/a.wav") == "Audio/a.wav"); CHECK(relativeTo("/s/One", "/s/One two/a.wav") == "/s/One two/a.wav"); CHECK(resolveIn("/s/One", "Audio/a.wav") == "/s/One/Audio/a.wav"); CHECK(resolveIn("/s/One", "D:/x.wav") == "D:/x.wav");
  CHECK(naturalLess("Take 2", "take 10")); CHECK(!naturalLess("Take 10", "take 2")); CHECK(naturalLess("a", "a1")); CHECK(plainSize(1450000000) == "1.4 GB" || plainSize(1450000000) == "1.5 GB"); CHECK(plainSize(999) == "999 bytes");
  std::string s; std::mt19937 g(1); for (int k = 0; k < 1000; ++k) s += char(g()); Hash64 h; size_t at = 0; while (at < s.size()) { size_t n = std::min(s.size() - at, size_t(g() % 23)); h.add(s.data() + at, n); at += n; } CHECK(h.get() == hashBytes(s.data(), s.size())); auto t = s; t[500] ^= 1; CHECK(hashBytes(t.data(), t.size()) != h.get()); CHECK(crc32("123456789", 9) == 0xCBF43926u); CHECK(crc32("56789", 5, crc32("1234", 4)) == 0xCBF43926u);
  CHECK(latin1ToUtf8("caf\xE9") == "caf\xC3\xA9"); CHECK(latin1ToUtf8("caf\xC3\xA9") == "caf\xC3\xA9"); CHECK(!validUtf8("\xE2\x82")); CHECK(!validUtf8("\xC3")); CHECK(validUtf8("")); const uint8_t w[] = {0x3D, 0xD8, 0x00, 0xDE, 0x41, 0}; CHECK(utf16ToUtf8(w, 6, false) == "\xF0\x9F\x98\x80" "A");
}
TEST("io file: reading past the end is safe") { Bytes b("\x01\x02\x03", 3); CHECK(b.le16() == 0x201); CHECK(b.le32() == 0 && b.bad && b.end()); Bytes c("abcdef", 6); auto s = c.sub(4); CHECK(s.str(9) == "abcd" && s.bad && !c.bad); CHECK(c.str(2) == "ef"); c.skip(size_t(-1)); CHECK(c.bad); }
TEST("io file: a save replaces the whole file or nothing") {
  std::string d = "/tmp/io/file_test", e, t; removeFolder(d); CHECK(makeFolder(d)); CHECK(saveFile(d + "/a.txt", "one", &e)); CHECK(saveFile(d + "/a.txt", "two two", &e)); CHECK(readFile(d + "/a.txt", t) && t == "two two"); CHECK(!fileExists(d + "/a.txt.new"));
  CHECK(!saveFile(d + "/missing/a.txt", "x", &e) && !e.empty()); CHECK(freePath(d, "a", "txt") == d + "/a 2.txt"); CHECK(copyFile(d + "/a.txt", d + "/b.txt", &e)); CHECK(fileSize(d + "/b.txt") == 7); CHECK(!copyFile(d + "/zz", d + "/c.txt", &e)); CHECK(!fileExists(d + "/c.txt")); CHECK(folderBytes(d) == 14); CHECK(freeBytes(d) > 0); CHECK(listFolder(d, true, true).size() == 2); CHECK(removeFolder(d)); CHECK(!folderExists(d));
}
