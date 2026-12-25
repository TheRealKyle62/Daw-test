#include "core/doc.h"
namespace daw {
void Doc::publish() { ++ver_; if (onChange) onChange(ptr()); }
void Doc::reset(SessionPtr s) { hist_.clear(); hist_.push_back({"Open", std::move(s)}); at_ = 0; merge_.clear(); saved_ = ptr(); publish(); }
bool Doc::edit(const std::string& name, const std::function<bool(Session&)>& fn, const std::string& key) {
  auto n = std::make_shared<Session>(s()); if (!fn(*n)) return false;
  if (!key.empty() && key == merge_ && at_ + 1 == steps() && at_ > 0) hist_.back().s = std::move(n);
  else {
    hist_.resize(size_t(at_) + 1); hist_.push_back({name, std::move(n)}); ++at_;
    if (steps() > kMax) { hist_.pop_front(); --at_; }
  }
  merge_ = key; publish(); return true;
}
void Doc::quiet(const std::function<void(Session&)>& fn) { bool clean = !dirty(); auto n = std::make_shared<Session>(s()); fn(*n); hist_[size_t(at_)].s = std::move(n); if (clean) saved_ = ptr(); publish(); }
bool Doc::jump(int k) { if (k < 0 || k >= steps() || k == at_) return false; at_ = k; merge_.clear(); publish(); return true; }
bool Doc::undo() { return jump(at_ - 1); }
bool Doc::redo() { return jump(at_ + 1); }
} // namespace daw
