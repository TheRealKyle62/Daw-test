#pragma once
// Audio device, shortcuts and window layouts, for the screens that need them.
#include "app/app.h"
namespace daw {
bool openAudio(App& app, std::string* why = nullptr);    // opens the chosen device at the session's sample rate. why: what went wrong and what to try
std::string audioProblem(App& app);                      // empty when session and device agree. Otherwise one plain sentence
void openSettings(App& app, const char* page = nullptr); // "Audio", "Appearance", "Mixing", "Shortcuts", "Windows"
std::string rateText(double rate);                       // "44.1 kHz"
bool testRun();                                          // started with --shot or --run: no device, no saved layout
} // namespace daw
