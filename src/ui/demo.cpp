// Help > Open the demo session.
#include "app/app.h"
#include "io/demo.h"
#include "ui/files.h"
namespace daw {
REGISTER_FEATURE(demoFeature) {
  app.add(Command{"help.demo", "Open the demo session", "Help", "", [&app] {
    whenSafe(app, "open the demo", [&app] { MediaPool made; auto s = std::make_shared<Session>(makeDemoSession(made)); std::map<Id, PcmPtr> audio; for (auto& m : s->media) audio[m->id] = made.get(m->id); startSession(app, s, {}, std::move(audio)); });
  }, {}, {}});
}
} // namespace daw
