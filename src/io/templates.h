#pragma once
// Starting points for a new session.
#include "core/model.h"
namespace daw {
struct NewSession { std::string name = "Untitled", kind = "blank"; double rate = 48000; int bits = 24; FrameRate fps; int64_t startFrame = 0; }; // kind: an id from templates(), or the path of a template file of the user's own
struct TemplateInfo { std::string id, name, about; bool own = false; };
std::vector<TemplateInfo> templates(const std::string& userFolder = {}); // built in, then the user's own files
bool makeSession(const NewSession& n, Session& out, std::string* err = nullptr);
bool saveTemplate(const Session& s, const std::string& userFolder, const std::string& name, std::string* err = nullptr); // tracks, effects and routing without clips
} // namespace daw
