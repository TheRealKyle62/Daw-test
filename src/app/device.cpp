#include "app/app.h"
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "miniaudio/miniaudio.h"
#include <cstring>
namespace daw {
struct AudioDevice::Impl {
  ma_context ctx{}; bool ctxOk = false; ma_device dev{}; bool open = false; Engine* e = nullptr; int inCh = 0, outCh = 0; std::vector<float> ib, ob; std::vector<float*> ip, op; int lat = 0; static constexpr int kMax = 8192;
  static void cb(ma_device* d, void* out, const void* in, ma_uint32 frames) {
    auto& s = *static_cast<Impl*>(d->pUserData); auto* o = static_cast<float*>(out); auto* i = static_cast<const float*>(in);
    for (ma_uint32 at = 0; at < frames;) { int n = int(std::min<ma_uint32>(frames - at, kMax)); if (i) for (int c = 0; c < s.inCh; ++c) for (int k = 0; k < n; ++k) s.ip[size_t(c)][k] = i[(at + ma_uint32(k)) * ma_uint32(s.inCh) + ma_uint32(c)]; s.e->process(i ? s.ip.data() : nullptr, i ? s.inCh : 0, s.op.data(), s.outCh, n);
      for (int c = 0; c < s.outCh; ++c) for (int k = 0; k < n; ++k) o[(at + ma_uint32(k)) * ma_uint32(s.outCh) + ma_uint32(c)] = s.op[size_t(c)][k]; at += ma_uint32(n); }
  }
};
AudioDevice::AudioDevice() : p_(new Impl) { ma_context_config c = ma_context_config_init(); c.threadPriority = ma_thread_priority_realtime; p_->ctxOk = ma_context_init(nullptr, 0, &c, &p_->ctx) == MA_SUCCESS; }
AudioDevice::~AudioDevice() { close(); if (p_->ctxOk) ma_context_uninit(&p_->ctx); }
static std::string idText(const ma_device_id& id) { std::string s; auto* b = reinterpret_cast<const uint8_t*>(&id); size_t n = sizeof id; while (n && !b[n - 1]) --n; char h[3]; for (size_t k = 0; k < n; ++k) { snprintf(h, 3, "%02x", b[k]); s += h; } return s; }
static std::vector<AudioDevice::Info> listDev(ma_context* c, bool ok, bool out) { std::vector<AudioDevice::Info> v; ma_device_info *p, *q; ma_uint32 np, nq; if (!ok || ma_context_get_devices(c, &p, &np, &q, &nq) != MA_SUCCESS) return v; auto* d = out ? p : q; for (ma_uint32 k = 0; k < (out ? np : nq); ++k) v.push_back({idText(d[k].id), d[k].name, bool(d[k].isDefault)}); return v; }
std::vector<AudioDevice::Info> AudioDevice::outputs() { return listDev(&p_->ctx, p_->ctxOk, true); }
std::vector<AudioDevice::Info> AudioDevice::inputs() { return listDev(&p_->ctx, p_->ctxOk, false); }
bool AudioDevice::open(Engine& e, const std::string& out, const std::string& in, double rate, int frames, int oc, int ic, bool excl, std::string* err) {
  close(); auto bad = [&](const std::string& m) { if (err) *err = m; return false; }; if (!p_->ctxOk) return bad("Windows did not give access to any audio system.");
  auto find = [&](const std::string& id, bool o, ma_device_id& r) { if (id.empty()) return false; ma_device_info *p, *q; ma_uint32 np, nq; if (ma_context_get_devices(&p_->ctx, &p, &np, &q, &nq) != MA_SUCCESS) return false; auto* d = o ? p : q; for (ma_uint32 k = 0; k < (o ? np : nq); ++k) if (idText(d[k].id) == id) { r = d[k].id; return true; } return false; };
  ma_device_id oi, ii; bool ho = find(out, true, oi), hi = find(in, false, ii); if (!out.empty() && !ho) return bad("The chosen output is not connected."); if (ic > 0 && !in.empty() && !hi) return bad("The chosen input is not connected.");
  ma_device_config c = ma_device_config_init(ic > 0 ? ma_device_type_duplex : ma_device_type_playback); c.sampleRate = ma_uint32(rate); c.periodSizeInFrames = ma_uint32(frames); c.periods = 2; c.performanceProfile = ma_performance_profile_low_latency; c.noClip = true; c.dataCallback = Impl::cb; c.pUserData = p_.get();
  c.playback.format = c.capture.format = ma_format_f32; c.playback.channels = ma_uint32(oc); c.capture.channels = ma_uint32(ic); c.playback.pDeviceID = ho ? &oi : nullptr; c.capture.pDeviceID = hi ? &ii : nullptr; c.playback.shareMode = c.capture.shareMode = excl ? ma_share_mode_exclusive : ma_share_mode_shared; c.wasapi.noAutoConvertSRC = false;
  if (ma_result r = ma_device_init(&p_->ctx, &c, &p_->dev); r != MA_SUCCESS) return bad(std::string("The device could not be opened: ") + ma_result_description(r) + ".");
  auto& s = *p_; s.e = &e; s.outCh = int(s.dev.playback.channels); s.inCh = ic > 0 ? int(s.dev.capture.channels) : 0; s.ib.assign(size_t(s.inCh * Impl::kMax), 0); s.ob.assign(size_t(s.outCh * Impl::kMax), 0); s.ip.clear(); s.op.clear(); for (int k = 0; k < s.inCh; ++k) s.ip.push_back(s.ib.data() + k * Impl::kMax); for (int k = 0; k < s.outCh; ++k) s.op.push_back(s.ob.data() + k * Impl::kMax);
  s.lat = int(s.dev.playback.internalPeriodSizeInFrames * s.dev.playback.internalPeriods); e.prepare(double(s.dev.sampleRate), s.outCh); s.open = true;
  if (ma_result r = ma_device_start(&s.dev); r != MA_SUCCESS) { close(); return bad(std::string("The device would not start: ") + ma_result_description(r) + "."); } return true;
}
void AudioDevice::close() { if (p_->open) { ma_device_uninit(&p_->dev); p_->open = false; } }
bool AudioDevice::running() const { return p_->open && ma_device_is_started(&p_->dev); }
double AudioDevice::rate() const { return p_->open ? p_->dev.sampleRate : 0; } int AudioDevice::frames() const { return p_->open ? int(p_->dev.playback.internalPeriodSizeInFrames) : 0; } int AudioDevice::latency() const { return p_->open ? p_->lat : 0; }
int AudioDevice::outChannels() const { return p_->outCh; } int AudioDevice::inChannels() const { return p_->inCh; } std::string AudioDevice::name() const { return p_->open ? p_->dev.playback.name : ""; }
} // namespace daw
