#pragma once
// Raw samples in files, both byte orders, to and from what the program uses.
#include <cstddef>
#include <cstdint>
namespace daw {
struct PcmLayout { int bytes = 2; bool big = false, isFloat = false, unsigned8 = false; int law = 0; }; // law: 1 A-law, 2 mu-law
void pcmToFloat(const uint8_t* p, float* x, int64_t samples, const PcmLayout& l); // NaN and infinity become silence
void intsToBytes(const int32_t* v, uint8_t* p, size_t samples, int bytes, bool big);
} // namespace daw
