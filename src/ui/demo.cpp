// Help > Open the demo session.
#include "app/app.h"
#include "io/demo.h"
namespace daw {
REGISTER_FEATURE(demoFeature) {
  app.add(Command{"help.demo", "Open the demo session", "Help", "", [&app] {
    auto open = [&app] {
      app.engine->stop(); app.pool.clear(); auto s = std::make_shared<Session>(makeDemoSession(app.pool));
      app.sel = {}; app.view = {}; app.cursor = 0; app.sessionPath.clear(); app.doc.reset(s); app.engine->locate(0);
    };
    if (app.doc.dirty()) app.ask("Open the demo?", "Changes since the last save will be lost.", "Open the demo", open); else open();
  }, {}, {}});
}
} // namespace daw
