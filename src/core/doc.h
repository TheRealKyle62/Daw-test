#pragma once
// The open session with its undo history. Used from the main thread only.
#include "core/model.h"
#include <deque>
#include <functional>
namespace daw {
class Doc {
public:
  Doc() { reset(std::make_shared<Session>()); }
  const Session& s() const { return *hist_[size_t(at_)].s; }
  SessionPtr ptr() const { return hist_[size_t(at_)].s; }
  void reset(SessionPtr s);
  // Changes a copy and publishes it as one named undo step. Return false from fn to drop the change.
  // Steps sharing a non-empty merge key in a row become one (dragging a fader).
  bool edit(const std::string& name, const std::function<bool(Session&)>& fn, const std::string& mergeKey = {});
  void endMerge() { merge_.clear(); } // call on mouse up
  // Changes that are not worth an undo step (heights, selection of a playlist view).
  void quiet(const std::function<void(Session&)>& fn);
  bool undo(); bool redo(); bool jump(int step);
  int step() const { return at_; } int steps() const { return int(hist_.size()); }
  const std::string& stepName(int k) const { return hist_[size_t(k)].name; }
  uint64_t version() const { return ver_; } // goes up on every published change
  bool dirty() const { return ptr() != saved_; }
  void markSaved() { saved_ = ptr(); }
  std::function<void(SessionPtr)> onChange; // the engine and caches listen here
private:
  struct Step { std::string name; SessionPtr s; };
  void publish();
  std::deque<Step> hist_; int at_ = 0; std::string merge_; uint64_t ver_ = 0; SessionPtr saved_;
  static constexpr int kMax = 500;
};
} // namespace daw
