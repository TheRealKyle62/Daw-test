#pragma once
// Showing, typing and dragging parameter values, and changing them in a session. Plain functions, no screen code.
#include "core/model.h"
#include "dsp/processor.h"
namespace daw {
// Knob position 0..1 for a value and back. Log parameters move by equal ratios; Db spends more travel near the top (-12 dB up has half the knob on wide ranges).
float paramToKnob(const ParamInfo& p, float v);
float knobToParam(const ParamInfo& p, float k);
std::string paramText(const ParamInfo& p, float v, bool unit = true);                 // "1.25 kHz", "-12.0 dB", "4.0:1", "On"
bool parseParam(const ParamInfo& p, const std::string& text, float& v);               // takes "1.2k", "80 Hz", "A4", "-6", "0.5 s", "off", a choice name; result is inside the range
float dragParam(const ParamInfo& p, float start, float pixelsUp, bool fine);          // where a knob ends up: 200 pixels cover the range, 2000 when fine
float stepParam(const ParamInfo& p, float v, int steps, bool fine);                   // wheel and arrow keys
inline std::string insertTarget(Id insert, const std::string& param) { return "ins:" + std::to_string(insert) + ":" + param; } // automation lane of a parameter
struct InsertAt { const Track* track = nullptr; const Insert* ins = nullptr; explicit operator bool() const { return ins; } };
InsertAt findInsert(const Session& s, Id insert);
Insert* editInsert(Session& s, Id insert);                                            // private copy of its track; null if it is gone
float insertValue(const Insert& i, const ParamInfo& p);                               // stored value or the default
} // namespace daw
