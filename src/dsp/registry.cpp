#include "dsp/processor.h"
#include <algorithm>
namespace daw {
ProcRegistry& ProcRegistry::get() { static ProcRegistry r; return r; }
void ProcRegistry::add(ProcInfo i, ProcFactory f) { v_.push_back(std::make_unique<ProcEntry>(ProcEntry{std::move(i), std::move(f)})); }
std::unique_ptr<Processor> ProcRegistry::make(const std::string& t) const { for (auto& e : v_) if (e->info.type == t) return e->make(); return nullptr; }
const ProcInfo* ProcRegistry::find(const std::string& t) const { for (auto& e : v_) if (e->info.type == t) return &e->info; return nullptr; }
std::vector<const ProcInfo*> ProcRegistry::all() const { std::vector<const ProcInfo*> o; for (auto& e : v_) o.push_back(&e->info); std::sort(o.begin(), o.end(), [](auto a, auto b) { return a->name < b->name; }); return o; }
} // namespace daw
