#pragma once
#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "msm2/sdk_bridge.hpp"
extern "C" bool ws_guarded_call(void (*callback)(void*), void* context);
// M21hy (owner 2026-12-11, part E): ray queries through the game's own asynchronous collision query system (analysis/COLLISION_QUERY_20261211.md,
// VERIFIED-STATIC). submit() queues a ray, collect() reads the closest hit some frames later. Build-gated by the opening bytes of every function used.
namespace ws::rays {
constexpr std::uintptr_t kManagerRva = 0xA15F5D0, kSubmitRva = 0x2C04A70, kRequestRva = 0x2BD2260, kReleaseRva = 0x2BDAF10, kReadyRva = 0x2BF2E40, kResultRva = 0x2BF2D90, kSlotsRva = 0xC0B21A0;
constexpr unsigned kFilter = 0xD;   // collision filter preset of the game's plain obstruction rays
struct Hit { float distance{}, n[3]{}, p[3]{}; std::uint32_t id{}; };
struct Ray { std::uint32_t handle{0xFFFF}; float from[3]{}, to[3]{}; int tag{}; std::uint64_t sentMs{}; bool pending{}; };
inline bool unit(const float* v) { const float l = std::hypot(v[0], v[1], v[2]); return l > 0.95f && l < 1.05f; }
// hits: 64 bytes each: +0 distance, +0xC surface normal, +0x18 position (world), +8 body id.
inline bool closest(const unsigned char* hits, unsigned count, const float* from, const float* to, Hit& out) {
  float len = 0, best = 1e9f; for (int i = 0; i < 3; ++i) len += (to[i] - from[i]) * (to[i] - from[i]); len = std::sqrt(len); bool any = false;
  for (unsigned k = 0; k < count; ++k) { Hit h; const unsigned char* b = hits + 64 * k; std::memcpy(&h.distance, b, 4); std::memcpy(&h.id, b + 8, 4); std::memcpy(h.n, b + 0xC, 12); std::memcpy(h.p, b + 0x18, 12);
    if (!std::isfinite(h.p[0] + h.p[1] + h.p[2]) || !unit(h.n)) continue;
    const float d = std::hypot(h.p[0] - from[0], h.p[1] - from[1], h.p[2] - from[2]);
    if (d <= len + 0.05f && d < best) { best = d; out = h; out.distance = d; any = true; } }
  return any;
}
class Queries {
  std::uintptr_t image{}; bool ok{}; unsigned faults{}, missLogs{};
  using Submit = std::uint32_t* (*)(void*, std::uint32_t*, const void*, const float*, const float*, unsigned char, unsigned char, const char*);
  using Request = void* (*)(void*, unsigned); using Release = void (*)(void*); using Ready = bool (*)(const std::uint32_t*); using Result = const void* (*)(const std::uint32_t*);
  struct SubmitCall { Queries* q; Ray* r; bool done; };
  static void submitCb(void* c) { auto& s = *static_cast<SubmitCall*>(c); const std::uintptr_t im = s.q->image; void* m = *reinterpret_cast<void**>(im + kManagerRva); if (!m) return;
    alignas(16) unsigned char req[0x80]{}; reinterpret_cast<Request>(im + kRequestRva)(req, kFilter); req[0x14] &= 0xFE;
    reinterpret_cast<Submit>(im + kSubmitRva)(m, &s.r->handle, req, s.r->from, s.r->to, 0, 1, "WallSprint::SurfaceRay");
    reinterpret_cast<Release>(im + kReleaseRva)(req); s.done = true; }
  struct ResultCall { Queries* q; const Ray* r; const void* set; };
  static void resultCb(void* c) { auto& s = *static_cast<ResultCall*>(c); const std::uintptr_t im = s.q->image;
    if (reinterpret_cast<Ready>(im + kReadyRva)(&s.r->handle)) s.set = reinterpret_cast<Result>(im + kResultRva)(&s.r->handle); }
  bool fault(const char* what) { if (++faults >= 3) ok = false; msm2::writeLog("WS_RAYS event=fault call=%s count=%u enabled=%u", what, faults, unsigned(ok)); return false; }
public:
  bool enabled() const { return ok; }
  void configure(std::uintptr_t base) {
    image = base; ok = base != 0;
    static const struct { std::uintptr_t rva; unsigned char b[6]; } sig[] = {{kSubmitRva, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40}}, {kRequestRva, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48}}, {kReleaseRva, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20}},
      {kReadyRva, {0x48, 0x8B, 0xD1, 0x48, 0x8D, 0x0D}}, {kResultRva, {0x48, 0x8B, 0xD1, 0x48, 0x8D, 0x0D}}};
    for (const auto& s : sig) { unsigned char b[6]{}; if (!ok || !msm2::readMemory(base + s.rva, b, 6) || std::memcmp(b, s.b, 6)) { ok = false; msm2::writeLog("WS_RAYS event=signature_mismatch rva=0x%llx bytes=%02x%02x%02x%02x%02x%02x", (unsigned long long)s.rva, b[0], b[1], b[2], b[3], b[4], b[5]); break; } }
    msm2::writeLog("WS_RAYS event=configure enabled=%u", unsigned(ok));
  }
  bool submit(Ray& r, const float* from, const float* to, int tag) {
    if (!ok || !std::isfinite(from[0] + from[1] + from[2] + to[0] + to[1] + to[2])) return false;
    r = Ray{}; for (int i = 0; i < 3; ++i) { r.from[i] = from[i]; r.to[i] = to[i]; } r.tag = tag;
    SubmitCall s{this, &r, false}; if (!ws_guarded_call(submitCb, &s)) return fault("submit");
    r.pending = s.done && (r.handle & 0xFFFF) != 0xFFFF; r.sentMs = GetTickCount64(); return r.pending;
  }
  // -1 = not ready, 0 = no hit, 1 = hit, -2 = error.
  // M21hz-r2 (run 20261211-225031 13:57:09.616, 14:11:08.158, VERIFIED-RUNTIME): of three rays sent together one had its hit after 15 ms and the others were never
  // "ready": a ray that hits nothing gets no result. A ray without a result after 45 ms is a miss. Slot {u16 generation, u8 state} is logged for the first misses.
  int collect(Ray& r, Hit& h, unsigned* count = nullptr, unsigned char* raw = nullptr) {
    if (!ok || !r.pending) return -2;
    ResultCall c{this, &r, nullptr}; if (!ws_guarded_call(resultCb, &c)) { r.pending = false; fault("result"); return -2; }
    if (!c.set) { if (GetTickCount64() - r.sentMs < 45) return -1;
      r.pending = false; struct { std::uint16_t gen; std::uint8_t state, pad; } slot{};
      if (missLogs < 12 && msm2::readMemory(image + kSlotsRva + 8 + 16u * (r.handle & 0xFFFF), &slot, 4)) { ++missLogs; msm2::writeLog("WS_RAYS event=miss handle_gen=%u slot_gen=%u slot_state=%u age_ms=%llu", r.handle >> 16, unsigned(slot.gen), unsigned(slot.state), (unsigned long long)(GetTickCount64() - r.sentMs)); }
      return 0; }
    struct { std::uintptr_t hits; std::uint16_t cap, n; } set{}; unsigned char b[64 * 16]; r.pending = false;
    if (!msm2::readMemory(reinterpret_cast<std::uintptr_t>(c.set), &set, 12)) return -2;
    const unsigned n = set.n > 16 ? 16 : set.n; if (count) *count = set.n;
    if (!n) return 0;
    if (!msm2::readMemory(set.hits, b, 64 * n)) return -2;
    if (raw) std::memcpy(raw, b, 64);
    return closest(b, n, r.from, r.to, h) ? 1 : 0;
  }
};
}
