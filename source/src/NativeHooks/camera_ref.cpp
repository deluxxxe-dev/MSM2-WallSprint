// M5b (2026-11-05). Independent, exact-build implementation; the reference mod was used only to learn which vanilla
// manager branch exists (analysis/M5_CAMERA_20261105.md). Identity: pinned EXE SHA (checked by caller) + .pdata begin +
// SHA256 of the first 64 entry bytes taken from the owner's current EXE.
//   HeroCameraManager+0x304 (byte): vanilla "actor-relative reference" branch selector (VERIFIED-STATIC decode).
// Behaviour: while WallSprint is active, +0x304 is set to 1 (vanilla then blends the follow-camera reference toward the
// actor orientation, which WS already sets to the wall). 300 ms after the last WS Update the original byte is restored.
// A read-only scan also looks for a camera-forward vector in the manager (ground, stick held forward) for M5c.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <bcrypt.h>
#include <MinHook.h>
#include <xinput.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <unordered_map>
#include <map>
#include <vector>
#include <mutex>
#include "NativeHooks/camera_ref.hpp"
#include "msm2/hook_capture.hpp"
#include "msm2/actor_writer.hpp"
#include "msm2/cam_step.hpp"
#include "msm2/camera_clear.hpp"
#include "msm2/wrap_join.hpp"
#include "msm2/face_vault.hpp"
#include "msm2/follow_limit.hpp"
#include "msm2/vex_hook.hpp"
#include "msm2/swing_frame.hpp"
#include "msm2/surface_rays.hpp"
#include "msm2/ws_settings.hpp"
#include "msm2/drive_command.hpp"
extern "C" { void ws_camset_thunk(); void* ws_camset_original{}; std::uintptr_t ws_camset_record(std::uintptr_t rcx, std::uintptr_t rdx, std::uintptr_t r8, std::uintptr_t r9) noexcept; }
extern "C" { void ws_camref_thunk(); void* ws_camref_original{}; extern std::uintptr_t ws_camref_this; extern std::uintptr_t ws_camref_raw, ws_camref_seq, ws_camref_ring[8]; extern std::atomic<void(*)()> ws_wallsprint_update_listener;
// M5c: +1/-1 once ground samples prove manager+0x1E0 is the camera forward and give the right = sign*cross(forward, up) handedness.
extern std::atomic<int> ws_camera_handedness; extern std::atomic<unsigned> ws_camera_forward_offset; extern std::atomic<int> ws_camera_forward_sign; extern std::atomic<std::uint64_t> ws_camera_engage_ms; }
namespace {
constexpr std::uintptr_t kEntryRva = 0x1065680;
constexpr char kEntrySha[] = "04c49502901d0740a191ec0d821bf8b5ed269b0c1936030028491f9c701e91e6";
constexpr std::uintptr_t kActorRelativeFlag = 0x304;
constexpr unsigned kScanSpan = 0x1000, kScanSlots = (kScanSpan - 12) / 4 + 1;
std::uintptr_t target{};
std::atomic<bool> installed{false}, killed{false};
std::atomic<std::uintptr_t> engagedManager{0};
std::atomic<unsigned char> savedFlag{0};
std::atomic<std::uint64_t> exitRestoreMs{0}, exitEpisode{0}, exitBlendStart{0};
std::atomic<std::uint64_t> lastWsMs{0}, engages{0}, restores{0}, refusedWritable{0}, wsSessionStartMs{0}, delayedUpdates{0};
constexpr std::uint64_t kEngageDelayMs = 0; // M5e-2 tried 1000 ms: did not stop the dive (REJECTED), reverted
struct Slot { unsigned fn{}, sn{}; double fsum{}, sdot{}, scross{}; };
Slot slots[kScanSlots];
unsigned scanSamples{}; std::uint64_t lastScanLog{};
// M5e diagnostic (read-only): camera-to-hero distance during WS entry, to locate the "camera too close" cause.
std::uint64_t statusLastMs{}; unsigned statusLogs{};
unsigned distOffsets[8]{}; unsigned distCount{}; std::uint64_t distLastMs{}, distEngageSeen{}; unsigned distBaselineLogs{}, distEntryLogs{};


bool sha256(const unsigned char* data, unsigned count, char (&text)[65]) {
  BCRYPT_ALG_HANDLE alg = nullptr; BCRYPT_HASH_HANDLE hash = nullptr; unsigned char object[512]{}, result[32]{}; DWORD size = 0, done = 0;
  bool ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0;
  if (ok) ok = BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&size), sizeof(size), &done, 0) >= 0 && size <= sizeof(object);
  if (ok) ok = BCryptCreateHash(alg, &hash, object, size, nullptr, 0, 0) >= 0;
  if (ok) ok = BCryptHashData(hash, const_cast<PUCHAR>(data), count, 0) >= 0;
  if (ok) ok = BCryptFinishHash(hash, result, 32, 0) >= 0;
  if (hash) BCryptDestroyHash(hash);
  if (alg) BCryptCloseAlgorithmProvider(alg, 0);
  constexpr char hex[] = "0123456789abcdef";
  for (unsigned i = 0; i < 32; ++i) { text[2 * i] = hex[result[i] >> 4]; text[2 * i + 1] = hex[result[i] & 15]; }
  text[64] = 0; return ok;
}
bool writableByte(std::uintptr_t p) {
  MEMORY_BASIC_INFORMATION m{};
  return VirtualQuery(reinterpret_cast<void*>(p), &m, sizeof(m)) && m.State == MEM_COMMIT &&
         !(m.Protect & (PAGE_GUARD | PAGE_NOACCESS)) && (m.Protect & 0xff) == PAGE_READWRITE;
}
void restore(const char* reason) {
  auto manager = engagedManager.exchange(0);
  if (!manager) return;
  exitRestoreMs.store(GetTickCount64()); exitEpisode.fetch_add(1);
  unsigned char current = 0;
  if (writableByte(manager + kActorRelativeFlag) && msm2::readMemory(manager + kActorRelativeFlag, &current, 1) && current == 1) {
    *reinterpret_cast<volatile unsigned char*>(manager + kActorRelativeFlag) = savedFlag.load();
  }
  restores.fetch_add(1);
  msm2::writeLog("WS_CAMERA_REF restore reason=%s manager=0x%llx restored_value=%u engages=%llu restores=%llu engage_delay_ms=%llu delayed_updates=%llu", reason,
                 static_cast<unsigned long long>(manager), unsigned(savedFlag.load()), static_cast<unsigned long long>(engages.load()),
                 static_cast<unsigned long long>(restores.load()), static_cast<unsigned long long>(kEngageDelayMs), static_cast<unsigned long long>(delayedUpdates.load()));
}
}

namespace {
void m5eDistance(const msm2::Snapshot& hero, std::uint64_t now) {
  auto manager = ws_camref_this;
  if (!manager || manager > UINTPTR_MAX - 0x1000 || !hero.hero || killed.load()) return;
  float blk[0x400 / 4];
  if (!msm2::readMemory(manager + 0xC00, blk, sizeof blk)) return;
  const float* p = hero.position;
  if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]) || std::fabs(p[0]) + std::fabs(p[1]) + std::fabs(p[2]) < 1.f) return;
  auto dist = [&](unsigned o) { const float* v = &blk[(o - 0xC00) / 4]; float dx = v[0] - p[0], dy = v[1] - p[1], dz = v[2] - p[2]; return std::sqrt(dx * dx + dy * dy + dz * dz); };
  if (!distCount) { // pick position-like slots once: 0.5..20 m from the hero, not unit vectors
    for (unsigned o = 0xC00; o + 12 <= 0x1000 && distCount < 8; o += 4) {
      const float* v = &blk[(o - 0xC00) / 4];
      if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2])) continue;
      float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l < 2.f) continue;
      float d = dist(o); if (d < 0.5f || d > 20.f) continue;
      if (distCount && o - distOffsets[distCount - 1] < 12) continue;
      distOffsets[distCount++] = o;
    }
    if (!distCount) return;
  }
  auto eng = ws_camera_engage_ms.load();
  bool entry = eng && now - eng < 3000;
  if (entry && eng != distEngageSeen) { distEngageSeen = eng; distEntryLogs = 0; }
  if (entry ? (now - distLastMs < 100 || distEntryLogs >= 30 || engages.load() > 12) : (now - distLastMs < 3000 || distBaselineLogs >= 20 || now - lastWsMs.load() < 1000)) return;
  distLastMs = now; if (entry) ++distEntryLogs; else ++distBaselineLogs;
  char t[700]; int len = 0;
  for (unsigned i = 0; i < distCount && len < int(sizeof t) - 30; ++i) len += std::snprintf(t + len, sizeof t - len, "%s0x%x:%.2f", i ? ";" : "", distOffsets[i], dist(distOffsets[i]));
  unsigned char st[4]{}; float bl[2]{}; msm2::readMemory(manager + 0x305, st, 4); msm2::readMemory(manager + 0x2fc, bl, 8);
  msm2::writeLog("WS_CAMERA_DISTANCE phase=%s t_ms=%llu engage=%llu distances=%s f2fc=%.3f f300=%.3f b305=%u,%u,%u,%u read_only=1", entry ? "entry" : "baseline",
    (unsigned long long)(entry ? now - eng : 0), (unsigned long long)engages.load(), t, bl[0], bl[1], st[0], st[1], st[2], st[3]);
}
}
namespace {
// M5e-3 diagnostic (read-only): find the camera pitch angle slot. On the ground (no WS for 1 s) every 50 ms,
// compare each float in manager +0..0x1000 with the pitch of the camera forward (+0xD34): +-radians, +-degrees.
struct PitchSlot { double e[4]{}; };
PitchSlot pitchSlots[0x1000 / 4]; unsigned pitchSamples{}; float pitchMin{10}, pitchMax{-10}; std::uint64_t pitchLastMs{}, pitchLastLog{}; unsigned pitchLogs{};
double rowDot[3]{};
void m5ePitch(const msm2::Snapshot& hero, std::uint64_t now) {
  auto manager = ws_camref_this;
  if (!manager || manager > UINTPTR_MAX - 0x1000 || killed.load() || engagedManager.load() || now - lastWsMs.load() < 1000 || now - pitchLastMs < 50 || pitchLogs >= 8) return;
  pitchLastMs = now;
  static float blk[0x1000 / 4];
  if (!msm2::readMemory(manager, blk, sizeof blk)) return;
  // M5e-3d: pitch of the actual view line camera position (+0xD54) -> hero (the matrix row naming is unproven).
  const float* c = &blk[0xD54 / 4];
  float lx = hero.position[0] - c[0], ly = hero.position[1] + 1.0f - c[1], lz = hero.position[2] - c[2];
  float ll = std::sqrt(lx * lx + ly * ly + lz * lz); if (!hero.hero || !std::isfinite(ll) || ll < 0.5f || ll > 30.f) return;
  lx /= ll; ly /= ll; lz /= ll;
  for (int r = 0; r < 3; ++r) { const float* v = &blk[(0xD24 + 0x10 * r) / 4]; rowDot[r] += v[0] * lx + v[1] * ly + v[2] * lz; }
  float pitch = std::asin(std::fmax(-1.f, std::fmin(1.f, ly)));
  pitchMin = std::fmin(pitchMin, pitch); pitchMax = std::fmax(pitchMax, pitch); ++pitchSamples;
  const double unit[4] = {1, -1, 57.29577951, -57.29577951};
  for (unsigned i = 0; i < 0x1000 / 4; ++i) { double v = blk[i]; if (!std::isfinite(v) || std::fabs(v) > 1e4) v = 1e4;
    for (int k = 0; k < 4; ++k) { double d = (v - unit[k] * pitch) / std::fabs(unit[k]); pitchSlots[i].e[k] += d * d; } }
  if (pitchSamples < 60 || pitchMax - pitchMin < 0.6f || now - pitchLastLog < 5000) return;
  pitchLastLog = now; ++pitchLogs;
  char t[900]; int len = 0, k2 = 0;
  const char* names[4] = {"rad", "-rad", "deg", "-deg"};
  for (unsigned i = 0; i < 0x1000 / 4 && k2 < 12; ++i) for (int k = 0; k < 4; ++k) {
    double rms = std::sqrt(pitchSlots[i].e[k] / pitchSamples); if (rms > 0.15) continue;
    if (i * 4 >= 0xD24 && i * 4 < 0xD60) continue; // the matrix rows and position themselves
    if (len < int(sizeof t) - 40) { len += std::snprintf(t + len, sizeof t - len, "%s0x%x:%s:%.3f", k2 ? ";" : "", i * 4, names[k], rms); }
    ++k2; }
  msm2::writeLog("WS_CAMERA_PITCH_SCAN samples=%u pitch_range=%.2f..%.2f view_line_dot_D24=%.3f D34=%.3f D44=%.3f candidates=%s read_only=1 rev=m5e3d", pitchSamples, pitchMin, pitchMax, rowDot[0] / pitchSamples, rowDot[1] / pitchSamples, rowDot[2] / pitchSamples, k2 ? t : "none");
}
}
namespace {
// M5e-3c: choose the live camera manager among recent callers: unit forward (+0xD34) and camera position
// (+0xD54) within 30 m of the hero; nearest wins. Keeps the previous choice while it stays valid.
std::uint64_t selectLastLog{}; unsigned selectChanges{};
bool liveCamera(std::uintptr_t m, const msm2::Snapshot& hero, float& distance) {
  if (!m || m > UINTPTR_MAX - 0x1000) return false;
  float v[8]{}; if (!msm2::readMemory(m + 0xD34, v, sizeof v)) return false; // forward D34..D3F, up D44, position D54 via second read
  float fl = v[0] * v[0] + v[1] * v[1] + v[2] * v[2]; if (!std::isfinite(fl) || fl < 0.9f || fl > 1.1f) return false;
  float p[3]{}; if (!msm2::readMemory(m + 0xD54, p, sizeof p) || !std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
  if (!hero.hero) { distance = 0; return true; }
  float dx = p[0] - hero.position[0], dy = p[1] - hero.position[1], dz = p[2] - hero.position[2];
  distance = std::sqrt(dx * dx + dy * dy + dz * dz); return std::isfinite(distance) && distance < 30.f;
}
extern std::atomic<bool> gbHoldA;
void selectCamera(const msm2::Snapshot& hero, std::uint64_t now) {
  // M21s (log 20261128-210055): after a reload the previous manager (from before the reload) still passed the live check
  // and was engaged again for 0.2 s before the new caller replaced it. A new hero drops the previous manager.
  static std::uintptr_t selHero = 0;
  if (hero.hero && hero.hero != selHero) { selHero = hero.hero;
    if (ws_camref_this) { if (engagedManager.load()) restore("hero_changed"); ws_camref_this = 0; } }
  std::uintptr_t seen[9]{}; unsigned n = 0;
  auto add = [&](std::uintptr_t m) { if (!m) return; for (unsigned i = 0; i < n; ++i) if (seen[i] == m) return; seen[n++] = m; };
  for (auto m : ws_camref_ring) { add(m); }
  add(ws_camref_raw);
  std::uintptr_t best = 0; float bestD = 1e9f, curD = 0; bool curOk = liveCamera(ws_camref_this, hero, curD);
  for (unsigned i = 0; i < n; ++i) { float d; if (liveCamera(seen[i], hero, d) && d < bestD) { bestD = d; best = seen[i]; } }
  std::uintptr_t pick = curOk ? ws_camref_this : best;
  // M10z-r8 (log 20261109-025529): after a face jump the camera was > 30 m from the hero, no manager counted as live and
  // the WS camera was dropped for 9 s. During a gravity hold the current manager is kept.
  if (!pick && ws_camref_this && gbHoldA.load()) pick = ws_camref_this;
  // M21q/M21r (logs 20261128-200809, -204631): after a load, fast travel or reload the camera block (+0xD34 forward,
  // +0xD54 position) of the caller is filled only while the hero is in the air, so the live check failed for every ground
  // entry (after a reload for all 8 entries) and the WS camera never engaged (no camera roll). The unit-forward fallback
  // of M21q never fired. During a gravity hold the latest recorded caller of the camera function is used directly.
  if (!pick && gbHoldA.load() && ws_camref_raw && ws_camref_raw <= UINTPTR_MAX - 0x1000) { pick = ws_camref_raw; bestD = -1.f; }
  if (pick != ws_camref_this) { ++selectChanges;
    msm2::writeLog("WS_CAMERA_SELECT manager=0x%llx previous=0x%llx distinct_callers=%u distance=%.2f changes=%u", (unsigned long long)pick, (unsigned long long)ws_camref_this, n, pick ? bestD : 0.f, selectChanges);
    if (engagedManager.load() && engagedManager.load() != pick) restore("camera_manager_changed");
    ws_camref_this = pick; }
  (void)now; (void)selectLastLog;
}
}
namespace {
// M6c diagnostic (read-only): ground sprint facing turn rate, to copy the ground behavior onto the wall.
// Samples (100 ms worker) on the ground (no WS for 1 s) with the stick held and horizontal speed > 5 m/s.
const float kTurnBins[] = {45, 90, 180, 270, 360, 540, 720, 900, 1200};
double steadySum[2]{}; float steadyMax[2]{}; unsigned steadyN[2]{}, steadyLogs{}; std::uint64_t steadySince[2]{}, steadyLastLog{};
unsigned turnHist[10]{}; unsigned turnSamples{}; float turnMax{}; double turnSpeedSum{}; float prevYaw{}; std::uint64_t prevYawMs{}, turnLastLog{}; unsigned turnLogs{}; bool prevYawOk{};
void m6GroundTurn(const msm2::Snapshot& hero, const ws::diag::Motion& motion, bool stick, std::uint64_t now) {
  auto axes = ws::diag::actorAxes(hero.prefix);
  float sp = motion.valid ? std::sqrt(motion.velocity.x * motion.velocity.x + motion.velocity.z * motion.velocity.z) : 0.f;
  bool ok = hero.hero && axes.valid && std::fabs(axes.up.y) > 0.95f && now - lastWsMs.load() > 1000 && stick && std::isfinite(sp) && sp > 5.f;
  float yaw = std::atan2(axes.forward.x, axes.forward.z);
  if (ok && prevYawOk && now > prevYawMs && now - prevYawMs <= 250) {
    float d = yaw - prevYaw; while (d > 3.14159265f) d -= 6.2831853f; while (d < -3.14159265f) d += 6.2831853f;
    float rate = std::fabs(d) * 57.29578f * 1000.f / float(now - prevYawMs);
    unsigned b = 0; while (b < 9 && rate >= kTurnBins[b]) ++b; ++turnHist[b]; ++turnSamples; turnMax = std::fmax(turnMax, rate); turnSpeedSum += sp;
  }
  // M6i: steady straight-line speed (yaw rate < 20 deg/s for >= 1 s, stick held), ground vs WS, to match WS speed.
  { bool wsNow = engagedManager.load() != 0 && now - lastWsMs.load() < 300; float sp3 = motion.valid ? std::sqrt(ws::dot(motion.velocity, motion.velocity)) : 0.f;
    float yr = 1e9f; if (prevYawOk && now > prevYawMs && now - prevYawMs <= 250) { float dd = yaw - prevYaw; while (dd > 3.14159265f) dd -= 6.2831853f; while (dd < -3.14159265f) dd += 6.2831853f; yr = std::fabs(dd) * 57.29578f * 1000.f / float(now - prevYawMs); }
    bool straight = stick && hero.hero && axes.valid && std::isfinite(sp3) && sp3 > 3.f && (wsNow || (now - lastWsMs.load() > 1000 && std::fabs(axes.up.y) > 0.95f && yr < 20.f));
    int k = wsNow ? 1 : 0; if (straight) { if (!steadySince[k]) steadySince[k] = now; if (now - steadySince[k] >= 1000) { steadySum[k] += sp3; steadyMax[k] = std::fmax(steadyMax[k], sp3); ++steadyN[k]; } } else steadySince[k] = 0;
    if (now - steadyLastLog >= 10000 && (steadyN[0] || steadyN[1]) && steadyLogs < 30) { steadyLastLog = now; ++steadyLogs;
      msm2::writeLog("WS_STEADY_SPEED ground_n=%u mean=%.2f max=%.2f | ws_n=%u mean=%.2f max=%.2f read_only=1", steadyN[0], steadyN[0] ? steadySum[0] / steadyN[0] : 0., steadyMax[0], steadyN[1], steadyN[1] ? steadySum[1] / steadyN[1] : 0., steadyMax[1]); } }
  prevYaw = yaw; prevYawMs = now; prevYawOk = ok;
  if (turnSamples >= 30 && now - turnLastLog >= 10000 && turnLogs < 20) { turnLastLog = now; ++turnLogs;
    msm2::writeLog("WS_GROUND_TURN_RATE samples=%u mean_speed=%.2f max_deg_s=%.0f hist_deg_s=<45:%u,<90:%u,<180:%u,<270:%u,<360:%u,<540:%u,<720:%u,<900:%u,<1200:%u,>=1200:%u read_only=1",
      turnSamples, turnSpeedSum / turnSamples, turnMax, turnHist[0], turnHist[1], turnHist[2], turnHist[3], turnHist[4], turnHist[5], turnHist[6], turnHist[7], turnHist[8], turnHist[9]); }
}
}
namespace {
// M6e diagnostic (read-only): camera framing, ground vs WS, for parity. Camera rows: +0xD44 forward (view-line dot
// 0.86 on ground, M5e-3d run), +0xD34 up, +0xD54 position. "Surface up" = hero actor up (wall normal during WS).
struct Framing { double off{}, offMax{}, dist{}, height{}, behind{}; unsigned n{}, nb{}; };
Framing framing[2]; std::uint64_t framingLastMs{}, framingLastLog{}; unsigned framingLogs{};
// M6l: WS framing split by travel direction (world vertical): 0 up, 1 sideways, 2 down.
struct DirBin { double dist{}, off{}, speed{}; unsigned n{}; }; DirBin dirBins[3];
void m6Framing(const msm2::Snapshot& hero, const ws::diag::Motion& motion, std::uint64_t now) {
  auto m = ws_camref_this; if (!m || m > UINTPTR_MAX - 0x1000 || !hero.hero || now - framingLastMs < 100) return;
  framingLastMs = now;
  float r[12]{}; if (!msm2::readMemory(m + 0xD34, r, 12) || !msm2::readMemory(m + 0xD44, r + 4, 12) || !msm2::readMemory(m + 0xD54, r + 8, 12)) return;
  ws::Vec3 f{r[4], r[5], r[6]}, c{r[8], r[9], r[10]}; float fl = std::sqrt(ws::dot(f, f)); if (!std::isfinite(fl) || fl < 0.9f || fl > 1.1f) return; f = f * (1 / fl);
  auto axes = ws::diag::actorAxes(hero.prefix); if (!axes.valid) return; ws::Vec3 up = axes.up;
  bool ws = engagedManager.load() != 0 && now - lastWsMs.load() < 300;
  ws::Vec3 p{hero.position[0], hero.position[1], hero.position[2]}; ws::Vec3 target = p + up * 1.0f, to = target - c;
  float d = std::sqrt(ws::dot(to, to)); if (!std::isfinite(d) || d < 0.3f || d > 30.f) return;
  float off = std::acos(std::fmax(-1.f, std::fmin(1.f, ws::dot(f, to * (1 / d))))) * 57.29578f;
  float h = ws::dot(c - p, up);
  auto& F = framing[ws ? 1 : 0]; F.off += off; F.offMax = std::fmax(F.offMax, off); F.dist += d; F.height += h; ++F.n;
  ws::Vec3 v = motion.velocity - up * ws::dot(motion.velocity, up), fp = f - up * ws::dot(f, up);
  float vl = std::sqrt(ws::dot(v, v)), fpl = std::sqrt(ws::dot(fp, fp));
  if (ws && motion.valid) { float sp = std::sqrt(ws::dot(motion.velocity, motion.velocity)); if (sp > 3.f) { float vy = motion.velocity.y / sp; int b = vy > 0.5f ? 0 : vy < -0.5f ? 2 : 1;
    dirBins[b].dist += d; dirBins[b].off += off; dirBins[b].speed += sp; ++dirBins[b].n; } }
  if (motion.valid && vl > 3.f && fpl > 0.2f) { F.behind += std::acos(std::fmax(-1.f, std::fmin(1.f, ws::dot(v, fp) / (vl * fpl)))) * 57.29578f; ++F.nb; }
  if (now - framingLastLog >= 10000 && framingLogs < 30 && (framing[0].n || framing[1].n)) { framingLastLog = now; ++framingLogs;
    auto avg = [](double a, unsigned n) { return n ? a / n : 0.; };
    msm2::writeLog("WS_CAMERA_FRAMING ground_n=%u off_center_deg=%.1f max=%.1f dist=%.2f height=%.2f travel_vs_view_deg=%.1f(n=%u) | ws_n=%u off_center_deg=%.1f max=%.1f dist=%.2f height=%.2f travel_vs_view_deg=%.1f(n=%u) read_only=1",
      framing[0].n, avg(framing[0].off, framing[0].n), framing[0].offMax, avg(framing[0].dist, framing[0].n), avg(framing[0].height, framing[0].n), avg(framing[0].behind, framing[0].nb), framing[0].nb,
      framing[1].n, avg(framing[1].off, framing[1].n), framing[1].offMax, avg(framing[1].dist, framing[1].n), avg(framing[1].height, framing[1].n), avg(framing[1].behind, framing[1].nb), framing[1].nb);
    auto bavg = [](double a, unsigned n) { return n ? a / n : 0.; };
    msm2::writeLog("WS_CAMERA_FRAMING_BY_DIR up_n=%u dist=%.2f off=%.1f speed=%.1f | side_n=%u dist=%.2f off=%.1f speed=%.1f | down_n=%u dist=%.2f off=%.1f speed=%.1f read_only=1",
      dirBins[0].n, bavg(dirBins[0].dist, dirBins[0].n), bavg(dirBins[0].off, dirBins[0].n), bavg(dirBins[0].speed, dirBins[0].n),
      dirBins[1].n, bavg(dirBins[1].dist, dirBins[1].n), bavg(dirBins[1].off, dirBins[1].n), bavg(dirBins[1].speed, dirBins[1].n),
      dirBins[2].n, bavg(dirBins[2].dist, dirBins[2].n), bavg(dirBins[2].off, dirBins[2].n), bavg(dirBins[2].speed, dirBins[2].n));
    for (auto& b : dirBins) b = {};
    framing[0] = {}; framing[1] = {}; }
}
}
namespace {
// M6r: setter capture (game thread). Copies 64 bytes behind rdx and r8 when they are readable.
constexpr std::uintptr_t kSetterRva = 0x3350220;
std::atomic<bool> setYawLock{false}; std::atomic<std::uint64_t> lockWrites{0}, lockSkips{0};
std::atomic<std::uint64_t> flagWrites{0}; std::atomic<std::uintptr_t> setR9{0};
std::atomic<std::uint64_t> angleHoldWrites{0}, angleManual{0};
std::atomic<std::uint64_t> exitBlendWrites{0}; std::atomic<bool> gbAirCam{false};
// M21bc: GetTickCount64 until which the camera turns with its reference (no preserve flags) after an edge wrap starts.
std::atomic<std::uint64_t> camWrapTurnUntilMs{0}; std::atomic<std::uint64_t> camWrapTurnCalls{0};
// M21bf: camera forward input (setter rdx block +0x00) turned rigidly with the camera up from an edge wrap on.
std::atomic<bool> camFwdArm{false}, camFwdOn{false}; float camFwd0[3]{}, camFwdFrom[3]{}; std::atomic<unsigned> camFwdWrites{0}, camFwdLogs{0};
std::atomic<std::uint64_t> setCalls{0}; std::atomic<std::uintptr_t> setRcx{0}, setRdx{0}, setR8{0};
std::atomic<float> setM[2][16]{}; std::atomic<unsigned> setMOk{0}; std::atomic<bool> setInstalled{false}; std::uintptr_t setTarget{};
std::atomic<unsigned> setMatrixSeq{0};std::atomic<std::uint64_t> setMatrixMs{0};std::atomic<std::uintptr_t> setMatrixOwner{0};std::atomic_flag setMatrixWriter=ATOMIC_FLAG_INIT;
unsigned setLogs{}; std::uint64_t setLastLog{};
void m6SetterLog(const msm2::Snapshot& hero, std::uint64_t now) {
  if (!setInstalled.load() || now - setLastLog < 500 || setLogs >= 120) return;
  bool wsNow = engagedManager.load() != 0 && now - lastWsMs.load() < 300; if (!wsNow && setLogs % 4) { if (now - setLastLog < 5000) return; }
  setLastLog = now; ++setLogs;
  auto axes = ws::diag::actorAxes(hero.prefix);
  char t[900]; int len = 0; unsigned ok = setMOk.load();
  for (int k = 0; k < 2; ++k) { if (!(ok & (1u << k))) { len += std::snprintf(t + len, sizeof t - len, " m%d=unreadable", k); continue; }
    float m[16]; for (int i = 0; i < 16; ++i) m[i] = setM[k][i].load(std::memory_order_relaxed);
    ws::Vec3 r0{m[0], m[1], m[2]}, r1{m[4], m[5], m[6]}, r2{m[8], m[9], m[10]};
    len += std::snprintf(t + len, sizeof t - len, " m%d=[%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.2f,%.2f,%.2f,%.2f] dots_vs_hero r0.right=%.2f r1.up=%.2f r2.fwd=%.2f",
      k, m[0], m[1], m[2], m[4], m[5], m[6], m[8], m[9], m[10], m[12], m[13], m[14], m[15],
      axes.valid ? ws::dot(r0, axes.right) : 0.f, axes.valid ? ws::dot(r1, axes.up) : 0.f, axes.valid ? ws::dot(r2, axes.forward) : 0.f); }
  msm2::writeLog("WS_CAMERA_SETTER exit_blend_writes=%llu angle_hold_writes=%llu manual=%llu flag_writes=%llu r9_in=0x%llx yaw_lock_writes=%llu skips=%llu calls=%llu ws=%u rcx=0x%llx rdx=0x%llx r8=0x%llx manager=0x%llx%s read_only=1", (unsigned long long)exitBlendWrites.load(), (unsigned long long)angleHoldWrites.load(), (unsigned long long)angleManual.load(), (unsigned long long)flagWrites.load(), (unsigned long long)setR9.load(), (unsigned long long)lockWrites.load(), (unsigned long long)lockSkips.load(), (unsigned long long)setCalls.load(), unsigned(wsNow),
    (unsigned long long)setRcx.load(), (unsigned long long)setRdx.load(), (unsigned long long)setR8.load(), (unsigned long long)ws_camref_this, t);
}
}
// M6s: yaw-stable WS camera reference (auto-centering OFF). M6r measured the setter's rdx block during WS:
// +0x00 = right at WS start (constant), +0x10 = wall normal (= hero up), +0x20 = current hero right (turns with the
// facing). Replacing +0x20 with the session-start right (projected onto the wall plane) keeps the reference yaw
// fixed while the roll onto the wall stays. Only with the pinned entry SHA, while the WS camera is engaged.
float lockRight[3]{}; bool lockValid{}; std::uint64_t lockLastMs{};
void yawLock(std::uintptr_t rdx) noexcept {
  auto now = GetTickCount64(); if (now - lockLastMs > 300) lockValid = false; lockLastMs = now;
  if (!setYawLock.load(std::memory_order_relaxed) || ws::drive::cameraAutoCenter.load(std::memory_order_relaxed) || !engagedManager.load() || killed.load()) { lockValid = false; return; }
  float v[12]; if (rdx < 0x10000 || rdx > UINTPTR_MAX - 48 || !msm2::readMemory(rdx, v, sizeof v)) { lockSkips.fetch_add(1); return; }
  for (float x : v) if (!std::isfinite(x)) { lockSkips.fetch_add(1); return; }
  float* up = v + 4; float* cur = v + 8;
  auto unit3 = [](float* a) { float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); if (!(l > 0.5f && l < 1.5f)) return false; for (int i = 0; i < 3; ++i) a[i] /= l; return true; };
  if (!unit3(up)) { lockSkips.fetch_add(1); return; }
  if (!lockValid) { std::memcpy(lockRight, cur, 12); lockValid = true; return; }
  float r[3]; std::memcpy(r, lockRight, 12); float d = r[0] * up[0] + r[1] * up[1] + r[2] * up[2]; for (int i = 0; i < 3; ++i) r[i] -= d * up[i];
  if (!unit3(r)) { std::memcpy(lockRight, cur, 12); lockSkips.fetch_add(1); return; }
  std::memcpy(lockRight, r, 12);
  std::memcpy(reinterpret_cast<void*>(rdx + 0x20), r, 12);
  lockWrites.fetch_add(1, std::memory_order_relaxed);
}
// M6t: setter flags. The ActorRelativeCamera reference (research hint) calls this setter with R9 = 3 to "preserve the
// current view" and the vanilla actor-relative call passes R9 = 0. HYPOTHESIS: flag bits 0/1 keep the current view
// yaw/pitch when the reference changes, i.e. no re-aim (no auto-centering). Auto-centering OFF -> R9 |= 3.
constexpr bool kSetterPreserveFlags = true, kSetterYawLock = false; // M6s yaw lock REJECTED (centering unchanged)
// M6z: rate-limited camera up (supersedes the M6y exit-only blend, which rarely triggered). The actor-relative
// reference follows the hero up, which turns ~90 deg in 0.1-0.2 s at WS entry/exit. Every setter call the up input
// (r8) is replaced with a camera up that turns toward the game's up at <= kCamUpDegPerSec. The camera stays engaged
// after WS until that up is back to world up (or 3 s). Preserve flags keep the world view during the turn.
constexpr float kCamUpDegPerSec = 150.f; constexpr std::uint64_t kExitBlendMs = 3000;
// M21gn (owner video 2026-12-11 14-19-21): at a wrap the camera went from rest to the full 150 deg/s in one frame and stopped
// in one frame (image motion 1 -> 18 px/frame and 18 -> 0.2). During the wrap/entry camera turn the rate now ramps up and
// down (1200 deg/s^2, at most 240 deg/s): 90 deg still takes about 0.6 s.
namespace { extern std::atomic<bool> gfOn; extern std::atomic<float> gfN0[3]; }
std::atomic<float> camNextN[3]{}; std::atomic<std::uint64_t> camNextMs{0};   // M21ih: the face the hero is turning to (set by rayFrame at a face request)
std::atomic<int> camFaceAhead{0};   // M21hz: the face a turn leads to, from rays: 0 unknown, 1 long, 2 short (set by rayFrame)
constexpr float kCamWrapAccel = 1200.f; float camUpRate{}; ws::CamStep camStep;   // turn speed: ws::settings::cameraTurnDegPerSec (240)
float camUp[3]{}; bool camUpValid{}; double camUpLastT{}; std::atomic<bool> camUpSettled{true}, camUpTurning{false};
namespace { extern std::uintptr_t camClearImage; }   // defined in the unnamed namespace below
// M21km-r8 (log 20261214-163202 07:37:24.8 UTC, VERIFIED-RUNTIME): B on the cornice underside (camera up 0,-1,0) left the
// camera upside down on the street for good: the small-step approach camUp + (tgt - camUp) * k stays on the line through
// both vectors when they are opposite and normalises back to the old up every frame. Opposite targets now roll the
// camera up about the view forward (a roll, not a pitch flip).
void exitBlend(std::uintptr_t r8) noexcept {
  if (!setYawLock.load(std::memory_order_relaxed) || killed.load() || r8 < 0x10000 || r8 > UINTPTR_MAX - 16) return;
  float tgt[3];
  if (!msm2::readMemory(r8, tgt, sizeof tgt) || !std::isfinite(tgt[0]) || !std::isfinite(tgt[1]) || !std::isfinite(tgt[2])) return;
  float tl = std::sqrt(tgt[0] * tgt[0] + tgt[1] * tgt[1] + tgt[2] * tgt[2]); if (!(tl > 0.5f && tl < 1.5f)) return; for (float& c : tgt) c /= tl;
  if (exitBlendStart.load(std::memory_order_relaxed)) { tgt[0] = 0; tgt[1] = 1; tgt[2] = 0; } // WS over: head for world up
  LARGE_INTEGER q{}, f{}; QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f); double t = double(q.QuadPart) / double(f.QuadPart), dt = camUpLastT > 0 ? t - camUpLastT : 0.; camUpLastT = t;
  if (!camUpValid || dt > 0.5) { camUp[0] = 0; camUp[1] = 1; camUp[2] = 0; camUpValid = true; camStep.reset(camUp); } // engage starts from world up
  // M21hv: see cam_step.hpp. Only for turns of the WS face itself (wrap / entry / re-pin window), never on the way out of WS.
  const bool wrapWin = GetTickCount64() < camWrapTurnUntilMs.load(std::memory_order_relaxed); const float raw[3]{tgt[0], tgt[1], tgt[2]};
  // M21ih (run 20261212-001443 15:27:09.57-10.28, VERIFIED-RUNTIME): on a 1 m deep step (wall -> underside -> front face) the look-ahead of the front face ("long") was
  // applied to the underside, where the hero still was: the camera went all the way to it and back. The target is now the face the hero is turning to, at once.
  if (const std::uint64_t nm = camNextMs.load(std::memory_order_acquire); nm && wrapWin && ws::settings::cameraStepSmooth.load(std::memory_order_relaxed) > 0.f && !exitBlendStart.load(std::memory_order_relaxed)) {
    const std::uint64_t age = GetTickCount64() - nm; float nn[3]; for (int i = 0; i < 3; ++i) nn[i] = camNextN[i].load(std::memory_order_relaxed);
    const bool other = gfOn.load() && age > 60 && gfN0[0].load() * nn[0] + gfN0[1].load() * nn[1] + gfN0[2].load() * nn[2] < 0.98f;   // the hold is on another face: the request came to nothing
    if (age > 700 || other) camNextMs.store(0); else for (int i = 0; i < 3; ++i) tgt[i] = nn[i]; }
  const int ahead = camFaceAhead.load(std::memory_order_relaxed);   // M21hz: no waiting on a long face, a longer wait on one that soon ends
  const ws::CamStep::Event stepEv = camStep.update(tgt, t, float(dt), wrapWin && !exitBlendStart.load(std::memory_order_relaxed), ws::settings::cameraStepSmooth.load(std::memory_order_relaxed), ws::settings::cameraStepHoldSec.load(std::memory_order_relaxed) * (ahead == 1 ? 0.1f : ahead == 2 ? 1.6f : 1.f));
  if (camStep.lean || stepEv != ws::CamStep::None) { const std::uint64_t until = GetTickCount64() + 1500; if (camWrapTurnUntilMs.load() < until) camWrapTurnUntilMs.store(until); }
  static std::atomic<unsigned> stepLogs{0};
  if (stepEv != ws::CamStep::None && stepLogs.fetch_add(1) < 120) msm2::writeLog("WS_CAMERA_STEP event=%s up=%.3f,%.3f,%.3f cam_up=%.3f,%.3f,%.3f base=%.3f,%.3f,%.3f lean_ms=%.0f ahead=%d",
    stepEv == ws::CamStep::Lean ? "lean" : stepEv == ws::CamStep::Return ? "return" : "commit", raw[0], raw[1], raw[2], camUp[0], camUp[1], camUp[2], camStep.base[0], camStep.base[1], camStep.base[2], (t - camStep.start) * 1000.0, ahead);
  float d = std::fmax(-1.f, std::fmin(1.f, camUp[0] * tgt[0] + camUp[1] * tgt[1] + camUp[2] * tgt[2])), ang = std::acos(d);
  float rate = kCamUpDegPerSec;
  if (wrapWin) {
    const float deg = ang * 57.29578f, acc = camStep.lean ? 0.6f * kCamWrapAccel : kCamWrapAccel;   // M21hv: a softer start while it only leans
    rate = std::fmin(std::fmin(camUpRate + acc * float(std::fmin(dt, 0.1)), ws::settings::cameraTurnDegPerSec.load(std::memory_order_relaxed)), std::sqrt(2.f * acc * deg)); }
  camUpRate = rate;
  float mx = float(rate * 3.14159265f / 180.f * std::fmin(dt, 0.1));
  camUpTurning.store(ang > mx + 0.01f || camStep.lean, std::memory_order_relaxed);
  if (ang <= mx || ang < 1e-4f) { std::memcpy(camUp, tgt, sizeof camUp); camUpRate = wrapWin && dt > 1e-4 ? ang * 57.29578f / float(dt) : 0.f; }
  else if (d < 0.f && d >= -0.995f) {   // M21km-r9c: the chord step stalls near the antipode (r9 run: 4 deg in 0.6 s); rotate
    float ax[3] = {camUp[1] * tgt[2] - camUp[2] * tgt[1], camUp[2] * tgt[0] - camUp[0] * tgt[2], camUp[0] * tgt[1] - camUp[1] * tgt[0]};
    const float al = std::sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]); if (!(al > 1e-4f)) { return; }
    for (float& e : ax) { e /= al; }
    const float c = std::cos(mx), sn = std::sin(mx); const float axu[3] = {ax[1] * camUp[2] - ax[2] * camUp[1], ax[2] * camUp[0] - ax[0] * camUp[2], ax[0] * camUp[1] - ax[1] * camUp[0]};
    for (int i = 0; i < 3; ++i) { camUp[i] = camUp[i] * c + axu[i] * sn; } }
  else if (d < -0.995f) {   // M21km-r8: target opposite to the camera up (B on a ceiling): roll about the view forward
    float f[3]{}, vm[3]{}; bool ok = camClearImage && msm2::readMemory(camClearImage + 0xC2F0FA0 - 0x18, vm, sizeof vm) && std::isfinite(vm[0]) && std::isfinite(vm[1]) && std::isfinite(vm[2]);
    if (ok) { const float pr = vm[0] * camUp[0] + vm[1] * camUp[1] + vm[2] * camUp[2]; for (int i = 0; i < 3; ++i) f[i] = vm[i] - pr * camUp[i]; }
    float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (!(fl > 0.2f)) { const float x[3] = {std::fabs(camUp[0]) < 0.9f ? 1.f : 0.f, 0.f, std::fabs(camUp[0]) < 0.9f ? 0.f : 1.f};
      f[0] = camUp[1] * x[2] - camUp[2] * x[1]; f[1] = camUp[2] * x[0] - camUp[0] * x[2]; f[2] = camUp[0] * x[1] - camUp[1] * x[0]; fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]); }
    if (!(fl > 1e-3f)) { return; }
    for (float& e : f) { e /= fl; }
    const float c = std::cos(mx), sn = std::sin(mx); const float fx[3] = {f[1] * camUp[2] - f[2] * camUp[1], f[2] * camUp[0] - f[0] * camUp[2], f[0] * camUp[1] - f[1] * camUp[0]};
    for (int i = 0; i < 3; ++i) camUp[i] = camUp[i] * c + fx[i] * sn;
    static std::atomic<unsigned> oppLogs{0}; if (oppLogs.fetch_add(1) < 20) msm2::writeLog("WS_CAMERA_UP event=opposite_roll cam_up=%.3f,%.3f,%.3f tgt=%.3f,%.3f,%.3f axis=%.3f,%.3f,%.3f view=%d", camUp[0], camUp[1], camUp[2], tgt[0], tgt[1], tgt[2], f[0], f[1], f[2], int(ok)); }
  else { float k = mx / ang; float v[3]; for (int i = 0; i < 3; ++i) v[i] = camUp[i] + (tgt[i] - camUp[i]) * k; // small-step approach
    float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (!(l > 1e-3f)) return; for (int i = 0; i < 3; ++i) camUp[i] = v[i] / l; }
  camUpSettled.store(camUp[1] > 0.9998f, std::memory_order_relaxed);
  std::memcpy(reinterpret_cast<void*>(r8), camUp, sizeof camUp); exitBlendWrites.fetch_add(1, std::memory_order_relaxed);
}
// M6v: angle hold. Disassembly of the setter (owner camera_code.json, cloud decode, not committed): rdx = forward input,
// r8 = up input, r9 = flags; the camera's view angles are the mover's floats +0x2CC (yaw) and +0x2D0 (pitch, negated)
// in the reference frame; flag 1/2 recompute them so the world view is kept when the reference changes. The WS input
// forward (+0x00 of the block) is constant, so the reference does not turn with the hero; the centering is the follow
// logic moving +0x2CC/+0x2D0 toward the travel. Auto-centering OFF: while neither the right stick nor keyboard/mouse
// input is active, undo any change of the two angles since the previous setter call.
constexpr bool kAngleHold = true; float holdYaw{}, holdPitch{}; bool holdAngles{}; std::uintptr_t holdMover{}; std::uint64_t holdMs{};
void angleHold(std::uintptr_t mover) noexcept {
  auto now = GetTickCount64(); if (now - holdMs > 300 || mover != holdMover) holdAngles = false; holdMs = now; holdMover = mover;
  if (!kAngleHold || !setYawLock.load(std::memory_order_relaxed) || ws::drive::cameraAutoCenter.load(std::memory_order_relaxed) || !engagedManager.load() || killed.load()) { holdAngles = false; return; }
  if (!mover || mover > UINTPTR_MAX - 0x400) return;
  float a[2]; if (!msm2::readMemory(mover + 0x2CC, a, sizeof a) || !std::isfinite(a[0]) || !std::isfinite(a[1]) || std::fabs(a[0]) > 100.f || std::fabs(a[1]) > 10.f) { holdAngles = false; return; }
  float rx = 0, ry = 0, th = ws::settings::stickManualThreshold.load(std::memory_order_relaxed); bool stick = msm2::writer::readRightStickInput(rx, ry) && rx * rx + ry * ry > th * th;
  // M6w: GetLastInputInfo marked ~85% of WS calls as manual in the owner's controller-only run (M6v), so the hold
  // rarely acted. Controller right stick only for now; mouse look detection is a separate later step.
  bool kbm = msm2::writer::mouseMovedWithin(ws::settings::mouseManualMs.load(std::memory_order_relaxed)); // M7a mouse look
  if (!holdAngles || stick || kbm) { holdYaw = a[0]; holdPitch = a[1]; holdAngles = true; if (stick || kbm) angleManual.fetch_add(1, std::memory_order_relaxed); return; }
  if (a[0] == holdYaw && a[1] == holdPitch) return;
  MEMORY_BASIC_INFORMATION mi{}; if (!VirtualQuery(reinterpret_cast<void*>(mover + 0x2CC), &mi, sizeof mi) || mi.State != MEM_COMMIT || !(mi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE))) return;
  float w[2]{holdYaw, holdPitch}; std::memcpy(reinterpret_cast<void*>(mover + 0x2CC), w, sizeof w);
  angleHoldWrites.fetch_add(1, std::memory_order_relaxed);
}
// M21bf (log 20261208-143048 05:34:25-27, VERIFIED-RUNTIME): after an edge wrap the same held stick walked the hero back
// over the edge (camera map: before the wrap the walk followed -row0 of the setter block, after it -row2; the up row turned
// 90 deg). M6v (VERIFIED-STATIC): the setter builds the camera reference from the up input r8 and the WS forward input at
// rdx+0x00, which stays constant during WS (M6r). HYPOTHESIS: at a wrap the up turned but that constant forward did not, so
// the reference frame flipped and the camera-relative stick mapped backwards. From an edge wrap on, the forward input is
// replaced by the forward captured at the wrap, rotated by the same rotation that takes the camera up from its value at
// the wrap to its current value (rigid turn round the edge). Kept until the WS camera returns to world up or disengages.
void rotateMinimal(const float* a,const float* b,const float* v,float* out) noexcept {
  float k[3]={a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]}, c=a[0]*b[0]+a[1]*b[1]+a[2]*b[2], s2=k[0]*k[0]+k[1]*k[1]+k[2]*k[2];
  if(!(s2>1e-10f)||c<-0.999f){for(int i=0;i<3;++i)out[i]=v[i];return;}
  float kv[3]={k[1]*v[2]-k[2]*v[1],k[2]*v[0]-k[0]*v[2],k[0]*v[1]-k[1]*v[0]}, kd=k[0]*v[0]+k[1]*v[1]+k[2]*v[2], f=(1.f-c)/s2;
  for(int i=0;i<3;++i)out[i]=v[i]*c+kv[i]+k[i]*kd*f;
}
void wrapForward(std::uintptr_t rdx) noexcept {
  if (killed.load(std::memory_order_relaxed) || !camUpValid) return;
  if (camFwdOn.load(std::memory_order_relaxed) && (!engagedManager.load() || (exitBlendStart.load() && camUpSettled.load()))) {
    camFwdOn.store(false); if (camFwdLogs.fetch_add(1) < 60) msm2::writeLog("WS_CAMERA_WRAP_FWD event=end writes=%u", camFwdWrites.load()); }
  if (rdx < 0x10000 || rdx > UINTPTR_MAX - 48) return;
  float v[12]; if (!msm2::readMemory(rdx, v, sizeof v)) return; for (float x : v) if (!std::isfinite(x)) return;
  if (camFwdArm.exchange(false)) {
    float base[3]={v[0],v[1],v[2]}; const bool had=camFwdOn.load();
    if (had) rotateMinimal(camFwdFrom, camUp, camFwd0, base);   // chained wrap: start from the current override
    // M21nx: a forward input along the up gives no direction; the forward row of the present reference (mover+0x228) does.
    else { const float du = base[0] * camUp[0] + base[1] * camUp[1] + base[2] * camUp[2]; const auto mv = setRcx.load(std::memory_order_relaxed); float r2[3];
      if (std::fabs(du) > 0.95f && mv > 0x10000 && mv < UINTPTR_MAX - 0x400 && msm2::readMemory(mv + 0x228, r2, sizeof r2) && std::isfinite(r2[0] + r2[1] + r2[2])) std::memcpy(base, r2, sizeof r2); }
    for(int i=0;i<3;++i){camFwd0[i]=base[i];camFwdFrom[i]=camUp[i];}
    camFwdOn.store(true); camFwdWrites.store(0);
    if (camFwdLogs.fetch_add(1) < 60) msm2::writeLog("WS_CAMERA_WRAP_FWD event=arm base=%s fwd=%.3f,%.3f,%.3f block_up=%.3f,%.3f,%.3f block_right=%.3f,%.3f,%.3f cam_up=%.3f,%.3f,%.3f",
      had ? "override":"block", base[0], base[1], base[2], v[4], v[5], v[6], v[8], v[9], v[10], camUp[0], camUp[1], camUp[2]); }
  if (!camFwdOn.load(std::memory_order_relaxed)) return;
  float f[3]; rotateMinimal(camFwdFrom, camUp, camFwd0, f);
  float d=f[0]*camUp[0]+f[1]*camUp[1]+f[2]*camUp[2]; for(int i=0;i<3;++i)f[i]-=d*camUp[i];
  float l=std::sqrt(f[0]*f[0]+f[1]*f[1]+f[2]*f[2]); if(!(l>0.2f)) return; for(float& x:f) x/=l;
  unsigned w=camFwdWrites.fetch_add(1);
  if (w==30 && camFwdLogs.fetch_add(1) < 60) msm2::writeLog("WS_CAMERA_WRAP_FWD event=writing block_fwd=%.3f,%.3f,%.3f new_fwd=%.3f,%.3f,%.3f cam_up=%.3f,%.3f,%.3f", v[0], v[1], v[2], f[0], f[1], f[2], camUp[0], camUp[1], camUp[2]);
  std::memcpy(reinterpret_cast<void*>(rdx), f, 12);
}
// M21nx (2026-12-26 07:52:31 UTC, view matrix, VERIFIED-RUNTIME): with the camera looking down (forward.y -0.82) a wall run that became a WS hold turned the
// picture upside down (screen up -0.47,-0.86,0.18 on a wall n 0,0,1), so S moved up the wall (log 20261226-163513 07:44:20.6). The preserve flags keep the
// world view while the up turns 90 deg, and a view that looks down the wall is then upright only when turned by 180 deg. Ground entries and transfers turn the
// view with the reference (M21bc, M21cf, M21fp); the wall-run start did not. When a turn of the up by more than 45 deg starts and the view would
// end against the present screen up, it now turns with the reference too. A view level or up along the wall is kept as before.
void entryFlipCheck(const float* up, bool ok) noexcept {
  static bool decided = false; static std::atomic<unsigned> logs{0};
  if (!ok || killed.load(std::memory_order_relaxed) || exitBlendStart.load(std::memory_order_relaxed) || !setYawLock.load(std::memory_order_relaxed) || !camClearImage) { decided = false; return; }
  const float l = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]); if (!(l > 0.5f && l < 1.5f)) return;
  const float n[3]{up[0] / l, up[1] / l, up[2] / l}, u[3]{camUpValid ? camUp[0] : 0.f, camUpValid ? camUp[1] : 1.f, camUpValid ? camUp[2] : 0.f};
  const float d = u[0] * n[0] + u[1] * n[1] + u[2] * n[2];
  if (d > 0.995f) { decided = false; return; }
  // M21nx-r1 (log 20261226-170406 08:09:40.764, VERIFIED-RUNTIME): the check also ran on the way out of WS (up back to the world up) and turned a view that was
  // upright anyway. World up as the target is left alone, and the test is now the picture itself: the screen up before and after, both across the view.
  if (decided || d > 0.7071f || d < -0.7071f || n[1] > 0.95f) return;
  decided = true; if (GetTickCount64() < camWrapTurnUntilMs.load(std::memory_order_relaxed)) return;   // already turns with the reference
  float f[3]; if (!msm2::readMemory(camClearImage + 0xC2F0FA0 - 0x18, f, sizeof f) || !std::isfinite(f[0] + f[1] + f[2])) return;
  const float fn = f[0] * n[0] + f[1] * n[1] + f[2] * n[2], fu = f[0] * u[0] + f[1] * u[1] + f[2] * u[2];
  const float along = (d - fu * fn) / std::sqrt(std::fmax(1e-4f, 1.f - fu * fu) * std::fmax(1e-4f, 1.f - fn * fn));   // cosine between the two screen ups
  const bool flip = along < 0.f;
  if (flip) { camWrapTurnUntilMs.store(GetTickCount64() + 2000); camWrapTurnCalls.store(0); camFwdArm.store(true); }
  if (logs.fetch_add(1) < 60) msm2::writeLog("WS_CAMERA_ENTRY event=up_turn flip=%u along=%.3f fwd=%.3f,%.3f,%.3f cam_up=%.3f,%.3f,%.3f up=%.3f,%.3f,%.3f", unsigned(flip), along, f[0], f[1], f[2], u[0], u[1], u[2], n[0], n[1], n[2]);
}
namespace { void zipCamDiag(std::uintptr_t rcx, std::uintptr_t r8, const float* r8In, bool r8Ok, std::uintptr_t r9, std::uintptr_t outR9) noexcept; void zipCentre(std::uintptr_t rcx) noexcept; bool camFaceAirNow() noexcept; }
namespace {
std::int64_t qpcNow(); double qpcSec(std::int64_t d);
// M21ie: view change wanted by the line-of-sight check (rayFrame, hero thread) and the part already applied (camera setter).
struct CamClear { std::atomic<float> wantPitch{0}, wantYaw{0}, gotPitch{0}, gotYaw{0}; std::atomic<bool> player{false}; std::atomic<std::uint64_t> quietUntilMs{0}; std::atomic<unsigned> writes{0}; } camClear;
void camClearStep(std::uintptr_t mover) noexcept {
  static double lastT = 0; const double t = qpcSec(qpcNow()); const float dt = float(t - lastT); lastT = t;
  const float wp = camClear.wantPitch.load(std::memory_order_relaxed), wy = camClear.wantYaw.load(std::memory_order_relaxed); float gp = camClear.gotPitch.load(std::memory_order_relaxed), gy = camClear.gotYaw.load(std::memory_order_relaxed);
  if (killed.load(std::memory_order_relaxed) || (wp == gp && wy == gy) || !mover || mover > UINTPTR_MAX - 0x400) return;
  float rx = 0, ry = 0; const float th = ws::settings::stickManualThreshold.load(std::memory_order_relaxed);
  if ((msm2::writer::readRightStickInput(rx, ry) && rx * rx + ry * ry > th * th) || msm2::writer::mouseMovedWithin(ws::settings::mouseManualMs.load(std::memory_order_relaxed))) {   // the player's camera wins
    camClear.wantPitch.store(0); camClear.wantYaw.store(0); camClear.gotPitch.store(0); camClear.gotYaw.store(0); camClear.player.store(true); camClear.quietUntilMs.store(GetTickCount64() + 1500); return; }
  const float dp = ws::camclear::step(wp, gp, dt), dy = ws::camclear::step(wy, gy, dt); if (dp == 0.f && dy == 0.f) { camClear.gotPitch.store(wp); camClear.gotYaw.store(wy); return; }
  float a[2]; if (!msm2::readMemory(mover + 0x2CC, a, sizeof a) || !std::isfinite(a[0] + a[1]) || std::fabs(a[0]) > 100.f || std::fabs(a[1]) > 10.f) return;
  MEMORY_BASIC_INFORMATION mi{}; if (!VirtualQuery(reinterpret_cast<void*>(mover + 0x2CC), &mi, sizeof mi) || mi.State != MEM_COMMIT || !(mi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE))) return;
  a[0] += dy; a[1] += dp; std::memcpy(reinterpret_cast<void*>(mover + 0x2CC), a, sizeof a); if (holdAngles) { holdYaw += dy; holdPitch += dp; }
  camClear.gotPitch.store(gp + dp); camClear.gotYaw.store(gy + dy); camClear.writes.fetch_add(1, std::memory_order_relaxed);
}
}
extern "C" std::uintptr_t ws_camset_record(std::uintptr_t rcx, std::uintptr_t rdx, std::uintptr_t r8, std::uintptr_t r9) noexcept {
  float r8In[3]{}; const bool r8Ok = r8 > 0x10000 && r8 < UINTPTR_MAX - 16 && msm2::readMemory(r8, r8In, sizeof r8In);   // M21dt diagnostic input
  if (kSetterYawLock) yawLock(rdx);
  entryFlipCheck(r8In, r8Ok);   // M21nx
  exitBlend(r8);
  wrapForward(rdx);
  // M21ff (run 20261210-184343 09:45:10.094-10.863, VERIFIED-RUNTIME; VERIFIED-STATIC): gbAirCam (M10p, 'camera re-centring
  // allowed in the air phase') is set at every face hold start and cleared only at the hold end, since the hold became the
  // standing face hold. So with WALLSPRINT_CAMERA_AUTOCENTER=0 the angle hold never ran on a face (angle_hold_writes 0 for
  // the whole session): a held S turned the camera yaw -3.04 -> -1.28 (100 deg) in 0.77 s and the S jump and zip went
  // sideways. The hold now stays off only while the hero is in the face air (jump/zip; M21du centres the zip there).
  if (!exitBlendStart.load(std::memory_order_relaxed) && !camUpTurning.load(std::memory_order_relaxed) && !(gbAirCam.load(std::memory_order_relaxed) && camFaceAirNow())) angleHold(rcx); // the hold would undo the re-expressed angles while the up turns; M10p: off while airborne in wall gravity (re-centering)
  zipCentre(rcx);   // M21du
  camClearStep(rcx);   // M21ie
  setR9.store(r9, std::memory_order_relaxed);
  std::uintptr_t outR9 = r9;
  // M21bc (owner log 20261208-112636 02:28:12-18, VERIFIED-RUNTIME): every setter call during the face hold had the preserve
  // flags (flag_writes == calls), so the world view stayed put while the reference turned 90 deg at an edge wrap: after the
  // wrap the camera looked along the old travel (= the new face normal; framing off-centre 79 deg, view vs travel 117 deg).
  // The vanilla crawl turns its camera round the corner with the hero (owner video 11-41-49). From the wrap start for 2 s
  // the flags are not added, so the view stays relative to the reference while the rate-limited up turns it.
  const bool wrapTurn = GetTickCount64() < camWrapTurnUntilMs.load(std::memory_order_relaxed);
  if (wrapTurn) camWrapTurnCalls.fetch_add(1, std::memory_order_relaxed);
  if (!wrapTurn && kSetterPreserveFlags && setYawLock.load(std::memory_order_relaxed) && !ws::drive::cameraAutoCenter.load(std::memory_order_relaxed) && engagedManager.load() && !killed.load()) {
    outR9 = r9 | 3; if (outR9 != r9) flagWrites.fetch_add(1, std::memory_order_relaxed); }
  setCalls.fetch_add(1, std::memory_order_relaxed); setRcx.store(rcx, std::memory_order_relaxed); setRdx.store(rdx, std::memory_order_relaxed); setR8.store(r8, std::memory_order_relaxed);
  if(setMatrixWriter.test_and_set(std::memory_order_acquire))return outR9;
  setMatrixSeq.fetch_add(1,std::memory_order_acq_rel);
  unsigned ok = 0; std::uintptr_t ptr[2]{rdx, r8};
  for (int k = 0; k < 2; ++k) { float m[16]; if (ptr[k] > 0x10000 && ptr[k] < UINTPTR_MAX - 64 && msm2::readMemory(ptr[k], m, sizeof m)) { ok |= 1u << k; for (int i = 0; i < 16; ++i) setM[k][i].store(m[i], std::memory_order_relaxed); } }
  setMOk.store(ok, std::memory_order_relaxed);setMatrixMs.store(GetTickCount64());setMatrixOwner.store(rcx);setMatrixSeq.fetch_add(1,std::memory_order_release);setMatrixWriter.clear(std::memory_order_release);
  zipCamDiag(rcx, r8, r8In, r8Ok, r9, outR9);
  return outR9;
}
namespace {
// M6x diagnostic (read-only): the camera jump on leaving WS. For each exit (restore of +0x304), log ~1.5 s at the
// 100 ms worker rate: mover (setter rcx) reference matrix +0x210 (3 rows), view angles +0x2CC/+0x2D0, manager +0x304,
// camera forward +0xD44 (world) and hero up. Also the last 3 samples before the exit. Max 6 exits.
struct ExitSample { std::uint64_t ms; float ref[9], yaw, pitch, fwd[3], up[3]; unsigned char flag; bool ok; };
ExitSample exitRing[3]{}; unsigned exitRingN{}; std::uint64_t exitLoggedEpisode{}, exitLastMs{}; unsigned exitLines{}, exitEpisodesLogged{};
bool exitSample(ExitSample& e, const msm2::Snapshot& hero, std::uint64_t now) {
  e = {}; e.ms = now; auto mover = setRcx.load(); auto m = ws_camref_this;
  if (!mover || mover > UINTPTR_MAX - 0x400 || !msm2::readMemory(mover + 0x210, e.ref, sizeof e.ref)) return false;
  float a[2]; if (!msm2::readMemory(mover + 0x2CC, a, sizeof a)) return false; e.yaw = a[0]; e.pitch = a[1];
  if (m && m <= UINTPTR_MAX - 0x1000) { msm2::readMemory(m + 0xD44, e.fwd, 12); msm2::readMemory(m + kActorRelativeFlag, &e.flag, 1); }
  auto ax = ws::diag::actorAxes(hero.prefix); if (ax.valid) { e.up[0] = ax.up.x; e.up[1] = ax.up.y; e.up[2] = ax.up.z; }
  e.ok = true; return true;
}
void exitLog(const char* phase, const ExitSample& e, std::uint64_t ep, std::uint64_t t0) {
  msm2::writeLog("WS_CAMERA_EXIT episode=%llu phase=%s t_ms=%lld flag304=%u yaw=%.4f pitch=%.4f ref_r0=%.3f,%.3f,%.3f ref_r1=%.3f,%.3f,%.3f ref_r2=%.3f,%.3f,%.3f view=%.3f,%.3f,%.3f hero_up=%.3f,%.3f,%.3f read_only=1",
    (unsigned long long)ep, phase, (long long)e.ms - (long long)t0, unsigned(e.flag), e.yaw, e.pitch, e.ref[0], e.ref[1], e.ref[2], e.ref[3], e.ref[4], e.ref[5], e.ref[6], e.ref[7], e.ref[8],
    e.fwd[0], e.fwd[1], e.fwd[2], e.up[0], e.up[1], e.up[2]);
}
void m6Exit(const msm2::Snapshot& hero, std::uint64_t now) {
  if (now - exitLastMs < 90) { return; }
  exitLastMs = now;
  auto ep = exitEpisode.load(), t0 = exitRestoreMs.load();
  ExitSample e; bool ok = exitSample(e, hero, now);
  if (engagedManager.load()) { if (ok) { exitRing[exitRingN % 3] = e; ++exitRingN; } return; }
  if (!ep || now - t0 > 1500 || exitEpisodesLogged > 6) return;
  if (ep != exitLoggedEpisode) { exitLoggedEpisode = ep; exitLines = 0; ++exitEpisodesLogged; if (exitEpisodesLogged > 6) return;
    for (unsigned k = exitRingN > 3 ? exitRingN - 3 : 0; k < exitRingN; ++k) { exitLog("before", exitRing[k % 3], ep, t0); }
    exitRingN = 0; }
  if (ok && exitLines < 18) { ++exitLines; exitLog("after", e, ep, t0); }
}
}
namespace {
// M8b diagnostic (read-only): hero velocity after WS ends (jump), split along the last WS wall normal n, world up y
// and the horizontal wall axis h = up x n, to measure the WR jump-off vector. 100 ms worker, <= 10 episodes x 14 lines.
std::atomic<float> m9N[3]{}; std::atomic<std::uintptr_t> m9Hero{0}; std::atomic<std::uint64_t> m9NMs{0};
ws::Vec3 jtN{}, jtPos{}, jtVel{}; bool jtWs{}, jtHave{}; std::uint64_t jtEnd{}; unsigned jtEpisodes{}, jtLines{};
void m8JumpTrace(const msm2::Snapshot& hero, const ws::diag::Motion& motion, std::uint64_t now) {
  auto axes = ws::diag::actorAxes(hero.prefix);
  bool ws = engagedManager.load() != 0 && now - lastWsMs.load() < 150;
  ws::Vec3 pos{hero.position[0], hero.position[1], hero.position[2]};
  if (ws) {
    if (hero.hero && axes.valid && std::fabs(axes.up.y) < 0.3f) { jtN = axes.up; jtPos = pos; jtVel = motion.valid ? motion.velocity : ws::Vec3{}; jtHave = true;
      m9N[0].store(axes.up.x); m9N[1].store(axes.up.y); m9N[2].store(axes.up.z); m9Hero.store(hero.hero); m9NMs.store(now); }
    jtWs = true; return;
  }
  if (jtWs) { jtWs = false; if (jtHave && jtEpisodes < 60) { jtEnd = lastWsMs.load(); jtLines = 0; ++jtEpisodes; } else jtEnd = 0; }
  if (!jtEnd || !jtHave || now - jtEnd > 1300 || jtLines >= 14 || !hero.hero) return;
  ws::Vec3 n = jtN, h{n.z, 0.f, -n.x}; float hl = std::sqrt(h.x * h.x + h.z * h.z); if (hl < 1e-3f) return; h = h * (1.f / hl);
  auto split = [&](const ws::Vec3& v, float out[3]) { out[0] = ws::dot(v, n); out[1] = v.y; out[2] = ws::dot(v, h); };
  float v[3]{}, d[3]{}, v0[3]{}; split(motion.valid ? motion.velocity : ws::Vec3{}, v); split(pos - jtPos, d); split(jtVel, v0);
  if (!jtLines) msm2::writeLog("WS_JUMP_TRACE episode=%u phase=ws_last n=%.3f,%.3f,%.3f vel_n=%.2f vel_y=%.2f vel_h=%.2f read_only=1", jtEpisodes, n.x, n.y, n.z, v0[0], v0[1], v0[2]);
  ++jtLines;
  msm2::writeLog("WS_JUMP_TRACE episode=%u phase=after t_ms=%llu valid=%u vel_n=%.2f vel_y=%.2f vel_h=%.2f disp_n=%.2f disp_y=%.2f disp_h=%.2f hero_up=%.3f,%.3f,%.3f read_only=1",
    jtEpisodes, (unsigned long long)(now - jtEnd), unsigned(motion.valid), v[0], v[1], v[2], d[0], d[1], d[2], axes.up.x, axes.up.y, axes.up.z);
}
}
namespace {
// M8c (2026-11-06): WS-only jump config. M8b A/B (analysis/M8_JUMP_PLAN_20261106.md) VERIFIED that
// WallRunJumpSetupConfig JumpOffData YBoost is the world-up speed added at a WR jump-off (vanilla ~10 m/s, 0 -> ~0.4).
// Instead of shipping a globally patched file, the loaded config is found in memory and the YBoost values are set to 0
// only while WS is active; they are restored 1.5 s after WS ends (after the jump-off read), on F8 and on stop.
// M8c-r4 runtime layout (VERIFIED-RUNTIME, one copy): each JumpOffData is 9 floats {SpeedMin, SpeedMax, GenBoostMin,
// GenBoostMax, GenBoostCap, YBoostMin, YBoostMax, TimeToPeakMin, TimeToPeakMax}; _00/_45/_90 are 48 bytes apart.
// Identity: all 27 vanilla floats, bit-exact. 1..4 matches accepted; every write re-checks the 27 floats.
constexpr float kJumpF[3][9] = {{8, 20, 3, 6, 30, 9, 14, 0.42f, 0.65f}, {8, 20, 3, 6, 30, 6, 12, 0.42f, 0.7f}, {10, 30, 4, 8, 28, 2, 2, 0.5f, 0.8f}};
constexpr unsigned kJumpStride = 48, kYMin = 5, kYMax = 6;
std::atomic<int> jcState{0};             // 0 idle, 1 scanning, 2 accepted, 3 refused
std::uintptr_t jcAddr[4]{}; unsigned jcCount{}; bool jcApplied{}; std::uint64_t jcWrites{}, jcRestores{}, jcConflicts{};
bool jcGroupsEqual(const float (&cur)[3][9], bool patched) {
  for (unsigned k = 0; k < 3; ++k) for (unsigned j = 0; j < 9; ++j) {
    if (patched && j < 5) continue;   // M8j/M9d: Speed* and GenBoost* may hold a charge value while patched
    float want = (patched && (j == kYMin || j == kYMax)) ? 0.f : kJumpF[k][j];
    if (std::memcmp(&cur[k][j], &want, 4)) return false; }
  return true;
}
bool jcMatches(std::uintptr_t a, bool patched) {
  float cur[3][9]; for (unsigned k = 0; k < 3; ++k) if (!msm2::readMemory(a + k * kJumpStride, cur[k], 36)) return false;
  return jcGroupsEqual(cur, patched);
}
// M10g (2026-11-07, read-only): the M10e/M10f block is the hero gravity ORIENTATION; the fall acceleration (~31-35
// m/s^2) comes from elsewhere. During the jump-config scan, also count float3 (0, -g, 0) with g in [20, 60] (exact
// zeros in x/z) per distinct g: a world/hero gravity vector would show as a few copies of one value.
struct GvBin { float g; std::uint32_t count; std::uintptr_t addr[4]; DWORD type[4]; };
GvBin gvBins[48]{}; unsigned gvBinN{}; std::uint64_t gvOverflow{};
void gvRecord(float g, std::uintptr_t a, DWORD type) {
  for (unsigned i = 0; i < gvBinN; ++i) if (gvBins[i].g == g) { auto& b = gvBins[i]; if (b.count < 4) { b.addr[b.count] = a; b.type[b.count] = type; } ++b.count; return; }
  if (gvBinN < 48) { auto& b = gvBins[gvBinN++]; b.g = g; b.count = 1; b.addr[0] = a; b.type[0] = type; } else ++gvOverflow;
}
DWORD WINAPI jcScan(void*) {
  struct WsEx { void* va; ULONG_PTR attr; };
  using QueryWsFn = BOOL (WINAPI*)(HANDLE, PVOID, DWORD);
  auto queryWs = reinterpret_cast<QueryWsFn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32QueryWorkingSetEx")));
  auto t0 = GetTickCount64(); std::uint64_t bytes = 0, regions = 0, nonResident = 0, mapped = 0, firstHits = 0; unsigned found = 0; std::uintptr_t hits[4]{};
  // The buffer and this DLL's own image are skipped so copies made by the scan itself are never matched.
  constexpr std::size_t kChunk = std::size_t(8) << 20;
  auto* buf = static_cast<unsigned char*>(VirtualAlloc(nullptr, kChunk, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  if (!buf) { jcState.store(3); msm2::writeLog("WS_JUMP_CFG_SCAN result=refused reason=no_buffer"); return 0; }
  HMODULE self = nullptr; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&jcScan), &self);
  SYSTEM_INFO si{}; GetSystemInfo(&si);
  auto p = reinterpret_cast<std::uintptr_t>(si.lpMinimumApplicationAddress), end = reinterpret_cast<std::uintptr_t>(si.lpMaximumApplicationAddress);
  std::uint32_t first; std::memcpy(&first, &kJumpF[0][0], 4);
  bool timeout = false;
  while (p < end && !killed.load()) {
    MEMORY_BASIC_INFORMATION m{}; if (!VirtualQuery(reinterpret_cast<void*>(p), &m, sizeof m)) break;
    auto base = reinterpret_cast<std::uintptr_t>(m.BaseAddress), next = base + m.RegionSize; if (next <= p) break;
    // History: r1/r2 timed out (low priority, quadratic search, non-resident reads); r3 found no raw u8 copy; r4 found
    // the float struct. Readable non-image memory, working-set-resident pages only, aligned 4-byte search.
    const DWORD prot = m.Protect & 0xff;
    const bool readable = prot == PAGE_READWRITE || prot == PAGE_READONLY || prot == PAGE_WRITECOPY;
    if (m.State == MEM_COMMIT && m.Type != MEM_IMAGE && readable && !(m.Protect & PAGE_GUARD) &&
        m.AllocationBase != static_cast<void*>(buf) && m.AllocationBase != static_cast<void*>(self)) {
      ++regions; if (m.Type != MEM_PRIVATE) mapped += m.RegionSize; const DWORD mbType = m.Type;
      for (std::uintptr_t q = base; q < next && !killed.load(); ) {
        std::size_t n = std::size_t(std::min<std::uintptr_t>(kChunk, next - q));
        std::size_t pages = (n + 4095) / 4096; static WsEx ws[2048];
        for (std::size_t k = 0; k < pages; ++k) { ws[k].va = reinterpret_cast<void*>(q + k * 4096); ws[k].attr = 0; }
        bool wsOk = queryWs && queryWs(GetCurrentProcess(), ws, DWORD(pages * sizeof(WsEx)));
        for (std::size_t k = 0; k < pages; ) {
          if (wsOk && !(ws[k].attr & 1)) { nonResident += 4096; ++k; continue; }
          std::size_t k2 = k; while (k2 < pages && (!wsOk || (ws[k2].attr & 1))) ++k2;
          auto runAddr = q + k * 4096; std::size_t runLen = std::min<std::size_t>((k2 - k) * 4096, n - k * 4096);
          if (msm2::readMemory(runAddr, buf, runLen)) { bytes += runLen;
            for (std::size_t w = 0; w + 36 <= runLen; w += 4) {
              std::uint32_t x; std::memcpy(&x, buf + w, 4);
              if ((x & 0x7fffffffu) == 0 && w + 12 <= runLen) { float g3[3]; std::memcpy(g3, buf + w, 12);   // M10g: (0, -g, 0)
                std::uint32_t zb; std::memcpy(&zb, buf + w + 8, 4);
                if ((zb & 0x7fffffffu) == 0 && g3[1] <= -20.f && g3[1] >= -60.f) gvRecord(g3[1], runAddr + w, mbType); }
              if (x != first) continue;
              ++firstHits; auto a = runAddr + w;
              if (std::memcmp(buf + w, kJumpF[0], 36)) continue;                       // group _00 in the buffer
              if (w + 2 * kJumpStride + 36 <= runLen && (std::memcmp(buf + w + kJumpStride, kJumpF[1], 36) || std::memcmp(buf + w + 2 * kJumpStride, kJumpF[2], 36))) continue;
              bool dup = false; for (unsigned j = 0; j < found; ++j) dup |= hits[j] == a;
              if (!dup && found < 4 && jcMatches(a, false)) hits[found++] = a;
            } }
          k = k2;
        }
        q += n;
        if (GetTickCount64() - t0 > 300000) { timeout = true; break; }
      }
    }
    if (timeout) break;
    p = next;
  }
  VirtualFree(buf, 0, MEM_RELEASE);
  for (unsigned i = 0; i < found; ++i) jcAddr[i] = hits[i];
  jcCount = found;
  bool ok = found >= 1 && found <= 4 && !timeout;
  MEMORY_BASIC_INFORMATION hm{}; bool hq = found && VirtualQuery(reinterpret_cast<void*>(hits[0]), &hm, sizeof hm);
  msm2::writeLog("WS_JUMP_CFG_SCAN result=%s layout=float27 matches=%u first_float_hits=%llu regions=%llu mib=%llu nonresident_mib=%llu mapped_mib=%llu ms=%llu timeout=%u addr0=0x%llx addr1=0x%llx addr0_type=0x%lx addr0_protect=0x%lx",
    ok ? "accepted" : "refused", found, (unsigned long long)firstHits, (unsigned long long)regions, (unsigned long long)(bytes >> 20),
    (unsigned long long)(nonResident >> 20), (unsigned long long)(mapped >> 20), (unsigned long long)(GetTickCount64() - t0), unsigned(timeout),
    (unsigned long long)hits[0], (unsigned long long)hits[1], hq ? (unsigned long)hm.Type : 0ul, hq ? (unsigned long)hm.Protect : 0ul);
  for (unsigned i = 0; i < gvBinN; ++i) { auto& b = gvBins[i]; if (b.count > 200) continue;   // very common values are not a single gravity
    msm2::writeLog("WS_GRAVITY_VECTOR g=%.4f count=%u a0=0x%llx t0=0x%lx a1=0x%llx t1=0x%lx a2=0x%llx a3=0x%llx read_only=1", double(b.g), b.count,
      (unsigned long long)b.addr[0], (unsigned long)b.type[0], (unsigned long long)b.addr[1], (unsigned long)b.type[1], (unsigned long long)b.addr[2], (unsigned long long)b.addr[3]); }
  msm2::writeLog("WS_GRAVITY_VECTOR_SUMMARY distinct=%u overflow=%llu read_only=1", gvBinN, (unsigned long long)gvOverflow);
  jcState.store(ok ? 2 : 3);
  return 0;
}
// M9d: M8j-r3 showed the jump-off capped near ReleaseData.InSpeedMax 22. Charge now scales Speed*, GenBoost* (incl. Cap)
// of every group and InSpeedMax. Runtime ReleaseData (M8c-r4 float context): {InSpeedMax 22, TimeToPeakMin 0.45,
// TimeToPeakMax 0.8} at group_00 - 32; identity checked (InSpeedMax may hold the charge value while patched).
constexpr float kRelease[3] = {22.f, 0.45f, 0.8f}; constexpr int kReleaseOff = -32;
bool jcReleaseOk(std::uintptr_t a) { float r[3]; if (!msm2::readMemory(a + kReleaseOff, r, 12)) return false; return !std::memcmp(&r[1], &kRelease[1], 8) && std::isfinite(r[0]) && r[0] >= 22.f && r[0] <= 22.f * 5.f; }
std::atomic_flag jcLock = ATOMIC_FLAG_INIT;   // tick vs F8/stop restore
void jcWriteAll(bool patch) {
  while (jcLock.test_and_set(std::memory_order_acquire)) Sleep(0);
  unsigned done = 0, conflict = 0;
  for (unsigned i = 0; i < jcCount; ++i) {
    auto a = jcAddr[i];
    if (!jcMatches(a, !patch)) { ++conflict; continue; }
    bool w = true; for (unsigned k = 0; k < 3; ++k) w = w && writableByte(a + k * kJumpStride) && writableByte(a + k * kJumpStride + 4 * kYMax + 3);
    if (!w) { ++conflict; continue; }
    for (unsigned k = 0; k < 3; ++k) { auto* f = reinterpret_cast<volatile float*>(a + k * kJumpStride);
      f[kYMin] = patch ? 0.f : kJumpF[k][kYMin]; f[kYMax] = patch ? 0.f : kJumpF[k][kYMax];
      if (!patch) { for (unsigned j = 0; j < 5; ++j) f[j] = kJumpF[k][j]; } }
    if (!patch && jcReleaseOk(a) && writableByte(a + kReleaseOff)) *reinterpret_cast<volatile float*>(a + kReleaseOff) = kRelease[0];
    ++done;
  }
  jcConflicts += conflict; (patch ? jcWrites : jcRestores) += done;
  if (jcWrites + jcRestores <= 40 || conflict) msm2::writeLog("WS_JUMP_CFG_WRITE op=%s copies=%u conflicts=%u writes=%llu restores=%llu",
    patch ? "yboost_0" : "restore_vanilla", done, conflict, (unsigned long long)jcWrites, (unsigned long long)jcRestores);
  jcLock.clear(std::memory_order_release);
}
// M8j: charge jump strength. SpeedMin/Max of every group = vanilla * k, only while the YBoost patch is applied
// (restored with it). Every write re-checks the patched identity.
// M9e: field attribution. Each charge scales one field group only, cycling: 0 = InSpeedMax, 1 = Speed*, 2 = GenBoost*.
std::atomic<unsigned> jcVariantN{0}; std::atomic<int> jcLastVariant{-1};
bool jcSetSpeed(float k) {
  if (jcState.load() != 2 || !jcApplied) return false;
  int variant = int(jcVariantN.fetch_add(1) % 3); jcLastVariant.store(variant);
  while (jcLock.test_and_set(std::memory_order_acquire)) Sleep(0);
  unsigned done = 0;
  for (unsigned i = 0; i < jcCount; ++i) { auto a = jcAddr[i];
    if (!jcMatches(a, true) || !jcReleaseOk(a) || !writableByte(a + kReleaseOff) || !writableByte(a + 2 * kJumpStride + 35)) continue;
    for (unsigned g = 0; g < 3; ++g) { auto* f = reinterpret_cast<volatile float*>(a + g * kJumpStride);
      for (unsigned j = 0; j < 5; ++j) f[j] = kJumpF[g][j] * (((variant == 1 && j < 2) || (variant == 2 && j >= 2)) ? k : 1.f); }
    *reinterpret_cast<volatile float*>(a + kReleaseOff) = kRelease[0] * (variant == 0 ? k : 1.f);
    ++done; }
  jcLock.clear(std::memory_order_release);
  return done > 0;
}
// M8d diagnostic (read-only): does a WS jump start on button press or on release? A 5 ms poller records jump-button
// (XInput A / Space) edges; at each WS end it logs the last press/release relative to the end. <= 30 lines.
std::atomic<bool> jiStarted{false};
std::atomic<std::uint64_t> jiPress{0}, jiRelease{0};
DWORD WINAPI jiPoll(void*) {
  bool prev = false, wasWs = false; std::uint64_t press = 0, release = 0; unsigned logs = 0;
  while (!killed.load()) {
    auto now = GetTickCount64(); bool b = msm2::writer::readJumpButton();
    if (b && !prev) { press = now; jiPress.store(now); }
    if (!b && prev) { release = now; jiRelease.store(now); }
    prev = b;
    if (logs >= 30) { wasWs = false; Sleep(5); continue; }
    bool ws = engagedManager.load() != 0 && now - lastWsMs.load() < 150;
    if (wasWs && !ws) { auto end = lastWsMs.load(); ++logs;
      msm2::writeLog("WS_JUMP_INPUT ws_end held_now=%u press_before_end_ms=%lld release_before_end_ms=%lld read_only=1", unsigned(b),
        press ? (long long)end - (long long)press : -1ll, (release && release > press) ? (long long)end - (long long)release : -1ll); }
    wasWs = ws; Sleep(5);
  }
  return 0;
}
// M8e/M8f diagnostics (read-only, pass-through). M8e: xinput9_1_0 got only ~16 calls/s and no XInputSetState, so it
// is not the game's gameplay pad path. M8f hooks XInputGetState/SetState in every XInput DLL (1_4, 1_3, 9_1_0, uap),
// counts only calls from outside this DLL (WS itself reads xinput1_4), records the A button as each module returns it
// and logs rumble on change. Module list is logged at 30 s and 120 s (Windows.Gaming.Input / GameInput / HID).
using XGetFn = DWORD (WINAPI*)(DWORD, XINPUT_STATE*); using XSetFn = DWORD (WINAPI*)(DWORD, XINPUT_VIBRATION*);
constexpr const wchar_t* kXMods[4] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll", L"xinputuap.dll"};
XGetFn xgOrig[4]{}; XSetFn xsOrig[4]{}; void* xgTarget[4]{}; void* xsTarget[4]{}; std::atomic<bool> xTried[4]{};
std::atomic<std::uint64_t> xgCalls[4]{}, xgPresses[4]{}, xsCalls[4]{}, xgPress{0}; std::atomic<bool> xgA[4]{};
std::atomic<unsigned> xsLogs{0}, xsLast{0xffffffffu}, xaLogs{0}; std::atomic<std::uint64_t> xhBlocked{0};
std::uintptr_t selfLo{}, selfHi{};
bool fromSelf(void* ret) { auto r = reinterpret_cast<std::uintptr_t>(ret); return r >= selfLo && r < selfHi; }
template <int M> DWORD WINAPI xgDetour(DWORD i, XINPUT_STATE* st) {
  DWORD r = xgOrig[M](i, st);
  if (fromSelf(__builtin_return_address(0))) return r;
  xgCalls[M].fetch_add(1, std::memory_order_relaxed);
  if (r == ERROR_SUCCESS && st && i == 0) {
    bool a = (st->Gamepad.wButtons & XINPUT_GAMEPAD_A) != 0;
    // M8g experiment: while WS is active, the game does not see A from XInput. If the WS jump still fires, the game's
    // gameplay pad path is not XInput. INI WALLSPRINT_JUMP_HOLDBACK_TEST (default 0, shipped 1), F8 stops it.
    if (a && ws::drive::jumpHoldbackTest.load() && !killed.load() && engagedManager.load() != 0 && GetTickCount64() - lastWsMs.load() < 150) {
      st->Gamepad.wButtons = WORD(st->Gamepad.wButtons & ~XINPUT_GAMEPAD_A);
      if (xhBlocked.fetch_add(1) < 40) msm2::writeLog("WS_JUMP_HOLDBACK module=%ls a_hidden=1 blocked=%llu", kXMods[M], (unsigned long long)xhBlocked.load()); }
    if (a && !xgA[M].exchange(true)) { auto now = GetTickCount64(); xgPress.store(now); xgPresses[M].fetch_add(1);
      if (xaLogs.fetch_add(1) < 40) { auto kp = jiPress.load(); msm2::writeLog("WS_INPUT_GAME_A module=%ls since_ws_seen_press_ms=%lld read_only=1", kXMods[M], kp ? (long long)(now - kp) : -1ll); } }
    else if (!a) xgA[M].store(false); }
  return r;
}
template <int M> DWORD WINAPI xsDetour(DWORD i, XINPUT_VIBRATION* v) {
  if (!fromSelf(__builtin_return_address(0))) { xsCalls[M].fetch_add(1, std::memory_order_relaxed);
    if (v && i == 0) { unsigned key = (unsigned(v->wLeftMotorSpeed) << 16) | v->wRightMotorSpeed;
      if (xsLast.exchange(key) != key && xsLogs.fetch_add(1) < 400) { auto now = GetTickCount64(); auto p = xgPress.load(), kp = jiPress.load();
        msm2::writeLog("WS_RUMBLE module=%ls left=%u right=%u since_game_A_press_ms=%lld since_jump_press_ms=%lld read_only=1", kXMods[M], unsigned(v->wLeftMotorSpeed), unsigned(v->wRightMotorSpeed),
          p ? (long long)(now - p) : -1ll, kp ? (long long)(now - kp) : -1ll); } } }
  return xsOrig[M](i, v);
}
template <int M> void xHookOne() {
  if (xTried[M].load()) return;
  HMODULE x = GetModuleHandleW(kXMods[M]); if (!x) return;
  xTried[M].store(true);
  auto g = reinterpret_cast<void*>(GetProcAddress(x, "XInputGetState")), sv = reinterpret_cast<void*>(GetProcAddress(x, "XInputSetState"));
  bool okG = g && MH_CreateHook(g, reinterpret_cast<void*>(&xgDetour<M>), reinterpret_cast<void**>(&xgOrig[M])) == MH_OK && MH_EnableHook(g) == MH_OK;
  bool okS = sv && MH_CreateHook(sv, reinterpret_cast<void*>(&xsDetour<M>), reinterpret_cast<void**>(&xsOrig[M])) == MH_OK && MH_EnableHook(sv) == MH_OK;
  if (okG) { xgTarget[M] = g; }
  if (okS) { xsTarget[M] = sv; }
  msm2::writeLog("WS_INPUT_HOOK module=%ls get=%u set=%u pass_through=1", kXMods[M], unsigned(okG), unsigned(okS));
}
void m8InputHooks(std::uint64_t now) {
  static std::uint64_t lastTry = 0, lastLog = 0, start = 0; static unsigned logs = 0; static bool mod30 = false, mod120 = false;
  if (!start) { start = now; HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&m8InputHooks), &self)) {
      MEMORY_BASIC_INFORMATION mb{}; auto lo = reinterpret_cast<std::uintptr_t>(self); std::uintptr_t q = lo;
      while (VirtualQuery(reinterpret_cast<void*>(q), &mb, sizeof mb) && mb.AllocationBase == static_cast<void*>(self)) q = reinterpret_cast<std::uintptr_t>(mb.BaseAddress) + mb.RegionSize;
      selfLo = lo; selfHi = q; } }
  if (now - lastTry > 2000) { lastTry = now; xHookOne<0>(); xHookOne<1>(); xHookOne<2>(); xHookOne<3>(); }
  if ((!mod30 && now - start > 30000) || (!mod120 && now - start > 120000)) { (mod30 ? mod120 : mod30) = true;
    const wchar_t* mods[] = {L"Windows.Gaming.Input.dll", L"GameInput.dll", L"hid.dll", L"dinput8.dll", L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll", L"xinputuap.dll", L"gameoverlayrenderer64.dll", L"steam_api64.dll", L"SDL2.dll", L"SDL3.dll"};
    char line[600]{}; int len = 0; for (auto m : mods) if (GetModuleHandleW(m) && len < 520) len += std::snprintf(line + len, sizeof line - std::size_t(len), "%s%ls", len ? "," : "", m);
    msm2::writeLog("WS_INPUT_MODULES t_s=%llu loaded=%s", (unsigned long long)((now - start) / 1000), line); }
  if (now - lastLog >= 10000 && logs < 30) { lastLog = now; ++logs;
    msm2::writeLog("WS_INPUT_HOOK_STATUS get_1_4=%llu get_1_3=%llu get_9_1_0=%llu get_uap=%llu presses_1_4=%llu presses_9_1_0=%llu set_1_4=%llu set_1_3=%llu set_9_1_0=%llu set_uap=%llu",
      (unsigned long long)xgCalls[0].load(), (unsigned long long)xgCalls[1].load(), (unsigned long long)xgCalls[2].load(), (unsigned long long)xgCalls[3].load(),
      (unsigned long long)xgPresses[0].load(), (unsigned long long)xgPresses[2].load(), (unsigned long long)xsCalls[0].load(), (unsigned long long)xsCalls[1].load(),
      (unsigned long long)xsCalls[2].load(), (unsigned long long)xsCalls[3].load()); }
}
// M8h (2026-11-07): M8g VERIFIED that hiding A from XInput during WS does not stop the WS jump, so gameplay pad input
// is not XInput. Windows.Gaming.Input is loaded. Pass-through hooks on the WGI Gamepad implementation (IGamepad vtable
// slots 7 put_Vibration and 8 GetCurrentReading, found through our own Gamepad object): call counts, A edges, rumble
// values on change; and, with WALLSPRINT_JUMP_HOLDBACK_TEST, A (GamepadButtons 0x4) hidden while WS is active.
struct WgiReading { std::uint64_t ts; std::uint32_t buttons; double lt, rt, lx, ly, rx, ry; };
struct WgiVibration { double left, right, ltrig, rtrig; };
using WgiReadFn = HRESULT (STDMETHODCALLTYPE*)(void*, WgiReading*); using WgiVibFn = HRESULT (STDMETHODCALLTYPE*)(void*, const WgiVibration*);
WgiReadFn wgiReadOrig{}; WgiVibFn wgiVibOrig{}; void* wgiReadTarget{}; void* wgiVibTarget{};
std::atomic<std::uint64_t> wgiReads{0}, wgiPresses{0}, wgiVibs{0}, wgiHidden{0}; std::atomic<bool> wgiA{false}; std::atomic<unsigned> wgiLogs{0};
// M10z-r2: B button (Xbox B, GamepadButtons 0x8) rising edges: cancels the kept WS gravity (owner: B, not A).
std::atomic<std::uint64_t> wgiBPresses{0};
// M21d (owner 2026-11-26): only a short B press (released within 0.3 s) cancels the face; B held is the edge-wrap modifier.
std::atomic<std::uint64_t> wgiBTaps{0},wgiBDownMs{0};std::atomic<bool> wgiBDown{false};
// M21e (owner 2026-11-26): LB (WGI LeftShoulder 0x400) replaces B as the edge-wrap button.
std::atomic<bool> wgiLbDown{false};bool wrapWanted();bool wrapWantedBig();bool wrapAuto();bool vaultObstacleNear(const float* p,std::uint64_t ms,const float* cn);constexpr std::uint64_t kBTapMs=300;
// M21l: game-only A press (the MOD's own A reading happens before it) and the hero machine's current state.
std::atomic<float> gfPlaneDNow{0.f};  // M21bz: plane distance of the applied hero position (WS_GRAVITY_FORCE_SAMPLE plane_d)
std::atomic<std::uint64_t> gcInjectUntilMs{0};std::atomic<std::uintptr_t> gHeroStateRva{0},gDetourStateRva{0},gHeroClassStateRva{0};std::atomic<std::uint64_t> gHeroStateMs{0};
// M21ag-r2: gravity-tick counter and the tick count when the hero class machine entered HeroStateJump (keyboard jump rest).
std::atomic<unsigned> gfTickNo{0}, gJumpEntryTick{0}; std::atomic<bool> gfNoTakeoff{false};   // M21ft-r3
// M21ft-r4: in-plane anchor after a lifted walk-off pivot (the output keeps only the motion along the new face normal).
std::atomic<float> gpAnchor[3]{}, gpN[3]{}; std::atomic<double> gpUntil{0}; std::atomic<unsigned> gpClamps{0}, gpSeq{0};
std::atomic<std::uint64_t> geEntryJumpUntilMs{0},geRtMaskUntilMs{0};std::atomic<std::uintptr_t> gHeroMachine{0};std::atomic<unsigned> geEntryJumpLogs{0},gcCrawlWrLogs{0};
WgiVibration wgiLastVib{-1, -1, -1, -1};
// M8j (2026-11-07): WS charge jump, controller only. M8i VERIFIED the game reads the pad through WGI
// GetCurrentReading (~77/s, A seen with 0 ms delay). While WS is active an A press is hidden from the game; on release
// the press is given back for 60 ms so the vanilla WS jump fires. Hold < 500 ms = normal WS jump; hold >= 500 ms sets
// SpeedMin/Max *= k first, k = sqrt(h / 1.8 m) with h the vanilla ground charge rise (M8e/M8f: ~15 m at 0.5 s rising
// linearly to ~39 m at 1.1 s, flat after) and 1.8 m the normal jump: k = 2.9 .. 4.65. HYPOTHESIS: Speed* sets the
// outward (wall-normal) jump-off speed. If WS ends while A is held, A stays hidden until release (no stray jump).
// INI WALLSPRINT_WS_CHARGE_JUMP (default 0, shipped 1); F8 stops it.
// M9b (2026-11-07): bounded velocity write test. M9a found two float3 slots matching the hero velocity in 92 % / 90 %
// of 1200 samples: [hero+0xBA0]+0x7FC and [hero+0xAE8]+0x1E0. On a WS charge release (hold >= 500 ms) a helper thread
// waits for the WS end (jump-off), then for 6 writes ~8 ms apart raises the wall-normal component of both slots to
// the charge launch speed v = sqrt(2 * 32 m/s^2 * h(hold)) (31-50 m/s; h = vanilla ground charge rise). Each write
// re-reads the pointer (private RW) and checks the slot is near the current velocity first. Speed* scaling is off.
// INI WALLSPRINT_WS_VELOCITY_WRITE (default 0, shipped 1); F8 stops it.
constexpr unsigned kVelSlot[2] = {0xBA0, 0xAE8}, kVelField[2] = {0x7FC, 0x1E0};
std::atomic<unsigned> m9Launches{0};
bool velReadable(std::uintptr_t p);
DWORD WINAPI m9Launch(void* arg) {
  float target = float(reinterpret_cast<std::uintptr_t>(arg)) / 100.f;
  auto t0 = GetTickCount64();
  while (!killed.load() && GetTickCount64() - t0 < 400) { auto now = GetTickCount64(), last = lastWsMs.load(); if (last < now && now - last > 30) break; Sleep(2); }
  auto hero = m9Hero.load(); float n[3] = {m9N[0].load(), m9N[1].load(), m9N[2].load()};
  unsigned writes = 0, refused = 0, why[2] = {0, 0}, wslot[2] = {0, 0}; std::uintptr_t ptrSeen[2] = {0, 0}; float before[2] = {-99, -99}, after[2] = {-99, -99};
  for (int i = 0; i < 6 && !killed.load() && hero; ++i) {
    for (int k = 0; k < 2; ++k) {
      std::uintptr_t obj = 0; if (!msm2::readMemory(hero + kVelSlot[k], &obj, 8)) { ++refused; why[k] = 1; continue; }
      auto a = obj + kVelField[k];
      // M9c: M9b refused slot 0 every time (velReadable needs 4 KiB after the object start). Check only the 12 bytes.
      MEMORY_BASIC_INFORMATION mb{}; if (!obj || !VirtualQuery(reinterpret_cast<void*>(a), &mb, sizeof mb) || mb.State != MEM_COMMIT || (mb.Protect & 0xff) != PAGE_READWRITE ||
          (mb.Protect & PAGE_GUARD) || reinterpret_cast<std::uintptr_t>(mb.BaseAddress) + mb.RegionSize < a + 12) { ++refused; why[k] = 2; ptrSeen[k] = obj; continue; }
      ptrSeen[k] = obj;
      float v[3]; if (!msm2::readMemory(a, v, 12) || !std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2])) { ++refused; why[k] = 3; continue; }
      float vn = v[0] * n[0] + v[1] * n[1] + v[2] * n[2]; if (i == 0) before[k] = vn;
      if (std::fabs(v[0]) > 150 || std::fabs(v[1]) > 150 || std::fabs(v[2]) > 150) { ++refused; why[k] = 4; continue; }
      if (vn < target) { auto* f = reinterpret_cast<volatile float*>(a); float d = target - vn; f[0] = v[0] + n[0] * d; f[1] = v[1] + n[1] * d; f[2] = v[2] + n[2] * d; ++writes; ++wslot[k]; }
      after[k] = vn;
    }
    Sleep(8);
  }
  msm2::writeLog("WS_VEL_WRITE target_vn=%.1f writes=%u writes_slot=%u/%u refused=%u refuse_reason=%u/%u ptr=0x%llx/0x%llx vn_before=%.2f/%.2f vn_last_read=%.2f/%.2f wait_ms=%llu n=%.3f,%.3f,%.3f",
    target, writes, wslot[0], wslot[1], refused, why[0], why[1], (unsigned long long)ptrSeen[0], (unsigned long long)ptrSeen[1], before[0], before[1], after[0], after[1], (unsigned long long)(GetTickCount64() - t0), n[0], n[1], n[2]);
  return 0;
}
std::atomic<double> wgiRt{0}; std::atomic<unsigned> wgiL3Edges{0}; std::atomic<float> wgiStick{0}; std::atomic<std::uint64_t> wsStopHops{0};
// M21ah (log 20261207-234112, VERIFIED-RUNTIME): keyboard movement leaves the pad stick at 0, so the face fall guard
// undid every world-down step (A on the face: 0.17 m in 1.5 s; S/D/W 4.5-5 m/s). The hero class machine is in its
// locomotion state 0xB4519A0 exactly while a movement key is held; that state counts as the stick held.
// M21aj (log 20261208-013121 01:35:58): after a keyboard running jump down the face the game stayed 0.85 s in its landing
// move 0xB44FD00 with A held and its y step was undone (pad stick 0, not the locomotion state). The MOD-side stick (pad, or
// W/A/S/D when the pad stick is neutral) also counts.
extern std::atomic<float> wgiLx, wgiLy;
float gfMoveMag() { float s = std::fmax(wgiStick.load(std::memory_order_relaxed), std::hypot(wgiLx.load(std::memory_order_relaxed), wgiLy.load(std::memory_order_relaxed)));
  return gHeroClassStateRva.load(std::memory_order_relaxed) == 0xB4519A0 ? std::fmax(s, 1.f) : s; }
// M10z-r11: air dash. While a wall-gravity hold is in the air (gfAir), A is not given to the game (its air action
// direction is world-horizontal and failed facing up/down the face); the force adds a dash along the camera forward
// projected on the face instead (15 m/s, decays with 0.4 s).
std::atomic<bool> gfAir{false}, gfFaceAirNow{false}; std::atomic<unsigned> gfDashReq{0}, gfFaceDiag{0}, gfZipLogs{0}, gfZipReq{0}; extern std::atomic<float> wgiLx, wgiLy;
extern std::atomic<bool> gfOn; extern std::atomic<unsigned> gfGen;
std::atomic<bool> gfPinnedNow{false},gfFaceMaskLatched{false};
std::atomic<std::uint64_t> gfFaceMaskUntil{0};
void faceFacingPress(float sx,float sy);
std::atomic<bool> gPadXDown{false}; std::atomic<std::uint64_t> gPadXPressMs{0};   // M21mk: pad X (trick) for the face trick remap
bool shouldNeutralFaceStick(bool hold,bool ws,bool killedNow,bool air,bool latched,std::uint64_t now,std::uint64_t until); bool airTrickStick(bool xDown,std::uint64_t xPressMs,std::uint64_t now,std::uintptr_t classState);
enum : int { kChIdle, kChHold, kChGive, kChSwallow };
std::atomic<int> chState{kChIdle}; std::atomic<std::uint64_t> chStart{0}, chGiveUntil{0}; unsigned chLogs{};
// M10t: the jump height of the last WS jump release (normal 1.8 m, charge 15 -> 39 m like the ground curve) for the
// wall-gravity launch along the wall normal.
std::atomic<float> gfJumpH{0}; std::atomic<std::uint64_t> gfJumpMs{0}, gfStopMs{0};
// M21cp (R5): the face charge release (M21co) stores its hold; the face jump launch uses the vanilla ground charge height.
std::atomic<std::uint64_t> gfChargeReleaseMs{0}, gfChargeHoldMs{0};
float chargeK(std::uint64_t ms) {
  if (ms < 500) return 1.f;
  float h = 15.f + 24.f * std::fmin(1.f, float(ms - 500) / 600.f);
  return std::sqrt(h / 1.8f);
}
// M8j-r2: input threads compare their own tick with lastWsMs stored by the game thread; a newer store made the unsigned
// difference wrap and read as "not WS". Signed check: a store newer than now counts as active.
bool wsActiveNow(std::uint64_t now) {
  auto last = lastWsMs.load(); return engagedManager.load() != 0 && last && (last >= now || now - last < 150);
}
// M9c: vanilla charge jumps are launched by releasing RT and A together. RT also holds the WR/WS, so releasing it
// ended the WS while A was charging and the charge was swallowed. While charging (and during the give-back) the game
// keeps seeing RT at its value from the charge start if that was >= 0.5.
std::atomic<double> chRt{0};
void chargeHoldRt(WgiReading* r) { double rt = chRt.load(); if (rt >= 0.5 && r->rt < rt) r->rt = rt; }
void wsChargeStep(WgiReading* r, bool a) {
  if (!ws::drive::wsChargeJump.load() || killed.load()) { chState.store(kChIdle); return; }
  auto now = GetTickCount64(); bool ws = wsActiveNow(now);
  // M8j-r3: `a && !prevA.exchange(a)` skipped the exchange while A was up, so prevA stayed true after the first press.
  static std::atomic<bool> prevA{false}; bool was = prevA.exchange(a); bool edge = a && !was;   // rising edge only
  switch (chState.load()) {
    case kChIdle:
      if (edge && ws) { chState.store(kChHold); chStart.store(now); chRt.store(r->rt); r->buttons &= ~0x4u; }
      break;
    case kChHold:
      r->buttons &= ~0x4u; chargeHoldRt(r);
      if (!ws) { chState.store(kChSwallow); if (chLogs++ < 60) msm2::writeLog("WS_CHARGE_JUMP event=ws_ended_while_held hold_ms=%llu", (unsigned long long)(now - chStart.load())); break; }
      if (!a) { auto hold = now - chStart.load(); float k = chargeK(hold); bool set = false;
        // M10u: along the wall normal the full ground charge (39 m, 51 m/s) flew through buildings (stores ignore collision):
        // charge 4 -> 12 m until the game's own velocity carries the motion.
        gfJumpH.store(hold < 500 ? 1.8f : 4.f + 8.f * std::fmin(1.f, float(hold - 500) / 600.f)); gfJumpMs.store(now);
        if (k > 1.f && ws::drive::wsVelocityWrite.load() && m9Launches.fetch_add(1) < 200) {
          float h = 15.f + 24.f * std::fmin(1.f, float(hold - 500) / 600.f); float v = std::sqrt(2.f * 32.f * h);
          if (HANDLE th = CreateThread(nullptr, 0, m9Launch, reinterpret_cast<void*>(std::uintptr_t(v * 100.f)), 0, nullptr)) { CloseHandle(th); set = true; } }
        else if (k > 1.f && !ws::drive::wsVelocityWrite.load()) set = jcSetSpeed(k);   // M8j fallback
        static unsigned jumpNo = 0; ++jumpNo;
        if (chLogs++ < 200) msm2::writeLog("WS_CHARGE_JUMP event=release jump_no=%u hold_ms=%llu mode=%s k=%.2f strength_written=%u variant=%s", jumpNo, (unsigned long long)hold, k > 1.f ? "charge" : "normal", k, unsigned(set),
          !set ? "none" : jcLastVariant.load() == 0 ? "InSpeedMax" : jcLastVariant.load() == 1 ? "Speed" : "GenBoost");
        chState.store(kChGive); chGiveUntil.store(now + 60); r->buttons |= 0x4u; }
      break;
    case kChGive:
      if (now < chGiveUntil.load()) { r->buttons |= 0x4u; chargeHoldRt(r); } else { chState.store(kChIdle); chRt.store(0); r->buttons &= ~0x4u; }
      break;
    case kChSwallow:
      if (a) r->buttons &= ~0x4u; else { chState.store(kChIdle); chRt.store(0); }
      break;
  }
}
// Test pad (2026-12-07, test tooling only): Windows input injection pads are not visible to the game's WGI on the owner
// PC, so automated tests replace the reading of the real (idle) pad instead. Only when an external test tool has created
// the named mapping below with the magic and active=1 are the buttons/axes of every WGI reading replaced (before any MOD
// logic reads them, so the MOD and the game see the same input). No mapping = no change. F8 stops it.
struct TestPadShm { std::uint32_t magic, active, seq, buttons; double lt, rt, lx, ly, rx, ry; };
constexpr std::uint32_t kTestPadMagic = 0x44505354u;   // "TSPD"
std::atomic<TestPadShm*> tpView{nullptr}; std::atomic<std::uint64_t> tpNextOpenMs{0}; std::atomic<unsigned> tpLogs{0};
void testPadApply(WgiReading* r) {
  if (killed.load(std::memory_order_relaxed)) return;
  auto* v = tpView.load(std::memory_order_acquire);
  if (!v) { auto now = GetTickCount64(); if (now < tpNextOpenMs.load(std::memory_order_relaxed)) return; tpNextOpenMs.store(now + 2000);
    HANDLE m = OpenFileMappingW(FILE_MAP_READ, FALSE, L"Local\\MSM2WS_TestPad"); if (!m) return;
    void* p = MapViewOfFile(m, FILE_MAP_READ, 0, 0, sizeof(TestPadShm)); CloseHandle(m); if (!p) return;
    TestPadShm* expected = nullptr; if (!tpView.compare_exchange_strong(expected, static_cast<TestPadShm*>(p))) { UnmapViewOfFile(p); return; }
    v = static_cast<TestPadShm*>(p); msm2::writeLog("WS_TEST_PAD event=mapped magic_ok=%u", unsigned(v->magic == kTestPadMagic)); }
  static bool wasActive = false; bool on = v->magic == kTestPadMagic && v->active == 1;
  if (on != wasActive) { wasActive = on; if (tpLogs.fetch_add(1) < 400) msm2::writeLog("WS_TEST_PAD event=%s seq=%u", on ? "override_on" : "override_off", v->seq); }
  if (!on) return;
  // VERIFIED-RUNTIME 2026-12-07: with the idle pad's timestamp kept, the MOD saw the override but the game ignored it
  // (HYPOTHESIS: the game skips readings whose timestamp did not change). The timestamp now advances (microseconds).
  { static std::uint64_t lastTs = 0; LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f);
    std::uint64_t t = std::uint64_t(c.QuadPart / f.QuadPart) * 1000000ull + std::uint64_t(c.QuadPart % f.QuadPart) * 1000000ull / std::uint64_t(f.QuadPart);
    t = std::max({t, r->ts + 1, lastTs + 1}); lastTs = t; r->ts = t; }
  r->buttons = v->buttons; r->lt = v->lt; r->rt = v->rt; r->lx = v->lx; r->ly = v->ly; r->rx = v->rx; r->ry = v->ry;
}
// M21ah (owner 2026-12-07: on a face the hero could not move in one direction with the keyboard): the face logic (locomotion-
// down exemption stick > 0.5, walk-off "stick neutral", takeoff/air/zip direction, walk mapping) read only the pad stick, so
// keyboard play looked like a neutral stick. W/A/S/D (game window in front) now give the MOD-side stick when the pad stick is
// neutral; the game's own input is unchanged. Read-only (GetAsyncKeyState), INI WALLSPRINT_WS_KEYBOARD_STICK, F8 stops it.
std::atomic<std::uint64_t> wgiLastReadMs{0};
bool kbStick(float& x, float& y) {
  x = 0; y = 0; if (!ws::drive::wsKeyboardStick.load(std::memory_order_relaxed) || killed.load()) return false;
  HWND w = GetForegroundWindow(); DWORD pid = 0; if (w) GetWindowThreadProcessId(w, &pid); if (pid != GetCurrentProcessId()) return false;
  auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
  x = float(down('D')) - float(down('A')); y = float(down('W')) - float(down('S'));
  float m = std::hypot(x, y); if (m > 1.f) { x /= m; y /= m; } return m > 0.f;
}
void kbStickLog(float x, float y, const char* src) {
  static std::atomic<unsigned> logs{0}; static std::atomic<int> last{-1}; int code = int(x + 1.5f) * 3 + int(y + 1.5f);
  if (last.exchange(code) != code && logs.fetch_add(1) < 200) msm2::writeLog("WS_KEYBOARD_STICK x=%.2f y=%.2f src=%s", x, y, src);
}
// M21ai: time of the last keyboard jump (Space) press with the game in front; the face air action refusal uses it.
std::atomic<std::uint64_t> kbJumpMs{0}; std::atomic<bool> kbLbDown{false};
// M21bb: GetTickCount64 of the jump press consumed as the MOD zip in the current face air (0 = none); cleared at takeoff/landing.
std::atomic<std::uint64_t> faAirZipMs{0}; std::atomic<unsigned> kbLbLogs{0};
std::atomic<float> gfZipDir[3]{};   // M21du: world direction of the current MOD face zip
// M21du (owner spec 2026-12-09: the vanilla zip centres the camera on the travel when the camera is not operated, not
// while it is; run 20261209-192500 09:27:21.9-22.5, M21dt diagnostic, VERIFIED-RUNTIME): during the MOD face zip the
// game's own centring turned the view angles mover+0x2CC/+0x2D0 by 91 deg yaw and 63 deg pitch in 0.6 s (the camera
// swing in the owner videos and captures). Fitted from the same samples: in the reference rows r0,r1,r2 at mover+0x210
// (r1 = face normal) the view is cos(p)sin(y) r0 - sin(p) r1 + cos(p)cos(y) r2 (two samples within 0.1 rad). While the
// face air has a MOD zip and there is no mouse / right-stick camera input, the yaw turns to the zip direction
// (y = atan2(z.r0, z.r2), time constant 0.12 s, <= 6 rad/s) and the pitch stays at its value at the zip start; both are
// written every setter call so the game's centring cannot move them. Camera input ends it for that zip. F8 stops it.
void zipCentre(std::uintptr_t rcx) noexcept {
  static bool on = false, manualSeen = false; static float cy = 0.f, cp = 0.f; static double lastT = 0.; static unsigned writes = 0, logs = 0; static std::uint64_t zipId = 0;
  const std::uint64_t z = faAirZipMs.load(std::memory_order_relaxed);
  auto stop = [&](const char* why) { if (on && logs < 80) { ++logs; msm2::writeLog("WS_ZIP_CENTRE event=end reason=%s writes=%u yaw=%.4f pitch=%.4f", why, writes, cy, cp); } on = false; };
  if (!z || !gfFaceAirNow.load(std::memory_order_relaxed) || killed.load(std::memory_order_relaxed) || !rcx || rcx > UINTPTR_MAX - 0x400) { stop(!z ? "no_zip" : "air_end"); if (!z) manualSeen = false; return; }
  if (z != zipId) { stop("new_zip"); zipId = z; manualSeen = false; }
  float rx = 0, ry = 0, th = ws::settings::stickManualThreshold.load(std::memory_order_relaxed);
  const bool stick = msm2::writer::readRightStickInput(rx, ry) && rx * rx + ry * ry > th * th;
  const bool kbm = msm2::writer::mouseMovedWithin(ws::settings::mouseManualMs.load(std::memory_order_relaxed));
  if (stick || kbm) { if (!manualSeen && logs < 80) { ++logs; msm2::writeLog("WS_ZIP_CENTRE event=manual input=%s", stick ? "stick" : "mouse"); } manualSeen = true; stop("manual"); return; }
  if (manualSeen) return;
  float a[2], r[9]; if (!msm2::readMemory(rcx + 0x2CC, a, sizeof a) || !msm2::readMemory(rcx + 0x210, r, sizeof r)) return;
  if (!std::isfinite(a[0]) || !std::isfinite(a[1]) || std::fabs(a[0]) > 100.f || std::fabs(a[1]) > 10.f) return;
  for (int k = 0; k < 3; ++k) { const float l = std::hypot(r[3 * k], r[3 * k + 1], r[3 * k + 2]); if (!(l > 0.95f && l < 1.05f)) return; }
  const float d[3] = {gfZipDir[0].load(), gfZipDir[1].load(), gfZipDir[2].load()};
  const float d0 = d[0] * r[0] + d[1] * r[1] + d[2] * r[2], d2 = d[0] * r[6] + d[1] * r[7] + d[2] * r[8];
  if (!(std::hypot(d0, d2) > 0.2f)) return;
  const float ty = std::atan2(d0, d2);
  LARGE_INTEGER q{}, f{}; QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f); const double t = double(q.QuadPart) / double(f.QuadPart);
  if (!on) { on = true; cy = a[0]; cp = a[1]; lastT = t; writes = 0;
    if (logs < 80) { ++logs; msm2::writeLog("WS_ZIP_CENTRE event=start yaw=%.4f pitch=%.4f target_yaw=%.4f dir=%.3f,%.3f,%.3f", a[0], a[1], ty, d[0], d[1], d[2]); } }
  const float dt = float(std::fmin(0.1, std::fmax(0.0, t - lastT))); lastT = t;
  float dy = std::remainder(ty - cy, 6.28318530718f); float step = dy * (1.f - std::exp(-dt / 0.12f)); const float mx = 6.f * dt;
  step = std::fmax(-mx, std::fmin(mx, step)); cy += step;
  MEMORY_BASIC_INFORMATION mi{}; if (!VirtualQuery(reinterpret_cast<void*>(rcx + 0x2CC), &mi, sizeof mi) || mi.State != MEM_COMMIT || !(mi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE))) return;
  const float w[2]{cy, cp}; std::memcpy(reinterpret_cast<void*>(rcx + 0x2CC), w, sizeof w); ++writes;
}
// M21ff-r1 (run 20261210-185922 10:00:49.770-50.188, VERIFIED-RUNTIME): with the hold off in the whole face air, the S jump's
// 0.42 s of air before the zip press still let the game's follow turn the yaw -3.04 -> -1.65 (80 deg), so the zip took the
// turned view. The hold now stays off only while a MOD zip is in the face air (M21du centres it then).
bool camFaceAirNow() noexcept { return gfFaceAirNow.load(std::memory_order_relaxed) && faAirZipMs.load(std::memory_order_relaxed) != 0; }   // M21ff
// M21dt diagnostic (owner videos WEBZIP / ZIP-CAMERACONTROL, run 20261209-185450 09:57:21.47-22.1 captures): right after
// the air zip starts the camera swings ~90 deg and back within ~0.4 s, while the game's hero up request turns from the
// face normal to world up (WS_SET_GRAVITY_HERO, substituted). Every 2nd camera setter call in MOD face air (<= 150
// lines per run): setter up input r8 before/after the MOD rate limit, view angles mover+0x2CC/+0x2D0, flags, view
// forward manager+0xD44. Decides the fix: up input turning to world up -> keep it on the face normal in MOD air; angles
// jumping with a steady up -> the game's zip re-aim of the view angles; neither -> the follow mode path.
void zipCamDiag(std::uintptr_t rcx, std::uintptr_t r8, const float* r8In, bool r8Ok, std::uintptr_t r9, std::uintptr_t outR9) noexcept {
  // M21dt-r1: also 2.5 s after the zip (landing hold), with the reference rows mover+0x210 (yaw/pitch frame) to fit the
  // yaw/pitch -> view mapping needed for a zip centring.
  const std::uint64_t zz = faAirZipMs.load(); const bool afterZip = zz && GetTickCount64() - zz < 2500;
  static unsigned calls = 0, lines = 0; if (!(gfFaceAirNow.load(std::memory_order_relaxed) || afterZip) || lines >= 200 || (calls++ & 1)) return;
  float up[3]{NAN, NAN, NAN}, a[2]{NAN, NAN}, v[3]{NAN, NAN, NAN}; if (r8 > 0x10000 && r8 < UINTPTR_MAX - 16) msm2::readMemory(r8, up, sizeof up);
  if (rcx > 0x10000 && rcx < UINTPTR_MAX - 0x400) msm2::readMemory(rcx + 0x2CC, a, sizeof a);
  const std::uintptr_t m = ws_camref_this; if (m && m < UINTPTR_MAX - 0x1000) msm2::readMemory(m + 0xD44, v, sizeof v);
  const std::uint64_t z = faAirZipMs.load(); ++lines; float rf[9]{NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN}; if (rcx > 0x10000 && rcx < UINTPTR_MAX - 0x400) msm2::readMemory(rcx + 0x210, rf, sizeof rf);
  msm2::writeLog("WS_ZIP_CAM up_in=%.3f,%.3f,%.3f up_ok=%u up_out=%.3f,%.3f,%.3f yaw=%.4f pitch=%.4f r9=%llu out_r9=%llu ref=%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f view=%.3f,%.3f,%.3f zip_age_ms=%lld state=0x%llx",
    r8In[0], r8In[1], r8In[2], unsigned(r8Ok), up[0], up[1], up[2], a[0], a[1], (unsigned long long)r9, (unsigned long long)outR9, rf[0], rf[1], rf[2], rf[3], rf[4], rf[5], rf[6], rf[7], rf[8], v[0], v[1], v[2],
    z ? (long long)(GetTickCount64() - z) : -1ll, (unsigned long long)gHeroClassStateRva.load());
}
// M21cy (owner report 2026-12-09, log 20261209-100555 01:09-01:43): in 34 min of owner play with the right mouse held at
// edges, WS_KEYBOARD_LB never logged down=1 (every edge: lb=0, lb_not_held); the injected test input was seen
// by GetAsyncKeyState in every run. A low-level mouse hook sees the button at the input thread, before the game's input
// path; it is an extra source next to GetAsyncKeyState. The first button events are logged with their injected flag.
std::atomic<bool> llRmbDown{false}; std::atomic<unsigned> llBtnLogs{0};
LRESULT CALLBACK llMouseProc(int code, WPARAM wp, LPARAM lp) {
  if (code == HC_ACTION) {
    const auto* m = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp);
    if (wp == WM_RBUTTONDOWN) llRmbDown.store(true); else if (wp == WM_RBUTTONUP) llRmbDown.store(false);
    if (wp != WM_MOUSEMOVE && wp != WM_MOUSEWHEEL && wp != WM_MOUSEHWHEEL && llBtnLogs.fetch_add(1) < 40)
      msm2::writeLog("WS_MOUSE_LL msg=0x%x data=0x%x injected=%u", unsigned(wp), unsigned(m->mouseData >> 16), unsigned((m->flags & LLMHF_INJECTED) != 0)); }
  return CallNextHookEx(nullptr, code, wp, lp);
}
DWORD WINAPI llMouseThread(void*) {
  HMODULE self = nullptr; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&llMouseProc), &self);
  HHOOK h = SetWindowsHookExW(WH_MOUSE_LL, llMouseProc, self, 0);
  msm2::writeLog("WS_MOUSE_LL event=install ok=%u err=%lu", unsigned(h != nullptr), h ? 0UL : GetLastError());
  if (!h) return 0;
  for (;;) { MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (killed.load()) { break; }
    MsgWaitForMultipleObjects(0, nullptr, FALSE, 100, QS_ALLINPUT); }
  UnhookWindowsHookEx(h); llRmbDown.store(false); return 0;
}
// M21hx (owner 2026-12-11): the WS switch. N presses of a rarely used button within the window ask for the other state; the worker
// tick (wsSwitchTick) carries it out. Presses outside the window start a new count, so single presses never switch.
struct SwitchCount { bool down{}; unsigned n{}; std::uint64_t first{};
  bool press(bool now, std::uint64_t ms, unsigned need, std::uint64_t window) {
    const bool edge = now && !down; down = now; if (!edge) return false;
    if (n && ms - first > window) n = 0;
    if (!n) first = ms;
    if (++n < need) return false;
    n = 0; return true; } };
std::atomic<bool> switchWant{true}; std::atomic<unsigned> switchSrc{0}; std::atomic_flag switchPadBusy = ATOMIC_FLAG_INIT;
void switchInput(SwitchCount& c, bool down, unsigned src) {
  if (c.press(down, GetTickCount64(), ws::settings::switchPresses.load(std::memory_order_relaxed), ws::settings::switchWindowMs.load(std::memory_order_relaxed))) {
    switchSrc.store(src); switchWant.store(!switchWant.load()); } }
DWORD WINAPI switchBeep(void* on) { if (on) { Beep(660, 90); Beep(990, 120); } else { Beep(990, 90); Beep(560, 160); } return 0; }
DWORD WINAPI kbThread(void*) {
  if (HANDLE t = CreateThread(nullptr, 0, llMouseThread, nullptr, 0, nullptr)) CloseHandle(t);
  for (;;) { Sleep(8); if (killed.load()) { wgiLx.store(0); wgiLy.store(0); return 0; }
    { static SwitchCount kc; const int vk = ws::settings::switchKey.load(std::memory_order_relaxed); DWORD pid = 0; if (HWND w = GetForegroundWindow()) GetWindowThreadProcessId(w, &pid);
      switchInput(kc, vk > 0 && vk < 256 && pid == GetCurrentProcessId() && (GetAsyncKeyState(vk) & 0x8000) != 0, 1); }
    { static bool prevSpace = false; bool sp = false;
      if (ws::drive::wsKeyboardStick.load(std::memory_order_relaxed)) { HWND w = GetForegroundWindow(); DWORD pid = 0; if (w) GetWindowThreadProcessId(w, &pid);
        sp = pid == GetCurrentProcessId() && (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0; }
      if (sp && !prevSpace) { kbJumpMs.store(GetTickCount64()); }
      prevSpace = sp;
      // M21al: the right mouse button is the keyboard/mouse binding of the game's ability modifier, the action of the pad LB
      // (owner key map 2026-12-08); held, it is the edge wrap button like LB.
      bool rmb = false; const char* rmbSrc = "none";
      if (ws::drive::wsKeyboardStick.load(std::memory_order_relaxed)) { HWND w = GetForegroundWindow(); DWORD pid = 0; if (w) GetWindowThreadProcessId(w, &pid);
        const bool as = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0, ll = llRmbDown.load(); rmbSrc = as && ll ? "both" : as ? "async" : ll ? "ll" : "none";
        rmb = pid == GetCurrentProcessId() && (as || ll); }
      if (kbLbDown.exchange(rmb) != rmb && kbLbLogs.fetch_add(1) < 100) msm2::writeLog("WS_KEYBOARD_LB down=%u src=%s", unsigned(rmb), rmbSrc); }
    if (GetTickCount64() - wgiLastReadMs.load() < 100) { continue; }   // the pad reading path stores the stick and LB
    wgiLbDown.store(kbLbDown.load());
    float x, y; kbStick(x, y); wgiLx.store(x); wgiLy.store(y); kbStickLog(x, y, "poll"); }
}
// M21bf-r1 (log 20261208-150107, VERIFIED-RUNTIME): the keyboard thread (right mouse = LB) started only with the first face
// hold, so before the first WS of a session the right mouse never counted as LB (no ground edge wrap on a roof). It now
// starts once on the first game input read (or with the face thread, whichever comes first).
void kbStartOnce() { static std::atomic<bool> started{false};
  if (ws::drive::wsKeyboardStick.load() && !started.exchange(true)) { if (HANDLE k = CreateThread(nullptr, 0, kbThread, nullptr, 0, nullptr)) CloseHandle(k); else started.store(false); } }
HRESULT STDMETHODCALLTYPE wgiReadDetour(void* self, WgiReading* r) {
  HRESULT hr = wgiReadOrig(self, r);
  kbStartOnce();
  if (SUCCEEDED(hr) && r) testPadApply(r);
  if (fromSelf(__builtin_return_address(0))) return hr;
  wgiReads.fetch_add(1, std::memory_order_relaxed);
  if (SUCCEEDED(hr) && r) {
    bool a = (r->buttons & 0x4u) != 0;
    { float px = float(r->lx), py = float(r->ly), kx, ky; bool kb = std::hypot(px, py) <= 0.2f && kbStick(kx, ky);
      wgiLx.store(kb ? kx : px,std::memory_order_relaxed);wgiLy.store(kb ? ky : py,std::memory_order_relaxed); wgiLastReadMs.store(GetTickCount64());
      // M21bt diagnostic (log 13:03:55.357, VERIFIED-RUNTIME): during a Shift+D sprint jump the MOD stick dropped to 0 at
      // the Space release while Windows kept D held (GetAsyncKeyState watcher). The source is logged: pad stick above 0.2
      // ("pad") or the game window not in front / no key ("kb_off").
      if (kb) kbStickLog(kx, ky, "wgi"); else kbStickLog(0, 0, std::hypot(px, py) > 0.2f ? "wgi_pad" : "wgi_kb_off");
      if (!kb && std::hypot(px, py) > 0.2f) { static unsigned pl = 0; if (pl++ < 20) msm2::writeLog("WS_KEYBOARD_STICK_PAD px=%.3f py=%.3f", px, py); } }
    if (a && !wgiA.exchange(true)) { auto now = GetTickCount64();
      if(gfOn.load() && gfPinnedNow.load() && !gfFaceAirNow.load() && !wsActiveNow(now) && !killed.load()) {
        gfFaceMaskLatched.store(true);faceFacingPress(float(r->lx),float(r->ly));
      }
      xgPress.store(now); wgiPresses.fetch_add(1);
      if (wgiLogs.fetch_add(1) < 80) { auto kp = jiPress.load(); auto last = lastWsMs.load();
        msm2::writeLog("WS_INPUT_GAME_A module=WGI since_ws_seen_press_ms=%lld ws=%u engaged=%u since_ws_update_ms=%lld charge_state=%d charge_enabled=%u",
          kp ? (long long)(now - kp) : -1ll, unsigned(wsActiveNow(now)), unsigned(engagedManager.load() != 0), last ? (long long)now - (long long)last : -1ll, chState.load(), unsigned(ws::drive::wsChargeJump.load())); } }
    else if (!a) wgiA.store(false);
    if (a && ws::drive::jumpHoldbackTest.load() && !killed.load() && engagedManager.load() != 0 && GetTickCount64() - lastWsMs.load() < 150) {
      r->buttons &= ~0x4u; if (wgiHidden.fetch_add(1) < 40) msm2::writeLog("WS_JUMP_HOLDBACK module=WGI a_hidden=1 blocked=%llu", (unsigned long long)wgiHidden.load()); }
    wsChargeStep(r, a);
    // M10z-r12 (log 20261109-044727): the face-jump A was still held when the hold became airborne and counted as a dash.
    // Only a new A press while already airborne dashes; an A held from before stays the game's (released as before).
    { static bool prevA2 = false, heldFromGround = false; bool air = gfAir.load(std::memory_order_relaxed) && !wsActiveNow(GetTickCount64());
      bool edgeA = a && !prevA2; prevA2 = a;
      if (!a) heldFromGround = false; else if (!air && a) heldFromGround = true;
      // M10z-r16: the replacement dash did not look like the vanilla air A (web zip); A stays the game's (its motion is
      // rotated onto the face during face jumps).
      if (edgeA && gfFaceAirNow.load(std::memory_order_relaxed) && !heldFromGround) gfZipReq.fetch_add(1);   // M10z-r18 web zip
      (void)air; }
    // M10z-r15: during a face jump the stick is not given to the game (its air control is world-horizontal: the body
    // turned sideways for up/down input); the takeoff walking velocity is kept by the force instead.
    // M10z-r17: raw stick kept for our air control; during a face jump the game gets a neutral stick.
    auto maskNow=GetTickCount64();
    { static std::uint64_t xPressMs = 0; static bool prevX = false; const bool xDown = (r->buttons & 0x10u) != 0; if (xDown && !prevX) xPressMs = maskNow; prevX = xDown; gPadXDown.store(xDown, std::memory_order_relaxed); gPadXPressMs.store(xPressMs, std::memory_order_relaxed);
      if(shouldNeutralFaceStick(gfOn.load(),wsActiveNow(maskNow),killed.load(),gfFaceAirNow.load(),gfFaceMaskLatched.load(),maskNow,gfFaceMaskUntil.load())) {
        if (airTrickStick(xDown, xPressMs, maskNow, gHeroClassStateRva.load(std::memory_order_relaxed))) { static std::uint64_t loggedPress = ~0ull; static std::atomic<unsigned> atLogs{0};
          if (loggedPress != xPressMs && atLogs.fetch_add(1) < 200) { loggedPress = xPressMs; msm2::writeLog("WS_FACE_AIR_TRICK event=stick_passed x=%u press_age_ms=%lld state=0x%llx stick=%.2f,%.2f", unsigned(xDown), xPressMs ? (long long)(maskNow - xPressMs) : -1LL, (unsigned long long)gHeroClassStateRva.load(std::memory_order_relaxed), r->lx, r->ly); } }
        else { r->lx=0;r->ly=0; } } }
    // M10z-r4 (owner: stopping during WS goes to the crawl; upright only after a jump): when the stick stays neutral for
    // 120 ms during a WS, one 60 ms A tap is given to the game (a small jump, 0.4 m) so the hero lands on the face in the
    // face-as-ground mode. Once per WS session; not while a charge is held.
    { float m = float(std::sqrt(r->lx * r->lx + r->ly * r->ly)); wgiStick.store(m, std::memory_order_relaxed);
      static std::uint64_t neutralSince = 0, hopUntil = 0, hopSession = 0; auto nowh = GetTickCount64();
      if (hopUntil && nowh < hopUntil) r->buttons |= 0x4u; else hopUntil = 0;
      if (ws::drive::wsGravityForce.load() && !killed.load() && wsActiveNow(nowh) && chState.load() == kChIdle && !a) {
        if (m < 0.2f) { if (!neutralSince) neutralSince = nowh;
          auto sess = wsSessionStartMs.load();
          // M10z-r5 (log 20261109-014651): the injected A tap gave no jump (the game pulled the hero into the crawl). The stop is
          // now handled by the force: M14 starts a0.5m nominal normal hop without injecting A,
          // then the wall gravity brings it back to land on the face.
          if (nowh - neutralSince >= 120 && hopSession != sess && nowh - sess > 600) { hopSession = sess; (void)hopUntil;
            gfStopMs.store(nowh); wsStopHops.fetch_add(1); } }
        else neutralSince = 0; }
      else neutralSince = 0; }
    wgiRt.store(r->rt, std::memory_order_relaxed);
    if (!switchPadBusy.test_and_set(std::memory_order_acquire)) { static SwitchCount pc; const unsigned mask = ws::settings::switchPadMask.load(std::memory_order_relaxed);
      switchInput(pc, mask && (r->buttons & mask) == mask, 2); switchPadBusy.clear(std::memory_order_release); }
    { bool b = (r->buttons & 0x8u) != 0; static std::atomic<bool> prevB{false}; bool was = prevB.exchange(b); if (b && !was) { wgiBPresses.fetch_add(1); wgiBDownMs.store(GetTickCount64()); }
      if (!b && was && GetTickCount64() - wgiBDownMs.load() < kBTapMs) wgiBTaps.fetch_add(1);
      wgiBDown.store(b); bool lb = (r->buttons & 0x400u) != 0; wgiLbDown.store(lb || kbLbDown.load());
      // M21f (log 20261126-172006 08:23:24): the game froze at an LB press while the hero walked on a face (no MOD event
      // ran; HYPOTHESIS: the game's own LB action under the rotated gravity). While a face hold/entry is active LB is the
      // MOD's wrap button only and is hidden from the game.
      static bool prevLbHidden = false; static std::atomic<unsigned> lbLogs{0};
      bool hideLb = lb && ws::drive::wsEdgeWrap.load(std::memory_order_relaxed) && ws::drive::wsGroundEntry.load(std::memory_order_relaxed) && !killed.load() && (gbHoldA.load() || gfOn.load());
      if (hideLb) { r->buttons &= ~0x400u; if (!prevLbHidden && lbLogs.fetch_add(1) < 40) msm2::writeLog("WS_LB_HIDDEN event=press"); }
      prevLbHidden = hideLb; }
    { bool l3 = (r->buttons & 0x1000u) != 0; static std::atomic<bool> prevL3{false}; bool was = prevL3.exchange(l3); if (l3 && !was) wgiL3Edges.fetch_add(1); }   // M10p gravity lock
    // M10q L3 stand: the left stick reads neutral until it was released (< 0.25) and pushed again (> 0.4).
    { static bool sawNeutral = false; double m2 = r->lx * r->lx + r->ly * r->ly;
      if (!ws::drive::stickMask.load(std::memory_order_relaxed)) sawNeutral = false;
      else { if (m2 < 0.0625) sawNeutral = true; if (sawNeutral && m2 > 0.16) { ws::drive::stickMask.store(false); sawNeutral = false; } else { r->lx = 0; r->ly = 0; } } }
    // M21l crawl stand: a 60 ms A press given to the game only (after every MOD read of this reading).
    if (GetTickCount64() < gcInjectUntilMs.load(std::memory_order_relaxed) && !killed.load()) r->buttons |= 0x4u;
    // M21n swing entry: while the game is still in its swing 0xB454950 right after a wall entry, it gets RT = 0 (the swing
    // ends like the vanilla WR start ends it); the MOD read RT above.
    if (GetTickCount64() < geRtMaskUntilMs.load(std::memory_order_relaxed) && !killed.load()) {
      if (gHeroStateRva.load(std::memory_order_relaxed) == 0xB454950) r->rt = 0; else geRtMaskUntilMs.store(0); }
  }
  return hr;
}
HRESULT STDMETHODCALLTYPE wgiVibDetour(void* self, const WgiVibration* v) {
  if (!fromSelf(__builtin_return_address(0))) { wgiVibs.fetch_add(1, std::memory_order_relaxed);
    if (v && (std::fabs(v->left - wgiLastVib.left) > 0.004 || std::fabs(v->right - wgiLastVib.right) > 0.004 || std::fabs(v->ltrig - wgiLastVib.ltrig) > 0.004 || std::fabs(v->rtrig - wgiLastVib.rtrig) > 0.004)) { wgiLastVib = *v;
      if (xsLogs.fetch_add(1) < 1500) { auto now = GetTickCount64(); auto p = xgPress.load(), kp = jiPress.load();
        msm2::writeLog("WS_RUMBLE module=WGI left=%.3f right=%.3f ltrig=%.3f rtrig=%.3f since_game_A_press_ms=%lld since_jump_press_ms=%lld game_A_held=%u since_release_ms=%lld read_only=1", v->left, v->right, v->ltrig, v->rtrig,
          p ? (long long)(now - p) : -1ll, kp ? (long long)(now - kp) : -1ll, unsigned(wgiA.load()), jiRelease.load() ? (long long)(now - jiRelease.load()) : -1ll); } } }
  return wgiVibOrig(self, v);
}
std::atomic<bool> wgiStarted{false};
DWORD WINAPI wgiSetup(void*) {
  HMODULE combase = LoadLibraryW(L"combase.dll"); if (!combase) { msm2::writeLog("WS_WGI_HOOK installed=0 reason=no_combase"); return 0; }
  using RoInitFn = HRESULT (WINAPI*)(int); using RoFactFn = HRESULT (WINAPI*)(void*, const IID&, void**);
  using StrFn = HRESULT (WINAPI*)(const wchar_t*, UINT32, void**); using StrDelFn = HRESULT (WINAPI*)(void*);
  auto roInit = reinterpret_cast<RoInitFn>(reinterpret_cast<void*>(GetProcAddress(combase, "RoInitialize")));
  auto roFact = reinterpret_cast<RoFactFn>(reinterpret_cast<void*>(GetProcAddress(combase, "RoGetActivationFactory")));
  auto mkStr = reinterpret_cast<StrFn>(reinterpret_cast<void*>(GetProcAddress(combase, "WindowsCreateString")));
  auto delStr = reinterpret_cast<StrDelFn>(reinterpret_cast<void*>(GetProcAddress(combase, "WindowsDeleteString")));
  if (!roInit || !roFact || !mkStr || !delStr) { msm2::writeLog("WS_WGI_HOOK installed=0 reason=no_ro_api"); return 0; }
  roInit(1);  // RO_INIT_MULTITHREADED on this helper thread only
  static const IID kStatics = {0x8bbce529, 0xd49c, 0x39e9, {0x95, 0x60, 0xe4, 0x7d, 0xde, 0x96, 0xb7, 0xc8}};
  static const IID kGamepad = {0xbc7bb43c, 0x0a69, 0x3903, {0x9e, 0x9d, 0xa5, 0x0f, 0x86, 0xa4, 0x5d, 0xe5}};
  const wchar_t* cls = L"Windows.Gaming.Input.Gamepad";
  for (int attempt = 0; attempt < 90 && !killed.load(); ++attempt, Sleep(2000)) {
    void* h = nullptr; if (FAILED(mkStr(cls, UINT32(std::wcslen(cls)), &h))) continue;
    void* statics = nullptr; HRESULT hr = roFact(h, kStatics, &statics); delStr(h);
    if (FAILED(hr) || !statics) { if (!attempt) msm2::writeLog("WS_WGI_HOOK factory_hr=0x%lx", (unsigned long)hr); continue; }
    auto svt = *reinterpret_cast<void***>(statics);
    void* view = nullptr; hr = reinterpret_cast<HRESULT (STDMETHODCALLTYPE*)(void*, void**)>(svt[10])(statics, &view);
    unsigned size = 0; void* pad = nullptr;
    if (SUCCEEDED(hr) && view) { auto vvt = *reinterpret_cast<void***>(view);
      reinterpret_cast<HRESULT (STDMETHODCALLTYPE*)(void*, unsigned*)>(vvt[7])(view, &size);
      if (size) reinterpret_cast<HRESULT (STDMETHODCALLTYPE*)(void*, unsigned, void**)>(vvt[6])(view, 0, &pad);
      reinterpret_cast<ULONG (STDMETHODCALLTYPE*)(void*)>(vvt[2])(view); }
    reinterpret_cast<ULONG (STDMETHODCALLTYPE*)(void*)>(svt[2])(statics);
    if (!pad) { if (attempt % 15 == 0) msm2::writeLog("WS_WGI_HOOK waiting gamepads=%u attempt=%d", size, attempt); continue; }
    void* igp = nullptr; auto pvt = *reinterpret_cast<void***>(pad);
    reinterpret_cast<HRESULT (STDMETHODCALLTYPE*)(void*, const IID&, void**)>(pvt[0])(pad, kGamepad, &igp);
    reinterpret_cast<ULONG (STDMETHODCALLTYPE*)(void*)>(pvt[2])(pad);
    if (!igp) { msm2::writeLog("WS_WGI_HOOK installed=0 reason=no_IGamepad"); return 0; }
    auto gvt = *reinterpret_cast<void***>(igp); void* readFn = gvt[8]; void* vibFn = gvt[7];
    reinterpret_cast<ULONG (STDMETHODCALLTYPE*)(void*)>(gvt[2])(igp);
    bool okR = MH_CreateHook(readFn, reinterpret_cast<void*>(&wgiReadDetour), reinterpret_cast<void**>(&wgiReadOrig)) == MH_OK && MH_EnableHook(readFn) == MH_OK;
    bool okV = MH_CreateHook(vibFn, reinterpret_cast<void*>(&wgiVibDetour), reinterpret_cast<void**>(&wgiVibOrig)) == MH_OK && MH_EnableHook(vibFn) == MH_OK;
    if (okR) { wgiReadTarget = readFn; }
    if (okV) { wgiVibTarget = vibFn; }
    msm2::writeLog("WS_WGI_HOOK installed_read=%u installed_vibration=%u gamepads=%u read_fn=0x%llx vib_fn=0x%llx pass_through=1", unsigned(okR), unsigned(okV), size,
      (unsigned long long)reinterpret_cast<std::uintptr_t>(readFn), (unsigned long long)reinterpret_cast<std::uintptr_t>(vibFn));
    return 0;
  }
  msm2::writeLog("WS_WGI_HOOK installed=0 reason=no_gamepad_in_180s");
  return 0;
}
void m8WgiHooks(std::uint64_t now) {
  static std::uint64_t lastLog = 0; static unsigned logs = 0;
  if (!killed.load() && GetModuleHandleW(L"Windows.Gaming.Input.dll") && !wgiStarted.exchange(true)) { if (HANDLE h = CreateThread(nullptr, 0, wgiSetup, nullptr, 0, nullptr)) CloseHandle(h); }
  if ((wgiReadTarget || wgiVibTarget) && now - lastLog >= 10000 && logs < 30) { lastLog = now; ++logs;
    msm2::writeLog("WS_WGI_STATUS reads=%llu a_presses=%llu vibration_calls=%llu hidden=%llu", (unsigned long long)wgiReads.load(), (unsigned long long)wgiPresses.load(), (unsigned long long)wgiVibs.load(), (unsigned long long)wgiHidden.load()); }
}
// M8i (2026-11-07): M8h could not hook WGI (our Gamepads list stayed empty for 180 s) and the WS jump still fired with
// XInput A hidden. HYPOTHESIS: the game reads the USB Xbox pad as a HID device (Raw Input and/or hid.dll parsing).
// Pass-through counting hooks on user32 GetRawInputData/GetRawInputBuffer (Raw Input types counted) and hid.dll
// HidP_*/HidD_* parsing/report functions; calls from the WS DLL are excluded. No value changed.
constexpr int kApiN = 9;
const char* const kApiMod[kApiN] = {"user32.dll", "user32.dll", "hid.dll", "hid.dll", "hid.dll", "hid.dll", "hid.dll", "hid.dll", "hid.dll"};
const char* const kApiName[kApiN] = {"GetRawInputData", "GetRawInputBuffer", "HidP_GetUsages", "HidP_GetUsagesEx", "HidP_GetData", "HidP_GetUsageValue", "HidP_GetScaledUsageValue", "HidD_GetInputReport", "HidP_GetButtonCaps"};
using Api8 = std::uintptr_t (WINAPI*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t);
Api8 apiOrig[kApiN]{}; void* apiTarget[kApiN]{}; std::atomic<std::uint64_t> apiCalls[kApiN]{}, rawType[3]{};
template <int K> std::uintptr_t WINAPI apiDetour(std::uintptr_t a, std::uintptr_t b, std::uintptr_t c, std::uintptr_t d, std::uintptr_t e, std::uintptr_t f, std::uintptr_t g, std::uintptr_t h) {
  // Generic forwarder: <= 8 integer/pointer arguments; unused stack slots are passed through untouched.
  bool outside = !fromSelf(__builtin_return_address(0));
  auto r = apiOrig[K](a, b, c, d, e, f, g, h);
  if (outside) { apiCalls[K].fetch_add(1, std::memory_order_relaxed);
    if (K == 0 && b == 0x10000003u && c && r != std::uintptr_t(UINT(-1))) { auto type = reinterpret_cast<const RAWINPUTHEADER*>(c)->dwType; if (type < 3) rawType[type].fetch_add(1, std::memory_order_relaxed); } }
  return r;
}
template <int K> void apiHookOne() {
  if (apiTarget[K]) return;
  HMODULE m = GetModuleHandleA(kApiMod[K]); if (!m) return;
  auto t = reinterpret_cast<void*>(GetProcAddress(m, kApiName[K])); if (!t) return;
  if (MH_CreateHook(t, reinterpret_cast<void*>(&apiDetour<K>), reinterpret_cast<void**>(&apiOrig[K])) == MH_OK && MH_EnableHook(t) == MH_OK) apiTarget[K] = t;
}
void m8ApiHooks(std::uint64_t now) {
  static std::uint64_t lastTry = 0, lastLog = 0; static unsigned logs = 0;
  if (killed.load()) return;
  if (now - lastTry > 2000) { lastTry = now; apiHookOne<0>(); apiHookOne<1>(); apiHookOne<2>(); apiHookOne<3>(); apiHookOne<4>(); apiHookOne<5>(); apiHookOne<6>(); apiHookOne<7>(); apiHookOne<8>(); }
  if (now - lastLog >= 10000 && logs < 30) { lastLog = now; ++logs;
    char line[700]; int len = std::snprintf(line, sizeof line, "WS_INPUT_API_STATUS raw_mouse=%llu raw_keyboard=%llu raw_hid=%llu", (unsigned long long)rawType[0].load(), (unsigned long long)rawType[1].load(), (unsigned long long)rawType[2].load());
    for (int k = 0; k < kApiN && len > 0 && len < int(sizeof line) - 60; ++k) len += std::snprintf(line + len, sizeof line - std::size_t(len), " %s=%s%llu", kApiName[k], apiTarget[k] ? "" : "unhooked:", (unsigned long long)apiCalls[k].load());
    msm2::writeLog("%s read_only=1", line); }
}
// M9a (2026-11-07, read-only): find the hero velocity vector in memory. M8j: the WR jump config caps the jump-off
// speed (~22 m/s, InSpeedMax), so a wall-normal charge launch and gravity toward the wall need the velocity itself.
// M9b/M9c REJECTED both level-1 matches ([hero+0xBA0]+0x7FC, [hero+0xAE8]+0x1E0) as motion sources.
// M9f: search two pointer levels (hero/Transform 0x2000 -> targets 0x1000 -> their pointers in the first 0x400 bytes,
// 0x800 each; <= 1500 regions, rebuilt every 10 s), then an automatic bounded probe: for each slot with hit ratio
// >= 0.8 (max 16, two trials each), during a fall with no WS for 2 s add +4 m/s to its y once and compare the
// change of the measured vertical velocity with the previous sample. A motion source shows ~+4 m/s.
// INI WALLSPRINT_VELOCITY_PROBE (default 0, shipped 1). F8 stops it.
struct VelStat { std::uint32_t hits{}; float ex[3]{}; std::uint8_t trials{}; float effect[2]{}; };
std::unordered_map<std::uint64_t, VelStat> velStats;
struct VelRegion { std::uintptr_t addr; std::uint32_t size; std::uint64_t key; };
std::vector<VelRegion> velRegions; std::uint64_t velBuilt{}, velLastLog{}, velSamples{}; unsigned velLogs{};
// M21o read-only diagnostic (log 20261128-192854): after a load the hero gravity block is known only after the first WR
// exit (`WS_SET_GRAVITY_HERO_ID`), so the first run into a wall after loading takes the vanilla WR (old WS, floating).
// When the block is identified, look once per hero for pointers to it (or to the object holding it, up to 0x800 before)
// from the hero, its Transform and its traversal machine, two levels deep, to find a fixed chain for an early lookup.
bool velReadable(std::uintptr_t p) {
  if (p < 0x10000 || p > 0x7FFFFFFFFFFFull || (p & 7)) return false;
  MEMORY_BASIC_INFORMATION m{}; return VirtualQuery(reinterpret_cast<void*>(p), &m, sizeof m) && m.State == MEM_COMMIT && m.Type == MEM_PRIVATE &&
    (m.Protect & 0xff) == PAGE_READWRITE && !(m.Protect & PAGE_GUARD) && reinterpret_cast<std::uintptr_t>(m.BaseAddress) + m.RegionSize >= p + 0x800;
}
// key: bit63 root, bits48-62 level-1 slot (0x7FFF = direct), bits32-47 level-2 slot + 1 (0 = none), bits0-31 field
std::uint64_t velKey(unsigned root, unsigned s1, unsigned s2p1, unsigned field) { return (std::uint64_t(root) << 63) | (std::uint64_t(s1 & 0x7FFF) << 48) | (std::uint64_t(s2p1 & 0xFFFF) << 32) | field; }
bool velRejected(std::uint64_t k) { return k == velKey(0, 0xBA0, 0, 0x7FC) || k == velKey(0, 0xAE8, 0, 0x1E0); }
void velBuild(const msm2::Snapshot& hero) {
  velRegions.clear();
  std::uintptr_t roots[2] = {hero.hero, hero.transform};
  static std::uintptr_t q[0x400], q2[0x80];
  for (unsigned r = 0; r < 2; ++r) { if (!roots[r] || !velReadable(roots[r])) continue;
    velRegions.push_back({roots[r], 0x2000, velKey(r, 0x7FFF, 0, 0)});
    if (!msm2::readMemory(roots[r], q, sizeof q)) continue;
    for (unsigned i = 0; i < 0x400 && velRegions.size() < 1500; ++i) { auto t = q[i];
      if (t == roots[0] || t == roots[1] || !velReadable(t)) continue;
      velRegions.push_back({t, 0x1000, velKey(r, i * 8, 0, 0)});
      if (!msm2::readMemory(t, q2, sizeof q2)) continue;
      for (unsigned j = 0; j < 0x80 && velRegions.size() < 1500; ++j) { auto u = q2[j];
        if (u == t || u == roots[0] || u == roots[1] || !velReadable(u)) continue;
        velRegions.push_back({u, 0x800, velKey(r, i * 8, j * 8 + 1, 0)}); } } }
}
std::uintptr_t velResolve(const msm2::Snapshot& hero, std::uint64_t key) {
  unsigned root = unsigned(key >> 63), s1 = unsigned((key >> 48) & 0x7FFF), s2 = unsigned((key >> 32) & 0xFFFF), field = unsigned(key & 0xFFFFFFFFu);
  std::uintptr_t p = root ? hero.transform : hero.hero; if (!p) return 0;
  if (s1 != 0x7FFF) { std::uintptr_t t = 0; if (!msm2::readMemory(p + s1, &t, 8) || !velReadable(t)) return 0; p = t;
    if (s2) { std::uintptr_t u = 0; if (!msm2::readMemory(p + (s2 - 1), &u, 8) || !velReadable(u)) return 0; p = u; } }
  return p + field;
}
struct VelProbe { std::uint64_t key{}; float vyBefore{}, accBefore{}; std::uint64_t ms{}; int armed{}; } vprobe; float velPrevVy{}; bool velPrevOk{}; std::uint64_t velProbeLast{};
unsigned velProbes{}; std::vector<std::uintptr_t> velTestedAddr;   // M9g: aliases (same object via other paths) skipped
void m9VelocitySearch(const msm2::Snapshot& hero, const ws::diag::Motion& motion, std::uint64_t now) {
  if (killed.load() || !hero.hero || !ws::drive::velocityProbe.load()) return;   // M10a: route closed, off unless probing
  if (!velBuilt || now - velBuilt > 10000) { velBuild(hero); velBuilt = now; }
  if (!motion.valid) { velPrevOk = false; return; }
  float vy = motion.velocity.y; float acc = velPrevOk ? vy - velPrevVy : 0.f; bool accOk = velPrevOk; velPrevVy = vy; velPrevOk = true;
  // probe evaluation: the sample after the write
  // M9g: evaluated over two samples after the write: effect = (vy2 - vy0) - 2 * acc_before (gravity trend removed)
  if (vprobe.armed == 1) vprobe.armed = 2;
  else if (vprobe.armed == 2) { vprobe.armed = 0; auto& st = velStats[vprobe.key];
    // M9h: +15 m/s push; a sample at |vy| < 0.5 after the write means a landing -> trial discarded (not counted).
    bool landed = std::fabs(vy) < 0.5f;
    float effect = (vy - vprobe.vyBefore) - 2.f * vprobe.accBefore;
    if (!landed) { if (st.trials < 2) st.effect[st.trials] = effect; ++st.trials; }
    msm2::writeLog("WS_VEL_PROBE key=0x%016llx trial=%u vy_before=%.2f vy_after2=%.2f acc_before=%.2f effect=%.2f expected=+15 landed_discarded=%u",
      (unsigned long long)vprobe.key, unsigned(st.trials), vprobe.vyBefore, vy, vprobe.accBefore, effect, unsigned(landed)); }
  // probe arming: falling, no WS for 2 s, steady gravity trend
  if (ws::drive::velocityProbe.load() && velSamples >= 300 && !vprobe.armed && now - velProbeLast > 600 && velProbes < 120 && accOk &&
      now - lastWsMs.load() > 2000 && vy < -5.f && acc < -1.f && acc > -6.f) {
    std::uint64_t best = 0; std::uint32_t bestHits = 0; std::uintptr_t a = 0;
    for (int pass = 0; pass < 8; ++pass) { best = 0; bestHits = 0;
      for (auto& kv : velStats) if (!velRejected(kv.first) && kv.second.trials < 2 && double(kv.second.hits) / double(velSamples) >= 0.8 && kv.second.hits > bestHits) { best = kv.first; bestHits = kv.second.hits; }
      if (!best) break;
      a = velResolve(hero, best);
      bool alias = false; for (auto t : velTestedAddr) alias |= t == a;
      auto& st0 = velStats[best];
      if (alias && st0.trials == 0) { st0.trials = 2; st0.effect[0] = st0.effect[1] = -77.f; best = 0; continue; }   // -77 = alias of a tested address
      break; }
    if (best) { float v[3];
      MEMORY_BASIC_INFORMATION mb{};
      if (a && VirtualQuery(reinterpret_cast<void*>(a), &mb, sizeof mb) && (mb.Protect & 0xff) == PAGE_READWRITE && msm2::readMemory(a, v, 12) &&
          std::fabs(v[1] - vy) < 0.25f * std::fabs(vy) + 1.f) {
        *reinterpret_cast<volatile float*>(a + 4) = v[1] + 15.f; ++velProbes; velProbeLast = now;
        if (velStats[best].trials == 0) velTestedAddr.push_back(a);
        vprobe = {best, vy, acc, now, 1}; }
      else { auto& st = velStats[best]; ++st.trials; st.effect[st.trials > 1 ? 1 : 0] = -99.f; } } }
  float sp = std::sqrt(ws::dot(motion.velocity, motion.velocity)); if (!std::isfinite(sp) || sp < 4.f || sp > 120.f) return;
  float tol = 0.25f * sp + 0.3f; ++velSamples;
  static unsigned char buf[0x2000];
  for (auto& rg : velRegions) {
    if (!msm2::readMemory(rg.addr, buf, rg.size)) continue;
    for (std::uint32_t o = 0; o + 12 <= rg.size; o += 4) {
      float v[3]; std::memcpy(v, buf + o, 12);
      float dx = v[0] - motion.velocity.x, dy = v[1] - motion.velocity.y, dz = v[2] - motion.velocity.z;
      if (!(dx * dx + dy * dy + dz * dz <= tol * tol)) continue;   // also rejects NaN
      auto& st = velStats[rg.key | o]; ++st.hits; st.ex[0] = v[0]; st.ex[1] = v[1]; st.ex[2] = v[2];
    }
  }
  if (now - velLastLog >= 30000 && velLogs < 20 && velSamples >= 20) { velLastLog = now; ++velLogs;
    std::vector<std::pair<std::uint64_t, VelStat>> top(velStats.begin(), velStats.end());
    std::sort(top.begin(), top.end(), [](auto& x, auto& y) { return x.second.hits > y.second.hits; });
    msm2::writeLog("WS_VEL_SEARCH samples=%llu regions=%zu candidates=%zu probes=%u read_only_except_probe=1", (unsigned long long)velSamples, velRegions.size(), velStats.size(), velProbes);
    for (std::size_t i = 0; i < top.size() && i < 16; ++i) { auto k = top[i].first; auto& st = top[i].second;
      msm2::writeLog("WS_VEL_CANDIDATE rank=%zu key=0x%016llx root=%s s1=0x%x s2=0x%x field=0x%x hits=%u ratio=%.2f trials=%u effect=%.2f/%.2f rejected=%u last=%.2f,%.2f,%.2f",
        i + 1, (unsigned long long)k, (k >> 63) ? "transform" : "hero", unsigned((k >> 48) & 0x7FFF), unsigned((k >> 32) & 0xFFFF) ? unsigned((k >> 32) & 0xFFFF) - 1 : 0xFFFFu,
        unsigned(k & 0xFFFFFFFFu), st.hits, double(st.hits) / double(velSamples), unsigned(st.trials), st.effect[0], st.effect[1], unsigned(velRejected(k)), st.ex[0], st.ex[1], st.ex[2]); } }
}
// M10a (2026-11-07, read-only): gravity owner discovery. Static evidence (analysis/MOTION_GRAVITY_OWNER_CONTRACT_20261031.md):
// GravityOrientationOwner calls SetGravityVector with RCX = load64(load64(entry RCX + 0xF0) + 0xF8) + 0x5F4; the setter
// writes RCX+12..23 and +24..35 (and scalars at +0/+4/+8). The owner type is UNKNOWN, so this chain is evaluated from
// the hero actor, its Transform and every heap object they point to (first 0x2000 bytes); the 9 floats at the end of
// each complete chain are logged when one of the vectors looks like gravity (|v| ~1 or 5-60, pointing down).
unsigned gvLogs{}; std::uint64_t gvLast{}; std::vector<std::uintptr_t> gvSeen;
// M10b: also up-pointing vectors (an "orientation" may store up), and every complete chain is logged once.
bool gvVec(const float* v) { float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (!std::isfinite(l)) return false;
  return ((l > 0.95f && l < 1.05f) || (l > 5.f && l < 60.f)) && std::fabs(v[1]) > 0.9f * l; }
[[maybe_unused]] void m10GravityChain(const msm2::Snapshot& hero, std::uint64_t now) {   // M10c-r2: no longer called (worker load)
  if (killed.load() || !hero.hero || gvLogs >= 60 || now - gvLast < 5000) { return; }
  gvLast = now;
  std::vector<std::pair<std::uintptr_t, unsigned>> bases; bases.push_back({hero.hero, 0xFFFFu}); bases.push_back({hero.transform, 0xFFFEu});
  static std::uintptr_t q[0x400];
  for (int r = 0; r < 2; ++r) { auto root = r ? hero.transform : hero.hero; if (!root || !msm2::readMemory(root, q, sizeof q)) continue;
    for (unsigned i = 0; i < 0x400; ++i) if (velReadable(q[i])) bases.push_back({q[i], (unsigned(r) << 15) | (i * 8)}); }
  unsigned chains = 0, hits = 0;
  for (auto& b : bases) {
    std::uintptr_t p1 = 0, p2 = 0; if (!msm2::readMemory(b.first + 0xF0, &p1, 8) || !velReadable(p1)) continue;
    if (!msm2::readMemory(p1 + 0xF8, &p2, 8) || !velReadable(p2)) continue;
    auto g = p2 + 0x5F4; float f[9]; if (!msm2::readMemory(g, f, sizeof f)) { continue; }
    ++chains;
    bool like = gvVec(f + 3) || gvVec(f + 6) || gvVec(f); if (like) { ++hits; }
    bool seen = false; for (auto x : gvSeen) { seen |= x == g; }
    if (seen) { continue; }
    gvSeen.push_back(g);
    if (gvLogs++ < 60) msm2::writeLog("WS_GRAVITY_CHAIN like=%u base=%s0x%x g=0x%llx f=%.3f,%.3f,%.3f | %.3f,%.3f,%.3f | %.3f,%.3f,%.3f read_only=1",
      unsigned(like), b.second == 0xFFFFu ? "hero" : b.second == 0xFFFEu ? "transform" : (b.second >> 15) ? "transform_ptr@" : "hero_ptr@", (b.second >= 0xFFFEu) ? 0u : (b.second & 0x7FFF),
      (unsigned long long)g, f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8]);
  }
  static unsigned sum = 0; if (sum++ < 30) msm2::writeLog("WS_GRAVITY_CHAIN_STATUS bases=%zu complete_chains=%u gravity_like=%u read_only=1", bases.size(), chains, hits);
}
// M10c (2026-11-07): gravity block test. M10b found, for one hero instance, [Transform+0xA88] -> +0xF0 -> +0xF8 -> +0x5F4
// holding (0,-1,0 | 0,1,0 | 0,1,0): the SetGravityVector target layout (scalars/vector at +0, vectors at +12/+24).
// Discovery: same chain from the Transform, its level-1 targets (0x2000 bytes) and their level-2 targets (0x400 bytes),
// identity = exactly that vanilla pattern. Test (INI WALLSPRINT_WS_GRAVITY_TEST, default 0, shipped 1): when a WS jump
// starts, write (-n | n | n) with n = last WS wall normal (gravity toward the wall), re-write each tick for 1.5 s,
// then restore the vanilla pattern. Each tick logs whether the game kept the written values.
constexpr float kGravVanilla[9] = {0, -1, 0, 0, 1, 0, 0, 1, 0};
std::uintptr_t gbAddr{}; std::uint64_t gbStart{}, gbLastScan{}; bool gbActive{}; unsigned gbLogs{}, gbTests{};
bool gbIsVanilla(const float* f) { for (int i = 0; i < 9; ++i) if (std::fabs(f[i] - kGravVanilla[i]) > 1e-4f) return false; return true; }
bool gbChain(std::uintptr_t b, std::uintptr_t& g) { std::uintptr_t p1 = 0, p2 = 0;
  if (!msm2::readMemory(b + 0xF0, &p1, 8) || !velReadable(p1) || !msm2::readMemory(p1 + 0xF8, &p2, 8) || !velReadable(p2)) return false;
  g = p2 + 0x5F4; float f[9]; return msm2::readMemory(g, f, sizeof f) && gbIsVanilla(f); }
std::atomic<std::uintptr_t> gbHero{0}, gbTransform{0}, gbFound{0}; std::atomic<bool> gbThread{false};
bool velReadable(std::uintptr_t p);
// M21z read-only diagnostic: what changes in the hero actor (0x2000 bytes) and its traversal machine (0x1000 bytes) when
// the game ends its air state 0xB44F0A0. A = 0.25 s into the air, E = at the transition. Candidates: dwords that are 0
// in A and a small positive float in E (a "grounded" timer) or that flip 0 <-> 1 (a flag). After a face-jump landing the
// same offsets are logged 0.3 s into our hold (W). Street jumps give the reference set (logged up to 12 jumps).
namespace lc { std::atomic<std::uintptr_t> machine{0}; std::atomic<std::uint64_t> airMs{0}; std::atomic<bool> haveA{false};
  std::uint32_t a[0x800+0x400], e[0x800+0x400], pre[0x800+0x400]; std::atomic<bool> havePre{false}; std::uint64_t preMs{}; std::mutex mu; std::uint16_t cand[64]; unsigned nc=0; unsigned jumps=0;
  std::atomic<std::uint64_t> holdMs{0}, x000Ms{0}; }
bool lcSnap(std::uint32_t* out){ auto h=gbHero.load(); auto m=lc::machine.load(); if(!h||!m)return false;
  return msm2::readMemory(h,out,0x2000)&&msm2::readMemory(m,out+0x800,0x1000); }
void lcAirStart(std::uintptr_t machine){ lc::machine.store(machine); lc::haveA.store(false); lc::havePre.store(false); lc::airMs.store(GetTickCount64()); }
bool lcTimerLike(std::uint32_t x){ float f; std::memcpy(&f,&x,4); return std::isfinite(f)&&f>1e-4f&&f<3.f; }
void lcAirEnd(std::uintptr_t to){ if(!lc::haveA.load()||lc::jumps>=12)return; std::lock_guard<std::mutex> g(lc::mu);
  // M21z-r2 (log 20261129-002638): A vs the transition itself only showed effects of the landing (h+0x970 0xd->0xc,
  // m+0xcfc 0->1 at every street and face landing). The condition must already be true just BEFORE the transition: A vs
  // the last snapshot taken <= 20 ms before it. Face jumps (gbHoldA) are logged but do not replace the street set.
  bool face=gbHoldA.load(); if(!lc::havePre.load())return;
  std::memcpy(lc::e,lc::pre,sizeof lc::e);
  ++lc::jumps; unsigned n=0; char t[1200]; int len=0; std::uint16_t local[64]; unsigned keep=0;
  for(unsigned i=0;i<0xC00&&n<40;++i){ std::uint32_t A=lc::a[i],E=lc::e[i]; if(A==E)continue;
    bool timer=A==0&&lcTimerLike(E), flag=(A==0&&E==1)||(A==1&&E==0)||((A^E)==0x1u&&A<0x100&&E<0x100);
    if(!timer&&!flag)continue;
    if(keep<64)local[keep++]=std::uint16_t(i);
    ++n;
    float fe; std::memcpy(&fe,&E,4); if(len<int(sizeof t)-40)len+=std::snprintf(t+len,sizeof t-len,"%s%s+0x%x:%08x>%08x(%.3f)",len?";":"",i<0x800?"h":"m",(i<0x800?i:i-0x800)*4,A,E,fe); }
  if(!face){std::memcpy(lc::cand,local,sizeof local);lc::nc=keep;} lc::haveA.store(false);
  msm2::writeLog("WS_LAND_CHECK event=%s to=0x%llx air_ms=%llu pre_age_ms=%llu candidates=%u list=%s read_only=1",face ? "face_pre_air_end":"street_pre_air_end",(unsigned long long)to,(unsigned long long)(GetTickCount64()-lc::airMs.load()),(unsigned long long)(GetTickCount64()-lc::preMs),n,len?t:"none"); }
// M21af (VERIFIED-STATIC from the local Spider-Man2.exe, analysis/M21AF_JUMP_LANDING_STATIC_20261207.md): the state
// descriptors name 0xB44F0A0 "HeroStateJump", 0xB459DD0 "HeroStateJumpLandIdle" and 0xB44E0B0 "HeroStateFall". After
// 0.2 s in the jump state its update asks the HeroTransitionManager (vtable RVA 0x543AF10, slot 97 = 0x1115180) for the
// landing every frame. That call returns false unless TM+0x7D4 >= 0.04 and HeroFreeRunTargeting (vtable RVA 0x54371D0,
// = [[TM+0x658]+0x240]) holds a valid landing record (+0x5B71 != 0, point +0x5B40..+0x5B48, built from the entries
// counted at +0x3F28). Read-only: find TM, FRT and the jump state object by vtable from the hero/transform/machine
// pointers (two levels, own thread), then log them on every 20 ms tick of the air state (and one tick after).
std::uint64_t wrRequestRva(std::uintptr_t p);
namespace af { constexpr std::uint64_t kTm=0x543AF10, kFrt=0x54371D0, kJumpLocal=0x5453148, kJump=0x5452E08;
  std::atomic<std::uintptr_t> tm{0}, frt{0}, js{0}; std::atomic<bool> running{false}; std::atomic<unsigned> scans{0}; }
bool afPtr(std::uintptr_t p){ return p>=0x10000&&p<=0x7FFFFFFFFFFFull&&!(p&7); }
std::uint64_t afVt(std::uintptr_t p){ std::uintptr_t v=0; return afPtr(p)&&msm2::readMemory(p,&v,8)?wrRequestRva(v):0; }
DWORD WINAPI afScan(void*){
  std::uintptr_t roots[3]={gbHero.load(),gbTransform.load(),gHeroMachine.load()}; const char* names[3]={"hero","transform","machine"};
  static std::uintptr_t q1[0x400], q2[0x100]; unsigned reads=0; std::uintptr_t hit[3]{}; char where[3][48]{};
  auto take=[&](std::uintptr_t p,std::uint64_t vt,int r,unsigned o1,int o2){
    int k=vt==af::kTm?0:vt==af::kFrt?1:(vt==af::kJumpLocal||vt==af::kJump)?2:-1; if(k<0||hit[k])return; hit[k]=p;
    if(o2<0)std::snprintf(where[k],sizeof where[k],"%s+0x%x",names[r],o1); else std::snprintf(where[k],sizeof where[k],"%s+0x%x+0x%x",names[r],o1,unsigned(o2)); };
  for(int r=0;r<3&&!killed.load()&&!(hit[0]&&hit[1]&&hit[2]);++r){ if(!roots[r]||!msm2::readMemory(roots[r],q1,sizeof q1))continue;
    for(unsigned i=0;i<0x400&&!killed.load()&&!(hit[0]&&hit[1]&&hit[2]);++i){ auto v=q1[i]; if(!afPtr(v))continue; ++reads;
      take(v,afVt(v),r,i*8,-1); if(!msm2::readMemory(v,q2,sizeof q2))continue;
      for(unsigned j=0;j<0x100;++j){ auto u=q2[j]; if(!afPtr(u))continue; if((++reads&1023)==0)Sleep(1); take(u,afVt(u),r,i*8,int(j*8)); } } }
  // M21af-r2 (log 20261207-212239, VERIFIED-RUNTIME): the two-level scan found the jump state (hero+0x80+0x378) but no
  // TM/FRT. VERIFIED-STATIC: the jump update calls the transition manager as [state+0x110]; take it from there (vtable checked).
  if(!hit[0]&&hit[2]){ std::uintptr_t t=0; if(msm2::readMemory(hit[2]+0x110,&t,8)&&afVt(t)==af::kTm){ hit[0]=t; std::snprintf(where[0],sizeof where[0],"js+0x110"); } }
  std::uintptr_t viaTm=0, p1=0; if(hit[0]&&msm2::readMemory(hit[0]+0x658,&p1,8)&&afPtr(p1))msm2::readMemory(p1+0x240,&viaTm,8);
  if(!hit[1]&&afVt(viaTm)==af::kFrt){ hit[1]=viaTm; std::snprintf(where[1],sizeof where[1],"tm+0x658+0x240"); }
  af::tm.store(hit[0]); af::frt.store(hit[1]); af::js.store(hit[2]);
  msm2::writeLog("WS_LAND_TARGET event=scan n=%u tm=0x%llx@%s frt=0x%llx@%s js=0x%llx@%s js_vt=0x%llx frt_via_tm_match=%u reads=%u image_ok=%u read_only=1",
    af::scans.load(),(unsigned long long)hit[0],hit[0]?where[0]:"none",(unsigned long long)hit[1],hit[1]?where[1]:"none",(unsigned long long)hit[2],hit[2]?where[2]:"none",
    (unsigned long long)afVt(hit[2]),unsigned(viaTm&&viaTm==hit[1]),reads,unsigned(afVt(roots[2])!=0));
  af::running.store(false); return 0; }
DWORD WINAPI lcThread(void*){ for(;;){ Sleep(20); if(killed.load())return 0; auto now=GetTickCount64();
    auto am=lc::airMs.load(); if(am&&!lc::haveA.load()&&now-am>=250&&now-am<400&&gHeroClassStateRva.load()==0xB44F0A0){ std::lock_guard<std::mutex> g(lc::mu); if(lcSnap(lc::a))lc::haveA.store(true); }
    if(am&&lc::haveA.load()&&now-am>=300&&gHeroClassStateRva.load()==0xB44F0A0){ std::lock_guard<std::mutex> g(lc::mu); if(gHeroClassStateRva.load()==0xB44F0A0&&lcSnap(lc::pre)){lc::havePre.store(true);lc::preMs=GetTickCount64();} }
    // M21z-r3 (log 20261129-003829): the only pre-transition candidate is h+0x970 (0xd in the air -> 0xc <= 16 ms before
    // every street landing), but on the face it is already 0xc 0.3 s into our hold and the game lands ~0.2 s later
    // (face air 1.09-1.11 s vs street 0.72-0.74 s). Log every change of h+0x960..+0x97f with the time since air start.
    { static std::uint32_t last[8]{}; static bool init=false; auto h=gbHero.load(); std::uint32_t cur[8];
      if(h&&msm2::readMemory(h+0x960,cur,sizeof cur)){ static unsigned logs=0;
        if(init&&std::memcmp(cur,last,sizeof cur)!=0&&logs<300){++logs;
          msm2::writeLog("WS_LAND_CHECK event=h960 since_air_ms=%lld state=0x%llx hold=%u words=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x read_only=1",
            am?(long long)(now-am):-1LL,(unsigned long long)gHeroClassStateRva.load(),unsigned(gbHoldA.load()),cur[0],cur[1],cur[2],cur[3],cur[4],cur[5],cur[6],cur[7]);}
        std::memcpy(last,cur,sizeof cur);init=true;} }
    // M21z-r8 (log 20261129-010601, VERIFIED-STATIC from the captured air-state vtable): air-state methods read the component
    // X = load64(load64(state+0xF0)+0xF8) - the object whose +0x5F4 is the hero gravity block - at X+0x460 (byte, contact
    // flag), X+0x440/+0x444 (floats, compared with thresholds before a landing effect call with X+0x424) and X+0x2BC+0x188/
    // +0x1A4. Log X+0x420..+0x47F on every change (words that are positions excluded by range), with air time and state.
    // M21ad (log 20261129-014346): the face air end is spot-dependent (same spot +-10 ms, spots 77-741 ms after our landing,
    // 26 spots in 13 logs) and the component holds a ground probe along our gravity (X+0x190/+0x19C starts 0.9/1.3 m off the
    // face, X+0x1B4/+0x1C0 hits on the face) whose origin drifts world-down from the hero (X+0x2C0 = -0.10 at hold +60 ms,
    // -0.21 at +400 ms). Log every changed word of X+0x000..+0x5EF (except the per-frame X+0x44C/+0x450/+0x454) on each
    // 20 ms tick of the game's air state and one tick after it, street jumps included; the first tick lists all non-zero words.
    { auto g=gbFound.load(); static std::uint32_t lw[0x17C]; static bool li=false, wasAir=false; static std::uint64_t base=0; static unsigned xl=0;
      std::uint32_t cw[0x17C]; bool air=gHeroClassStateRva.load()==0xB44F0A0;
      if(g>0x5F4&&am&&(air||wasAir)&&msm2::readMemory(g-0x5F4,cw,sizeof cw)){
        if(base!=am){ base=am; li=false; }
        static char t[3900]; int len=0; unsigned nchg=0;
        for(int i=0;i<0x17C;++i){ int o=i*4; if(o==0x44C||o==0x450||o==0x454)continue;
          if(li ? cw[i]==lw[i] : cw[i]==0)continue;
          if(len<int(sizeof t)-16){ len+=std::snprintf(t+len,sizeof t-len,"%s%03x:%08x",nchg?",":"",o,cw[i]); ++nchg; } }
        auto lm=lc::x000Ms.load(); long long landMs=(lm&&lm>=am)?(long long)(now-lm):-1LL;
        if(nchg&&xl<1500){ ++xl; msm2::writeLog("WS_LAND_CHECK event=xd since_air_ms=%lld since_land_ms=%lld air=%u base=%u n=%u w=%s read_only=1",
            (long long)(now-am),landMs,unsigned(air),unsigned(!li),nchg,t); }
        std::memcpy(lw,cw,sizeof cw); li=true; }
      wasAir=air; }
    // M21ae (log 20261129-015453): in every face hold X+0x2BC..+0x2C4 (copies at +0x2C8/+0x2D4) is a world-down vector that
    // grows linearly from -0.10 to -0.33 over ~0.7 s and drops to 0 at the air end, like a per-frame displacement of a fall
    // under world gravity, while our writes keep the hero still. The air end came early only at low spots (A-2, 0.9 m above
    // the sidewalk: 166-179 ms) and at the ~1.3 s timeout on high spots (A-1, A-3, most B). To find the game's own air
    // velocity, dump hero+0x0..0x1FFF and machine+0x0..0xFFF at 450, 650 and 990 ms after every air start (street jumps too).
    { static std::uint64_t doneAm[3]{}; static const unsigned at[3]={450,650,990}; static unsigned dl=0;
      for(int k=0;k<3;++k) if(am&&doneAm[k]!=am&&now>=am+at[k]&&now<am+at[k]+200){ doneAm[k]=am;
        static std::uint32_t sw[0xC00]; bool okh=false; { std::lock_guard<std::mutex> g(lc::mu); okh=lcSnap(sw); }
        if(okh&&dl<400){ auto lm=lc::x000Ms.load(); long long landMs=(lm&&lm>=am)?(long long)(now-lm):-1LL;
          for(int part=0;part<8&&dl<400;++part){ ++dl; static char t[400*9+1]; int len=0; int b=part*384, e=std::min(b+384,0xC00);
            for(int i=b;i<e;++i)len+=std::snprintf(t+len,sizeof t-len,"%s%08x",i>b?",":"",sw[i]);
            msm2::writeLog("WS_LAND_CHECK event=hm since_air_ms=%lld since_land_ms=%lld state=0x%llx part=%d first=%s+0x%x words=%s read_only=1",
              (long long)(now-am),landMs,(unsigned long long)gHeroClassStateRva.load(),part,b<0x800?"h":"m",(b<0x800?b:b-0x800)*4,t); } } } }
    // M21af: landing target of the jump state (see afScan). Scan at an air start until TM and FRT are found (<= 4 scans);
    // a pointer whose vtable no longer matches is dropped. Every tick of the air state (+1 tick): FRT found/valid bytes,
    // record point, entry count, TM+0x7D4 and TM+0x710..+0x718 (hero position, HYPOTHESIS), jump state +0x24C/+0x25C
    // (floats compared with 0 / -2.0 in the update, meaning UNKNOWN), +0x354 (sub-state) and the bytes +0x36D..+0x36F.
    { static std::uint64_t scanAm=0; static bool wasAirT=false; static unsigned tl=0; bool air=gHeroClassStateRva.load()==0xB44F0A0;
      if(af::tm.load()&&afVt(af::tm.load())!=af::kTm)af::tm.store(0);
      if(af::frt.load()&&afVt(af::frt.load())!=af::kFrt)af::frt.store(0);
      if(af::js.load()){ auto v=afVt(af::js.load()); if(v!=af::kJumpLocal&&v!=af::kJump)af::js.store(0); }
      // M21af-r3 (log 20261207-213651): the jump state object changes between jumps (reads failed from the 2nd jump on).
      // Re-take it every tick from the path the scan found (hero+0x80 -> +0x378), vtable-checked.
      if(air&&!af::js.load()){ std::uintptr_t p=0, s=0; auto h=gbHero.load();
        if(h&&msm2::readMemory(h+0x80,&p,8)&&afPtr(p)&&msm2::readMemory(p+0x378,&s,8)){ auto v=afVt(s); if(v==af::kJumpLocal||v==af::kJump)af::js.store(s); } }
      if(air&&am&&scanAm!=am&&(!af::tm.load()||!af::frt.load())&&af::scans.load()<4&&!af::running.exchange(true)){ scanAm=am; af::scans.fetch_add(1);
        HANDLE th=CreateThread(nullptr,0,&afScan,nullptr,0,nullptr); if(th)CloseHandle(th); else af::running.store(false); }
      if(am&&(air||wasAirT)&&tl<1500&&(af::tm.load()||af::frt.load())){ ++tl;
        std::uint8_t fb[2]{}; float pt[3]{}, tp[3]{}, t7d4=-1.f, j24c=-99.f, j25c=-99.f; std::uint32_t cnt=0, sub=0xFFFFFFFFu; std::uint8_t jb[3]{};
        auto f=af::frt.load(), t=af::tm.load(), j=af::js.load();
        bool okf=f&&msm2::readMemory(f+0x5B70,fb,2)&&msm2::readMemory(f+0x5B40,pt,12)&&msm2::readMemory(f+0x3F28,&cnt,4);
        bool okt=t&&msm2::readMemory(t+0x7D4,&t7d4,4)&&msm2::readMemory(t+0x710,tp,12);
        bool okj=j&&msm2::readMemory(j+0x24C,&j24c,4)&&msm2::readMemory(j+0x25C,&j25c,4)&&msm2::readMemory(j+0x354,&sub,4)&&msm2::readMemory(j+0x36D,jb,3);
        // M21af-r3: the jump update also reads the mover [[state+0x128]+0xF8] +0x461 (byte) and +0x448 (float, < 2.2).
        std::uintptr_t m1=0, mv=0; float m448=-99.f; std::uint8_t m461=0xFF;
        bool okm=j&&msm2::readMemory(j+0x128,&m1,8)&&afPtr(m1)&&msm2::readMemory(m1+0xF8,&mv,8)&&afPtr(mv)&&msm2::readMemory(mv+0x448,&m448,4)&&msm2::readMemory(mv+0x461,&m461,1);
        // M21af-r4 (VERIFIED-STATIC): TM slot 148 (+0x4A0, also called by the jump update) takes its target from
        // G = [[TM+0x658]+0x258]: record G+0x14458, valid byte G+0x1446D (refreshed when G+0x1446E is set), point G+0x14460..68,
        // byte rec+0x19 = G+0x14471. r3 showed ground jumps landing with TM+0x7D4 = 0 and FRT invalid, so this is the candidate.
        std::uintptr_t g1=0, gg=0; std::uint8_t gb[0x1A]{}; float gp[3]{};
        bool okg=t&&msm2::readMemory(t+0x658,&g1,8)&&afPtr(g1)&&msm2::readMemory(g1+0x258,&gg,8)&&afPtr(gg)&&msm2::readMemory(gg+0x14458,gb,sizeof gb)&&msm2::readMemory(gg+0x14460,gp,12);
        auto lm=lc::x000Ms.load(); long long landMs=(lm&&lm>=am)?(long long)(now-lm):-1LL;
        msm2::writeLog("WS_LAND_TARGET since_air_ms=%lld since_land_ms=%lld air=%u hold=%u state=0x%llx frt=%u found=%u valid=%u pt=%.2f,%.2f,%.2f n=%u tm=%u t7d4=%.3f tm_pos=%.2f,%.2f,%.2f js=%u j24c=%.3f j25c=%.3f sub=%u jb=%02x%02x%02x mv=%u m448=%.3f m461=%u g=%u gv=%u gd=%u g19=%u gpt=%.2f,%.2f,%.2f read_only=1",
          (long long)(now-am),landMs,unsigned(air),unsigned(gbHoldA.load()),(unsigned long long)gHeroClassStateRva.load(),unsigned(okf),unsigned(fb[0]),unsigned(fb[1]),pt[0],pt[1],pt[2],cnt,
          unsigned(okt),t7d4,tp[0],tp[1],tp[2],unsigned(okj),j24c,j25c,sub,jb[0],jb[1],jb[2],unsigned(okm),m448,unsigned(m461),
          unsigned(okg),unsigned(gb[0x15]),unsigned(gb[0x16]),unsigned(gb[0x19]),gp[0],gp[1],gp[2]);
        // The landing transition (TM slot 96, 0x1115320) reads the record point and the bytes rec+0x44..+0x46: dump the
        // whole 0x50-byte record when it becomes valid (<= 40), as the layout reference for a later face-landing record.
        static bool lastValid=false; bool v=okf&&fb[1]; static unsigned rl=0; std::uint32_t rw[20];
        if(v&&!lastValid&&rl<40&&msm2::readMemory(f+0x5B30,rw,sizeof rw)){ ++rl; char t[20*9+1]; int len=0;
          for(int i=0;i<20;++i)len+=std::snprintf(t+len,sizeof t-len,"%s%08x",i?",":"",rw[i]);
          msm2::writeLog("WS_LAND_TARGET event=record since_air_ms=%lld hold=%u words=%s read_only=1",(long long)(now-am),unsigned(gbHoldA.load()),t); }
        lastValid=v; }
      wasAirT=air; }
    // M21ac (log 20261129-013518): in running-up jumps X+0x438 was 0 (our writes held) in 3 of 5 and the game still stayed
    // airborne 721-734 ms, so another condition blocks B. Capture the whole component X+0x000..+0x5EF at hold +60 ms
    // (standing vs running jumps are compared offline), once per hold.
    { auto hs=lc::x000Ms.load(); static std::uint64_t done60=0, done400=0; auto g=gbFound.load(); unsigned at=0;
      if(hs&&g>0x5F4&&done60!=hs&&now>=hs+60){ done60=hs; at=60; }
      else if(hs&&g>0x5F4&&done400!=hs&&now>=hs+400&&now<hs+800&&gHeroClassStateRva.load()==0xB44F0A0){ done400=hs; at=400; }
      if(at){ static unsigned dl=0; if(dl++<32){ static std::uint32_t xw[0x17C];
          if(msm2::readMemory(g-0x5F4,xw,sizeof xw)){ static char t[0x17C*9+1]; int len=0; for(int i=0;i<0x17C;++i)len+=std::snprintf(t+len,sizeof t-len,"%s%08x",i?",":"",xw[i]);
            msm2::writeLog("WS_LAND_CHECK event=x000 hold_ms=%u state=0x%llx stick=%.2f,%.2f words=%s read_only=1",at,(unsigned long long)gHeroClassStateRva.load(),wgiLx.load(),wgiLy.load(),t);} } } }
    auto hm=lc::holdMs.load(); if(hm&&now-hm>=300){ lc::holdMs.store(0); std::lock_guard<std::mutex> g(lc::mu); static std::uint32_t w[0xC00]; static unsigned wl=0;
      if(wl<30&&lc::nc&&lcSnap(w)){ ++wl; char t[900]; int len=0; for(unsigned k=0;k<lc::nc;++k){ unsigned i=lc::cand[k]; float f; std::memcpy(&f,&w[i],4);
          if(len<int(sizeof t)-40)len+=std::snprintf(t+len,sizeof t-len,"%s%s+0x%x:%08x(%.3f)",len?";":"",i<0x800?"h":"m",(i<0x800?i:i-0x800)*4,w[i],f); }
        msm2::writeLog("WS_LAND_CHECK event=face_hold_0.3s state=0x%llx values=%s read_only=1",(unsigned long long)gHeroClassStateRva.load(),t); } } } }
DWORD WINAPI gbChainFind(void* arg) {
  std::uintptr_t block = reinterpret_cast<std::uintptr_t>(arg);
  std::uintptr_t roots[3] = {gbHero.load(), gbTransform.load(), gHeroMachine.load()}; const char* names[3] = {"hero", "transform", "machine"};
  static std::uintptr_t q1[0x400], q2[0x100]; unsigned hits = 0, reads = 0;
  for (int r = 0; r < 3 && hits < 30 && !killed.load(); ++r) { if (!roots[r] || !msm2::readMemory(roots[r], q1, sizeof q1)) continue;
    for (unsigned i = 0; i < 0x400 && hits < 30; ++i) {
      auto v = q1[i];
      if (v <= block && block - v <= 0x800) { ++hits; msm2::writeLog("WS_GRAVITY_CHAIN root=%s off1=0x%x delta=0x%llx level=1 read_only=1", names[r], i * 8, (unsigned long long)(block - v)); continue; }
      if (!velReadable(v)) continue;
      if ((++reads & 63) == 0) Sleep(1);
      if (!msm2::readMemory(v, q2, sizeof q2)) continue;
      for (unsigned j = 0; j < 0x100 && hits < 30; ++j) { auto u = q2[j];
        if (u <= block && block - u <= 0x800) { ++hits; msm2::writeLog("WS_GRAVITY_CHAIN root=%s off1=0x%x off2=0x%x delta=0x%llx level=2 read_only=1", names[r], i * 8, j * 8, (unsigned long long)(block - u)); } } } }
  msm2::writeLog("WS_GRAVITY_CHAIN event=done block=0x%llx hits=%u reads=%u roots=0x%llx,0x%llx,0x%llx read_only=1", (unsigned long long)block, hits, reads,
    (unsigned long long)roots[0], (unsigned long long)roots[1], (unsigned long long)roots[2]);
  return 0;
}
// M10e (2026-11-07): observe the game's SetGravityVector (RVA 0x35132A0, no .pdata; accepted 79-byte identity
// sha256 7aaa6fef...31aa, analysis/MOTION_GRAVITY_OWNER_RESOLUTION_20261031.md). Pass-through: the original runs first
// with untouched registers; afterwards RCX (the gravity block) and the 9 floats it now holds are recorded. Distinct
// blocks are logged (<= 24); if the chain search finds nothing, a single vanilla block seen here is used for the test.
constexpr std::uintptr_t kSetGravityRva = 0x35132A0;
constexpr char kSetGravitySha[] = "7aaa6fefc1776035cffb9c3f291ac59c892444826dbd8b191092d71a910631aa";
using SetGravFn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t);
SetGravFn sgOrig{}; void* sgTarget{}; std::atomic<std::uint64_t> sgCalls{0}; std::atomic<unsigned> sgDistinct{0}; std::atomic<std::uintptr_t> sgLast{0};
std::uintptr_t sgSeen[24]{};
// M10j: per-block call counts, and input substitution: while active, calls for the hero's block get the wall normal
// as the up input instead of the game's (0,1,0). Integer copies only before the original call (no xmm use).
std::atomic<std::uint64_t> sgCount[24]{}; std::atomic<std::uintptr_t> sgSubBlock{0}; std::atomic<bool> sgSubActive{false};
std::atomic<std::uint32_t> sgSubBits[3]{}; std::atomic<std::uint64_t> sgSubCalls{0}; std::atomic<std::uintptr_t> sgHeroBlock{0}, sgHeroByUp{0}; std::atomic<bool> sgAirPhase{false}, sgLocked{false}, sgGameLanded{false}; std::atomic<float> sgLastVy{0}; std::atomic<unsigned> sgHeroLogs{0}, sgOtherLogs{0};
// M10q (owner, log 20261108-005204, videos A/B): the gravity block only turns the body; the fall still follows world y
// (31-35 m/s^2 measured), so the hero never fell toward the wall. Real wall gravity: on the game thread (this detour,
// hero block, air phase) the hero position is corrected each frame through the game's own Transform::SetPosition
// (public template AOB, unique match + pdata function begin required): the game's vertical displacement is replaced by
// the launch vertical speed, and gravity G along -up (the substituted up, also during the blend) is integrated.
// The plane of the wall left is never crossed (d >= 0); touching it again ends the hold (unlocked) or holds the hero
// there (L3 lock). Caps: |v| <= 30 m/s, 1500 frames per hold, F8 stops.
constexpr float kGfG = 33.f;
using SetPosFn = void (*)(void*, float*);
std::atomic<SetPosFn> spFn{nullptr}; std::atomic<std::uintptr_t> gfTransform{0};
extern "C" bool ws_guarded_call(void (*callback)(void*), void* context);
// M10r: M10q's SetPosition was refused (unique match at RVA 0x49CE582 but no pdata begin: a leaf function has no unwind
// entry). Now: leaf accepted when the byte before is int3/ret/nop; the first call per session is SEH-guarded and must
// read back the written position, otherwise (or when not admitted) the position is written directly at Transform+0x30.
std::atomic<int> gfMode{0};   // 0 unknown, 1 SetPosition verified, 2 direct store
struct SpCall { SetPosFn fn; void* tr; float* q; };
void spCallCb(void* c) { auto* k = static_cast<SpCall*>(c); k->fn(k->tr, k->q); }
struct DirectStore { std::uintptr_t a; const float* q; };
void directStoreCb(void* c) { auto* k = static_cast<DirectStore*>(c); auto* f = reinterpret_cast<volatile float*>(k->a); f[0] = k->q[0]; f[1] = k->q[1]; f[2] = k->q[2]; }
bool gfWritePos(std::uintptr_t tr, float* q) {
  auto fn = spFn.load(std::memory_order_relaxed); int mode = gfMode.load(std::memory_order_relaxed);
  if (fn && mode != 2) { SpCall c{fn, reinterpret_cast<void*>(tr), q}; bool ok = ws_guarded_call(spCallCb, &c);
    if (mode == 1 && ok) return true;
    float b[3]{}; bool rb = ok && msm2::readMemory(tr + 0x30, b, 12) && std::fabs(b[0] - q[0]) < 1e-3f && std::fabs(b[1] - q[1]) < 1e-3f && std::fabs(b[2] - q[2]) < 1e-3f;
    gfMode.store(rb ? 1 : 2);
    msm2::writeLog("WS_GRAVITY_FORCE_ROUTE set_position_call_ok=%u readback_ok=%u route=%s", unsigned(ok), unsigned(rb), rb ? "set_position" : "direct_store");
    if (rb) return true; }
  if (gfMode.load() != 2) { gfMode.store(2); msm2::writeLog("WS_GRAVITY_FORCE_ROUTE route=direct_store reason=set_position_not_admitted"); }
  MEMORY_BASIC_INFORMATION mb{}; if (!VirtualQuery(reinterpret_cast<void*>(tr + 0x30), &mb, sizeof mb) || (mb.Protect & 0xff) != PAGE_READWRITE) return false;
  DirectStore d{tr + 0x30, q}; return ws_guarded_call(directStoreCb, &d);
}
std::atomic<bool> gfOn{false}, gfContact{false}; std::atomic<unsigned> gfGen{0}, gfContactGen{0};
std::atomic<float> gfP0[3]{}, gfN0[3]{}, gfVy0{0}, gfStandoff{-1.f};
std::atomic<bool> gfPlaneFromWall{false};
std::atomic<std::uint64_t> gfFrames{0}, gfWrites{0}, gfReadFails{0}, gfClamps{0};
std::atomic<float> gfDyGameSum{0}; std::atomic<unsigned> gfSampleLogs{0}, gfMoveLogs{0}, gfFaceJumpLogs{0}; std::atomic<std::uint64_t> gfPinDrops{0}, gfFaceJumps{0}, gfSkippedStores{0};
// M10q: seamless return. While blending, the up for the next call is computed per call (smoothstep over 2 s).
std::atomic<std::int64_t> sbBlendQpc{0}; std::atomic<float> sbN[3]{};
std::int64_t qpcNow() { LARGE_INTEGER q; QueryPerformanceCounter(&q); return q.QuadPart; }
double qpcSec(std::int64_t d) { static std::int64_t f = 0; if (!f) { LARGE_INTEGER q; QueryPerformanceFrequency(&q); f = q.QuadPart; } return double(d) / double(f); }
void sbBlendStep() {
  auto b = sbBlendQpc.load(std::memory_order_relaxed); if (!b) return;
  float t = float(qpcSec(qpcNow() - b) / 1.0); if (t > 1.f) t = 1.f; if (t < 0.f) t = 0.f; float s = t * t * (3.f - 2.f * t);
  float up[3] = {sbN[0].load() * (1 - s), sbN[1].load() * (1 - s) + s, sbN[2].load() * (1 - s)};
  float l = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]); if (!(l > 1e-3f)) return;
  for (int i = 0; i < 3; ++i) { up[i] /= l; std::uint32_t bits; std::memcpy(&bits, &up[i], 4); sgSubBits[i].store(bits, std::memory_order_relaxed); }
}
// M21gm (owner video 2026-12-11 14-19-21, run 20261211-141102 05:17:18.1 / 22.9, VERIFIED-RUNTIME): the up turn of a wrap or
// entry ran on the 100 ms worker tick with GetTickCount64, so a 0.25 s turn had 3 steps (blend_ms=328 in every wrap) while
// the pivot position followed the QPC clock. The up is now computed per gravity-setter call from one QPC start time, with
// the same eased fraction the pivot position uses; the direction is a great-circle turn (even rate, also above 90 deg).
constexpr double kGeTurnSec = 0.25;
std::atomic<std::int64_t> geTurnQpc{0}; std::atomic<float> geTurnFrom[3]{}, geTurnTo[3]{};
float geTurnT(std::int64_t q0) { float t = float(qpcSec(qpcNow() - q0) / kGeTurnSec); return t < 0.f ? 0.f : t > 1.f ? 1.f : t; }
void gbWrite(const float* v);
void geTurnDir(const float* a, const float* b, float s, float* out) {
  float c = a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; c = std::fmax(-1.f, std::fmin(1.f, c));
  const float th = std::acos(c), sn = std::sin(th); float wa = 1.f - s, wb = s;
  if (sn > 0.02f) { wa = std::sin((1.f - s) * th) / sn; wb = std::sin(s * th) / sn; }
  for (int i = 0; i < 3; ++i) out[i] = a[i] * wa + b[i] * wb;
}
void geTurnStep() {
  const auto q0 = geTurnQpc.load(std::memory_order_acquire); if (!q0) return;
  const float t = geTurnT(q0), s = t * t * (3.f - 2.f * t); float a[3], b[3], up[3];
  for (int i = 0; i < 3; ++i) { a[i] = geTurnFrom[i].load(std::memory_order_relaxed); b[i] = geTurnTo[i].load(std::memory_order_relaxed); }
  geTurnDir(a, b, s, up); const float l = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]); if (!(l > 1e-3f)) return;
  for (int i = 0; i < 3; ++i) { up[i] /= l; std::uint32_t bits; std::memcpy(&bits, &up[i], 4); sgSubBits[i].store(bits, std::memory_order_relaxed); }
}
// M21go (run 20261211-144433 05:47:55.2, WS_WRAP_TRACE, VERIFIED-RUNTIME): the hero up turned 4.8 / 3.4 / 9.1 / 4.8 / 5.5 /
// 11.4 deg per frame although the pivot position was even: the gravity setter (M21gm) is not called for the hero in the
// turn, so the block only got the worker's values (its own ~10 ms clock, beating with the 15 ms frames). The first hero
// SetPosition call of each frame now writes the turn's up into the block; the worker writes only when none came for 50 ms.
std::atomic<std::int64_t> geTurnGameQpc{0};
void geTurnFrame() noexcept {
  if (!geTurnQpc.load(std::memory_order_acquire)) return;
  const auto now = qpcNow(); if (qpcSec(now - geTurnGameQpc.load(std::memory_order_relaxed)) < 0.006) return;
  geTurnGameQpc.store(now, std::memory_order_relaxed); geTurnStep();
  float u[3]; for (int i = 0; i < 3; ++i) { const std::uint32_t b = sgSubBits[i].load(std::memory_order_relaxed); std::memcpy(&u[i], &b, 4); }
  const float want[9] = {-u[0], -u[1], -u[2], u[0], u[1], u[2], u[0], u[1], u[2]}; gbWrite(want);
}
// M21gp (same run 05:47:55.47-.73, VERIFIED-RUNTIME): the pivot ended 0.249 m outside the real wall (the game's ground height
// along the new gravity, X+0x440, read exactly that; rest position 0.249 m further in). The hero was unpinned for 0.2 s:
// the game's fall and the plane clamp moved him -0.13..+0.23 m to and fro per frame, then the settle pulled him in within
// 4 frames. After a side pivot with the ground 0.03-0.7 m away the hero and the hold plane now glide onto it together in
// 0.2 s (eased); motion in the face plane is unchanged and the M21bd settle takes the rest.
// M21gp-r2 (run 20261211-155241 06:54:13.755-14.95, VERIFIED-RUNTIME): an LB sprint wrap with no measured overshoot ended
// 0.868 m off the new wall; the 0.7 m limit left the hero there, he ran on in the air for 1 s, the fall request became a
// false corner and WS was cancelled. The glide now takes up to 1.5 m (the wall-seen limit), 0.2 s up to 0.35 m, then
// longer with the distance (0.5 s at most). probeFace measures from the capsule (0.86 m above the feet): limit 2.4 m.
double ggSec = 0.2;
// M21hc (run 20261211-163345 07:50:35.06-35.50, camera sampled outside the game, VERIFIED-RUNTIME): a 35 deg walk re-pin onto a
// billboard ended with the game's ground 0.481 m further in (flag 2) while the hold plane stayed at the re-pin point: the
// game's fall and the plane worked against each other, the hero sank and came back twice by 0.15-0.2 m (2.9 deg per frame
// on the screen). The M21gp glide now also runs after a face transfer without a pivot; the follow point's offset from the
// hero fades out with it.
std::atomic<std::int64_t> ggCamQpc{0};
// M21hl (run 20261211-190311 10:05:00.26 and :01.69, VERIFIED-RUNTIME): in an LB sprint wrap (6.8 m/s) the hero moved 5-8 m/s until the
// pivot end, 3.4 m/s in the next two frames and 6.8 m/s 0.1 s later (2.4-2.7 deg per frame on the screen): the pivot ended with
// half of the run speed along the new face and the carry began there. Both use this share now (was 0.5).
constexpr float kCarryStart = 0.75f;
void carryStart(const float* p);
// M21gv (run 20261211-152700 06:28:46.3-06:30:38.4, VERIFIED-RUNTIME): after a wrap the M21bg walk measurement read the wall's
// relief (+-0.1-0.17 m over 1 m) as tilts of -5.9, 4.0, 8.8 and -4.7 deg; half of one was applied and stayed (n 0.996,0,-0.092
// on a wall n 1,0,0). The next 9 m run left the wall by 0.6 m, the fall request was taken as a corner in the middle of the
// wall and the hero turned into the building. The game's own probe (X+0x1C0 hit, 9 normals) held the real normal 8 of 9.
// probeFace: the normal shared by >= 5 of 9 probe hits, with the hit within 1.5 m of the capsule along it. `side` is the
// in-plane distance from the capsule to the hit (small: that wall is right under the feet).
bool probeFace(float* n, float* side) {
  float b[30], lc[3]; if (gbAddr <= 0x5F4 || !msm2::readMemory(gbAddr - 0x5F4 + 0x1C0, b, sizeof b) || !msm2::readMemory(gbAddr - 0x5F4 + 0x190, lc, sizeof lc)) return false;
  for (int k = 0; k < 5; ++k) { const float* m = b + 3 + 3 * k; const float l = std::hypot(m[0], m[1], m[2]); if (!(l > 0.98f && l < 1.02f)) continue;
    int c = 0; for (int j = 0; j < 9; ++j) { const float* o = b + 3 + 3 * j; if (m[0] * o[0] + m[1] * o[1] + m[2] * o[2] >= 0.996f) ++c; }
    if (c < 5) continue;
    const float d[3] = {lc[0] - b[0], lc[1] - b[1], lc[2] - b[2]}, h = (d[0] * m[0] + d[1] * m[1] + d[2] * m[2]) / l;
    const float r = std::hypot(d[0] - h * m[0] / l, d[1] - h * m[1] / l, d[2] - h * m[2] / l);
    if (!std::isfinite(h + r) || std::fabs(h) > 2.4f) return false;
    for (int i = 0; i < 3; ++i) n[i] = m[i] / l;
    if (side) *side = r;
    return true; }
  return false;
}
std::atomic<bool> geRefProbe{false};   // M21gv: the published normal is the probe's (exact), not a walk estimate
std::atomic<std::int64_t> ggQpc{0}; float ggA[3]{}, ggN[3]{}, ggH{}; unsigned ggCalls{};
void glideStart(const float* p, const float* n, float h) {
  for (int i = 0; i < 3; ++i) { ggA[i] = p[i]; ggN[i] = n[i]; } ggH = h; ggCalls = 0; ggSec = std::fmin(0.5, 0.2 * std::fmax(1.0, double(h) / 0.35)); ggQpc.store(qpcNow(), std::memory_order_release);
  msm2::writeLog("WS_FACE_EDGE_WRAP event=glide_start h=%.3f ms=%.0f p=%.3f,%.3f,%.3f", h, ggSec * 1000.0, p[0], p[1], p[2]);
}
// M12_WALK_MODEL_BEGIN: bounded circular fit; no camera data or game memory.
constexpr double kFacePi = 3.14159265358979323846;
bool faceBasis(const float* n, float* up, float* side) {
  double len = std::sqrt(double(n[0])*n[0]+double(n[1])*n[1]+double(n[2])*n[2]);
  if (!std::isfinite(len) || len < 0.9 || len > 1.1) return false;
  float unit[3]; for(int i=0;i<3;++i) unit[i]=float(n[i]/len);
  for(int i=0;i<3;++i) up[i]=(i==1 ? 1.f : 0.f)-unit[1]*unit[i];
  float ul=std::sqrt(up[0]*up[0]+up[1]*up[1]+up[2]*up[2]);
  if (!(ul>0.2f)) return false;
  for(int i=0;i<3;++i) up[i]/=ul;
  side[0]=unit[1]*up[2]-unit[2]*up[1]; side[1]=unit[2]*up[0]-unit[0]*up[2]; side[2]=unit[0]*up[1]-unit[1]*up[0];
  return true;
}
struct FaceWalkModel {
  struct Sample { double time{}, stick{}, walk{}; float speed{}; bool steady{}; } ring[64]{};
  unsigned next{}, used{}; int hand{1}; double theta{}, updated{}; bool valid{}, hasWalk{};
  double lastWalk{},previousStick{},previousStickTime{}; bool haveStick{}; unsigned fitSamples{},agreeing{}; bool fitSpan{}; float velocity[3]{};
  unsigned count(double now) const {
    unsigned total=0; for(unsigned i=0;i<used;++i) if(now>=ring[i].time && now-ring[i].time<=20.0) ++total;
    return total;
  }
  double age(double now) const { return hasWalk && now>=lastWalk ? now-lastWalk : -1.0; }
  bool fresh(double now) const { return valid && now>=updated && now-updated<20.0; }
  bool observe(double now, float sx, float sy, const float* step, double dt, const float* n) {
    float up[3],side[3];
    if (!std::isfinite(now) || !std::isfinite(sx) || !std::isfinite(sy) || sx*sx+sy*sy<=0.25f ||
        !std::isfinite(dt) || dt<0.002 || dt>0.1 || !faceBasis(n,up,side)) { haveStick=false; return false; }
    double angle=std::atan2(double(sx),double(sy));
    bool steady=haveStick && now>=previousStickTime && now-previousStickTime<=0.1 && std::fabs(std::remainder(angle-previousStick,2*kFacePi))<20*kFacePi/180;
    previousStick=angle;previousStickTime=now;haveStick=true;
    double u=0,s=0; for(int i=0;i<3;++i) {
      if (!std::isfinite(step[i])) return false;
      u+=double(step[i])*up[i]; s+=double(step[i])*side[i];
    }
    double speed=std::hypot(u,s)/dt;
    if (!std::isfinite(speed) || !std::isfinite(float(speed)) || speed<=1.0) return false;
    float measured[3]; for(int i=0;i<3;++i) { measured[i]=float((u*up[i]+s*side[i])/dt); if(!std::isfinite(measured[i])) return false; }
    ring[next]={now,angle,std::atan2(s,u),float(speed),steady}; next=(next+1)%64; if(used<64) ++used;
    hasWalk=true; lastWalk=now;
    for(int i=0;i<3;++i) velocity[i]=measured[i];
    double c[2]{},v[2]{}; unsigned total=0;
    for(unsigned i=0;i<used;++i) {
      const auto& a=ring[i]; if(!a.steady || now<a.time || now-a.time>20.0) continue;
      ++total;
      for(int h=0;h<2;++h) { double d=a.walk-(h==0 ? 1 : -1)*a.stick; c[h]+=std::cos(d); v[h]+=std::sin(d); }
    }
    int candidate=hand;
    if(total && std::fabs(std::hypot(c[0],v[0])-std::hypot(c[1],v[1]))>1e-6)
      candidate=std::hypot(c[0],v[0])>std::hypot(c[1],v[1]) ? 1 : -1;
    int index=candidate==1 ? 0 : 1;
    double center=std::atan2(v[index],c[index]);
    bool inlier[64]{}; agreeing=0;fitSamples=total;fitSpan=false;
    // Authored agreement tolerance: residual within20deg of candidate circular mean.
    for(unsigned i=0;i<used;++i) { const auto& a=ring[i];
      inlier[i]=a.steady && now>=a.time && now-a.time<=20.0 && std::fabs(std::remainder(a.walk-candidate*a.stick-center,2*kFacePi))<=20*kFacePi/180;
      if(inlier[i]) ++agreeing;
    }
    for(unsigned i=0;i<used;++i) if(inlier[i]) for(unsigned j=0;j<i;++j) if(inlier[j])
      if(std::fabs(std::remainder(ring[i].stick-ring[j].stick,2*kFacePi))>=kFacePi/3.0-1e-6) fitSpan=true;
    if(candidate!=hand && agreeing>=30 && agreeing*5>=total*4 && fitSpan) hand=candidate;
    double tc=0,ts=0;
    for(unsigned i=0;i<used;++i) { const auto& a=ring[i]; if(!a.steady || now<a.time || now-a.time>2.0) continue;
      double d=a.walk-hand*a.stick; tc+=std::cos(d); ts+=std::sin(d); }
    if(std::hypot(tc,ts)>1e-6) { theta=std::atan2(ts,tc); updated=now; valid=true; }
    return true;
  }
  bool direction(double now, float sx, float sy, const float* n, float* out) const {
    for(int i=0;i<3;++i) out[i]=0;
    float up[3],side[3];
    if(!fresh(now) || !std::isfinite(sx) || !std::isfinite(sy) || sx*sx+sy*sy<=0.04f || !faceBasis(n,up,side)) return false;
    double angle=hand*std::atan2(double(sx),double(sy))+theta;
    for(int i=0;i<3;++i) out[i]=float(std::cos(angle)*up[i]+std::sin(angle)*side[i]);
    return true;
  }
  float meanSpeed(double now) const {
    double sum=0; unsigned total=0;
    for(unsigned i=0;i<used;++i) if(now>=ring[i].time && now-ring[i].time<=0.3) { sum+=ring[i].speed; ++total; }
    return total ? float(sum/total) : 0.f;
  }
  const char* takeoff(double now, float sx, float sy, const float* n, float* out) const {
    const char* source="none";
    if(hasWalk && age(now)>=0 && age(now)<0.3) { for(int i=0;i<3;++i) out[i]=velocity[i]; source="walk"; }
    else if(direction(now,sx,sy,n,out)) source="model";
    else { for(int i=0;i<3;++i) out[i]=0; return source; }
    float length=std::hypot(out[0],out[1],out[2]);
    float speed=meanSpeed(now); if(!(speed>0.f)) speed=source[0]=='w' ? length : 5.f;
    if(std::hypot(sx,sy)>0.5f) speed=std::fmax(5.f,speed);
    // M21v (log 20261128-231300 14:15:12.081): a 24.4 m/s walk sample (a fall step) launched the face jump 16 m along
    // the face. The takeoff carries at most 15 m/s in the plane.
    speed=std::fmin(speed,15.f);
    for(int i=0;i<3;++i) out[i]*=speed/length;
    return source;
  }
};
// Only takeoff may replace this snapshot; every air-steer/zip in that jump uses it.
struct FaceAirMapping {
  int hand{1}; double theta{},takeoff{},pairAge{-1},pairSteady{}; bool valid{}; const char* mappingSource{"model"};
  void freeze(const FaceWalkModel& model,double now) { hand=model.hand;theta=model.theta;takeoff=now;valid=model.fresh(now);mappingSource="model";pairAge=-1;pairSteady=0; }
  bool direction(float sx,float sy,const float* n,float* out) const {
    for(int i=0;i<3;++i) out[i]=0;
    float up[3],side[3];
    if(!valid || !std::isfinite(sx) || !std::isfinite(sy) || sx*sx+sy*sy<=0.04f || !faceBasis(n,up,side)) return false;
    double angle=hand*std::atan2(double(sx),double(sy))+theta;
    for(int i=0;i<3;++i) out[i]=float(std::cos(angle)*up[i]+std::sin(angle)*side[i]);
    return true;
  }
};
struct FaceTakeoffHistory {
  int trustedHand{1},recentHand{1};double recentTheta{},recentTime{},recentSteady{};bool recentValid{};
  void track(const FaceWalkModel& model) { if(model.fitSamples && model.agreeing*5>=model.fitSamples*4) trustedHand=model.hand; }
  bool remember(const FaceWalkModel& model) {
    track(model);if(!model.used)return false;
    const auto& sample=model.ring[(model.next+63)%64];double newest=sample.time,previous=newest,span=0;
    double stick[64]{},walk[64]{};unsigned total=0;bool covered=false;
    for(unsigned j=0;j<model.used;++j){const auto& a=model.ring[(model.next+63-j)%64];
      if(!std::isfinite(a.time)||a.time>previous||(j&&(previous-a.time<=0||previous-a.time>0.1))||!(a.speed>2.f))return false;
      for(unsigned k=0;k<total;++k)if(std::fabs(std::remainder(a.stick-stick[k],2*kFacePi))>=10*kFacePi/180 || std::fabs(std::remainder(a.walk-walk[k],2*kFacePi))>=10*kFacePi/180)return false;
      stick[total]=a.stick;walk[total++]=a.walk;previous=a.time;span=newest-a.time;
      if(span>=0.3-1e-9){covered=true;break;}
    }
    if(!covered)return false;
    recentHand=trustedHand;recentTheta=std::remainder(sample.walk-trustedHand*sample.stick,2*kFacePi);
    recentTime=sample.time;recentSteady=span;recentValid=true;return true;
  }
  void freeze(FaceAirMapping& out,const FaceWalkModel& model,double now,const char* source,float sx,float sy,const float* n,const float* velocity) {
    track(model);float up[3],side[3];
    if(source[0]=='w' && std::hypot(sx,sy)>0.2f && faceBasis(n,up,side)) {
      double u=0,s=0;for(int i=0;i<3;++i){u+=velocity[i]*up[i];s+=velocity[i]*side[i];}
      if(std::isfinite(u) && std::isfinite(s) && std::hypot(u,s)>1e-4) {
        out.hand=trustedHand;out.theta=std::remainder(std::atan2(s,u)-trustedHand*std::atan2(sx,sy),2*kFacePi);out.takeoff=now;out.valid=true;out.mappingSource="takeoff";out.pairAge=0;out.pairSteady=0;return;
      }
    }
    if(source[0]!='w' && recentValid && now>=recentTime) {
      out.hand=recentHand;out.theta=recentTheta;out.takeoff=now;out.valid=true;out.mappingSource="walk_pair";out.pairAge=now-recentTime;out.pairSteady=recentSteady;return;
    }
    out.freeze(model,now);
  }
};
// Frame anchors use current Transform BEFORE this frame's first SetPosition call, not its first desired-current delta.
// Subtract our own committed corrections over the interval, so later game calls contribute once, and drop/plane stores do not train the fit.
struct FaceWalkFrame {
  double start{}; float position[3]{}, correction[3]{}, sx{},sy{}, normalStep{},gameStep[3]{},gameDt{}; bool anchored{},eligible{},normalValid{},gameValid{},nativeAnchor{};
  void advance(double now, const float* current, bool walking, float x, float y, const float* n, FaceWalkModel& model,bool native=true) {
    normalValid=gameValid=false;
    if(anchored){for(int i=0;i<3;++i)gameStep[i]=current[i]-position[i]-correction[i];gameDt=float(now-start);
      gameValid=native&&nativeAnchor&&now-start>=0.005&&now-start<=0.1&&std::isfinite(std::hypot(gameStep[0],gameStep[1],gameStep[2]));}
    if(anchored && native&&nativeAnchor&&eligible && walking) { float step[3]; for(int i=0;i<3;++i) step[i]=current[i]-position[i]-correction[i];
      double len=std::sqrt(double(n[0])*n[0]+double(n[1])*n[1]+double(n[2])*n[2]);
      normalStep=float((double(step[0])*n[0]+double(step[1])*n[1]+double(step[2])*n[2])/len);
      normalValid=std::isfinite(normalStep) && len>0.9 && len<1.1 && now-start>=0.002 && now-start<=0.1;
      model.observe(now,sx,sy,step,now-start,n); }
    start=now; sx=x; sy=y; anchored=true;nativeAnchor=native;eligible=walking;
    for(int i=0;i<3;++i) { position[i]=current[i]; correction[i]=0; }
  }
  void applied(const float* desired, const float* corrected, bool walking) {
    eligible=eligible && walking;
    for(int i=0;i<3;++i) correction[i]+=corrected[i]-desired[i];
  }
};
bool faceZipDirection(const FaceAirMapping& model, float sx, float sy, const float* n, const float* currentVelocity, float* out, bool& fallback) {
  fallback=false;
  if(model.direction(sx,sy,n,out)) return true;
  if(!std::isfinite(sx) || !std::isfinite(sy) || sx*sx+sy*sy>0.04f) return false;
  float up[3],side[3]; if(!faceBasis(n,up,side)) return false;
  double u=0,s=0; for(int i=0;i<3;++i) { if(!std::isfinite(currentVelocity[i])) return false; u+=double(currentVelocity[i])*up[i]; s+=double(currentVelocity[i])*side[i]; }
  double speed=std::hypot(u,s); if(!(speed>1e-4)) return false;
  for(int i=0;i<3;++i) out[i]=float((u*up[i]+s*side[i])/speed);
  fallback=true; return true;
}
// Direction steering keeps planar speed; neutral input calls no steering at all.
void steerFaceVelocity(float* velocity,const float* target,float dt,const float* n) {
  float up[3],side[3]; if(!faceBasis(n,up,side) || !std::isfinite(dt) || dt<=0.f) return;
  double u=0,s=0,tu=0,ts=0; for(int i=0;i<3;++i) { u+=velocity[i]*up[i]; s+=velocity[i]*side[i]; tu+=target[i]*up[i]; ts+=target[i]*side[i]; }
  if(std::hypot(tu,ts)<1e-4) return;
  double speed=std::hypot(u,s), angle=std::atan2(s,u), goal=std::atan2(ts,tu);
  if(speed<1e-4) { speed=5.f; angle=goal; }
  else angle+=std::remainder(goal-angle,2*kFacePi)*std::fmin(1.f,dt*6.f);
  for(int i=0;i<3;++i) velocity[i]=float(speed*(std::cos(angle)*up[i]+std::sin(angle)*side[i]));
}
struct FaceJumpTrace {
  bool valid{}; double takeoff{}; float origin[3]{},velocity[3]{},sx{},sy{}; const char* source{"none"};
  void start(double now,const float* p,const float* v,float x,float y,const char* why) {
    valid=true;takeoff=now;sx=x;sy=y;source=why;
    for(int i=0;i<3;++i){origin[i]=p[i];velocity[i]=v[i];}
  }
  bool split(const float* p,const float* n,float* delta,float* v) const {
    float up[3],side[3]; if(!valid || !faceBasis(n,up,side)) return false;
    float len=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
    for(int k=0;k<3;++k) { delta[k]=v[k]=0; for(int i=0;i<3;++i) {
      float axis=k==0 ? up[i] : k==1 ? side[i] : n[i]/len;
      delta[k]+=(p[i]-origin[i])*axis;v[k]+=velocity[i]*axis;
    } }
    return true;
  }
};
// M12_WALK_MODEL_END
// M15_PHYSICS_BEGIN: both production integration sites share these tested steps.
void generalGravityStep(float* v,const float* up,float g,float dt,bool faceAirFrame) {
  if(faceAirFrame)return;
  for(int i=0;i<3;++i)v[i]-=g*up[i]*dt;
  float speed=std::hypot(v[0],v[1],v[2]);if(speed>30.f)for(int i=0;i<3;++i)v[i]*=30.f/speed;
}
void faceAirStep(float* q,const float* previous,float* v,const float* normal,const float* planar,float* dash,float g,float dt) {
  float decay=std::exp(-dt/0.5f);
  for(int i=0;i<3;++i){v[i]-=g*normal[i]*dt;q[i]=previous[i]+(v[i]+0.5f*g*normal[i]*dt+planar[i]+dash[i])*dt;dash[i]*=decay;}
}
void releasedAirStep(float* q,const float* previous,const float* velocity,float* dash,float dt) {
  float total[3];for(int i=0;i<3;++i)total[i]=velocity[i]+dash[i];
  float speed=std::hypot(total[0],total[1],total[2]),scale=speed>30.f ? 30.f/speed : 1.f;
  for(int i=0;i<3;++i){q[i]=previous[i]+total[i]*scale*dt;dash[i]*=std::exp(-dt/0.4f);}
}
// M15_PHYSICS_END
// M21kv (owner 2026-12-14: in face-gravity air the hero passes through other things): a hit judged small (M21kq: no gravity
// transfer onto cars, awnings, lamp heads) still blocked nothing, so the arc went through it. For 0.25 s after such a hit
// the face air drops the velocity part that goes into it (slides along it); the gravity stays the face's.
std::atomic<std::uint64_t> gfBlockMs{0}; std::atomic<float> gfBlockN[3]{};
void faceAirBlock(float* v, const float* bn) { const float d = v[0] * bn[0] + v[1] * bn[1] + v[2] * bn[2]; if (d < 0.f) for (int i = 0; i < 3; ++i) v[i] -= d * bn[i]; }
// M16_FALL_BEGIN: measured world-down signature; no zero-step/nonzero-resume proxy.
struct FaceFallWindow {
  struct Sample{double end{},dt{},down{};} samples[64]{};unsigned next{},used{};
  double clock{},firstAbove{-1},speed{},previous{},delay{-1};bool ready{};
  void reset(){next=used=0;firstAbove=-1;ready=false;speed=previous=0;delay=-1;}
  bool mean(double end,double& value)const{double sum=0,covered=0;
    for(unsigned i=0;i<used;++i){const auto& a=samples[i];double overlap=std::fmax(0.0,std::fmin(end,a.end)-std::fmax(end-0.1,a.end-a.dt));sum+=a.down*overlap/a.dt;covered+=overlap;}
    if(covered<0.1-1e-7)return false;
    value=sum/covered;return std::isfinite(value);
  }
  bool push(double now,double down,double dt){
    if(!std::isfinite(now)||!std::isfinite(down)||!std::isfinite(dt)||dt<0.005||dt>0.1){reset();return false;}
    if(used&&(now<=clock||now-clock>0.1+1e-7))reset();
    clock=now;
    samples[next]={now,dt,down};next=(next+1)%64;used=std::min(64u,used+1);
    bool current=mean(now,speed);ready=current&&mean(now-0.1,previous);
    if(current&&speed>1){if(firstAbove<0)firstAbove=now;}else if(current)firstAbove=-1;
    delay=firstAbove>=0 ? now-firstAbove : -1;
    return ready&&speed>3&&speed-previous>1.5;
  }
};
// M20: the game's own walk/sprint toward world down on a face is locomotion, not a fall. Exempt only while the stick
// is pushed, the 0.3 s in-plane movement direction is within 45 deg of world down projected on the face and the world-down
// speed stays within the measured sprint envelope (~10.2 m/s, limit 11.5 m/s).
struct FaceLocomotionDown {
  static constexpr float kLimit=11.5f,kFrameLimit=20.f,kCos45=0.70710678f;
  float dirs[32][3]{};double times[32]{};unsigned next{},count{};bool active{},coasting{};float lastCos{},lastSpeed{},lastStick{};double coastStart{};
  // M20b: per-frame speeds jitter with the frame time (13-16 m/s single frames inside a ~10 m/s sprint), so the limit
  // uses the world-down speed over the last 0.1 s.
  float winDown[32]{},winDt[32]{};double winTime[32]{};unsigned winNext{},winCount{};
  void reset(){next=count=winNext=winCount=0;active=coasting=false;lastCos=lastSpeed=0.f;}
  float windowSpeed(double now)const{double down=0,time=0;for(unsigned j=0;j<winCount;++j){if(winTime[j]<=now-0.1||winTime[j]>now)continue;down+=winDown[j];time+=winDt[j];}
    return time>0 ? float(std::fmax(0.0,down/time)) : 0.f;}
  bool update(bool eligible,bool valid,float stick,const float* delta,float dt,const float* up,double now){
    lastStick=stick;
    if(!eligible||!valid||!std::isfinite(stick)||!std::isfinite(dt)||dt<0.005f||dt>0.1f||!std::isfinite(now)){reset();return false;}
    float len=std::hypot(up[0],up[1],up[2]);
    if(!std::isfinite(len)||!(len>0.9f&&len<1.1f)){reset();return false;}
    float u[3]={up[0]/len,up[1]/len,up[2]/len},normal=delta[0]*u[0]+delta[1]*u[1]+delta[2]*u[2],tangent[3];
    for(int i=0;i<3;++i)tangent[i]=(delta[i]-normal*u[i])/dt;
    float speed=std::hypot(tangent[0],tangent[1],tangent[2]);
    if(!std::isfinite(speed)){reset();return false;}
    if(speed>1.f){for(int i=0;i<3;++i)dirs[next][i]=tangent[i]/speed;times[next]=now;next=(next+1)%32;count=std::min(32u,count+1);}
    float down[3]={u[1]*u[0],-1.f+u[1]*u[1],u[1]*u[2]},downLen=std::hypot(down[0],down[1],down[2]);
    winDown[winNext]=-delta[1];winDt[winNext]=dt;winTime[winNext]=now;winNext=(winNext+1)%32;winCount=std::min(32u,winCount+1);
    float previousSpeed=windowSpeed(now-0.1);lastSpeed=windowSpeed(now);
    if(!(downLen>=0.3f)){active=coasting=false;lastCos=0;return false;}
    float mean[3]{};unsigned used=0;
    for(unsigned j=0;j<count;++j){if(times[j]<now-0.3||times[j]>now)continue;for(int i=0;i<3;++i)mean[i]+=dirs[j][i];++used;}
    float meanLen=std::hypot(mean[0],mean[1],mean[2]);
    lastCos=used&&meanLen>1e-6f ? (mean[0]*down[0]+mean[1]*down[1]+mean[2]*down[2])/(meanLen*downLen) : 0.f;
    bool downward=used>=3&&lastCos>=kCos45&&lastSpeed<=kLimit;
    if(stick>0.5f&&downward){active=true;coasting=false;return true;}
    // The game's own sprint stop after the stick is released keeps decelerating toward world down for ~0.5-1 s: exempt
    // while the 0.1 s speed does not rise by more than 1 m/s against the previous 0.1 s (a real fall gains ~2.6 m/s per
    // 0.1 s) and for at most 1 s.
    if((active||coasting)&&stick<=0.5f&&downward&&lastSpeed<=previousSpeed+1.f){
      if(!coasting){coasting=true;coastStart=now;}
      if(now-coastStart<=1.0){active=true;return true;}
    }
    active=coasting=false;return false;
  }
};
struct FaceWalkoff { bool farGround{};   // M21nh
  // M21kh: M21gx was an upward escape under an overhang. A vertical
  // wall sends the hero across a gap without gaining world height.
  static bool noGroundEscape(float normalY) {
    return !std::isfinite(normalY) || normalY < -0.01f;
  }
  bool fromSwing{};
  FaceFallWindow detector{};bool active{},havePrevious{},flight{};unsigned rises{},quiet{},frames{},logs{},next{},count{};
  float previousSpeed{},elapsed{},carry[3]{},velocities[64][3]{};double velocityTimes[64]{};
  void historyReset(){havePrevious=false;rises=quiet=0;detector.reset();}
  int step(bool eligible,bool valid,float stick,const float* delta,float dt,const float* up,float originalDistance=0.f,double now=-1) {
    valid=valid&&std::isfinite(std::hypot(delta[0],delta[1],delta[2]))&&std::isfinite(dt)&&dt>=0.005f&&dt<=0.1f;
    float speed=valid ? std::fmax(0.f,-delta[1]/dt) : 0.f;
    if(active){++frames;elapsed+=valid ? dt : 0.f;quiet=valid&&speed<2.f ? std::min(3u,quiet+1) : 0;
      // M21ep (run 20261210-031454 18:19:26.684, VERIFIED-RUNTIME): at the foot of a face the release came with the hero
      // 0.06 m inside the original plane (street contact); it then stood and walked with plane_d -0.06 for 30 s and the
      // hold stayed `released` (no re-pin, no guards). Landing now allows up to 0.3 m inside; a real walk-off falls metres.
      // M21fj (run 20261210-210525 12:07:19.404-19.889, VERIFIED-RUNTIME): after a no-wall zip landing (M21fi) the release
      // came as the game's fall began (window speed 3.0); its world-down steps paused and three quiet frames ended the
      // walk-off at t 0.050 (`land reason=game_fall_ended`), and two more releases followed before the real fall at 19.889.
      // The quiet landing now needs at least 0.2 s of walk-off.
      // M21jm (log 20261212-103005 01:35:54.409-.611, VERIFIED-RUNTIME): after a swing jump on a wall the hero flew 8.25 m/s up the face, 3.3 m off it;
      // with no world-down speed the quiet landing fired at 0.2 s and pinned him in the air (speed 0), so the next swing started at rest and hung.
      // A flight released from a swing or glide (flight) ends by touching the face (probe contact); the quiet landing waits 3 s for it.
      if(quiet>=3&&elapsed>=(flight ? 3.f : 0.2f)&&originalDistance > -0.3f&&!farGround){active=false;flight=false;historyReset();return 2;}return 0;}
    if(!eligible||!valid){historyReset();return 0;}
    if(now<0)now=detector.clock+dt;
    if(detector.push(now,-delta[1],dt)){
      float prior[3]{};unsigned selected=0;double cutoff=std::fmin(now-0.2,detector.firstAbove-0.1);
      // M21jv (log 20261213-035439 19:06:52.706 UTC, VERIFIED-RUNTIME):
      // a release from idle carried 5.41 m/s with walk_age_s=6.65. Keep the
      // held-input obstacle case, but expire old walking samples at rest.
      for(unsigned j=0;j<count&&selected<10;++j){
        const unsigned k=(next+63-j)%64;
        if(velocityTimes[k]>cutoff || (stick<=0.5f && now-velocityTimes[k]>0.5))continue;
        for(int i=0;i<3;++i)prior[i]+=velocities[k][i];
        ++selected;
      }
      for(int i=0;i<3;++i)carry[i]=selected ? prior[i]/selected : 0.f;
      active=true;flight=false;quiet=frames=0;elapsed=0;return 1;
    }
    // Cache only walking before the fall; never launch with the world's fall velocity.
    if(speed<=6.f&&stick>0.5f){float normal=0;for(int i=0;i<3;++i)normal+=delta[i]*up[i];float tangent[3];
      for(int i=0;i<3;++i)tangent[i]=(delta[i]-normal*up[i])/dt;
      if(std::hypot(tangent[0],tangent[1],tangent[2])>1.f){for(int i=0;i<3;++i)velocities[next][i]=tangent[i];velocityTimes[next]=now;next=(next+1)%64;count=std::min(64u,count+1);
        for(int i=0;i<3;++i){carry[i]=0;for(unsigned j=0;j<count;++j)carry[i]+=velocities[j][i];carry[i]/=count;}}
    }
    return 0;
  }
};
// M21ki (log 20261213-175316 08:55:55.333-58.897 UTC, VERIFIED-RUNTIME): a
// flight from the big wall touched the side of a building 130 m away (probe
// normals 0,0,-1, 69 deg off the face). The contact counted as a landing, but
// the game's ground along the face gravity grew from 0.08 to 0.74 m (air flag
// 2) and the hero hung there 3.5 s until the hang cancel. A contact with no
// support flies on: within 3 s of a flight's contact landing, ground >= 0.6 m
// with flag 2 for 0.25 s and < 1.5 m of travel start the face fall again.
// At most two per 10 s; later ones keep the existing landing handling.
// M21ki-r1 (log 20261213-181737 09:20:04.939-10.826 UTC, VERIFIED-RUNTIME): a
// second flight touched an inside corner. The game ground stayed 0-0.23 m,
// but the probes mostly held the side n=(0,0,-1) (69 deg off) and the wall
// 21 deg off was 0.58 m away; the hero hung 6 s and was cancelled. A probe
// majority more than 45 deg off the face (`side`) also counts as no support.
// M21ki-r2 (log 20261214-041855 19:21:38.561-47.298 UTC, VERIFIED-RUNTIME):
// the same corner again; the face fall began 0.42 s after the swing through
// the ordinary walk-off detector (flight=0), so the refly was never armed.
// Every face-fall contact landing arms it now.
struct FlightRefly {
  double landT{-1e9}, farSince{-1}, firstT{-1e9};
  float landP[3]{};
  unsigned count{};
  void landed(double t, const float* p) {
    landT = t;
    farSince = -1;
    for (int i = 0; i < 3; ++i) landP[i] = p[i];
  }
  // M21ki-r10 (logs 20261214-062709/-063925, VERIFIED-RUNTIME): with no input the
  // hero drifted 1.02 m in the first 0.23 s after an edge contact, so the 1.5 m
  // "walked away" test could disarm the refly. It now needs stick input.
  bool step(double t, bool held, unsigned flag, float ground, const float* p, bool side = false, bool input = true) {
    if (!held || t < landT || t - landT > 3.0) { farSince = -1; return false; }
    const bool noGround = side || (flag == 2 && std::isfinite(ground) && ground >= 0.6f);
    if (!noGround) { farSince = -1; return false; }
    if (farSince < 0) farSince = t;
    if (t - farSince < 0.25) return false;
    const float moved = std::hypot(p[0] - landP[0], p[1] - landP[1], p[2] - landP[2]);
    landT = -1e9;
    farSince = -1;
    if (input && (!std::isfinite(moved) || moved >= 1.5f)) return false;
    if (t - firstT > 10.0) { firstT = t; count = 0; }
    if (count >= 2) return false;
    ++count;
    return true;
  }
};
// M16_FALL_END

// M17_CONTACT_BEGIN: bounded release probe and last pre-step rollback point.
// M21jy (log 20261213-080458 23:14:21.517-25.322 UTC, VERIFIED-RUNTIME):
// landing expired at a corner. Later probes had 7 side hits at 0.15 m and
// 2 nearly aligned hits at 0.85 m. HYPOTHESIS: only the latter support
// the capsule. Require two distinct vertical planes and no stray normals.
// M21ki-r1: 1 when at least 5 of the 9 probe normals are more than 45 deg
// off the face (a side only), 0 when at least 5 are within 45 deg (support),
// -1 otherwise or for invalid data.
int probeSideMajority(const float* b,const float* up){
  int side=0,stand=0;
  for(int k=0;k<9;++k){
    const float* m=b+3+3*k;
    const float l=m[0]*m[0]+m[1]*m[1]+m[2]*m[2],c=up[0]*m[0]+up[1]*m[1]+up[2]*m[2];
    if(!std::isfinite(l+c)||std::fabs(l-1.f)>0.02f)return -1;
    if(c>=0.7071f)++stand;else ++side;
  }
  return side>=5 ? 1 : stand>=5 ? 0 : -1;
}
int cornerSupport(const float* b,const float* capsule,const float* up,const float* side){
  auto dot=[](const float* a,const float* v){return a[0]*v[0]+a[1]*v[1]+a[2]*v[2];};
  const float d[3]={capsule[0]-b[0],capsule[1]-b[1],capsule[2]-b[2]};
  if(!(std::fabs(up[1])<0.1f && std::fabs(dot(up,up)-1.f)<0.01f &&
       std::fabs(dot(up,side))<0.35f && dot(d,side)>=0.f && dot(d,side)<0.35f &&
       dot(d,d)<1.44f))return -1;
  int support=-1,count=0;
  for(int k=0;k<9;++k){
    const float* m=b+3+3*k;
    if(!(std::fabs(dot(m,m)-1.f)<0.001f && std::fabs(m[1])<0.05f))return -1;
    if(dot(m,side)>=0.996f)continue;
    const float c=dot(up,m),sd=dot(d,m);
    if(!(c>0.95f && c<0.999f && std::fabs(dot(side,m))<0.1f &&
         sd>=0.60f && sd<=1.10f))return -1;
    if(support<0)support=k;
    if(!(dot(b+3+3*support,m)>=0.9995f))return -1;
    ++count;
  }
  return count>=2 && count<=4 ? support : -1;
}
struct FaceContactProbe {
  // M21jx (log 20261213-043414 19:42:45.272-50.612 UTC, VERIFIED-RUNTIME):
  // after a long fall, three contacts against n=(0,0,-1) with up=(.986,0,-.166)
  // led to Fall/JumpLandIdle swaps. HYPOTHESIS: a side push read as support.
  // Keep the face gravity and slide only on a confirmed near-vertical side.
  float side[3]{},sidePush{};
  bool sideOnly{};double sideT0{-1};float sideP0[3]{};   // M21ki-r6
  // M21ki-r7 (log 20261214-055441 20:57:10.001/.857 UTC, VERIFIED-RUNTIME): after three
  // slides along (0,0,-1) the probe found nothing (probed=0) while the game still pushed
  // back along up and -z; the contact became a landing, then a hang. In a refly chain the
  // last side slid along stands in for a missing probe.
  float lastSide[3]{};bool haveLastSide{};
  bool sideHitRemembered(const float* up,const float* actual,const float* desired){
    return sideOnly&&haveLastSide&&sideHit(up,lastSide,actual,desired);
  }
  bool sideHit(const float* up,const float* hit,const float* actual,const float* desired){
    const float c=up[0]*hit[0]+up[1]*hit[1]+up[2]*hit[2];
    if(!clean || !(std::fabs(up[1])<0.15f && std::fabs(hit[1])<0.05f && c>0.f && c<0.5f))return false;
    // M21ki-r6 (log 20261214-052227 20:24:52.604-55.968 UTC, VERIFIED-RUNTIME): during
    // a refly the game blocked the whole step and pushed back along the face up
    // (d 0.1345,-,-0.0522 = 0.144 * up), never sideways, while the probe held the
    // side (0,0,-1). A refly knows there is no support: such a push slides along the
    // side. Less than 0.3 m of travel in 1 s ends the slide (the old landing runs).
    if(sideOnly){
      float along=0.f;for(int i=0;i<3;++i)along+=(desired[i]-actual[i])*up[i];
      if(!(along>0.01f && along<0.6f))return false;
      if(sideT0<0){sideT0=lastObserved;for(int i=0;i<3;++i)sideP0[i]=actual[i];}
      else if(lastObserved-sideT0>1.0){
        const float moved=std::hypot(actual[0]-sideP0[0],actual[1]-sideP0[1],actual[2]-sideP0[2]);
        if(!(moved>=0.3f))return false;
        sideT0=lastObserved;for(int i=0;i<3;++i)sideP0[i]=actual[i];
      }
      for(int i=0;i<3;++i){side[i]=hit[i];lastSide[i]=hit[i];}
      haveLastSide=true;
      sidePush=std::min(along,0.10f);
      return true;
    }
    const float dx=desired[0]-actual[0],dz=desired[2]-actual[2];
    const float push=dx*hit[0]+dz*hit[2];
    if(!(push>0.01f && push<0.6f && push>=0.95f*std::hypot(dx,dz)))return false;
    for(int i=0;i<3;++i)side[i]=hit[i];
    sidePush=std::min(push,0.10f);
    return true;
  }
  void slide(const float* from,float* to,float* velocity){
    if(!(sidePush>0.f))return;
    float into=0.f,step=0.f;
    for(int i=0;i<3;++i){into+=velocity[i]*side[i];step+=(to[i]-from[i])*side[i];}
    for(int i=0;i<3;++i){
      velocity[i]-=std::min(0.f,into)*side[i];
      to[i]+=std::max(0.f,sidePush-step)*side[i];
    }
    sidePush=0.f;
  }
  bool clean{};double wait{0.20};double start{},lastObserved{};   // wait: M21no
  float used{},plane[3]{},normal[3]{},before[3]{};
  void begin(double now,const float* p,const float* n,const float* position){clean=false;wait=0.20;sidePush=0.f;sideOnly=false;sideT0=-1;start=now;lastObserved=0;used=0;for(int i=0;i<3;++i){plane[i]=p[i];normal[i]=n[i];before[i]=position[i];}}
  int contact(float along,float distance)const{return std::isfinite(along)&&along>0.01f&&(clean||distance<0.f) ? (clean ? 2:1) : 0;}
  void observe(double now){if(std::isfinite(now)&&now>=start)lastObserved=now;}
  bool advance(double now){if(!clean&&now>=start&&now-start>=wait&&lastObserved>=start+wait&&now-lastObserved<=0.1){clean=true;return true;}return false;}
  void limit(const float* position,float* desired,const float* up){
    for(int i=0;i<3;++i)before[i]=position[i];
    if(clean)return;
    float len=std::hypot(up[0],up[1],up[2]);if(!(len>0.9f&&len<1.1f))return;
    float along=0;for(int i=0;i<3;++i)along+=(desired[i]-position[i])*up[i]/len;
    if(along<0){float allowed=-std::fmin(-along,std::fmax(0.f,0.10f-used));used-=allowed;
      for(int i=0;i<3;++i)desired[i]+=(allowed-along)*up[i]/len;}
  }
};
// M17_CONTACT_END
// M13_FALL_GUARD_BEGIN: raw negative frame motion is allowed unless it has a fall signature.
struct FaceFallGuard {
  float dt{}, rawY{}, passedDown{}, speed{}, previousSpeed{}; unsigned rises{};
  bool havePrevious{}, frameWalking{}, observed{}, falling{}; const char* reason{"none"};
  void resetMotion() { rawY=passedDown=speed=previousSpeed=0.f; rises=0; havePrevious=observed=falling=frameWalking=false; reason="none"; }
  void begin(float seconds, bool walking) {
    if(frameWalking && observed && dt>0.f) {
      float completed=std::fmax(0.f,-rawY/dt);
      rises=havePrevious && completed>previousSpeed+0.2f ? std::min(6u,rises+1) : 0;
      previousSpeed=completed; havePrevious=true;
    } else { rises=0; havePrevious=false; }
    dt=seconds; rawY=passedDown=speed=0.f; observed=false; falling=false; reason="none"; frameWalking=walking;
    if(!walking) { rises=0; havePrevious=false; }
  }
  float apply(float currentY, float desiredY, bool walking, float exemptLimit=-1.f) {
    reason="none";
    if(!walking) { frameWalking=false; havePrevious=false; rises=0; rawY=passedDown=0.f; return std::fmax(currentY,desiredY); }
    rawY+=desiredY-currentY; observed=true;
    speed=dt>0.f && std::isfinite(dt) ? std::fmax(0.f,-rawY/dt) : 0.f;
    bool accelerating=havePrevious && rises>=5 && speed>6.f && speed>previousSpeed+0.2f;
    // M20: ground locomotion toward world down within the sprint envelope is never undone.
    bool exempt=exemptLimit>0.f && dt>0.f && std::isfinite(dt) && std::isfinite(speed) && speed<=exemptLimit && !falling;
    if(!exempt && (speed>9.f || accelerating)) { falling=true; reason=speed>9.f ? "speed_over_9" : "accelerating_six_frames"; }
    if(!(dt>0.f) || !std::isfinite(dt) || !std::isfinite(speed)) { falling=true; reason="invalid_frame_time_or_speed"; }
    if(falling) {
      if(reason[0]=='n') reason="same_frame_fall";
      float restored=desiredY+passedDown+std::fmax(0.f,currentY-desiredY); passedDown=0.f; return restored;
    }
    passedDown+=std::fmax(0.f,currentY-desiredY); return desiredY;
  }
};
// M13_FALL_GUARD_END
// M12_LANDING_BEGIN: owned geometry/timing tests exercise the actual helpers.
float facePlaneDistance(const float* p, const float* plane, const float* n) {
  return (p[0]-plane[0])*n[0] + (p[1]-plane[1])*n[1] + (p[2]-plane[2])*n[2];
}
void clampStopPush(float* p, const float* plane, const float* n) {
  float correction = 0.5f - facePlaneDistance(p, plane, n);
  for (int i=0;i<3;++i) p[i] += correction*n[i];
}
struct FaceReapproach {
  float offTime{}; double lastAttempt{-1.0};
  bool step(bool eligible, float d, float dt, double now) {
    if (!eligible || !std::isfinite(d) || d<=0.3f || !std::isfinite(dt) || dt<=0.f || !std::isfinite(now)) { offTime=0.f; return false; }
    offTime=std::fmin(0.25f,offTime+dt);
    if(offTime>0.2f && (lastAttempt<0 || now-lastAttempt>=1.0)) { offTime=0.f; lastAttempt=now; return true; }
    return false;
  }
};
// M13_PLANE_FOLLOW_BEGIN: five quiet game frames permit bounded local plane adaptation.
struct FacePlaneFollow {
  unsigned quiet{};
  float step(bool eligible, bool valid, float normalStep, float distance) {
    // 2mm is an authored rest tolerance, not an engine constant.
    if(!eligible || !valid || !std::isfinite(normalStep) || !std::isfinite(distance) || std::fabs(normalStep)>0.002f) { quiet=0; return 0.f; }
    quiet=std::min(5u,quiet+1);
    return quiet>=5 ? std::fmax(-0.05f,std::fmin(0.05f,0.25f*distance)) : 0.f;
  }
};
// M13_PLANE_FOLLOW_END
struct FacePlaneHistory {
  float last[3]{}; bool valid{};
  bool changed(const float* p) {
    float ds = 0.f; for (int i=0;i<3;++i) { float d = p[i]-last[i]; ds += d*d; }
    if (valid && ds <= 0.05f*0.05f) return false;
    for (int i=0;i<3;++i) last[i] = p[i];
    bool wasValid = valid; valid = true; return wasValid;
  }
};
// M13: controlled stop only; face/WS jumps keep their existing normal launch/arc.
void capStopVelocity(float* v, const float* n) {
  float len=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]); if(!(len>0.9f && len<1.1f)) return;
  float vn=(v[0]*n[0]+v[1]*n[1]+v[2]*n[2])/len;
  if(vn < -4.f) for(int i=0;i<3;++i) v[i]+=(-4.f-vn)*n[i]/len;
}
void setFaceDistance(float* p,const float* plane,const float* n,float distance) {
  float nn=n[0]*n[0]+n[1]*n[1]+n[2]*n[2]; if(!(nn>0.8f && std::isfinite(nn))) return;
  float correction=(distance-facePlaneDistance(p,plane,n))/nn;
  for(int i=0;i<3;++i) p[i]+=correction*n[i];
}
struct FaceStopControl {
  bool active{}; unsigned landings{}; double firstLanding{-1.0}; float approachFloor{};
  void start() { active=true; landings=0; firstLanding=-1.0; }
  void landed(double now) { if(active) { ++landings; if(firstLanding<0) firstLanding=now; } }
  bool protect(double now) const { return active && firstLanding>=0 && now>=firstLanding && now-firstLanding<0.3; }
  void beginFrame(float dt,float currentD) { approachFloor=currentD-4.f*dt; }
  void limit(float* p,const float* plane,const float* n,bool pinned,bool air,bool push,double now) const {
    if(!active || air) return;
    float d=facePlaneDistance(p,plane,n);
    if(pinned && protect(now) && d>0.02f) setFaceDistance(p,plane,n,0.02f);
    else if(!pinned && !push && d<approachFloor) setFaceDistance(p,plane,n,approachFloor);
  }
};
struct StopHopArc {
  float d0{},v{},gravity{},apex{0.8f};
  bool solve(float distance){
    if(!std::isfinite(distance)||distance<0.f||distance>=0.8f)return false;
    d0=distance;float height=apex-d0;float root=std::sqrt(2.f*height)+std::sqrt(2.f*apex);
    gravity=root*root/(0.35f*0.35f);v=std::sqrt(2.f*height*gravity);return true;
  }
};
float launchStopHop(const StopHopArc& arc,const float* n,float* normalVelocity,float* planarVelocity,float* dash) {
  for(int i=0;i<3;++i){normalVelocity[i]=n[i]*arc.v;planarVelocity[i]=dash[i]=0.f;}
  return arc.v;
}
struct StopStandProbe {
  bool active{},frozen{true};double start{},last{};unsigned samples{};
  void begin(double now){active=true;frozen=true;start=last=now;samples=0;}
  int sample(double now,bool nativeValid,bool neutral,bool pinned,float length){
    if(!active)return -1;
    if(!nativeValid||!neutral||!pinned||!std::isfinite(length)||now<last||now-last>0.1){active=false;return 2;}
    last=now;++samples;frozen=frozen&&length<1e-5f;
    if(now-start<1.0)return -1;
    active=false;return frozen ? 1:0;
  }
};
// M18_STOP_BEGIN: stop-only release lifetime; raw input edges never inferred from model motion.
struct StopEpisode {
  bool active{},reported{};double start{},landing{-1};unsigned presses{},blocked{};
  void begin(double now,unsigned a){*this={};active=true;start=now;landing=-1;presses=a;}
  bool block(double now,float stick,unsigned a){
    if(!active)return false;
    if(landing<0||now<landing+1.5){++blocked;return true;}
    if(stick<0.2f&&a==presses){++blocked;return true;}
    active=false;return false;
  }
  bool report(double now){if(reported||(!active&&start==0))return false;if(active&&(landing<0||now<landing+1.5))return false;reported=true;return true;}
};
struct StopTraceBudget {
  unsigned frames{},lines{};
  bool due(double elapsed,unsigned episode){if(episode>3||elapsed<0||elapsed>1.5||lines>=100)return false;++frames;++lines;return true;}
};
// M18B_DEBOUNCE_BEGIN: poll-independent callback identity cancels even a missed resume.
struct StopDebounce {
  bool seen{},pending{};double off{};unsigned long long token{};
  unsigned sample(bool ws,unsigned long long update,double now){
    unsigned event=0;
    if(pending&&(ws||update!=token)){event|=1;pending=false;if(update!=token)seen=true;}
    if(ws){seen=true;return event;}
    if(seen&&!pending){seen=false;pending=true;off=now;token=update;event|=4;}
    if(pending&&now-off>=0.15-1e-9){pending=false;event|=2;}
    return event;
  }
};
// M18B_DEBOUNCE_END
// M18_STOP_END
// M12_LANDING_END
// M14_FRAME_CLOCK_BEGIN: first-call frame dt; native grouping uses previous native-call gap.
struct HeroFrameClock {
  double first{},last{},dt{},maxIntra{},minDt{}; bool initialized{},nativeMode{};
  void rebase(double now,bool native) { first=last=now;initialized=true;nativeMode=native;dt=0; }
  bool step(double now,bool native) {
    if(!std::isfinite(now)) return false;
    if(!initialized || native!=nativeMode || now<last) { rebase(now,native);return false; }
    double gap=now-last;last=now;
    bool next=native ? gap>=0.005 : now-first>=0.005; // fallback timer polls are not Hero SetPosition calls
    if(!next) { if(native) maxIntra=std::fmax(maxIntra,gap);return false; }
    dt=now-first;first=now;if(minDt==0 || dt<minDt) minDt=dt;
    return true;
  }
};
// M14_FRAME_CLOCK_END
std::atomic<double> gfMaxIntraMs{0},gfMinFrameMs{0};
// M14_FACING_BEGIN: press masking and sampled normal-arc evidence, no rotation write.
bool shouldNeutralFaceStick(bool hold,bool ws,bool killedNow,bool air,bool latched,std::uint64_t now,std::uint64_t until) {
  return hold && !ws && !killedNow && (air || latched || now<until);
}
// M21kl (owner 2026-12-14: under WS the air trick fires but the stick neither picks its kind nor stops it; Xbox X + stick):
// the face air hides the stick from the game (M10z-r17), so the trick only ever saw a neutral stick. While pad X is held,
// within 400 ms of an X press, or while the game is in HeroStateAirTrick2 0xB44C120, the stick stays the game's.
bool airTrickStick(bool xDown,std::uint64_t xPressMs,std::uint64_t now,std::uintptr_t classState) {
  return xDown || (xPressMs && now>=xPressMs && now-xPressMs<400) || classState==0xB44C120;
}
struct FaceFacingProbe {
  bool active{},delayed{}; unsigned id{}; double takeoff{},peakTime{}; float origin[3]{},peak{},walkUp{},walkSide{};
  void begin(unsigned press,double now,const float* p,float up,float side) {
    active=true;delayed=false;id=press;takeoff=now;peakTime=0;peak=0;walkUp=up;walkSide=side;
    for(int i=0;i<3;++i) origin[i]=p[i];
  }
  bool sample(double now,const float* p,const float* n) {
    if(!active) return false;
    float len=std::hypot(n[0],n[1],n[2]);
    if(len>0.9f && len<1.1f) { float delta=0;for(int i=0;i<3;++i)delta+=(p[i]-origin[i])*n[i]/len;
      if(std::isfinite(delta) && delta>peak) {peak=delta;peakTime=now-takeoff;} }
    if(!delayed && now-takeoff>=0.1) {delayed=true;return true;}
    return false;
  }
};
// M14_FACING_END
std::atomic<unsigned> gfFacingLogs{0},gfFacingPressId{0},gfFacingPressGen{0},gfFacingWalkGen{0},gfFacingWalkSeq{0};
std::atomic<float> gfFacingWalk[3]{},gfFacingPressUp{0},gfFacingPressSide{0},gfFacingFwdUp{0},gfFacingFwdSide{0};std::atomic<bool> gfFacingFwdValid{false};
// M16_AIR_FACING_BEGIN: verified row layout, owned math; no native access here.
struct FaceAirFacing {
  bool active{},checked{},previousWrite{};int sign{1};unsigned holdWrites{},writes{},overwritten{};float maxDev{},forward[3]{},up[3]{};
  static bool unit(float* v){float len=std::hypot(v[0],v[1],v[2]);if(!std::isfinite(len)||len<1e-4f)return false;for(int i=0;i<3;++i)v[i]/=len;return true;}
  static float dot(const float* a,const float* b){float v=0;for(int i=0;i<3;++i)v+=a[i]*b[i];return v;}
  static void cross(const float* a,const float* b,float* c){c[0]=a[1]*b[2]-a[2]*b[1];c[1]=a[2]*b[0]-a[0]*b[2];c[2]=a[0]*b[1]-a[1]*b[0];}
  bool target(const float* f,const float* n){float u[3],v[3];for(int i=0;i<3;++i)u[i]=n[i];if(!unit(u))return false;
    float along=dot(f,u);for(int i=0;i<3;++i)v[i]=f[i]-along*u[i];if(!unit(v))return false;
    for(int i=0;i<3;++i){up[i]=u[i];forward[i]=v[i];}previousWrite=false;return true;}
  bool begin(const float* f,const float* n){active=false;checked=previousWrite=false;writes=overwritten=0;maxDev=0;active=target(f,n);return active;}
  bool prepare(const float* rows,float* out,bool enabled,bool phase,bool stop=false){
    if(!enabled||!phase||!active){previousWrite=false;return false;}
    float axes[3][3],lengths[3];for(int r=0;r<3;++r){for(int i=0;i<3;++i)axes[r][i]=rows[4*r+i];float len=std::hypot(axes[r][0],axes[r][1],axes[r][2]);
      if(!std::isfinite(len)||len<0.8f||len>1.2f){previousWrite=false;return false;}lengths[r]=len;for(float& x:axes[r])x/=len;}
    if(std::fabs(dot(axes[0],axes[1]))>0.1f||std::fabs(dot(axes[0],axes[2]))>0.1f||std::fabs(dot(axes[1],axes[2]))>0.1f||(!stop&&dot(axes[1],up)<0.95f)){previousWrite=false;return false;}
    float right[3];cross(axes[1],axes[2],right);float handed=dot(right,axes[0]);if(std::fabs(handed)<0.95f){previousWrite=false;return false;}
    int currentSign=handed>0 ? 1:-1;if(!checked){sign=currentSign;checked=true;}else if(currentSign!=sign){previousWrite=false;return false;}
    float cosine=std::fmax(-1.f,std::fmin(1.f,dot(axes[2],forward)));float deviation=std::acos(cosine)*180.f/3.14159265358979323846f;
    maxDev=std::fmax(maxDev,deviation);bool turned=deviation>2.f;if(previousWrite&&turned)++overwritten;previousWrite=false;
    if((!turned&&(!stop||dot(axes[1],up)>0.9999f))||holdWrites>=4000)return false;
    std::memcpy(out,rows,48);cross(up,forward,right);for(int i=0;i<3;++i){out[i]=sign*right[i]*lengths[0];out[4+i]=up[i]*lengths[1];out[8+i]=forward[i]*lengths[2];}return true;
  }
  void committed(){++writes;++holdWrites;previousWrite=true;}
};
// M16_AIR_FACING_END
// M18_ROTATION_BEGIN: projected normalised blend, only for the stop continuation.
struct StopRotation {
  double landing{-1},hold{0.4};float forward[3]{},normal[3]{};
  void begin(const float* f,const float* n){landing=-1;hold=0.4;for(int i=0;i<3;++i){forward[i]=f[i];normal[i]=n[i];}}
  bool target(double now,const float* rows,float* out){
    float gameUp[3]={rows[4],rows[5],rows[6]};bool deviates=FaceAirFacing::unit(gameUp)&&FaceAirFacing::dot(gameUp,normal)<0.984807753f;
    if(landing>=0&&deviates)while(hold<0.8-1e-9&&now>=landing+hold-1e-9)hold=std::fmin(0.8,hold+0.1);
    if(landing>=0&&now>=landing+hold+0.2-1e-9)return false;
    float game[3]={rows[8],rows[9],rows[10]},along=FaceAirFacing::dot(game,normal);
    for(int i=0;i<3;++i)game[i]-=along*normal[i];
    float t=landing<0 ? 0.f:float(std::fmax(0.0,std::fmin(1.0,(now-landing-hold)/0.2)));
    if(!FaceAirFacing::unit(game))t=0;
    for(int i=0;i<3;++i)out[i]=(1-t)*forward[i]+t*game[i];
    if(!FaceAirFacing::unit(out))for(int i=0;i<3;++i)out[i]=forward[i];
    return true;
  }
};
// M18_ROTATION_END
// M18_DECEL_BEGIN: first-native-call to first-native-call displacement, bounded freshness.
struct StopMotion {
  std::uintptr_t owner{};double first{},last{},sampleTime{};bool anchored{},valid{};float position[3]{},velocity[3]{};
  void observe(std::uintptr_t tr,double now,const float* p){
    if(owner!=tr||!anchored||now<last||now-last>0.1){owner=tr;first=last=now;anchored=true;valid=false;for(int i=0;i<3;++i)position[i]=p[i];return;}
    double gap=now-last;last=now;if(gap<0.005)return;
    double dt=now-first;valid=dt>=0.005&&dt<=0.1;
    for(int i=0;i<3;++i){velocity[i]=float((p[i]-position[i])/dt);position[i]=p[i];}
    valid=valid&&std::isfinite(std::hypot(velocity[0],velocity[1],velocity[2]));sampleTime=first=now;
  }
  bool take(std::uintptr_t tr,double now,const float* n,float* out)const{
    bool ok=valid&&owner==tr&&now>=sampleTime&&now-sampleTime<=0.1;float along=ok ? FaceAirFacing::dot(velocity,n):0;
    for(int i=0;i<3;++i)out[i]=ok ? velocity[i]-along*n[i]:0;
    return ok;
  }
};
struct StopDeceleration {
  float initial[3]{},distance{};bool seeded{};
  float begin(const float* v){seeded=true;distance=0;for(int i=0;i<3;++i)initial[i]=v[i];return std::hypot(v[0],v[1],v[2]);}
  void integrate(float* q,const float* previous,double elapsed,float dt){
    float t0=float(std::fmax(0.0,std::fmin(0.35,elapsed))),t1=std::fmin(0.35f,t0+dt);
    float area=(t1-t0)*(1-(t0+t1)/(2*0.35f));
    for(int i=0;i<3;++i)q[i]+=initial[i]*area;
    (void)previous;distance+=std::hypot(initial[0],initial[1],initial[2])*area;
  }
  float speed(double elapsed)const{return std::hypot(initial[0],initial[1],initial[2])*float(std::fmax(0.0,1-elapsed/0.35));}
};
// M18_DECEL_END
thread_local StopMotion stopNativeMotion;
std::atomic_flag stopMotionWriter=ATOMIC_FLAG_INIT;std::atomic<unsigned> stopMotionSeq{0};std::atomic<std::uintptr_t> stopMotionOwner{0};std::atomic<double> stopMotionTime{0};std::atomic<float> stopMotionVelocity[3]{};
void sampleStopMotion(std::uintptr_t tr,double now,const float* p){
  stopNativeMotion.observe(tr,now,p);if(!stopNativeMotion.valid||stopMotionWriter.test_and_set())return;
  stopMotionSeq.fetch_add(1);stopMotionOwner.store(tr);stopMotionTime.store(stopNativeMotion.sampleTime);
  for(int i=0;i<3;++i)stopMotionVelocity[i].store(stopNativeMotion.velocity[i]);
  stopMotionSeq.fetch_add(1);stopMotionWriter.clear();
}
struct StopEndSnapshot {std::uintptr_t transform{};double time{};float velocity[3]{},forward[3]{};bool carryValid{},forwardValid{};};
StopEndSnapshot stopEndSnapshot;
// M21: no-hop ground/air -> wall entry. The WR request context carries the wall contact point (+0x2C) and normal (+0x38)
// (VERIFIED-RUNTIME log 20261126-141647: normal (-0.867,0,0.499) = the WS normal). The game thread posts a request and
// vetoes the WR; the worker rotates the hero gravity up from world up to the wall normal over 0.25 s and then starts the
// face hold without a stop hop.
std::atomic<bool> geArmedNow{false},gfEntryNoHop{false};std::atomic<unsigned> geReqSeq{0};std::atomic<float> geN[3]{},geP[3]{};
std::atomic<std::uint64_t> geVetoUntilMs{0};std::atomic<unsigned> geLogs{0};
// M21b: B cancels the face; the game would start WR/WS again at once while the stick and RT still push into the wall,
// so every WR request of the hero machine is refused and WS detection is ignored until this time.
std::atomic<std::uint64_t> geBUntilMs{0};std::atomic<unsigned> geBVetoes{0},geSameFaceVetoes{0},geSameFaceLogs{0};
constexpr std::uint64_t kBCancelBlockMs=1500,kTransferSettleMs=1000;
// M21c: hold start time (game-thread readable) and a face-to-face transfer request posted by the same-face callback.
// M21d: outer-edge wrap. A walk-off whose release leaves the face plane (no wall behind it) while B is held becomes a
// face transfer onto the face whose normal is the in-plane travel direction (the face around the edge).
// M21h: last pinned on-face position and in-plane travel direction (game thread), used when the game starts its
// ledge state at a face edge.
std::atomic<float> gfEdgeP[3]{},gfEdgeDir[3]{},gfEdgeN[3]{};std::atomic<bool> gfEdgeValid{false};
// M21fy: last top wrap that found no top (world-up ground far); top wraps near it are held at the edge for 3 s.
std::atomic<float> geNoTopP[3]{};std::atomic<std::uint64_t> geNoTopMs{0};std::atomic<float> geSideFarP[3]{};std::atomic<std::uint64_t> geSideFarMs{0};
// M21ga: parallel face behind a top edge (probe at the top wrap): point, normal, time.
std::atomic<float> geSetBackP[3]{},geSetBackN[3]{};std::atomic<std::uint64_t> geSetBackMs{0};
std::atomic<float> geSbOldP[3]{},geSbOldN[3]{};std::atomic<std::uint64_t> geSbDoneMs{0};
// M21dx: the face and edge point of the last M21dw downward_side wrap, for the way back when it finds no wall.
std::atomic<float> geDsN[3]{},geDsP[3]{};std::atomic<std::uint64_t> geDsMs{0},geDsBackMs{0};std::atomic<std::uint64_t> geLedgeWrapMs{0};std::atomic<unsigned> geLedgeLogs{0};
// M21at/M21au/M21av post-wrap settle state (see wrapSettleRefuse and the M21av plane step in gfStep).
// M21be: last hero position the game reported grounded (gravity block flag 0) during a pinned face hold.
std::atomic<float> geGroundedP[3]{}; std::atomic<double> geGroundedT{0.0}; std::atomic<float> geGroundedN[3]{};
// M21id (run 20261211-233734 14:45:21.297, VERIFIED-RUNTIME): wall -> 1 m deep underside of a billboard -> billboard face. The last grounded point was still on the wall
// (0.5 s old); the wrap off the underside used it as its corner, 1.8 m behind the hero: 2.5 m in one frame. Only a point of the walked face counts.
bool groundedOnEdgeFace() noexcept { return geGroundedN[0].load()*gfEdgeN[0].load()+geGroundedN[1].load()*gfEdgeN[1].load()+geGroundedN[2].load()*gfEdgeN[2].load()>0.9f; }
// M21gu (run 20261211-112837 02:35:10.07-13.31, VERIFIED-RUNTIME): standing still on the cornice slope (n 0,-0.342,0.940), no LB,
// the game's idle change moved the hero 1.1 m up and off the slope's end; with no ground (9999999, flag 2) the pinned fall
// hung for 3 s and WS was cancelled like B. A pinned hero that stands still in the fall for 0.3 s with no ground now
// glides back in 0.25 s to the last place the game saw him grounded on this face (0.2-2 m away), at most twice per 10 s.
std::atomic<std::int64_t> rgQpc{0}; float rgA[3]{}, rgB[3]{};
// M21mm (log 20261216-121708 03:28:26.066-.334 UTC, VERIFIED-RUNTIME): running up the east wall (up -1,0,0) the wall-cross guard
// glided the hero 1 m back from a sill 29 ms before a face jump (W+Space) took off; the glide wrote the position for its 0.25 s
// over the jump arc, so the hero stayed on the wall (plane_d 0.04 at 0.25 s against 1.57 m in the next jump). A wall-cross /
// pinned-walk glide (rgWalkGlide) now ends when the face air starts; the arc's own hit check takes over from there.
std::atomic<bool> rgWalkGlide{false};
// M21mz (log 20261217-045314 19:58:21.891-23.966 UTC, VERIFIED-RUNTIME): a face jump at a wall foot went under the street; the
// under-floor glide put the hero back on it, but its writes ended at 0.25 s while the face air still pushed him down: a
// second crossing started a new glide, the B cancel stopped the stores halfway (feet 0.16 m under the street) and the
// game's fall took him through the world (y -29, then a teleport). A glide before an under-floor cancel (rgHoldEnd) now
// keeps writing its end point until the position stores stop.
std::atomic<bool> rgHoldEnd{false};
void restoreGroundClamp(float* b) noexcept {
  const auto q0 = rgQpc.load(std::memory_order_acquire); if (!q0) return;
  if (rgHoldEnd.load(std::memory_order_relaxed) && !gfOn.load(std::memory_order_relaxed)) { rgQpc.store(0); rgHoldEnd.store(false); return; }
  if (rgWalkGlide.load(std::memory_order_relaxed) && gfFaceAirNow.load(std::memory_order_relaxed)) { rgQpc.store(0); rgWalkGlide.store(false);
    static std::atomic<unsigned> al{0}; if (al.fetch_add(1) < 40) msm2::writeLog("WS_FACE_WALL_CROSS event=glide_end reason=face_air t=%.3f", qpcSec(qpcNow() - q0)); return; }
  const float t = float(qpcSec(qpcNow() - q0) / 0.25), x = std::fmin(1.f, std::fmax(0.f, t)), s = x * x * (3.f - 2.f * x);
  for (int i = 0; i < 3; ++i) b[i] = rgA[i] + (rgB[i] - rgA[i]) * s;
  if (t >= 1.f && !rgHoldEnd.load(std::memory_order_relaxed)) { rgQpc.store(0); rgWalkGlide.store(false); }
}
std::atomic<std::uint64_t> geSettleUntilMs{0}, geSettleStartMs{0}; std::atomic<unsigned> geSettleRefusals{0}, geSettleShiftLogs{0}; std::atomic<float> geSettleShift{0.f};
struct EdgeWrap { bool armed{},requested{},stopped{}; double t{}; float p[3]{},delay{},dir[3]{},speed{}; } gfWrap; std::atomic<bool> geWrapHold{false},geForceHold{false};std::atomic<std::uint64_t> geWsExitMs{0};std::atomic<float> geFromN[3]{},geFromP[3]{},geToP[3]{};std::atomic<std::uint64_t> geTransferMs{0}; std::atomic<unsigned> gfWrapLogs{0};
// M21ap (owner 2026-12-08 R2, log 20261208-072039): during the 0.25 s gravity turn of an LB wrap the hero position was not
// controlled; the game walked it on past the edge and the new hold started 0.86-1.44 m off the new face (float). While the
// pivot runs, every hero SetPosition keeps only the game's motion along the edge line and puts the hero at the old
// standoff above the edge, along the blended up: the hero turns round the edge like on the ground.
std::atomic<bool> gcyWallAhead{false}; std::atomic<float> gcyDir[3]{};   // M21hd: the carried run meets a wall / its direction
struct GePivot { std::atomic<bool> on{false}; float k[3]{}, e[3]{}, from[3]{}, to[3]{}, so{}, so0{}, back{}, lift{}, v{}, f[3]{}; std::atomic<float> soAdd{0}, addT0{0}; std::atomic<std::int64_t> qpc0{0}; std::atomic<unsigned> edits{0}; } gePivot;
struct GeGroundWalk { std::atomic<float> d[2]{}, p[3]{}; std::atomic<double> t{0}; } geGroundWalk; std::atomic<unsigned> geGroundWrapLogs{0};
// M21er-r1: time of the last game change WR 0xB467FD0 -> climb over the top 0xB4507C0.
std::atomic<std::uint64_t> gWrTopVaultMs{0};
// M21my: time of the last MOD face-swing end (swing release), for the edge-wrap arm.
std::atomic<std::uint64_t> gSwingEndMs{0};
// M21na: time and point of the last face-fall contact landing.
std::atomic<std::uint64_t> gfLastLandMs{0}; float gfLastLandP[3]{};
// M21nb: the last steep (> 50 deg) landing-probe majority (>= 7 of 9): time, normal, probe point.
std::atomic<std::uint64_t> gSteepMajMs{0}; float gSteepMajN[3]{}, gSteepMajP[3]{};
// M21mw-r2: start time of the current WS hold (every GRAVITY_TEST start, also transfers).
std::atomic<std::uint64_t> gHoldAnyStartMs{0};
std::atomic<float> geEntryY{-1e9f};   // M21la: hero y at the last ground/air entry
std::atomic<std::uint64_t> geGroundEntryMs{0};   // M21lq: time of the last ground/air entry start
std::atomic<std::uint64_t> geTransferEntryMs{0};   // M21ls: time of the last face transfer entry start
std::atomic<float> geTransferFromN[3]{}, geTransferFromP[3]{};   // M21lu: the face left by that transfer (normal, hero point)
std::atomic<std::uint64_t> geHoldStartMs{0};std::atomic<float> geRefN[3]{},geRefP[3]{};std::atomic<unsigned> geRefSeq{0},geRefLogs{0};std::atomic<bool> geTransfer{false};std::atomic<unsigned> geTransferRefused{0};constexpr float kSameFaceCos=0.9396926f,kSameFacePlane=0.6f;
std::atomic<bool> stopEndReady{false};std::atomic<bool> stopHopRun{false};std::atomic<unsigned> stopDebounceLogs{0};
StopDebounce stopDebounce;
bool readStopMotion(std::uintptr_t tr,double now,const float* n,float* out){
  auto seq=stopMotionSeq.load();if(seq%2)return false;StopMotion snapshot;snapshot.owner=stopMotionOwner.load();snapshot.sampleTime=stopMotionTime.load();snapshot.valid=seq!=0;
  for(int i=0;i<3;++i)snapshot.velocity[i]=stopMotionVelocity[i].load();
  if(seq!=stopMotionSeq.load())return false;
  return snapshot.take(tr,now,n,out);
}


// M17_CAMERA_MAP_BEGIN: eight bounded hypotheses, admitted only by observed walking.
struct CameraFaceMap {
  struct Sample{float error[8]{},direction[3]{};} samples[256]{};
  std::uint64_t edges[256][4]{};unsigned used{},next{},validMask{},candidateSamples[8]{};std::uintptr_t owner{};float normal[3]{},medianError[8]{999,999,999,999,999,999,999,999};
  void reset(std::uintptr_t source,const float* n){used=next=validMask=0;owner=source;std::memset(edges,0,sizeof edges);for(int i=0;i<3;++i)normal[i]=n[i];FaceAirFacing::unit(normal);for(float& e:medianError)e=999;for(unsigned& count:candidateSamples)count=0;}
  void sync(std::uintptr_t source,const float* n){float u[3]={n[0],n[1],n[2]};if(!FaceAirFacing::unit(u))return;if(owner!=source||FaceAirFacing::dot(u,normal)<0.999f)reset(source,n);}
  static bool coherent(const float* m,const float* n){
    for(int r=0;r<3;++r)for(int i=0;i<3;++i)if(!std::isfinite(m[4*r+i]))return false;
    float up[3]={n[0],n[1],n[2]},row0[3]={m[0],m[1],m[2]},rowUp[3]={m[4],m[5],m[6]},row2[3]={m[8],m[9],m[10]};
    // M21fu: the setter m0 rows seen at runtime on faces are degenerate (r0 = -r2, e.g. r0=1,0,0 r2=-1,0,0), not a rotation
    // basis; refuse such a matrix so no candidate is ever admitted or chosen from it.
    if(!(FaceAirFacing::unit(up)&&FaceAirFacing::unit(rowUp)&&FaceAirFacing::unit(row2)&&FaceAirFacing::dot(rowUp,up)>0.95f))return false;
    return !FaceAirFacing::unit(row0)||std::fabs(FaceAirFacing::dot(row0,row2))<0.95f;
  }
  static bool predict(unsigned candidate,const float* m,float sx,float sy,const float* n,float* out){
    if(candidate>=8||!std::isfinite(sx)||!std::isfinite(sy)||std::hypot(sx,sy)<=0.2f)return false;
    float up[3]={n[0],n[1],n[2]};if(!FaceAirFacing::unit(up))return false;unsigned row=candidate/2<2 ? 8:0;float sign=(candidate/2)%2 ? -1.f:1.f;
    float forward[3];for(int i=0;i<3;++i)forward[i]=sign*m[row+i];float along=FaceAirFacing::dot(forward,up);for(int i=0;i<3;++i)forward[i]-=along*up[i];if(!FaceAirFacing::unit(forward))return false;
    float right[3];FaceAirFacing::cross(forward,up,right);float hand=candidate%2 ? -1.f:1.f;
    for(int i=0;i<3;++i)out[i]=sy*forward[i]+sx*hand*right[i];
    return FaceAirFacing::unit(out);
  }
  bool threeDirections(int candidate=-1)const{
    std::uint64_t valid[4]{};for(unsigned i=0;i<used;++i)if(candidate<0||samples[i].error[candidate]>=0)valid[i/64]|=std::uint64_t(1)<<(i%64);
    for(unsigned i=0;i<used;++i)if(valid[i/64]&(std::uint64_t(1)<<(i%64)))for(unsigned j=0;j<i;++j)if((valid[j/64]&(std::uint64_t(1)<<(j%64)))&&(edges[i][j/64]&(std::uint64_t(1)<<(j%64))))
      for(int word=0;word<4;++word)if(edges[i][word]&edges[j][word]&valid[word])return true;
    return false;
  }
  bool observe(const float* m,float sx,float sy,const float* actual,const float* n,float* errors){
    if(!coherent(m,n))return false;
    float wanted[3]={actual[0],actual[1],actual[2]};if(!FaceAirFacing::unit(wanted))return false;
    bool any=false;for(unsigned c=0;c<8;++c){float predicted[3];errors[c]=-1;if(!predict(c,m,sx,sy,n,predicted))continue;errors[c]=std::acos(std::fmax(-1.f,std::fmin(1.f,FaceAirFacing::dot(predicted,wanted))))*180.f/3.14159265358979323846f;any=true;}if(!any)return false;
    unsigned at=next;next=(next+1)%256;used=std::min(256u,used+1);auto& entry=samples[at];for(int c=0;c<8;++c)entry.error[c]=errors[c];for(int i=0;i<3;++i)entry.direction[i]=m[8+i];FaceAirFacing::unit(entry.direction);
    for(auto& word:edges[at])word=0;
    for(unsigned j=0;j<used;++j)if(j!=at){auto bitAt=std::uint64_t(1)<<(at%64),bitJ=std::uint64_t(1)<<(j%64);bool apart=FaceAirFacing::dot(entry.direction,samples[j].direction)<0.8660254037844386;
      if(apart){edges[at][j/64]|=bitJ;edges[j][at/64]|=bitAt;}else edges[j][at/64]&=~bitAt;}
    validMask=0;
    for(unsigned c=0;c<8;++c){float values[256];unsigned count=0;for(unsigned i=0;i<used;++i)if(samples[i].error[c]>=0)values[count++]=samples[i].error[c];candidateSamples[c]=count;medianError[c]=999;if(!count)continue;
      unsigned middle=count/2;std::nth_element(values,values+middle,values+count);float med=values[middle];if(count%2==0)med=(med+*std::max_element(values,values+middle))*0.5f;medianError[c]=med;
      if(count>=40&&threeDirections(int(c))&&med<10.f)validMask|=1u<<c;}
    return true;
  }
  int choose(const float* m,float sx,float sy,const float* n,float* out,const char*& reason)const{
    if(!validMask){bool samplesReady=false,directionsReady=false;for(int c=0;c<8;++c)if(candidateSamples[c]>=40){samplesReady=true;directionsReady|=threeDirections(c);}
      reason=!samplesReady ? "samples_lt_40" : !directionsReady ? "camera_directions_lt_3":"median_not_lt_10";return -1;}
    int best=-1;for(int c=0;c<8;++c)if((validMask&(1u<<c))&&(best<0||medianError[c]<medianError[best]))best=c;
    if(!coherent(m,n)||!predict(unsigned(best),m,sx,sy,n,out)){reason="current_basis_or_stick_invalid";return -1;}
    for(int c=0;c<8;++c)if(c!=best&&(validMask&(1u<<c))&&medianError[c]<=medianError[best]+0.1f){float other[3];if(!predict(unsigned(c),m,sx,sy,n,other)||FaceAirFacing::dot(out,other)<0.9993908270190958){reason="ambiguous_current_direction";return -1;}}
    reason="validated";return best;
  }
};
// M17_CAMERA_MAP_END
// M14_STATE_CORE_BEGIN: owned bounded snapshots/label classification, no native reads or writes.
enum class StateLabel:unsigned { F,W,J,H,G,A,L,Other };
enum class StateView:unsigned { Byte,Int,Float,Pointer };
struct StateContext { bool hold{},pinned{},air{},pushed{},vertical{}; };
struct StateFrameMetrics { double time{};float length{},dy{},vy{};unsigned quietY{},zeroPushed{};bool valid{};float direction[3]{}; };
struct StateFrameSampler {
  HeroFrameClock clock{};bool anchored{};float position[3]{},correction[3]{};StateContext previous{};StateFrameMetrics metrics{};
  void reset(){anchored=false;clock={};metrics={};}
  void call(double now,const float* p,StateContext c) {
    if(!anchored){clock.rebase(now,true);anchored=true;for(int i=0;i<3;++i){position[i]=p[i];correction[i]=0;}previous=c;return;}
    if(!clock.step(now,true))return;
    float d[3];for(int i=0;i<3;++i)d[i]=p[i]-position[i]-correction[i];
    float length=std::hypot(d[0],d[1],d[2]);double dt=clock.dt;
    bool valid=std::isfinite(length)&&std::isfinite(dt)&&dt>=0.005&&dt<=0.1;
    unsigned quiet=valid&&!c.hold&&c.vertical&&!previous.hold&&previous.vertical&&std::fabs(d[1])<0.002f ? std::min(10u,metrics.quietY+1) : 0;
    unsigned zero=valid&&c.hold&&c.pinned&&!c.air&&c.pushed&&previous.hold&&previous.pinned&&!previous.air&&previous.pushed&&length<=1e-5f ? std::min(10u,metrics.zeroPushed+1) : 0;
    metrics={now,length,d[1],valid ? float(d[1]/dt) : 0.f,quiet,zero,valid};
    if(valid&&length>1e-5f)for(int i=0;i<3;++i)metrics.direction[i]=d[i]/length;
    for(int i=0;i<3;++i){position[i]=p[i];correction[i]=0;}previous=c;
  }
  void applied(const float* wanted,const float* actual){for(int i=0;i<3;++i)correction[i]+=actual[i]-wanted[i];}
};
double stateAirAge(double now,double takeoff) {
  return std::isfinite(now)&&std::isfinite(takeoff)&&takeoff>0&&now>=takeoff ? now-takeoff : -1.0;
}
StateLabel chooseStateLabel(bool hold,bool pinned,bool air,float stick,double airTime,bool vertical,float ySpeed,const StateFrameMetrics& m,unsigned airRun=0,bool released=false) {
  if(hold){
    if(released)return StateLabel::L;
    if(air&&airTime>=0.05)return StateLabel::J;
    if(pinned&&!air){
      if(stick<0.2f)return StateLabel::F;
      if(stick>0.5f&&m.valid&&m.zeroPushed>=10)return StateLabel::H;
      if(stick>0.5f&&m.valid&&m.length>1e-5f)return StateLabel::W;
    }
  }else if(vertical){
    if(std::isfinite(ySpeed)&&std::fabs(ySpeed)>1.5f&&airRun>=3)return StateLabel::A;
    if(m.valid&&m.quietY>=10)return StateLabel::G;
  }
  return StateLabel::Other;
}
struct StateAirRun {
  unsigned consecutive{};
  unsigned sample(bool noHoldVertical,float speed){consecutive=noHoldVertical&&std::isfinite(speed)&&std::fabs(speed)>1.5f ? std::min(3u,consecutive+1) : 0;return consecutive;}
};
struct PositionChild {std::uintptr_t address{};unsigned heroOffset{},readable{};unsigned char bytes[0x200]{};};
struct PositionMirror {unsigned heroOffset{},offset{},matchG{},matchW{},totalG{},totalW{},nL{},nJ{};std::uintptr_t address{};double meanL{NAN},meanJ{NAN};};
struct StateSnap { unsigned char hero[0x1000]{},transform[0x100]{};unsigned heroBytes{},transformBytes{};StateLabel label{StateLabel::Other};float walking[3]{};double time{},takeoff{};bool pending{},positionValid{};float position[3]{};unsigned childCount{},childAttempts{};PositionChild children[64]{}; };
struct StateValues {
  std::uint64_t data[240]{};unsigned used{};
  bool contains(std::uint64_t v)const{for(unsigned i=0;i<used;++i)if(data[i]==v)return true;return false;}
  void add(std::uint64_t v){if(!contains(v)&&used<240)data[used++]=v;}
};
struct StateSeparation {StateValues ground{},air{},h{},j{},l{};};
struct StateCandidate {unsigned offset{};StateView view{};unsigned score{};};
struct StateSnapshotRing {
  StateSnap snapshots[420]{};unsigned next[7]{},sizes[7]{},used{};
  void reset(){for(auto& s:snapshots)s.heroBytes=s.transformBytes=0;for(unsigned i=0;i<7;++i)next[i]=sizes[i]=0;used=0;}
  StateSnap& reserve(StateLabel label){unsigned k=unsigned(label);auto& s=snapshots[k*60+next[k]];next[k]=(next[k]+1)%60;if(sizes[k]<60){++sizes[k];++used;}s.heroBytes=s.transformBytes=0;s.label=label;s.pending=false;s.positionValid=false;s.childCount=s.childAttempts=0;return s;}
  void resolveJ(double now,double takeoff,double landing){for(auto& s:snapshots)if(s.heroBytes>=4&&s.label==StateLabel::J&&s.pending){
    if(s.takeoff!=takeoff || (landing>=s.takeoff && landing-s.time<0.05)){s.heroBytes=0;s.pending=false;}
    else if(now-s.time>=0.05)s.pending=false;
  }}
  void counts(unsigned* out)const{for(unsigned i=0;i<8;++i)out[i]=0;for(const auto& s:snapshots)if(s.heroBytes>=4&&!s.pending)++out[unsigned(s.label)];}
  bool coverage(StateLabel target=StateLabel::A)const{unsigned c[8];counts(c);return c[0]>=10&&c[1]>=10&&c[4]>=10&&c[unsigned(target)]>=(target==StateLabel::H ? 5u:10u);}
  bool separate(unsigned off,StateView view,StateSeparation& out,StateLabel target=StateLabel::A)const {
    out={};unsigned width=view==StateView::Byte ? 1 : view==StateView::Pointer ? 8 : 4;
    if(view==StateView::Pointer && off%8)return false;
    bool actualPointer=false;
    for(const auto& s:snapshots){if(s.heroBytes<4||s.pending||s.label==StateLabel::Other)continue;
      bool ground=s.label==StateLabel::F||s.label==StateLabel::W||s.label==StateLabel::G;
      bool selected=ground||s.label==target;
      if(s.heroBytes<off+width){if(selected)return false;continue;}
      std::uint64_t value=0;std::memcpy(&value,s.hero+off,width);
      if(selected){
        if(view==StateView::Int){std::int32_t v;std::memcpy(&v,s.hero+off,4);if(v < -65536 || v>65535)return false;}
        if(view==StateView::Float){float v;std::memcpy(&v,s.hero+off,4);if(!std::isfinite(v)||(v!=0&&std::fabs(v)<1e-20f))return false;if(v==0)value=0;}
        if(view==StateView::Pointer){if(value && (value<0x10000 || value>0x7fffffffffffULL || value%8))return false;actualPointer|=value!=0;}
      }
      if(ground)out.ground.add(value);
      if(s.label==target)out.air.add(value);
      if(s.label==StateLabel::H)out.h.add(value);
      if(s.label==StateLabel::J)out.j.add(value);
      if(s.label==StateLabel::L)out.l.add(value);
    }
    if(!out.ground.used||!out.air.used||(view==StateView::Pointer&&!actualPointer))return false;
    for(unsigned i=0;i<out.ground.used;++i)if(out.air.contains(out.ground.data[i]))return false;
    return true;
  }
  std::vector<StateCandidate> candidates(StateLabel target=StateLabel::A)const {
    std::vector<StateCandidate> result;if(!coverage(target))return result;result.reserve(64);
    for(unsigned off=0;off<0x1000;off+=4){StateCandidate best{};bool have=false;
      for(StateView view:{StateView::Byte,StateView::Int,StateView::Float,StateView::Pointer}){StateSeparation sets;
        if(separate(off,view,sets,target)){unsigned score=sets.ground.used+sets.air.used;if(!have||score<best.score){best={off,view,score};have=true;}}}
      if(have)result.push_back(best);
    }
    std::sort(result.begin(),result.end(),[](const StateCandidate&a,const StateCandidate&b){return a.score!=b.score ? a.score<b.score : a.offset<b.offset;});
    if(result.size()>64)result.resize(64);
    return result;
  }
  void transformMeans(unsigned row,StateLabel label,double* sums,unsigned* n)const {
    for(unsigned k=0;k<4;++k){sums[k]=0;n[k]=0;}
    for(const auto& s:snapshots){if(s.heroBytes<4||s.pending||s.label!=label||s.transformBytes<row+16)continue;
      for(unsigned k=0;k<4;++k){float v;std::memcpy(&v,s.transform+row+4*k,4);if(std::isfinite(v)){sums[k]+=v;++n[k];}}}
    for(unsigned k=0;k<4;++k)if(n[k])sums[k]/=n[k];
  }
  bool movementVector(unsigned off,unsigned& match,unsigned& n)const {
    match=n=0;
    for(const auto& s:snapshots)if(s.heroBytes>=4&&!s.pending&&s.label==StateLabel::W){
      ++n;if(s.heroBytes<off+12)continue;float v[3];std::memcpy(v,s.hero+off,12);
      float length=std::hypot(v[0],v[1],v[2]),walking=std::hypot(s.walking[0],s.walking[1],s.walking[2]);
      if(!std::isfinite(length)||length<1e-5f||walking<0.9f)continue;
      double dot=0;for(int i=0;i<3;++i)dot+=double(v[i])*s.walking[i];
      if(dot/(length*walking)>0.98)++match;
    }
    return n>=10 && match*10>=n*9;
  }
  std::vector<PositionMirror> positionMirrors()const {
    unsigned countsByLabel[8];counts(countsByLabel);unsigned totalG=countsByLabel[unsigned(StateLabel::G)],totalW=countsByLabel[unsigned(StateLabel::W)];
    std::vector<PositionMirror> result;if(totalG<10||totalW<10)return result;
    using Key=std::pair<unsigned,std::uintptr_t>;struct Presence{unsigned g{},w{};};std::map<Key,Presence> identities;
    identities[{0xffffffffu,0}]={totalG,totalW};
    for(const auto& s:snapshots)if(s.heroBytes>=4&&!s.pending&&s.positionValid&&(s.label==StateLabel::G||s.label==StateLabel::W)){
      for(unsigned j=0;j<s.childCount;++j){const auto& child=s.children[j];auto& count=identities[{child.heroOffset,child.address}];if(s.label==StateLabel::G)++count.g;else ++count.w;}}
    for(const auto& item:identities){if(item.second.g*10<totalG*9||item.second.w*10<totalW*9)continue;
      struct View{const StateSnap* snapshot{};const unsigned char* bytes{};unsigned size{};};std::vector<View> views;views.reserve(used);
      unsigned maxBytes=item.first.first==0xffffffffu ? 0x1000:0x200;
      for(const auto& s:snapshots){if(s.heroBytes<4||s.pending||!s.positionValid)continue;
        if(item.first.first==0xffffffffu)views.push_back({&s,s.hero,s.heroBytes});
        else for(unsigned j=0;j<s.childCount;++j){const auto& c=s.children[j];if(c.heroOffset==item.first.first&&c.address==item.first.second){views.push_back({&s,c.bytes,c.readable});break;}}}
      for(unsigned off=0;off+12<=maxBytes;off+=4){PositionMirror candidate;candidate.heroOffset=item.first.first;candidate.address=item.first.second;candidate.offset=off;candidate.totalG=totalG;candidate.totalW=totalW;double sumL=0,sumJ=0;
        for(const auto& view:views){if(view.size<off+12)continue;float v[3];std::memcpy(v,view.bytes+off,12);const auto& s=*view.snapshot;
          double distance=std::hypot(double(v[0])-s.position[0],double(v[1])-s.position[1],double(v[2])-s.position[2]);if(!std::isfinite(distance))continue;
          if(s.label==StateLabel::G&&distance<=0.05)++candidate.matchG;
          if(s.label==StateLabel::W&&distance<=0.05)++candidate.matchW;
          if(s.label==StateLabel::L){sumL+=distance;++candidate.nL;}if(s.label==StateLabel::J){sumJ+=distance;++candidate.nJ;}}
        if(candidate.matchG*10<totalG*9||candidate.matchW*10<totalW*9)continue;
        candidate.meanL=candidate.nL ? sumL/candidate.nL : NAN;candidate.meanJ=candidate.nJ ? sumJ/candidate.nJ : NAN;result.push_back(candidate);
      }
    }
    std::sort(result.begin(),result.end(),[](const PositionMirror& a,const PositionMirror& b){double la=a.nL ? a.meanL:-1,lb=b.nL ? b.meanL:-1;if(la!=lb)return la>lb;double ja=a.nJ ? a.meanJ:-1,jb=b.nJ ? b.meanJ:-1;if(ja!=jb)return ja>jb;return a.heroOffset!=b.heroOffset ? a.heroOffset<b.heroOffset : a.offset<b.offset;});
    if(result.size()>32)result.resize(32);
    return result;
  }

};
struct StateCadence {
  bool started{};std::uint64_t next{};
  bool due(std::uint64_t now){if(!started){started=true;next=now+50;return true;}if(now<next)return false;next+=((now-next)/50+1)*50;return true;}
};
template<class Reader> unsigned readStatePrefix(std::uintptr_t base,unsigned char* out,unsigned bytes,Reader read){
  if(!base||base>UINTPTR_MAX-bytes)return 0;
  unsigned readable=0;for(unsigned off=0;off<bytes;off+=0x100){if(!read(base+off,out+off,0x100))break;readable=off+0x100;}return readable;
}
template<class Reader> void capturePositionObjects(StateSnap& s,std::uintptr_t hero,Reader read){
  s.positionValid=false;s.childCount=s.childAttempts=0;
  if(s.transformBytes<0x3c)return;
  std::memcpy(s.position,s.transform+0x30,12);
  s.positionValid=std::isfinite(std::hypot(s.position[0],s.position[1],s.position[2]));if(!s.positionValid)return;
  std::uintptr_t seen[64]{};
  for(unsigned off=0;off+8<=std::min(0x400u,s.heroBytes)&&s.childAttempts<64;off+=8){std::uintptr_t address{};std::memcpy(&address,s.hero+off,8);
    if(address==hero||address<0x10000||address>0x7fffffffffffULL||address%8)continue;
    bool duplicate=false;for(unsigned i=0;i<s.childAttempts;++i)duplicate|=seen[i]==address;if(duplicate)continue;
    seen[s.childAttempts++]=address;auto& child=s.children[s.childCount];child.address=address;child.heroOffset=off;child.readable=readStatePrefix(address,child.bytes,0x200,read);if(child.readable>=12)++s.childCount;
  }
}
// M14_STATE_CORE_END
StateSnapshotRing stateSnapshots;
std::mutex stateSnapshotsMu,stateFramesMu;
StateFrameSampler stateFrames;
std::atomic<bool> stateDiagOn{false},stateVertical{false};
std::atomic<std::uintptr_t> stateHeroTransform{0};
std::atomic<unsigned> stateEpoch{0},stateDrops{0};
unsigned stateFrameEpoch{},stateFrameDrops{};std::uintptr_t stateFrameTransform{};
std::atomic<double> gfFaceTakeoffTime{0},gfFaceLandingTime{0};
void stateReport(const char* reason){
  std::lock_guard<std::mutex> lock(stateSnapshotsMu);if(!stateSnapshots.used)return;
  stateSnapshots.resolveJ(qpcSec(qpcNow()),gfFaceTakeoffTime.load(),gfFaceLandingTime.load());
  unsigned counts[8];stateSnapshots.counts(counts);auto mirrors=stateSnapshots.positionMirrors();unsigned positionG=0,positionW=0;
  for(const auto& sample:stateSnapshots.snapshots)if(sample.heroBytes>=4&&!sample.pending&&sample.positionValid){positionG+=sample.label==StateLabel::G;positionW+=sample.label==StateLabel::W;}
  msm2::writeLog("WS_STATE_SUMMARY report=%s ring_used=%u F=%u W=%u J=%u H=%u G=%u A=%u L=%u other=%u candidate_count_A=0 candidate_count_H=0 ground_air_search_retired=1 position_mirror_count=%u diagnostic_only=1",
    reason,stateSnapshots.used,counts[0],counts[1],counts[2],counts[3],counts[4],counts[5],counts[6],counts[7],unsigned(mirrors.size()));
  msm2::writeLog("WS_POSITION_MIRROR_SUMMARY report=%s G=%u W=%u L=%u J=%u position_G=%u position_W=%u coverage_complete=%u candidate_count=%u max_objects=64 pointer_depth=1 tolerance_m=0.05 minimum_G_W=10 diagnostic_only=1",reason,counts[4],counts[1],counts[6],counts[2],positionG,positionW,unsigned(counts[4]>=10&&counts[1]>=10&&positionG*10>=counts[4]*9&&positionW*10>=counts[1]*9),unsigned(mirrors.size()));
  for(const auto& mirror:mirrors){char object[80];if(mirror.heroOffset==0xffffffffu)std::snprintf(object,sizeof object,"hero");else std::snprintf(object,sizeof object,"hero_ptr_0x%x@0x%llx",mirror.heroOffset,(unsigned long long)mirror.address);
    msm2::writeLog("WS_POSITION_MIRROR obj=%s off=0x%x G_match=%u/%u W_match=%u/%u L_mean_dist=%.6f J_mean_dist=%.6f L_n=%u J_n=%u report=%s diagnostic_only=1",object,mirror.offset,mirror.matchG,mirror.totalG,mirror.matchW,mirror.totalW,mirror.meanL,mirror.meanJ,mirror.nL,mirror.nJ,reason);}
  for(unsigned row=0;row<0x100;row+=16){double j[4],w[4];unsigned nj[4],nw[4];stateSnapshots.transformMeans(row,StateLabel::J,j,nj);stateSnapshots.transformMeans(row,StateLabel::W,w,nw);
    if(!(nj[0]+nj[1]+nj[2]+nj[3]+nw[0]+nw[1]+nw[2]+nw[3]))continue;
    msm2::writeLog("WS_STATE_TRANSFORM report=%s off=0x%x J_mean=%.9g,%.9g,%.9g,%.9g W_mean=%.9g,%.9g,%.9g,%.9g J_n=%u,%u,%u,%u W_n=%u,%u,%u,%u finite_only=1",
      reason,row,j[0],j[1],j[2],j[3],w[0],w[1],w[2],w[3],nj[0],nj[1],nj[2],nj[3],nw[0],nw[1],nw[2],nw[3]);
  }
}
struct GfLocal { CameraFaceMap cameraMap{};bool cameraLiveUsed{};int cameraCandidate{-1};const char* cameraReason{"not_checked"};double cameraCheckTime{-1}; FaceAirFacing airFacing{};FaceWalkoff walkoff{};FlightRefly refly{};float airHandoff[3]{};bool airHandoffOn{},airHandoffJump{};FaceLocomotionDown locoDown{};FaceContactProbe probe{};double fallIgnoreUntil{}; FaceTakeoffHistory takeoffHistory{}; FaceFacingProbe facing{}; unsigned stopTraceId{};StopTraceBudget stopTrace{};bool stopReleaseBlocked{};StopDeceleration stopDecel{};StopRotation stopRotation{};StopEpisode stopEpisode{};bool stopHop{};StopHopArc hopArc{};StopStandProbe standProbe{}; double stopHopTakeoff{}; HeroFrameClock frameClock{}; FaceAirMapping airMapping{}; FaceJumpTrace jumpTrace{}; FaceStopControl stop{}; FacePlaneFollow follow{}; FaceReapproach reapproach{}; FacePlaneHistory planeHistory{}; bool stopPushFrame{}; FaceFallGuard fallGuard{}; std::int64_t callLast{}; FaceWalkModel walk{}; FaceWalkFrame walkFrame{}; const char* airSource{"none"}; unsigned gen{~0u}; bool init{}; std::int64_t last{}; float pLast[3]{}, vy{}, vg[3]{}, vh[2]{}, t{}, pinT{}, pushT{}, faceJumpT{-1.f}, dash[3]{}, faceAirT{}, lastCorr[3]{}, frameDt{}, moveDir[3]{}, moveDirT{9.f}, moveVel[3]{}, airVel[3]{}; std::int64_t moveQpc{}; bool faceAir{}; unsigned holdLogs{}, dashSeen{}, zipSeen{}; bool left{}, model{}, launched{}, pinned{}; unsigned frames{}, pinPresses{}; std::int64_t stepQpc{}; float vyEma{}; bool landHold{}; float landP[3]{}; double landHoldStart{}, landAirEnd{}; float jumpRestD{}; bool airNoSteer{}; unsigned laFrames{},laWrites{},laFlagBlocked{},laHeightBlocked{}; float laMaxOld{},laLastH{},laLast43c{}; std::uint8_t laLastFlag{}; bool landCarryOn{}, lfsOn{}, zipUsedAir{}; float lfsMoved{}, lfsUndone{}, lfsH0{}; double lfsStart{}; unsigned lfsFrames{}; float landCarry[3]{}, landCarryAdded{}; double landCarryStart{}; unsigned landCarryFrames{}; std::uint64_t chargeWaitMs{}; } gfL;
void gfLogPlane(const char* event) {
  msm2::writeLog("WS_GRAVITY_FORCE_PLANE event=%s point=%.3f,%.3f,%.3f source=%s",
    event, gfP0[0].load(), gfP0[1].load(), gfP0[2].load(), gfPlaneFromWall.load() ? "wall_point_0x338" : "ws_position_minus_0.5n");
}
void gfCheckPlane() {
  float p[3] = {gfP0[0].load(), gfP0[1].load(), gfP0[2].load()};
  if (gfL.planeHistory.changed(p)) gfLogPlane("changed_gt_0.05m");
}
// M10u: velocity search. The game's own vertical speed is estimated from its per-frame steps between our stores
// (gfVyGame); gvTestAddr (set by the search) gets the model's vertical speed each tick during a test hold.
std::atomic<float> gfVyGame{0}; std::atomic<std::int64_t> gfVyGameQpc{0}; std::atomic<std::uintptr_t> gvTestAddr{0}; std::atomic<std::uint64_t> gvTestWrites{0};
struct FloatStore { std::uintptr_t a; float v; }; void floatStoreCb(void* c) { auto* k = static_cast<FloatStore*>(c); *reinterpret_cast<volatile float*>(k->a) = k->v; }
std::atomic<bool> gfModelUsed{false};
void gbWrite(const float* v);
std::atomic<unsigned> cameraMapChecks{0};
bool capturedCameraMatrix(float* matrix,std::uintptr_t& owner,const char*& reason){
  if(!setInstalled.load()){reason="setter_not_installed";return false;}
  for(int attempt=0;attempt<2;++attempt){unsigned seq=setMatrixSeq.load(std::memory_order_acquire);if(seq&1u)continue;unsigned ok=setMOk.load();auto time=setMatrixMs.load();owner=setMatrixOwner.load();for(int i=0;i<16;++i)matrix[i]=setM[0][i].load(std::memory_order_relaxed);
    if(seq!=setMatrixSeq.load(std::memory_order_acquire))continue;
    auto now=GetTickCount64();if(!(ok&1u)||!owner){reason="matrix_unreadable";return false;}if(now<time||now-time>150){reason="matrix_stale";return false;}reason="fresh";return true;}
  reason="matrix_publication_busy";return false;
}
bool cameraLiveDirection(const float* n,float sx,float sy,float* out){
  gfL.cameraLiveUsed=false;gfL.cameraCandidate=-1;
  if(!ws::drive::wsFaceCameraMap.load()){gfL.cameraReason="disabled";return false;}
  float matrix[16];std::uintptr_t owner{};if(!capturedCameraMatrix(matrix,owner,gfL.cameraReason))return false;
  gfL.cameraMap.sync(owner,n);gfL.cameraCandidate=gfL.cameraMap.choose(matrix,sx,sy,n,out,gfL.cameraReason);gfL.cameraLiveUsed=gfL.cameraCandidate>=0;return gfL.cameraLiveUsed;
}
void cameraMapObserve(bool steady,const float* n,double now){
  float matrix[16],errors[8];for(float& e:errors)e=-1;std::uintptr_t owner{};const char* reason="unavailable";bool have=capturedCameraMatrix(matrix,owner,reason);
  const auto& sample=gfL.walk.ring[(gfL.walk.next+63)%64];if(sample.speed<=2.f)return;float sx=float(std::sin(sample.stick)),sy=float(std::cos(sample.stick));
  if(have){gfL.cameraMap.sync(owner,n);float down=gfL.walkFrame.gameValid ? -gfL.walkFrame.gameStep[1]/gfL.frameDt : 99.f;
    bool qualified=steady&&down<=6.f&&now>=gfL.fallIgnoreUntil;
    if(qualified){if(!gfL.cameraMap.observe(matrix,sx,sy,gfL.walk.velocity,n,errors))reason="source_rows_invalid";else reason="sampled_steady";}
    else{reason=steady ? "fall_or_landing_guard":"walking_not_steady";for(unsigned c=0;c<8;++c){float predicted[3],actual[3]={gfL.walk.velocity[0],gfL.walk.velocity[1],gfL.walk.velocity[2]};if(CameraFaceMap::predict(c,matrix,sx,sy,n,predicted)&&FaceAirFacing::unit(actual))errors[c]=std::acos(std::fmax(-1.f,std::fmin(1.f,FaceAirFacing::dot(predicted,actual))))*180.f/3.14159265358979323846f;}}
  }
  if(now-gfL.cameraCheckTime<0.5||cameraMapChecks.load()>=200)return;
  gfL.cameraCheckTime=now;if(cameraMapChecks.fetch_add(1)>=200)return;
  msm2::writeLog("WS_CAMERA_MAP_CHECK errors_deg=%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f median_deg=%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f n=%u camera_directions_ge_3=%u valid_mask=0x%x reason=%s steady=%u r0=%.3f,%.3f,%.3f r1=%.3f,%.3f,%.3f r2=%.3f,%.3f,%.3f source=setter_m0 fresh=%u camera_owner=0x%llx candidate_n=%u,%u,%u,%u,%u,%u,%u,%u",
    errors[0],errors[1],errors[2],errors[3],errors[4],errors[5],errors[6],errors[7],gfL.cameraMap.medianError[0],gfL.cameraMap.medianError[1],gfL.cameraMap.medianError[2],gfL.cameraMap.medianError[3],gfL.cameraMap.medianError[4],gfL.cameraMap.medianError[5],gfL.cameraMap.medianError[6],gfL.cameraMap.medianError[7],gfL.cameraMap.used,unsigned(gfL.cameraMap.threeDirections()),gfL.cameraMap.validMask,reason,unsigned(steady),have ? matrix[0]:0,have ? matrix[1]:0,have ? matrix[2]:0,have ? matrix[4]:0,have ? matrix[5]:0,have ? matrix[6]:0,have ? matrix[8]:0,have ? matrix[9]:0,have ? matrix[10]:0,unsigned(have),(unsigned long long)owner,gfL.cameraMap.candidateSamples[0],gfL.cameraMap.candidateSamples[1],gfL.cameraMap.candidateSamples[2],gfL.cameraMap.candidateSamples[3],gfL.cameraMap.candidateSamples[4],gfL.cameraMap.candidateSamples[5],gfL.cameraMap.candidateSamples[6],gfL.cameraMap.candidateSamples[7]);
}
// M12: axes are the learned rotation/mirror of the game's own face walking; no camera-manager reads.
bool faceScreenAxes(const float* n, float* p, float* r) {
  return gfL.airMapping.direction(0.f,1.f,n,p) && gfL.airMapping.direction(1.f,0.f,n,r);
}
std::atomic<float> wgiLx{0}, wgiLy{0};
bool faceAirDir(const float* n, float* out) {
  for(int i=0;i<3;++i) out[i]=0;
  float sx=wgiLx.load(std::memory_order_relaxed), sy=wgiLy.load(std::memory_order_relaxed);
  float mag=std::hypot(sx,sy), p[3],r[3];
  if(!std::isfinite(mag) || mag<=0.2f)return false;
  if(cameraLiveDirection(n,sx,sy,out))return true;
  if(!faceScreenAxes(n,p,r))return false;
  for(int i=0;i<3;++i) out[i]=(sx*r[i]+sy*p[i])/mag;
  return true;
}
std::atomic<double> gfLastReleaseMs{0};std::atomic<bool> gfWalkoffActive{false};std::atomic<std::uint64_t> gfNoGroundFallMs{0};std::atomic<float> gfWalkoffSpeed{0},gfWalkoffDistance{0},gfFallUp{0},gfFallPlanar{0},gfFallTime{0};std::atomic<unsigned> gfWalkoffFrames{0};
void walkoffEnd(const char* why){if(gfWalkoffActive.exchange(false))msm2::writeLog("WS_FACE_FALL event=end reason=%s t=%.3f v_u=%.3f v_plane=%.3f plane_d=%.3f frames=%u",why,gfFallTime.load(),gfFallUp.load(),gfFallPlanar.load(),gfWalkoffDistance.load(),gfWalkoffFrames.load());}
thread_local std::uintptr_t faceFacingNativeTransform=0;
struct FaceFacingCallScope {std::uintptr_t old{faceFacingNativeTransform};explicit FaceFacingCallScope(std::uintptr_t tr){faceFacingNativeTransform=tr;}~FaceFacingCallScope(){faceFacingNativeTransform=old;}};
std::atomic<std::uintptr_t> airFacingTransform{0},airFacingHoldTransform{0};std::atomic<unsigned> airFacingGeneration{0};
std::atomic<std::uint64_t> stopTraceStartMs{0};std::atomic<bool> stopTraceStarted{false},stopTraceFailure{false};std::atomic<unsigned> stopTraceSamples{0};
void stopTraceMissing(const char* reason){if(!stopTraceFailure.exchange(true))msm2::writeLog("WS_STOP_TRACE event=unavailable reason=%s",reason);}
void stopTracePoll(std::uint64_t now){auto start=stopTraceStartMs.load();if(start&&now>=start&&now-start>=1500&&!stopTraceSamples.load())stopTraceMissing(stopTraceStarted.load() ? "no_native_call":"episode_not_started");}
std::atomic<bool> stopFacingRun{false},zipLandHold{false};std::atomic<float> stopMaxUp{0},stopMaxFwd{0},stopExtended{0};
std::atomic<bool> airFacingRun{false};std::atomic<unsigned> airFacingWrites{0},airFacingOverwritten{0};std::atomic<float> airFacingMaxDev{0};
void airFacingEnd(const char* reason){zipLandHold.store(false);if(stopFacingRun.exchange(false))msm2::writeLog("WS_STOP_TRACE event=rotation writes=%u max_up_dev_deg=%.3f max_fwd_dev_deg=%.3f blend_s=0.2 extended_s=%.3f reason=%s",airFacingWrites.load(),stopMaxUp.load(),stopMaxFwd.load(),stopExtended.load(),reason);if(airFacingRun.exchange(false))msm2::writeLog("WS_FACE_AIR_FACING writes=%u overwritten_next_call=%u max_dev_deg=%.3f reason=%s",airFacingWrites.load(),airFacingOverwritten.load(),airFacingMaxDev.load(),reason);airFacingTransform.store(0);}
void airFacingBegin(const float* direction,const float* normal){
  airFacingEnd("new_air_phase");
  auto tr=airFacingHoldTransform.load();
  if(!ws::drive::wsFaceAirFacing.load()||!tr||gfTransform.load()!=tr||gfL.gen!=gfGen.load()||!gfL.airFacing.begin(direction,normal))return;
  airFacingTransform.store(tr);airFacingGeneration.store(gfL.gen);
  airFacingWrites.store(0);airFacingOverwritten.store(0);airFacingMaxDev.store(0);airFacingRun.store(true);
}
struct FaceAxesStore {std::uintptr_t tr{};unsigned gen{};const float* expected{};const float* rows{};bool wrote{};};
void faceAxesStoreCb(void* raw){auto& c=*static_cast<FaceAxesStore*>(raw);
  if(faceFacingNativeTransform!=c.tr||killed.load()||!gfOn.load()||wsActiveNow(GetTickCount64())||!ws::drive::wsFaceAirFacing.load()||gfGen.load()!=c.gen||gfTransform.load()!=c.tr||airFacingTransform.load()!=c.tr||airFacingGeneration.load()!=c.gen||!airFacingRun.load()||!(gfFaceAirNow.load()||gfWalkoffActive.load()||stopFacingRun.load()))return;
  if(std::memcmp(reinterpret_cast<const void*>(c.tr),c.expected,48))return;
  for(int row=0;row<3;++row)std::memcpy(reinterpret_cast<void*>(c.tr+16*row),c.rows+4*row,12); // Never store W.
  c.wrote=true;
}
// M21dg diagnostic (read-only; runtime 20261209-143446 05:37:33-05:39:29, VERIFIED-RUNTIME): walking down the wall n 0,0,1
// the hero stopped against a stone band at y 33.4 (screenshot: the band juts out of the glass). With LB (and LB+Shift) the
// game made no wall-run request there (the concave transfer starts only from that request, |n.y| < 0.3), so no wrap.
// Every unit 3-vector in the mover X (gravity block - 0x5F4, +0x000..+0x7FF) is logged once per blocked episode.
// M21dg-r1 (runtime 20261209-144946 05:52:28-05:53:40): the hero shook 0.15 m along the face normal while blocked at a
// street corner, so the travel is measured in the face plane only.
// M21dh (same run, external read-only reads of X while pushing A into that corner, OBSERVED-CORRELATION): only while the
// hero pushed into an obstacle X+0x160 held a contact point and X+0x16C its unit normal (copies at +0x3E8/+0x3F4 and
// +0x46C/+0x478): point -108.200,2.387,37.948 n -1,0,0 (a wall 0.46 m to the right of the hero at -108.660,2.386,36.649);
// on a slope-faced obstacle n -0.565,0.825,0.025; gone after the key release. With LB held, a blocked hero whose contact
// normal is steeper than 50 deg to the face (and within 1.2 m) now transfers onto that surface like a concave wrap
// (n.y >= 0.7 -> world up, as the re-pin); without LB nothing changes (it stands against it, owner spec).
extern std::atomic<std::uint64_t> gfRepinBlendUntilMs; extern std::atomic<float> atStickWorld[3];
void blockedScanStep(const float* p){
  static std::uint64_t since=0;static float p0[3]{};static bool wrapped=false,lbLogged=false;static std::atomic<unsigned> wrapLogs{0};
  const std::uint64_t ms=GetTickCount64();const float sx=wgiLx.load(),sy=wgiLy.load();
  if(!gfOn.load()||!gfPinnedNow.load()||gfFaceAirNow.load()||gfWalkoffActive.load()||sx*sx+sy*sy<0.25f||gbAddr<=0x5F4){since=0;wrapped=lbLogged=false;return;}
  const float n0[3]={gfN0[0].load(),gfN0[1].load(),gfN0[2].load()};float dv[3]={p[0]-p0[0],p[1]-p0[1],p[2]-p0[2]};
  const float dn=dv[0]*n0[0]+dv[1]*n0[1]+dv[2]*n0[2];for(int i=0;i<3;++i)dv[i]-=dn*n0[i];
  // M21dp: the in-plane direction of the last travel before the block (set whenever the hero moved >= 0.05 m).
  static float lastDir[3]{};static bool lastDirOk=false;
  // M21eh (run 20261210-002132 15:24:35-38, VERIFIED-RUNTIME): at the foot of a wall (n 0,0,1) the hero, pushing down into
  // the street with LB, slid sideways along it at ~0.5 m/s (x -151.5 -> -150.0), so every 200 ms window had >= 0.05 m of
  // travel and the block was never seen. The block is now a lack of progress along the last direction walked at
  // >= 1.5 m/s; slower travel neither renews that direction nor ends the window.
  {const float tl=std::hypot(dv[0],dv[1],dv[2]);const std::uint64_t dt=since ? ms-since:0;
   const bool fast=since&&tl>=0.05f&&tl<2.f&&dt>0&&tl*1000.f>=1.5f*float(dt);
   // M21ei (run 20261210-003638 15:39:51-53, VERIFIED-RUNTIME, no LB): at the foot of a wall (n -0.113,0,0.994) the hero
   // was turned by the street into a sideways slide at ~2.4 m/s with the stick unchanged, and that slide became the
   // last direction (dir 0.994,0,0.113, facing 0.00). A turn of more than 60 deg with the same stick is a deflection by
   // the obstacle, not a new walk direction, so it does not renew the direction.
   static float lastSx=0.f,lastSy=0.f;
   if(fast){float nd[3];for(int i=0;i<3;++i)nd[i]=dv[i]/tl;
     const bool sameStick=std::fabs(sx-lastSx)<0.1f&&std::fabs(sy-lastSy)<0.1f;
     const bool deflected=lastDirOk&&sameStick&&nd[0]*lastDir[0]+nd[1]*lastDir[1]+nd[2]*lastDir[2]<0.5f;
     if(!deflected){std::memcpy(lastDir,nd,sizeof lastDir);lastDirOk=true;lastSx=sx;lastSy=sy;}}
   const float along=lastDirOk ? dv[0]*lastDir[0]+dv[1]*lastDir[1]+dv[2]*lastDir[2]:tl;
   if(!since||along>=0.05f){if(!since)lastDirOk=false;
     since=ms;wrapped=lbLogged=false;std::memcpy(p0,p,sizeof p0);return;}}
  if(ms-since<200)return;
  float cp[6];const bool cok=msm2::readMemory(gbAddr-0x5F4+0x160,cp,sizeof cp)&&std::isfinite(cp[0]+cp[1]+cp[2]+cp[3]+cp[4]+cp[5]);
  const float* cn=cp+3;const float cl=cok ? cn[0]*cn[0]+cn[1]*cn[1]+cn[2]*cn[2]:0.f;
  // M21eg (run 20261209-235626 15:08:11, VERIFIED-RUNTIME external read): walking down a wall (n -1,0,0) into the street
  // with LB the contact was X+0x160 -241.606,1.000,85.420 n 0,1,0 while the feet were at -240.19,1.40,85.42: 1.47 m away,
  // over the old 1.2 m limit, so no wrap. On a face the body stands along the face normal, so the contact may lie up to
  // the body height out along it: the limit is now 1.2 m in the face plane with -0.5..2.0 m along the normal.
  const float cdv[3]={cp[0]-p[0],cp[1]-p[1],cp[2]-p[2]},cdn=cdv[0]*n0[0]+cdv[1]*n0[1]+cdv[2]*n0[2];
  const float cd=cok&&cdn>-0.5f&&cdn<2.f ? std::hypot(cdv[0]-cdn*n0[0],cdv[1]-cdn*n0[1],cdv[2]-cdn*n0[2]):1e9f,c=cok ? cn[0]*n0[0]+cn[1]*n0[1]+cn[2]*n0[2]:1.f;
  // M21dp (log 20261209-172445 08:28:50-52.4, VERIFIED-RUNTIME): walking up the chamfer n -0.707,0,0.707 with LB the hero
  // was stopped (state 0xB4451D0, HYPOTHESIS: under the stone band) and X+0x160 gave n 0.707,0,0.707 at 1.20 m, a face
  // square to the travel (up), not facing it; the wrap went there, found no wall (h 9.838) and WS was cancelled (fall to
  // the street). The obstacle must face the last travel direction: dot(contact normal, travel) < -0.5.
  // M21ek (run 20261210-010741 16:10:11, VERIFIED-RUNTIME): standing at the foot of a wall (n 0,0,1) and then pushing
  // down into the street with LB gave `skipped reason=not_facing_travel dir_ok=0` (no walk before the push). Without a
  // last direction, a floor contact (n.y >= 0.7, present only while pushing into it, M21dh) is taken against the
  // world-down direction in the face plane.
  float downIn[3]={-n0[1]*n0[0],-1.f-n0[1]*n0[1],-n0[1]*n0[2]};
  {const float dl=std::hypot(downIn[0],downIn[1],downIn[2]);for(int i=0;i<3;++i)downIn[i]=dl>0.3f ? downIn[i]/dl:0.f;}
  const float facing=lastDirOk&&cok ? cn[0]*lastDir[0]+cn[1]*lastDir[1]+cn[2]*lastDir[2]
    :cok&&cn[1]>=0.7f ? cn[0]*downIn[0]+cn[1]*downIn[1]+cn[2]*downIn[2]:cok ? -1.f:1.f;
  // M21eo (run 20261210-025640 18:00:46.337, VERIFIED-RUNTIME): after a side walk-off without LB the hero landed against
  // a building side 70 deg off (n -0.939,0,0.344, `steep_lb_not_held`) and LB+A into it gave `not_facing_travel dir_ok=0
  // facing=1.00`: with no last travel direction, a non-floor contact was never taken. The contact normal is present only
  // while pushing into an obstacle (M21dh), so without a last direction a non-floor contact counts as faced.
  // M21nt (45 logs of 2026-12-16..26, VERIFIED-RUNTIME): 7 of 20 spells of running in place were `not_facing_travel` with facing -0.49 to
  // 0.05: the last travel was along the obstacle or older than the push. The stick's own world direction in the face's plane decides too.
  // It also refuses: log 20261226-155857 07:03:15.891 UTC, pushing up at a door the hero touched the floor under him and WS ended on it.
  float stick=0.f;{float st[3],sn=0.f,sl=0.f;for(int i=0;i<3;++i){st[i]=atStickWorld[i].load(std::memory_order_relaxed);sn+=st[i]*n0[i];}
    for(int i=0;i<3;++i){st[i]-=sn*n0[i];sl+=st[i]*st[i];}sl=std::sqrt(sl);if(cok&&sl>0.05f&&std::isfinite(sl))stick=(cn[0]*st[0]+cn[1]*st[1]+cn[2]*st[2])/sl;}
  // Same log 07:07:04.917-.957: standing over a ledge in a corner, pushing down (stick 0,-0.946,0.325), the contact changed between the ledge
  // and the side wall; with no last travel the side wall (stick -0.33) was taken. With no last travel only the stick decides.
  const bool faced=stick!=0.f&&!lastDirOk ? stick< -0.6f:(facing< -0.5f&&stick<0.5f)||stick< -0.6f;
  const bool contact=cok&&std::fabs(cl-1.f)<0.02f&&cd<1.2f&&c<0.6428f&&faced;
  if(cok&&std::fabs(cl-1.f)<0.02f&&cd<1.2f&&c<0.6428f&&!faced&&!wrapped){static std::uint64_t nfMs=0;static std::atomic<unsigned> nfLogs{0};
    if(ms-nfMs>1000&&nfLogs.fetch_add(1)<40){nfMs=ms;msm2::writeLog("WS_FACE_BLOCKED_WRAP event=skipped reason=not_facing_travel n=%.3f,%.3f,%.3f dir=%.3f,%.3f,%.3f dir_ok=%u facing=%.2f stick=%.2f dist=%.2f",cn[0],cn[1],cn[2],lastDir[0],lastDir[1],lastDir[2],unsigned(lastDirOk),facing,stick,cd);}}
  const std::uint64_t tms=geTransferMs.load(),hs=geHoldStartMs.load();const bool settling=(tms&&ms-tms<1000)||(hs&&ms-hs<1000);
  if(contact&&!wrapped&&!settling){
    if(!wrapWantedBig()){if(!lbLogged&&wrapLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_BLOCKED_WRAP event=lb_not_held n=%.3f,%.3f,%.3f angle_deg=%.1f",cn[0],cn[1],cn[2],std::acos(std::fmax(-1.f,std::fmin(1.f,c)))*57.2958f);lbLogged=true;}
    else if(!wgiLbDown.load()&&vaultObstacleNear(cp,ms,cn)){static std::uint64_t voMs=0;static std::atomic<unsigned> voLogs{0};
      // M21ly (log 20261216-052620 20:33:30.958 UTC): blocked 1.6 s at the 1 m thin obstacle with no vault, the automatic
      // wrap took its 1 m side face; the hero ran off it, jumped and WS was cancelled. A vault-sized obstacle seen there is
      // not a face to wrap onto without LB.
      if(ms-voMs>1000&&voLogs.fetch_add(1)<40){voMs=ms;msm2::writeLog("WS_FACE_BLOCKED_WRAP event=skipped reason=vault_obstacle n=%.3f,%.3f,%.3f point=%.3f,%.3f,%.3f",cn[0],cn[1],cn[2],cp[0],cp[1],cp[2]);}}
    else{const bool top=cn[1]>=0.7f;const float worldUp[3]={0.f,1.f,0.f};const float* tn=top ? worldUp:cn;
      if(!geTransfer.exchange(true)){for(int i=0;i<3;++i){geP[i].store(cp[i]);geN[i].store(tn[i]);}
        if(top){geWrapHold.store(true);geLedgeWrapMs.store(ms);}
        geVetoUntilMs.store(ms+1500);geReqSeq.fetch_add(1);gfRepinBlendUntilMs.store(ms+600);wrapped=true;
        if(wrapLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_BLOCKED_WRAP event=request kind=%s n=%.3f,%.3f,%.3f point=%.3f,%.3f,%.3f dist=%.2f angle_deg=%.1f blocked_ms=%llu",top ? "world_up":std::fabs(cn[1])<0.3f ? "wall":"slope",cn[0],cn[1],cn[2],cp[0],cp[1],cp[2],cd,std::acos(std::fmax(-1.f,std::fmin(1.f,c)))*57.2958f,(unsigned long long)(ms-since));}}}
  // M21dg unit-vector dump (WS_FACE_BLOCKED_SCAN) removed in M21ev: the contact is read from X+0x160/+0x16C (M21dh, M21eo).
}
// M21em (run 20261210-013717 16:39:42-16:40:15, VERIFIED-RUNTIME): after a face transfer the game stayed in 0xB455650 (an
// air state) with the hold pinned; S, then RMB+S, moved nothing for 30 s+ (position fixed -147.128,15.961,199.631). Third
// such state after the 0xB4662B0 hang (M21ej) and the 0xB440A50 perch (M21el). On a face a pushed stick takes the game to
// its loco 0xB4519A0 at once (also when blocked by an obstacle), so: stick >= 0.5 for 1.5 s, never loco in that time and
// < 0.1 m of travel -> the hold is stuck in a state it cannot run -> end WS like B.
void stuckStateStep(const float* p){
  static std::uint64_t since=0;static float p0[3]{};static std::atomic<unsigned> logs{0};
  const std::uint64_t ms=GetTickCount64();const float sx=wgiLx.load(),sy=wgiLy.load();const std::uintptr_t st=gHeroClassStateRva.load();
  if(!gfOn.load()||!gfPinnedNow.load()||gfFaceAirNow.load()||gfWalkoffActive.load()||killed.load()||sx*sx+sy*sy<0.25f||st==0xB4519A0||st==0xB463C10||st==0xB463E40||st==0xB4633E0){since=0;return;}
  // M21nu (log 20261226-155857 07:05:28.095 and 07:09:10.271 UTC, VERIFIED-RUNTIME): crawling on a face (0xB463C10, 0xB463E40, 0xB4633E0) into a
  // ledge ended WS here after 1.5 s. The crawl moves with the stick like the run, so against an obstacle it is only blocked.
  if(!since){since=ms;std::memcpy(p0,p,sizeof p0);return;}
  if(std::hypot(p[0]-p0[0],p[1]-p0[1],p[2]-p0[2])>=0.1f){since=0;return;}
  // M21nl (owner log 20261217-120254 03:04:09.789-11.453 UTC, VERIFIED-RUNTIME): after a 14.4 m/s face fall the hero stood in the
  // game's landing 0xB459DD0 on real ground (0.000 m, flag 0) with the stick held and WS was ended here after 1.5 s. Landing
  // moves of 1.9 s and 3.3 s (falls of 18-21 m/s) are normal in the logs, so on the ground the landings get 4 s.
  { std::uint8_t lf=0xFF; const bool landing=(st==0xB459DD0||st==0xB44FD00)&&gbAddr>0x5F4&&msm2::readMemory(gbAddr-0x5F4+0x45C,&lf,1)&&lf==0;
    if(ms-since<(landing ? 4000u : 1500u))return; }
  since=0;wgiBTaps.fetch_add(1);
  if(logs.fetch_add(1)<20)msm2::writeLog("WS_FACE_STUCK_STATE event=cancel_like_b state=0x%llx stick=%.2f,%.2f p=%.3f,%.3f,%.3f",(unsigned long long)st,sx,sy,p[0],p[1],p[2]);
}
void airFacingStep(){
  if(!faceFacingNativeTransform||!airFacingRun.load()||killed.load()||!gfOn.load()||!ws::drive::wsFaceAirFacing.load()||wsActiveNow(GetTickCount64())||!(gfFaceAirNow.load()||gfWalkoffActive.load()||stopFacingRun.load()))return;
  auto tr=faceFacingNativeTransform;if(!tr||tr>UINTPTR_MAX-48||gfL.gen!=gfGen.load())return;
  if(tr!=gfTransform.load()||tr!=airFacingHoldTransform.load()){airFacingEnd("hold_identity_changed");return;}
  if(tr!=airFacingTransform.load()||gfL.gen!=airFacingGeneration.load()){airFacingEnd("phase_identity_changed");return;}
  float rows[12],target[12];if(!msm2::readMemory(tr,rows,48)){gfL.airFacing.previousWrite=false;return;}
  bool stop=stopFacingRun.load();
  // M21de: the zip-landing hold ends at stick input, at a face change, or when the hero is no longer pinned.
  if(stop&&zipLandHold.load()){
    const float sx=wgiLx.load(),sy=wgiLy.load(),cn[3]={gfN0[0].load(),gfN0[1].load(),gfN0[2].load()};
    const char* why=sx*sx+sy*sy>0.0625f ? "zip_hold_stick":FaceAirFacing::dot(cn,gfL.stopRotation.normal)<0.985f ? "zip_hold_face_changed":!gfPinnedNow.load() ? "zip_hold_unpinned":nullptr;
    if(why){airFacingEnd(why);return;}
  }
  if(stop){double priorHold=gfL.stopRotation.hold;float direction[3];bool continuing=gfL.stopRotation.target(qpcSec(qpcNow()),rows,direction);stopExtended.store(float(gfL.stopRotation.hold-0.4));
    if(!continuing){airFacingEnd("stop_blend_complete");return;}
    if(gfL.stopRotation.hold>priorHold)msm2::writeLog("WS_STOP_TRACE event=rotation_extended extended_s=%.3f total_window_s=%.3f",gfL.stopRotation.hold-0.4,gfL.stopRotation.hold+0.2);
    float up[3]={rows[4],rows[5],rows[6]},fwd[3]={rows[8],rows[9],rows[10]};
    if(FaceAirFacing::unit(up))stopMaxUp.store(std::fmax(stopMaxUp.load(),std::acos(std::fmax(-1.f,std::fmin(1.f,FaceAirFacing::dot(up,gfL.stopRotation.normal))))*180.f/float(kFacePi)));
    if(FaceAirFacing::unit(fwd))stopMaxFwd.store(std::fmax(stopMaxFwd.load(),std::acos(std::fmax(-1.f,std::fmin(1.f,FaceAirFacing::dot(fwd,gfL.stopRotation.forward))))*180.f/float(kFacePi)));
    gfL.airFacing.target(direction,gfL.stopRotation.normal);
  }
  bool wanted=gfL.airFacing.prepare(rows,target,true,true,stop);
  if(wanted){bool writable=true;for(int row=0;row<3;++row)writable=writable&&writableByte(tr+16*row)&&writableByte(tr+16*row+11);
    FaceAxesStore context{tr,gfL.gen,rows,target,false};
    if(writable&&ws_guarded_call(faceAxesStoreCb,&context)&&context.wrote)gfL.airFacing.committed();
  }
  airFacingWrites.store(gfL.airFacing.writes);airFacingOverwritten.store(gfL.airFacing.overwritten);airFacingMaxDev.store(gfL.airFacing.maxDev);
}
void stopTraceSample(const float* p,const float* gameRows,bool gameValid,bool written){
  double now=qpcSec(qpcNow()),elapsed=now-gfL.stopEpisode.start;
  if(!gfL.stopTraceId||!gfL.stopTrace.due(elapsed,gfL.stopTraceId))return;
  float rows[12];if(!gameValid||!msm2::readMemory(faceFacingNativeTransform,rows,48)){stopTraceMissing("read_failed");return;}
  float n[3]={gfN0[0].load(),gfN0[1].load(),gfN0[2].load()},up[3]={rows[4],rows[5],rows[6]},fwd[3]={rows[8],rows[9],rows[10]},vertical[3]{},side[3]{};
  float gameUp[3]={gameRows[4],gameRows[5],gameRows[6]},gameFwd[3]={gameRows[8],gameRows[9],gameRows[10]};
  if(!FaceAirFacing::unit(up)||!FaceAirFacing::unit(fwd)||!FaceAirFacing::unit(gameUp)||!FaceAirFacing::unit(gameFwd)||!faceBasis(n,vertical,side)){stopTraceMissing("invalid_rows");return;}
  stopTraceSamples.fetch_add(1);
  float stepN=FaceAirFacing::dot(gfL.walkFrame.gameStep,n),tangent[3];for(int i=0;i<3;++i)tangent[i]=gfL.walkFrame.gameStep[i]-stepN*n[i];
  float plane[3]={gfP0[0].load(),gfP0[1].load(),gfP0[2].load()};
  msm2::writeLog("WS_STOP_TRACE t=%.4f plane_d=%.4f v_plane=%.4f up_dot_n=%.6f fwd_up=%.6f fwd_side=%.6f game_step_n=%.6f game_step_plane=%.6f writes=%u release_blocked=%u episode=%u game_step_valid=%u blocked_frames=%u v_source=stop_model game_up_dot_n=%.6f game_fwd_up=%.6f game_fwd_side=%.6f written=%u",
    elapsed,facePlaneDistance(p,plane,n),gfL.stopDecel.speed(now-gfL.stopHopTakeoff),FaceAirFacing::dot(up,n),FaceAirFacing::dot(fwd,vertical),FaceAirFacing::dot(fwd,side),stepN,std::hypot(tangent[0],tangent[1],tangent[2]),airFacingWrites.load(),unsigned(gfL.stopReleaseBlocked),gfL.stopTraceId,unsigned(gfL.walkFrame.gameValid),gfL.stopEpisode.blocked,FaceAirFacing::dot(gameUp,n),FaceAirFacing::dot(gameFwd,vertical),FaceAirFacing::dot(gameFwd,side),unsigned(written));
}
// M19_WR_START_BEGIN: read-only evidence attached to the actual lifecycle queue event.
struct FaceWrEvidence {
  float velocity[3]{},normal[3]{},sx{},sy{},rt{-1};double ms{},holdTime{},sinceRelease{-1};std::uintptr_t transform{};unsigned generation{},state{},stepValid{1};
  // M20: state at the tagged native frame; 0 pinned, 1 released walk-off fall, 2 face air, 3 stop hop, 4 other.
  static const char* stateName(unsigned v){return v==0 ? "pinned" : v==1 ? "released" : v==2 ? "face_air" : v==3 ? "stop_hop" : "other";}
  bool fresh(double when)const{return std::isfinite(when)&&when>=ms-5&&when-ms<=100;}
  bool metrics(float& speed,float& up,float& side)const{
    float vertical[3]{},horizontal[3]{};if(!faceBasis(normal,vertical,horizontal))return false;
    float along=0;for(int i=0;i<3;++i)along+=velocity[i]*normal[i];float tangent[3];for(int i=0;i<3;++i)tangent[i]=velocity[i]-along*normal[i];
    speed=std::hypot(tangent[0],tangent[1],tangent[2]);up=side=0;
    if(!std::isfinite(speed))return false;
    if(speed>1e-5f)for(int i=0;i<3;++i){up+=tangent[i]*vertical[i]/speed;side+=tangent[i]*horizontal[i]/speed;}
    return true;
  }
};
// M19_WR_START_END
struct FaceWrSlot {std::atomic<std::uint64_t> tag{0};std::atomic<double> ms{0},hold{0},sinceRelease{-1};std::atomic<std::uintptr_t> tr{0};std::atomic<unsigned> gen{0},state{0},stepValid{0};std::atomic<float> v[3]{},n[3]{},sx{0},sy{0},rt{-1};};
FaceWrSlot faceWrFrames[64];std::atomic<std::uint64_t> faceWrSequence{0};std::atomic_flag faceWrWriter=ATOMIC_FLAG_INIT;
std::atomic<unsigned> faceWrLogs{0};std::uintptr_t faceWrImage{},faceWrImageSize{};
void faceWrPublish(bool frame){
  // M20: every state of an admitted hold (not only pinned), so WR starts right after a release are recorded too.
  bool eligible=installed.load()&&!killed.load()&&ws::drive::wsGravityTest.load()&&gfOn.load()&&!wsActiveNow(GetTickCount64());
  if(!eligible){ws_face_wr_diagnostic_tag.store(0);return;}
  if(!frame||!(gfL.frameDt>0.f))return;
  unsigned state=gfWalkoffActive.load() ? 1u : stopHopRun.load() ? 3u : gfFaceAirNow.load() ? 2u : gfPinnedNow.load() ? 0u : 4u;
  bool stepValid=gfL.walkFrame.gameValid;double release=gfLastReleaseMs.load(),nowMs=double(GetTickCount64());
  if(faceWrWriter.test_and_set())return;
  auto id=faceWrSequence.fetch_add(1)+1;auto& a=faceWrFrames[id%64];a.tag.store(0);a.ms.store(double(GetTickCount64()));a.hold.store(gfL.t);a.tr.store(gfTransform.load());a.gen.store(gfL.gen);
  for(int i=0;i<3;++i){a.v[i].store(stepValid ? gfL.walkFrame.gameStep[i]/gfL.frameDt : 0.f);a.n[i].store(gfN0[i].load());}
  a.state.store(state);a.stepValid.store(stepValid ? 1u:0u);a.sinceRelease.store(release>0&&nowMs>=release ? (nowMs-release)/1000.0 : -1.0);
  a.sx.store(wgiLx.load());a.sy.store(wgiLy.load());a.rt.store(wgiReadTarget ? float(wgiRt.load()):-1.f);a.tag.store(id);ws_face_wr_diagnostic_tag.store(id);faceWrWriter.clear();
}
void faceWrEvent(const ws::capture::Event& event,double when) noexcept {
  if(!installed.load()||killed.load()||!ws::drive::wsGravityTest.load())return;
  auto id=event.faceTag;auto& a=faceWrFrames[id%64];if(a.tag.load()!=id)return;
  FaceWrEvidence e;e.ms=a.ms.load();e.holdTime=a.hold.load();e.state=a.state.load();e.stepValid=a.stepValid.load();e.sinceRelease=a.sinceRelease.load();e.transform=a.tr.load();e.generation=a.gen.load();e.sx=a.sx.load();e.sy=a.sy.load();e.rt=a.rt.load();
  for(int i=0;i<3;++i){e.velocity[i]=a.v[i].load();e.normal[i]=a.n[i].load();}
  if(a.tag.load()!=id||!e.fresh(when))return;
  float speed=0,up=0,side=0;if(!e.metrics(speed,up,side)||faceWrLogs.fetch_add(1)>=40)return;
  bool callerOk=event.caller>=faceWrImage&&event.caller-faceWrImage<faceWrImageSize;
  msm2::writeLog("WS_FACE_WR_START t=%.4f speed=%.4f move_dir_up=%.6f move_dir_side=%.6f stick=%.3f,%.3f rt=%.3f hook=%s caller_rva=0x%llx caller_valid=%u owner=0x%llx transform=0x%llx generation=%u face_sample_age_ms=%.3f native_thread=%u state=%s step_valid=%u since_release_s=%.3f source=tagged_native_face_frame read_only=1",
    e.holdTime,speed,up,side,e.sx,e.sy,e.rt,event.kind==0 ? "init":"entry",(unsigned long long)(callerOk ? event.caller-faceWrImage:0),unsigned(callerOk),(unsigned long long)event.self,(unsigned long long)e.transform,e.generation,when-e.ms,event.thread,FaceWrEvidence::stateName(e.state),e.stepValid,e.sinceRelease);
}
void faceInputLog(const char* event, const float* n, const float* velocity, const char* source, double now, bool velocityFallback=false) {
  float up[3]{},side[3]{}; faceBasis(n,up,side);
  float u=0,s=0; for(int i=0;i<3;++i) { u+=velocity[i]*up[i]; s+=velocity[i]*side[i]; }
  float speed=std::hypot(u,s), sx=wgiLx.load(),sy=wgiLy.load();
  msm2::writeLog("%s stick=%.2f,%.2f a_s=%.6f h=%d theta_deg=%.2f sample_count=%u sample_age_s=%.3f model_age_s=%.3f source=%s dir_up=%.3f dir_side=%.3f speed=%.3f velocity_fallback=%u frozen_h=%d frozen_theta_deg=%.2f takeoff_time_s=%.6f mapping_valid=%u mirror_agree=%u mirror_total=%u theta_takeoff_deg=%.2f h_used=%d mapping_source=%s pair_age_s=%.3f pair_steady_s=%.3f camera_map_reason=%s camera_candidate=%d camera_map_n=%u",
    event,sx,sy,std::atan2(sx,sy),gfL.airMapping.hand,gfL.airMapping.theta*180.0/kFacePi,gfL.walk.count(now),gfL.walk.age(now),
    gfL.walk.valid ? now-gfL.walk.updated : -1.0,source,speed>1e-4f ? u/speed : 0.f,speed>1e-4f ? s/speed : 0.f,speed,unsigned(velocityFallback),gfL.airMapping.hand,gfL.airMapping.theta*180.0/kFacePi,gfL.airMapping.takeoff,unsigned(gfL.airMapping.valid),gfL.walk.agreeing,gfL.walk.fitSamples,gfL.airMapping.theta*180.0/kFacePi,gfL.airMapping.hand,gfL.cameraLiveUsed ? "camera_live":gfL.airMapping.mappingSource,gfL.airMapping.pairAge,gfL.airMapping.pairSteady,gfL.cameraReason,gfL.cameraCandidate,gfL.cameraMap.used);
}
void facingComponents(const float* walking,float* forward,float* walk,bool& valid) {
  float n[3]={gfN0[0].load(),gfN0[1].load(),gfN0[2].load()},up[3],side[3],f[3]{};
  auto tr=gfTransform.load();valid=tr && tr<=UINTPTR_MAX-0x2c && faceBasis(n,up,side) && msm2::readMemory(tr+0x20,f,12);
  forward[0]=forward[1]=walk[0]=walk[1]=0.f;
  if(valid) for(int i=0;i<3;++i) { if(!std::isfinite(f[i])) {valid=false;break;} forward[0]+=f[i]*up[i];forward[1]+=f[i]*side[i]; }
  if(faceBasis(n,up,side)) for(int i=0;i<3;++i){walk[0]+=walking[i]*up[i];walk[1]+=walking[i]*side[i];}
}
void faceFacingPress(float sx,float sy) {
  float walking[3]{},f[2],w[2];bool walkValid=false;
  for(int attempt=0;attempt<2;++attempt) { auto seq=gfFacingWalkSeq.load(std::memory_order_acquire);if(seq&1u)continue;
    for(int i=0;i<3;++i)walking[i]=gfFacingWalk[i].load(std::memory_order_relaxed);
    if(seq==gfFacingWalkSeq.load(std::memory_order_acquire)){walkValid=gfFacingWalkGen.load()==gfGen.load();break;}
  }
  if(!walkValid)for(float& x:walking)x=0;
  bool valid=false;facingComponents(walking,f,w,valid);
  gfFacingPressUp.store(w[0]);gfFacingPressSide.store(w[1]);gfFacingPressGen.store(gfGen.load());
  gfFacingFwdUp.store(f[0]);gfFacingFwdSide.store(f[1]);gfFacingFwdValid.store(valid);
  unsigned id=gfFacingPressId.fetch_add(1,std::memory_order_release)+1;
  if(gfFacingLogs.fetch_add(1)<40) msm2::writeLog("WS_FACE_JUMP_FACING event=press id=%u forward_read=%u forward_up=%.3f forward_side=%.3f walk_read=%u walking_up=%.3f walking_side=%.3f stick=%.2f,%.2f peak_delta_n=0 peak_time_s=0 source=transform_0x20 phase=WGI_press",
    id,unsigned(valid),f[0],f[1],unsigned(walkValid),w[0],w[1],sx,sy);
}
void faceFacingLog(const char* event,bool terminal=false) {
  if(!gfL.facing.active)return;
  float unused[3]{},f[2],w[2];bool valid=false;facingComponents(unused,f,w,valid);
  if(gfFacingLogs.fetch_add(1)<40) msm2::writeLog("WS_FACE_JUMP_FACING event=%s id=%u forward_read=%u forward_up=%.3f forward_side=%.3f walking_up=%.3f walking_side=%.3f peak_delta_n=%.3f peak_time_s=%.3f source=transform_0x20 phase=pre_position_callback",
    event,gfL.facing.id,unsigned(valid),f[0],f[1],gfL.facing.walkUp,gfL.facing.walkSide,gfL.facing.peak,gfL.facing.peakTime);
  if(terminal)gfL.facing.active=false;
}
std::atomic<unsigned> gfJumpTraceLogs{0};
void faceJumpTrace(const char* event,const float* p,const float* n,double now,bool terminal=false) {
  float d[3],v[3];
  if(gfL.jumpTrace.split(p,n,d,v) && gfJumpTraceLogs.fetch_add(1)<60)
    msm2::writeLog("WS_FACE_JUMP_TRACE event=%s t=%.3f delta_up=%.3f delta_side=%.3f delta_n=%.3f takeoff_v_up=%.3f takeoff_v_side=%.3f takeoff_v_n=%.3f stick=%.2f,%.2f stick_now=%.2f,%.2f source=%s",
      event,now-gfL.jumpTrace.takeoff,d[0],d[1],d[2],v[0],v[1],v[2],gfL.jumpTrace.sx,gfL.jumpTrace.sy,wgiLx.load(),wgiLy.load(),gfL.jumpTrace.source);
  if(terminal) gfL.jumpTrace.valid=false;
}
std::atomic<unsigned> gfFallUndoLogs{0};
std::atomic<bool> gfLocoDownNow{false};std::atomic<unsigned> gfLocoDownLogs{0},gfLocoDownFrames{0};
// M21az (R3, log 20261208-112636, VERIFIED-RUNTIME): in the air the in-plane motion is the MOD's airVel (the game's own
// steps are zero). After the landing the game restarted its run from ~1.3 m/s and needed ~0.6 s to reach ~5 m/s again
// (down-face jumps 4/4, stick held), seen as a landing lag. The landing now carries the air speed in the air direction
// until the game's own step along it reaches 90 %; it ends on stick release/turn, another state, a new jump or 0.8 s.
void landCarryArm(const float* n,double now){
  gfL.landCarryOn=false; if(gfL.stopHop||gfMoveMag()<0.5f)return;
  float vn=gfL.airVel[0]*n[0]+gfL.airVel[1]*n[1]+gfL.airVel[2]*n[2],v[3]; for(int i=0;i<3;++i)v[i]=gfL.airVel[i]-vn*n[i];
  float sp=std::hypot(v[0],v[1],v[2]); if(!std::isfinite(sp)||sp<1.f||sp>12.f)return;
  std::memcpy(gfL.landCarry,v,12); gfL.landCarryOn=true; gfL.landCarryStart=now; gfL.landCarryAdded=0.f; gfL.landCarryFrames=0;
  msm2::writeLog("WS_FACE_LAND_CARRY event=start speed=%.3f dir=%.3f,%.3f,%.3f",sp,v[0]/sp,v[1]/sp,v[2]/sp); }
void landCarryStep(float* q,const float* n,float dt,double now){
  if(!gfL.landCarryOn)return;
  float sp=std::hypot(gfL.landCarry[0],gfL.landCarry[1],gfL.landCarry[2]),d[3],st[3];
  for(int i=0;i<3;++i)d[i]=gfL.landCarry[i]/sp;
  // r3 (log 20261208-123208): p - pLast was 0 on the call that runs this step (the game's step arrives on a later call of
  // the frame), so the carry was added on top of the game's own run. The game's own step is the walk-frame measurement.
  const float* gs=gfL.walkFrame.gameStep; bool gv=gfL.walkFrame.gameValid;
  float g=gv ? gs[0]*d[0]+gs[1]*d[1]+gs[2]*d[2] : 0.f;
  std::uintptr_t c=gHeroClassStateRva.load(); double t=now-gfL.landCarryStart; const char* why=nullptr;
  if(gfL.landHold&&!gfL.landAirEnd&&t<=0.8)return; // the hold keeps the landing point while the game is still airborne
  if(!(dt>0.004f&&dt<0.1f)||!std::isfinite(g))why="invalid";
  // M21bs (log 20261208-214254 12:51:10, VERIFIED-RUNTIME): with the M21bq hand-off the held hero alternates 0xB44E0B0 /
  // 0xB459DD0 (fall / landing) and 0xB44FD00 after the landing, so the carry ended after 0.13 s (reason=state) and the
  // speed dipped 5 -> 3 m/s, back to 5 m/s only after ~0.6 s. While held on the face those two states are accepted too.
  else if(c!=0xB44FD00&&c!=0xB4519A0&&!(c==0xB44E0B0&&t<0.1)&&!(gfL.pinned&&(c==0xB44E0B0||c==0xB459DD0)))why="state";
  else if(gfMoveMag()<0.5f)why="stick";
  else if(faceAirDir(n,st)&&st[0]*d[0]+st[1]*d[1]+st[2]*d[2]<0.5f)why="direction";
  else if(g>=0.9f*sp*dt)why="caught_up";
  else if(t>0.8)why=gfL.landHold&&!gfL.landAirEnd ? "land_hold":"timeout";
  if(why){gfL.landCarryOn=false;msm2::writeLog("WS_FACE_LAND_CARRY event=end reason=%s t=%.3f frames=%u added_m=%.3f game_speed=%.3f state=0x%llx",why,t,gfL.landCarryFrames,gfL.landCarryAdded,dt>0?g/dt:0.f,(unsigned long long)c);return;}
  if(!gv)return; // no measured game step this call: add nothing
  float target=sp*std::fmin(1.f,float(0.8-t)/0.25f); // fades out over the last 0.25 s
  float add=std::fmin(target*dt-std::fmax(g,0.f),target*dt); if(add<=0.f)return;
  for(int i=0;i<3;++i){q[i]+=add*d[i];}
  gfL.landCarryAdded+=add; ++gfL.landCarryFrames; }
// M21ba (R3 slide, log 20261208-124726 03:49:43, VERIFIED-RUNTIME): a down-diagonal face jump landed on our plane while
// the real surface there lay 0.40 m further in (game ground height X+0x440 = 0.40, airborne flag X+0x45C = 2); the game
// went 0xB44F0A0 -> 0xB459DD0 -> its fall 0xB44E0B0 in one tick, and its fall moves the hero world-down (the plane clamp
// keeps the normal distance), so the hero slid down the face 1.6 -> 15 m/s until the fall detector released it (same as the
// owner's 02:28:00 slide). For 1.5 s after a face landing, while the game is in that fall and reports 0.02-0.6 m above its
// ground, the MOD lowers the hero (and the plane) along the face normal toward that ground and removes the game's
// world-down in-plane step; at most 0.6 m per landing.
// M21ea (run 20261209-214202 12:44:10.453-11.543, VERIFIED-RUNTIME): LB side walk from the post chamfer n -0.707,0,0.707
// toward the front face: the game went from locomotion straight into its fall with no state request (ground_h 0.218,
// flag 2), so ledgeWrap never ran; the fall slid the hero world-down 1.09 s (ground 0.2 -> 1.9 m) until the fall detector
// release and a landing on the front face. While that pinned fall runs with LB held and no wrap for 1.5 s, the wrap is
// started from the face frame once the game's ground is gone (flag 2, >= 0.75 m, the M21di edge threshold).
// M21en/M21es: one way back to the face the last shallow (<= 50 deg) transfer came from, while the hero is still within
// 1 m of that face; at most once per 10 s (shared by the hang and the no-ground fall paths).
std::atomic<std::uint64_t> geWayBackMs{0};
// M21ks (log 20261214-215642 13:04:30.66-31.47 UTC, VERIFIED-RUNTIME; owner: "建物の裏側に入ってる"): an auto edge wrap at the
// end of the lamp side face (-0.939,0,0.344) guessed (-0.344,0,-0.939), no wall; the half retry (-0.907,0,-0.421) found
// none either, and the way back then went to the first guess, because every transfer records its start face as the face
// to go back to. The hero fell world-down behind the building. A half retry now keeps the real face it started from.
std::atomic<bool> geHalfKeepFrom{false}; std::atomic<float> geRealFromN[3]{}, geRealFromP[3]{};
bool faceWayBack(const float* hp, std::uint64_t tms, std::uint64_t maxSinceMs, bool needPin = true) {
  const std::uint64_t trMs = geTransferMs.load(), wb = geWayBackMs.load();
  float fn[3], fp[3]; for (int i = 0; i < 3; ++i) { fn[i] = geFromN[i].load(); fp[i] = geFromP[i].load(); }
  const float fc = fn[0] * gfN0[0].load() + fn[1] * gfN0[1].load() + fn[2] * gfN0[2].load(), fl = std::hypot(fn[0], fn[1], fn[2]);
  const bool back = (!needPin || gfPinnedNow.load()) && trMs && tms - trMs < maxSinceMs && (!wb || tms - wb > 10000) && fl > 0.99f && fl < 1.01f && fc >= 0.6428f && fc < 0.985f && std::isfinite(fp[0] + fp[1] + fp[2])
    && std::fabs((hp[0] - fp[0]) * fn[0] + (hp[1] - fp[1]) * fn[1] + (hp[2] - fp[2]) * fn[2]) < 1.f
    && std::hypot(hp[0] - geToP[0].load(), hp[1] - geToP[1].load(), hp[2] - geToP[2].load()) < 2.5f;   // M21en-r1: 20261210-023611 17:40:26 the old face was 2.53 m away -> transfer_no_wall
  // M21ex (run 20261210-150745 06:09:10.873, VERIFIED-RUNTIME): 2.97 s after a re-pin from the lamp chamfer (n 0.344,0,0.939)
  // onto the main wall at y 31.7, the hero had walked up to y 54.9 and the game fell at the roof edge; the old (infinite)
  // plane was 0.6 m away, so the way back sent him to a face that is not there (transfer_no_wall -> cancel, 50 m drop).
  // The way back now also needs the hero within 2.5 m of the transfer point.
  if (!back || geTransfer.exchange(true)) return false;
  geWayBackMs.store(tms);
  for (int i = 0; i < 3; ++i) { geP[i].store(fp[i]); geN[i].store(fn[i]); }
  geVetoUntilMs.store(tms + 1500); geReqSeq.fetch_add(1); gfRepinBlendUntilMs.store(tms + 600);
  return true;
}
struct GfLastWalk { float dir[3]{}; float speed{}; double t{-1e9}; } gfLastWalk;   // M21ah-r2: the walk model's last sample time/velocity at those ticks
// M21hn (run 20261211-193617 10:38:44.134-47.763, VERIFIED-RUNTIME): a 0.3 s step over the cap of the leaning wall; the stick was up
// again when the no-ground fall was handled 83 ms later, so the way back ran: 8 fall / landing swaps at the end of the slope, then
// the hang cancel. A walk within the last 0.5 s counts like a held stick (also for the M21hj walk-off).
bool walkedJustNow() { const double age = qpcSec(qpcNow()) - gfLastWalk.t; return gfMoveMag() > 0.5f || (age >= 0.0 && age < 0.5 && gfLastWalk.speed > 0.5f); }
bool walkedOverRidge(const float* hp) {   // M21he-r1
  float d = 0.f; for (int i = 0; i < 3; ++i) d += (hp[i] - geFromP[i].load()) * geFromN[i].load();
  return walkedJustNow() && d < -0.1f;
}
// M21hp (run 20261211-201150 11:14:29.684-34.9, VERIFIED-RUNTIME): M21hj let the hero walk off the leaning top (`walk_off_face_fall`); 0.37 s
// later the no-ground fall took the way back all the same (stick up for more than 0.5 s by then, the hero in front of the former
// plane) and he swapped fall / landing on the edge. A transfer that ended as a walk-off gets no way back any more.
std::atomic<std::uint64_t> geWalkedOffTr{0};
// M21hq (run 20261211-201707 11:19:28-31.938, VERIFIED-RUNTIME): a hero who stopped on the very end of a face (half of the capsule past it,
// game ground 5.7 m away, flag 2) swapped fall / landing on the rim until the hang way back, which found no wall: WS cancelled. With a
// neutral stick and 0.6 s in fall / landing without moving 0.2 m he now steps back 0.3-1 m to the place he walked on before
// (M21gu glide, 0.25 s, same two tries per 10 s). The last walked places are kept every 0.1 m.
struct GeTrail { float p[3]{}, n[3]{}; } geTrail[16]; unsigned geTrailN = 0;
void trailStep(const float* p, const float* n) {
  const std::uintptr_t c = gHeroClassStateRva.load(); if (c != 0xB4519A0 && c != 0xB4595E0) return;
  if (geTrailN) { const GeTrail& l = geTrail[(geTrailN - 1) % 16]; if (std::hypot(p[0] - l.p[0], p[1] - l.p[1], p[2] - l.p[2]) < 0.1f) return; }
  GeTrail& t = geTrail[geTrailN++ % 16]; std::memcpy(t.p, p, 12); std::memcpy(t.n, n, 12);
}
void rimStepBack() {
  static std::uint64_t since = 0, win = 0; static unsigned tries = 0; static float at[3]{}; static std::atomic<unsigned> logs{0};
  const std::uintptr_t c = gHeroClassStateRva.load(), htr = gfTransform.load(); const std::uint64_t ms = GetTickCount64(); float hp[3]{};
  if ((c != 0xB44E0B0 && c != 0xB459DD0) || gfMoveMag() > 0.3f || geTransfer.load() || rgQpc.load() || ggQpc.load() || gePivot.on.load() || killed.load() || !gfOn.load() || gbAddr <= 0x5F4
      || !htr || !msm2::readMemory(htr + 0x30, hp, 12) || !std::isfinite(hp[0] + hp[1] + hp[2])) { since = 0; return; }
  if (!since || std::hypot(hp[0] - at[0], hp[1] - at[1], hp[2] - at[2]) > 0.2f) { since = ms; std::memcpy(at, hp, 12); return; }
  if (ms - since < 600 || !gfPinnedNow.load() || gfFaceAirNow.load()) return;
  float gh = -1.f; std::uint8_t gfl = 0xFF; msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &gfl, 1);
  if (gfl != 2 || (std::isfinite(gh) && gh <= 0.75f)) return;
  if (ms - win > 10000) { win = ms; tries = 0; } if (tries >= 2) return;
  for (unsigned k = 0; k < 16 && k < geTrailN; ++k) { const GeTrail& t = geTrail[(geTrailN - 1 - k) % 16];
    const float d = std::hypot(hp[0] - t.p[0], hp[1] - t.p[1], hp[2] - t.p[2]);
    if (d > 1.f) break;
    if (d < 0.3f || t.n[0] * gfN0[0].load() + t.n[1] * gfN0[1].load() + t.n[2] * gfN0[2].load() < 0.99f) continue;
    ++tries; since = 0; for (int i = 0; i < 3; ++i) { rgA[i] = hp[i]; rgB[i] = t.p[i]; } rgWalkGlide.store(false); rgHoldEnd.store(false); rgQpc.store(qpcNow(), std::memory_order_release);
    if (logs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_FALL event=rim_step_back dist=%.3f try=%u ground_h=%.3f p=%.3f,%.3f,%.3f to=%.3f,%.3f,%.3f", d, tries, gh, hp[0], hp[1], hp[2], t.p[0], t.p[1], t.p[2]);
    return; }
}
bool ledgeWrap(std::uintptr_t requested); extern std::uintptr_t wrRequestImage;
// M21ig: the wall behind the edge ahead of a walking hero (LB held), found by a ray shot back from beyond the edge. Written and read on the hero thread.
struct RayEdge { float n[3]{}, p[3]{}; std::atomic<std::uint64_t> ms{0}; } rayEdge;
void fallWrapKick(){
  rimStepBack();   // M21hq
  static std::uint64_t kickMs=0; static std::atomic<unsigned> kickLogs{0};
  // M21ee (run 20261209-232120 14:23:36.4-47.3, VERIFIED-RUNTIME): after an M21dy face fall the pinned hero slid down the
  // old plane to the street (y 1.603, z 119.19) and stayed 11 s in the game's fall with its ground 3.4 m away along the
  // face gravity (flag 2): standing on the street, the walk-off detector (world-down acceleration) never released it.
  // A pinned fall that has not moved (< 0.5 m/s) for 1.5 s with the game ground > 0.75 m away is cancelled like B.
  { static std::uint64_t stillSince=0; const std::uint64_t ms=GetTickCount64();
    const bool fallNow=gHeroClassStateRva.load()==0xB44E0B0&&gfPinnedNow.load()&&!gfFaceAirNow.load()&&gbAddr>0x5F4&&!killed.load();
    float sp=99.f; if(gfL.walkFrame.gameValid&&gfL.frameDt>0.f){const float* g=gfL.walkFrame.gameStep; sp=std::hypot(g[0],g[1],g[2])/gfL.frameDt;}
    // M21nf (log 20261217-072412 22:36:00.897-04.092 UTC, VERIFIED-RUNTIME): after a face_fall_kept transfer the hero stood pinned
    // (no motion for 3.2 s) with the game in its fall and its ground 3.6 m away, but the walk frame was not valid after the
    // re-pin (sp 99), so the M21mv still-fall mark never came and the stuck cancel ended WS like B. Without a valid walk frame
    // the speed is the hero's own travel over the last check (<= 0.2 s).
    // M21nf-r1 (log 20261217-092313 00:42:53.969-57.358 and 00:46:14 UTC, VERIFIED-RUNTIME): the same stand (street, game in its
    // fall, ground 24.8 m along the face gravity, position unchanged 3 s) with a valid walk frame: the game's own fall step is not
    // zero while the hold keeps the hero in place, so the mark never came either. The hero's own travel is now always used.
    { static float spP[3]{}; static std::uint64_t spMs=0; const std::uintptr_t str=gfTransform.load(); float sq[3];
      if(str&&msm2::readMemory(str+0x30,sq,12)&&std::isfinite(sq[0]+sq[1]+sq[2])){
        if(spMs&&ms>spMs&&ms-spMs<=200) sp=std::hypot(sq[0]-spP[0],sq[1]-spP[1],sq[2]-spP[2])*1000.f/float(ms-spMs);
        for(int i=0;i<3;++i){spP[i]=sq[i];} spMs=ms; } }
    float gh=-1.f; std::uint8_t gfl=0xFF; if(fallNow){msm2::readMemory(gbAddr-0x5F4+0x440,&gh,4); msm2::readMemory(gbAddr-0x5F4+0x45C,&gfl,1);}
    // M21es (run 20261210-113808 02:42:05.706-09.776, VERIFIED-RUNTIME): 0.7 s after a walk re-pin onto the post chamfer
    // (n 0,-0.391,0.920, 23 deg) the game went into its fall with no ground (ground_h 9999999, flag 2); the hero stayed in
    // that fall 3.4 s until this stuck-fall cancel. Within 3 s of a shallow transfer such a fall goes back to the face the
    // hero came from at once (M21en way back, within 1 m of it).
    // M21he-r1 (08:42:32.261, 08:50:12.410, 09:04:12.589, VERIFIED-RUNTIME): the hero walked over a ridge onto the next face and off
    // that face's real edge; the way back took him to the slope behind the ridge, which is not under him (transfer_no_wall, WS
    // lost). In all three the stick was held and he was 0.29-0.32 m behind the former plane. The way backs that worked had a
    // neutral stick. While walking and behind the former plane, the walk-off detector starts the face fall instead.
    if(fallNow&&gfl==2&&(!std::isfinite(gh)||gh>0.75f)){const std::uintptr_t htr=gfTransform.load();float hp[3]{};
      if(htr&&msm2::readMemory(htr+0x30,hp,12)&&std::isfinite(hp[0]+hp[1]+hp[2])&&!walkedOverRidge(hp)&&geWalkedOffTr.load()!=geTransferMs.load()&&faceWayBack(hp,ms,3000)){stillSince=0;static std::atomic<unsigned> wbLogs{0};
        if(wbLogs.fetch_add(1)<20)msm2::writeLog("WS_FACE_FALL event=no_ground_way_back n=%.3f,%.3f,%.3f since_transfer_ms=%llu ground_h=%.3f",geFromN[0].load(),geFromN[1].load(),geFromN[2].load(),(unsigned long long)(ms-geTransferMs.load()),gh);}}
    { static std::uint64_t lostSince=0, rgWin=0; static unsigned rgTries=0; static std::atomic<unsigned> rgLogs{0}; const auto htr=gfTransform.load(); float hp[3]{};
      const bool lost=fallNow&&gfl==2&&gh>100.f&&sp<0.5f&&gfMoveMag()<0.3f&&!geTransfer.load()&&!rgQpc.load();
      if(!lost)lostSince=0; else if(!lostSince)lostSince=ms;
      else if(ms-lostSince>=300&&htr&&msm2::readMemory(htr+0x30,hp,12)){ lostSince=0;
        if(ms-rgWin>10000){rgWin=ms;rgTries=0;}
        const float dn=geGroundedN[0].load()*gfN0[0].load()+geGroundedN[1].load()*gfN0[1].load()+geGroundedN[2].load()*gfN0[2].load();
        const float dist=std::hypot(hp[0]-geGroundedP[0].load(),hp[1]-geGroundedP[1].load(),hp[2]-geGroundedP[2].load());
        if(dn>0.99f&&dist>0.2f&&dist<2.f&&rgTries<2){ ++rgTries; for(int i=0;i<3;++i){rgA[i]=hp[i];rgB[i]=geGroundedP[i].load();} rgWalkGlide.store(false); rgHoldEnd.store(false); rgQpc.store(qpcNow(),std::memory_order_release); stillSince=0;
          if(rgLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_FALL event=restore_ground dist=%.3f try=%u p=%.3f,%.3f,%.3f to=%.3f,%.3f,%.3f",dist,rgTries,hp[0],hp[1],hp[2],rgB[0],rgB[1],rgB[2]); } } }
    if(!fallNow||sp>=0.5f||gfl!=2||!std::isfinite(gh)||gh<=0.75f)stillSince=0;
    else if(!stillSince)stillSince=ms;
    else if(ms-stillSince>=1500){stillSince=0;wgiBTaps.fetch_add(1);static std::atomic<unsigned> sfLogs{0};
      if(sfLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_FALL event=stuck_fall action=cancel_like_b ground_h=%.3f speed=%.3f",gh,sp);}
    // M21mv (log 20261217-033029 18:37:07.455-09.700 UTC, VERIFIED-RUNTIME): a face jump landed past the wall end (no wall, M21fi);
    // the game was already in its fall when the hold pinned the hero, so the M21kn mark (set only at the change into the fall
    // while pinned) never came: he stood 2.2 s with the game ground 7.24 m away, then the stuck-fall cancel like B. A pinned,
    // still fall with that ground for 0.3 s now sets the mark and the face fall starts (face gravity kept).
    // M21mv-r2 (log 20261217-100937 01:20:09.831-11.812 UTC, VERIFIED-RUNTIME): standing still at a street wall in the game's fall
    // (face ground 9999999) the mark never came and the 1.5 s stuck-fall cancel fired: an older mark that was never used (it is
    // used only within 1.5 s while the game is in its fall) stayed set and blocked every new one. A mark >= 1.5 s old is replaced.
    if(stillSince&&ms-stillSince>=300&&(!gfNoGroundFallMs.load()||ms-gfNoGroundFallMs.load()>=1500)){ gfNoGroundFallMs.store(GetTickCount64()); static std::atomic<unsigned> sfmLogs{0};
      if(sfmLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_FALL event=still_fall_mark ground_h=%.3f still_ms=%llu",gh,(unsigned long long)(ms-stillSince)); } }
  if(gHeroClassStateRva.load()!=0xB44E0B0||!gfPinnedNow.load()||gfFaceAirNow.load()||!wrapWanted()||gbAddr<=0x5F4||!wrRequestImage||killed.load())return;
  const std::uint64_t ms=GetTickCount64(); if(ms-geLedgeWrapMs.load()<1500||ms-kickMs<1500)return;
  float gh=-1.f; std::uint8_t gfl=0xFF; msm2::readMemory(gbAddr-0x5F4+0x440,&gh,4); msm2::readMemory(gbAddr-0x5F4+0x45C,&gfl,1);
  if(gfl!=2||!std::isfinite(gh)||gh<0.75f)return;
  kickMs=ms; const bool started=ledgeWrap(wrRequestImage+0xB44E0B0);
  if(kickLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_EDGE_WRAP event=fall_kick ground_h=%.3f flag=%u started=%u",gh,unsigned(gfl),unsigned(started));
}
void landFallSettle(float* q,float* p0,const float* n,float dt,double now){
  double land=gfFaceLandingTime.load(); std::uintptr_t c=gHeroClassStateRva.load();
  // M21ez (run 20261210-154852 06:50:17.8-25.8, VERIFIED-RUNTIME): a D zip landed just past the lamp wall's side edge
  // (x -159.1, game contact on the side face n 0.990,0,0.142). The game swapped fall 0xB44E0B0 / landing 0xB459DD0 for
  // 7.5 s; every swap opened a new settle window (36 windows, the 1.5 m cap is per window) and the settles moved the plane
  // 6.9 m in along n 0,0,1 until the hang cancel dropped the hero 40 m. The inward settle is now also capped at 2 m in
  // total while the game stays in its fall / landing / landing-move / zip-air states (reset by any other state).
  static float chainMoved=0.f; static unsigned chainLogs=0; constexpr float kChainMax=2.f;
  if(!gfPinnedNow.load()||!(c==0xB44E0B0||c==0xB459DD0||c==0xB44FD00||c==0xB45D6B0)) chainMoved=0.f;
  float h=-1.f; std::uint8_t fl=0;
  // M21cd (log 20261209 16:32:56-33:06, VERIFIED-RUNTIME): past the top edge the hero landed on the parapet 0.35-0.43 m
  // above the game's ground (flag 2); M21by keeps the game in its landing 0xB459DD0, so this settle (fall state only) never
  // ran and the hero shook 0.13 m along the normal in a 1.8 s landing/fall loop. The settle also runs in the landing.
  // M21dm (log 20261209-160316 07:05:37.958-38.406, VERIFIED-RUNTIME): after a zip landing 1.458 m above the game's ground
  // the game stayed in its zip air 0xB45D6B0 for 0.43 s (hand-off skipped above 1 m), so the settle waited for the fall
  // state. The landing window also covers the zip air state.
  bool window=land>0&&now-land<1.5&&!gfL.walkoff.active&&(c==0xB44E0B0||c==0xB459DD0||c==0xB45D6B0)&&gbAddr>0x5F4&&dt>0.f&&dt<0.1f;
  // M21dk (log 20261209-153529 06:38:48.7-53.0, VERIFIED-RUNTIME): walking on the face 3 s after a landing, the hero
  // reached a part of the face whose real surface lies 0.55 m further in (game ground X+0x440 = 0.546-0.547, flag 2,
  // constant over 3 m of travel: a parallel step, not an edge). The plane kept the hero 0.55 m above it: fall/landing-move
  // loop every 140 ms, then the M21df release and the M21dd hang cancel ended WS and the hero dropped 10 m (the owner's
  // "drops off at an empty spot"). The same settle now also runs outside the landing window when the pinned hero has
  // been in that gap (flag 2, 0.05-0.6 m) for 200 ms in the fall, landing or landing-move state.
  // M21fg-r1 (run 20261210-194520 10:50:19.9-10:52:30, VERIFIED-RUNTIME): with the M21fg fall let through under the flat
  // cornice underside, the game stayed in its fall 0xB44E0B0 for 2+ min while the pinned hold undid its world-down steps
  // (FALL_UNDO speed_over_9, fall speed ~40, fall_blocked 1); the hero did not move and S/W/A/D moved it < 0.01 m. The
  // M21dd hang cancel only sees fall/landing swaps. A pinned hold whose game stays in its fall for 3 s with the hero moving
  // < 0.3 m is now cancelled like B (the owner's own way out of a stuck hold).
  // M21ni (log 20261217-104025 01:57:09.370-12.389 UTC, VERIFIED-RUNTIME): a face fall skimming a flat roof (y 5.49) read the
  // game's world-down step as a contact landing; the hero then hung pinned in the game's fall 3 s with nothing along the face
  // gravity (9999999, flag 2) and neither the still-fall mark nor a release came. After 1 s of such a stand with the game's
  // face ground > 0.75 m (flag 2) the no-ground mark is set once, so the face fall starts (the release_held log names a
  // blocker); the cancel at 3 s stays for a stand that is still stuck.
  { static double fsSince=0; static float fsP[3]{}; static bool fsMarked=false; static std::atomic<unsigned> fsLogs{0};
    if(gfPinnedNow.load()&&!gfFaceAirNow.load()&&!gfL.walkoff.active&&c==0xB44E0B0){
      if(fsSince==0||std::hypot(q[0]-fsP[0],q[1]-fsP[1],q[2]-fsP[2])>=0.3f){fsSince=now;fsMarked=false;for(int i=0;i<3;++i)fsP[i]=q[i];}
      else if(now-fsSince>=1.0&&!fsMarked&&gbAddr>0x5F4){ fsMarked=true; float sgh=-1.f; std::uint8_t sfl=0;
        if(msm2::readMemory(gbAddr-0x5F4+0x440,&sgh,4)&&msm2::readMemory(gbAddr-0x5F4+0x45C,&sfl,1)&&sfl==2&&std::isfinite(sgh)&&sgh>0.75f){
          gfNoGroundFallMs.store(GetTickCount64()); static std::atomic<unsigned> smLogs{0};
          if(smLogs.fetch_add(1)<40) msm2::writeLog("WS_FACE_PINNED_FALL event=stuck_fall_mark ms=1000 ground_h=%.3f n=%.3f,%.3f,%.3f",sgh,n[0],n[1],n[2]); } }
      else if(now-fsSince>=3.0){ fsSince=0; wgiBTaps.fetch_add(1);
        if(fsLogs.fetch_add(1)<20) msm2::writeLog("WS_FACE_PINNED_FALL event=stuck_cancel ms=3000 n=%.3f,%.3f,%.3f action=cancel_like_b",n[0],n[1],n[2]); } }
    else fsSince=0; }
  static double gapSince=0;
  if(!window&&gfPinnedNow.load()&&!gfFaceAirNow.load()&&!gfL.walkoff.active&&(c==0xB44E0B0||c==0xB459DD0||c==0xB44FD00)&&gbAddr>0x5F4&&dt>0.f&&dt<0.1f){
    float gh=-1.f; std::uint8_t gf=0; msm2::readMemory(gbAddr-0x5F4+0x440,&gh,4); msm2::readMemory(gbAddr-0x5F4+0x45C,&gf,1);
    if(gf==2&&std::isfinite(gh)&&gh>0.05f&&gh<0.6f){ if(gapSince==0) gapSince=now; } else gapSince=0;
    // M21dz (run 20261209-183334 09:35:56.057-56.349, VERIFIED-RUNTIME): a step gap on the post face (h 0.098-0.132)
    // put the game straight from locomotion into its fall without a state request (no veto possible); the 200 ms wait
    // made it a 0.29 s fall pose (settle 56.277, landing move 56.349). In the fall state the settle now starts at once;
    // the landing states keep the 200 ms wait.
    const double gapWait=c==0xB44E0B0?0.0:0.2;
    if(gapSince>0&&now-gapSince>=gapWait){ window=true; static unsigned stepLogs=0;
      if(!gfL.lfsOn&&stepLogs++<40) msm2::writeLog("WS_FACE_LAND_SETTLE event=step_gap h=%.3f gap_ms=%.0f state=0x%llx",gh,(now-gapSince)*1000.0,(unsigned long long)c); } }
  else if(!window) gapSince=0;
  if(window){msm2::readMemory(gbAddr-0x5F4+0x440,&h,4);msm2::readMemory(gbAddr-0x5F4+0x45C,&fl,1);}
  // M21dl (log 20261209-155029 06:52:47.7-48.8 and 153529 06:37:51.4-52.5, VERIFIED-RUNTIME; owner R4 "zip landing lag
  // sometimes"): a zip landed on the plane with the game's ground 1.216 m further in (flag 2); the 0.6 m cap kept the
  // settle off, the game fell after 0.42 s, the fall detector released the hero after 0.7 s and it landed 0.42 s later
  // (1.1 s from the zip landing to standing). The settle now covers up to 1.5 m (still only toward the game's own ground).
  constexpr float kSettleMax=1.5f;
  bool act=window&&fl==2&&std::isfinite(h)&&h>0.02f&&h<kSettleMax&&gfL.lfsMoved<kSettleMax&&chainMoved<kChainMax;
  if(window&&fl==2&&std::isfinite(h)&&h>0.02f&&h<kSettleMax&&!(chainMoved<kChainMax)&&chainLogs++<20)
    msm2::writeLog("WS_FACE_LAND_SETTLE event=chain_cap moved=%.3f h=%.3f state=0x%llx",chainMoved,h,(unsigned long long)c);
  if(!act){ if(gfL.lfsOn){gfL.lfsOn=false;
      // M21dn (log 20261209-161552 07:18:13.891-15.370, VERIFIED-RUNTIME): the settle moved the plane 1.06 m in, but the
      // hero stopped at the real surface earlier (game ground 0.072, flag 0); the plane stayed ~0.2 m inside the wall
      // (plane_d +0.24), the game asked for its fall every frame and the refusal held the landing pose for 1.5 s. When the
      // settle ends on the ground, the plane is put back through the hero (0.02-0.6 m along the normal only).
      if(fl!=2||h<=0.02f){ const std::uintptr_t htr=gfTransform.load(); float hp[3]{};
        float nn0=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
        if(htr&&nn0>0.9f&&nn0<1.1f&&msm2::readMemory(htr+0x30,hp,12)&&std::isfinite(hp[0]+hp[1]+hp[2])){
          float d=0.f; for(int i=0;i<3;++i) d+=(hp[i]-p0[i])*n[i]/nn0;
          if(d>0.02f&&d<0.6f){ for(int i=0;i<3;++i){p0[i]+=d*n[i]/nn0;gfP0[i].store(p0[i]);}
            msm2::writeLog("WS_FACE_LAND_SETTLE event=plane_realign d=%.3f",d);} } }
      msm2::writeLog("WS_FACE_LAND_SETTLE event=end reason=%s t=%.3f frames=%u moved_in=%.3f undone_down=%.3f h0=%.3f h=%.3f flag=%u state=0x%llx",
        !window ? (c!=0xB44E0B0&&c!=0xB459DD0 ? "state":"window") : fl!=2 ? "grounded_flag" : h<=0.02f ? "grounded_height" : "cap",
        now-gfL.lfsStart,gfL.lfsFrames,gfL.lfsMoved,gfL.lfsUndone,gfL.lfsH0,h,unsigned(fl),(unsigned long long)c);}
    if(!window){gfL.lfsMoved=0.f;}
    return; }
  if(!gfL.lfsOn){gfL.lfsOn=true;gfL.lfsStart=now;gfL.lfsFrames=0;gfL.lfsUndone=0.f;gfL.lfsH0=h;
    msm2::writeLog("WS_FACE_LAND_SETTLE event=start h=%.3f since_landing_s=%.3f",h,now-land);}
  float nn=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]); if(!(nn>0.9f&&nn<1.1f))return;
  float un[3]={n[0]/nn,n[1]/nn,n[2]/nn};
  if(gfL.walkFrame.gameValid){ // remove the world-down in-plane part of the game's own step
    float dn[3]={un[1]*un[0],-1.f+un[1]*un[1],un[1]*un[2]},dl=std::hypot(dn[0],dn[1],dn[2]);
    if(dl>0.3f){const float* gs=gfL.walkFrame.gameStep; float dd=(gs[0]*dn[0]+gs[1]*dn[1]+gs[2]*dn[2])/(dl*dl);
      if(dd>0.f&&std::isfinite(dd)){for(int i=0;i<3;++i){q[i]-=dd*dn[i];} gfL.lfsUndone+=dd*dl;}}}
  float v=std::fmin(2.f+9.8f*float(now-gfL.lfsStart),10.f), m=std::fmin(std::fmin(std::fmin(h,v*dt),kSettleMax-gfL.lfsMoved),kChainMax-chainMoved);
  if(m>0.f){for(int i=0;i<3;++i){q[i]-=m*un[i];p0[i]-=m*un[i];gfP0[i].store(p0[i]);} gfL.lfsMoved+=m; chainMoved+=m;}
  ++gfL.lfsFrames; }
// M21hr (run 20261211-204616 12:08:09.4-13.0, VERIFIED-RUNTIME): on the cornice slope (n 0,-0.391,0.920) the game pushes the standing
// hero 0.168 m out along the face normal every frame and snaps him back. On a face that points down this push has a world-down part
// (0.066 m); the guard undid it as a fall, so the hero crept up the face and into the underside above. That part is not a fall now.
// M21hs (same run 12:08:13.58-.66; that the push comes from the underside is a HYPOTHESIS): walking there, steps of 0.13-0.51 m world-down were undone
// and the hero went through the underside (y 8.85 -> 10.0): no wall, WS cancelled. On a face that points down, in the game's walk
// with its ground near (flag 0/1, |h| < 0.6 m), a step below 0.6 m is kept. Other faces are unchanged.
// M21ia (owner 2026-12-11, part E; names from RTTI, analysis/HERO_STATES_20261211.md): the game's own parkour and swing run on a face too
// (SprintMount 13x, Swing 16x in 100 logs), but the face hold worked against them: drop undo, walk-off detector, face-air arc, follow plane.
// While such a state runs the hero position is the game's alone; the gravity stays the face's. Afterwards the plane is taken from the hero's place.
// 1 = parkour over an obstacle, 2 = web swing.
int nativeMoveKind(std::uintptr_t c) {
  switch (c) {
    case 0xB453400: case 0xB4536F0: case 0xB441AF0: case 0xB4420F0: case 0xB450DC0: case 0xB454C50: return ws::settings::faceParkour.load(std::memory_order_relaxed) ? 1 : 0;  // SprintMount, SprintMountToVault, LedgeVault, LedgeJump, ParkourPivot, VaultDismount
    case 0xB454950: case 0xB45D1B0: return ws::settings::faceSwing.load(std::memory_order_relaxed) ? 2 : 0;   // Swing, SwingCorner
    case 0xB4691D0: return ws::settings::faceWings.load(std::memory_order_relaxed) ? 3 : 0;   // M21iq: WingsuitGlide
    default: return 0; } }
const char* nativeMoveName(int k) { return k == 1 ? "parkour" : k == 2 ? "swing" : "wings"; }
struct NativeMove { int kind{}; double start{}, logT{}, t{}; float from[3]{}, last[3]{}, vel[3]{}; bool sampled{}; } nativeMove; std::atomic<int> nativeMoveNow{0}; std::atomic<unsigned> nativeMoveLogs{0};
// M21ko-r2 (log 20261214-210834 12:16:21.348-22.07 UTC, VERIFIED-RUNTIME): the straight-down wrap onto a guessed underside
// (LB rule M21dy) ran without LB on the lamp building side at y 2; there was no underside, the face fall that followed sank
// the hero under the street (y -3.645) and he flew 2.8 km beneath the city. Those two guesses stay LB-only.
// M21ko (owner 2026-12-14 evening: the LB-only wrap is cancelled; during WS a face where no parkour starts is always wrapped
// onto). wrapWanted() replaces "LB held" at the wrap decisions; LB itself still blocks parkour where it did. Convex edges:
// only the walk-off (the game's fall request) wraps without LB, the game's own edge leap / sprint jump stays (parkour first).
// Concave faces: not while a climbable step (the face vault, <= 2.2 m) was seen in the last 1.5 s: that is parkour's.
std::atomic<std::uint64_t> gVaultSeenMs{0};
// M21li (run 20261215-155736 07:04:31.463-.925 UTC): a glide_back moved the hero 0.57 m back against the stick, the vault
// rays took that motion as the way and the vault ran 5.4 m the wrong way. No vault is seen or asked for 300 ms after one.
std::atomic<std::uint64_t> gGlideBackMs{0};
// M21li (same run 07:04:32.19-.60 UTC): in VaultDismount 0xB454C50 the hero sank 0.22 m into the wall (plane_d -0.56), then
// the game pushed him 2.9 m along the wall (0.32 m in one frame). For a vault over a thin obstacle (ground behind it level
// with the face) the hero stays on the face's plane where the vault began. M21lk: also for a low step (over=2), whose top is above it.
struct VaultOverPlane { std::atomic<std::uint64_t> ms{0}; float p[3]{}, n[3]{}; } vaultOverPlane;
// M21ko-r3 (log 20261214-212754 12:47:17.157-18.290 UTC, VERIFIED-RUNTIME): at a wall's top edge the game's auto traversal
// took the hero onto the roof (n 0,1,0) and the auto wrap took him back down the wall, four times in 1.1 s, then no wall,
// cancel. The owner asked for the auto wrap during WS on faces only: not from the vanilla ground, not from a world-up face.
// M21ko-r4 (log 20261214-221929 13:31:23.864-24.622 UTC, VERIFIED-RUNTIME): at the top of a wall (n 1,0,0) the game's edge leap
// 0xB44F4C0 started (parkour); 0.41 s into it the auto wrap armed from the walk and wrapped onto a guess (0,0,-1): no wall,
// cancel like B. Parkour comes first (owner): no auto wrap while the game is in a traversal state (edge leap 0xB44F4C0,
// auto traversal 0xB453400, parkour pivot 0xB450DC0) or within 0.4 s after one.
bool parkourStateNow() {
  static std::atomic<std::uint64_t> lastMs{0}; const auto st = gHeroClassStateRva.load(std::memory_order_relaxed); const auto ms = GetTickCount64();
  // M21me (log 20261216-084509 23:51:43.300-44.283 UTC): an edge leap at the top of a band whose face drops 4.1 m behind went into
  // the fall 0xB44E0B0; the auto edge wrap fired 0.42 s after the leap (just past the 0.4 s) onto a guessed world-up top: no
  // top, back to the wall, no wall, cancel like B, a 22 m fall to the street. The fall that follows a traversal state belongs
  // to it (on the ground it is the drop after the leap): no auto wrap until the game leaves that fall.
  static std::atomic<bool> chain{false};
  if (st == 0xB44F4C0 || st == 0xB453400 || st == 0xB450DC0) { lastMs.store(ms); chain.store(true); return true; }
  const auto l = lastMs.load();
  if (chain.load() && st == 0xB44E0B0 && l && ms >= l && ms - l < 3000) { lastMs.store(ms); return true; }
  chain.store(false); return l && ms >= l && ms - l < 400;
}
bool wrapAuto() { return ws::settings::autoWrap.load(std::memory_order_relaxed) && gfOn.load(std::memory_order_relaxed) && gfN0[1].load(std::memory_order_relaxed) < 0.7f && nativeMoveNow.load(std::memory_order_relaxed) != 1 && !parkourStateNow(); }
bool wrapWanted() { return wgiLbDown.load() || wrapAuto(); }
bool wrapWantedBig() { if (wgiLbDown.load()) return true; if (!wrapAuto()) return false; const std::uint64_t v = gVaultSeenMs.load(std::memory_order_relaxed); return !v || GetTickCount64() - v > 1500; }
float faceGuardY(const float* from, const float* to) {
  static std::atomic<unsigned> hrLogs{0}, hsLogs{0};
  const float current=from[1], raw=to[1], ny=gfN0[1].load();
  const float out=(to[0]-from[0])*gfN0[0].load()+(to[1]-from[1])*ny+(to[2]-from[2])*gfN0[2].load();
  const float push=ny< -0.1f&&std::isfinite(out)&&out>0.f&&out<0.6f ? std::fmax(out*ny,std::fmin(0.f,raw-current)) : 0.f;
  const float desired=raw-push;
  bool locoDown=gfLocoDownNow.load(std::memory_order_relaxed);
  bool walking=gfMoveMag()>0.25f||locoDown;
  float result=gfL.fallGuard.apply(current,desired,walking,locoDown ? FaceLocomotionDown::kFrameLimit : -1.f);
  if(result!=desired && ny< -0.2f && walking && gbAddr>0x5F4 && gHeroClassStateRva.load()==0xB4519A0 && current-raw<0.6f) {
    std::uint8_t fl=0xFF; float gh=1e9f; msm2::readMemory(gbAddr-0x5F4+0x45C,&fl,1); msm2::readMemory(gbAddr-0x5F4+0x440,&gh,4);
    const bool keep=fl<=1&&std::isfinite(gh)&&std::fabs(gh)<0.6f;
    if(hsLogs.fetch_add(1)<60) msm2::writeLog("WS_FACE_FALL_UNDO event=overhang_push keep=%u step=%.3f,%.3f,%.3f ground_h=%.3f flag=%u p=%.3f,%.3f,%.3f",unsigned(keep),to[0]-from[0],to[1]-from[1],to[2]-from[2],gh,unsigned(fl),from[0],from[1],from[2]);
    if(keep) return raw;
  }
  if(push< -0.02f && result==desired && hrLogs.fetch_add(1)<20) msm2::writeLog("WS_FACE_FALL_UNDO event=normal_push_kept out=%.3f push_y=%.3f walking=%u",out,push,unsigned(walking));
  if(result!=desired) {
    gfPinDrops.fetch_add(1,std::memory_order_relaxed);
    if(walking && gfFallUndoLogs.fetch_add(1)<100)
      msm2::writeLog("WS_FACE_FALL_UNDO frame=%u speed=%.3f reason=%s undo_y=%.4f",gfL.frames,gfL.fallGuard.speed,gfL.fallGuard.reason,result-desired);
  }
  return result+push;
}
// Both first and later SetPosition calls expose allowed downward steps in the existing bounded sample stream.
void faceMoveSample(const float* current, const float* desired, const float* corrected, const char* call) {
  if (gfMoveMag() <= 0.25f || gfL.frames % 10 != 0 || gfMoveLogs.fetch_add(1) >= 200) return;
  float n[3] = {gfN0[0].load(), gfN0[1].load(), gfN0[2].load()};
  float g[3] = {desired[0]-current[0], desired[1]-current[1], desired[2]-current[2]};
  float wu[3] = {-n[0]*n[1], 1.f-n[1]*n[1], -n[2]*n[1]};
  float wl = std::sqrt(wu[0]*wu[0]+wu[1]*wu[1]+wu[2]*wu[2]); if (wl > 1e-3f) for (float& c : wu) c /= wl;
  float side[3] = {n[1]*wu[2]-n[2]*wu[1], n[2]*wu[0]-n[0]*wu[2], n[0]*wu[1]-n[1]*wu[0]};
  float d = 0.f, dn = 0.f; for (int i=0;i<3;++i) { d += (desired[i]-gfP0[i].load())*n[i]; dn += (corrected[i]-desired[i])*n[i]; }
  msm2::writeLog("WS_FACE_MOVE_SAMPLE frame=%u stick=%.2f step_n=%.4f step_up=%.4f step_side=%.4f plane_d=%.3f store_dn=%.4f store_dy=%.4f call=%s fall_speed=%.3f fall_rises=%u fall_blocked=%u",
    gfL.frames, wgiStick.load(), g[0]*n[0]+g[1]*n[1]+g[2]*n[2], g[0]*wu[0]+g[1]*wu[1]+g[2]*wu[2], g[0]*side[0]+g[1]*side[1]+g[2]*side[2], d, dn, corrected[1]-desired[1], call, gfL.fallGuard.speed,gfL.fallGuard.rises,unsigned(gfL.fallGuard.falling));
}
// M10z-r9: the hero mover (RVA 0x3519E10) moves [obj+0x110] (current) to [obj+0x11C] (desired) through the game's own
// collision sweep and then writes the Transform. When it runs for the hero, the force edits the desired position there
// (mvA = current, mvB = desired) instead of storing the Transform from the thread (no fight with the game, collision kept).
std::atomic<std::int64_t> gmQpc{0};
bool gmActive() { auto q = gmQpc.load(std::memory_order_relaxed); return q && qpcSec(qpcNow() - q) < 0.05; }
struct GmBlock { unsigned n{}; float lastAn{}; } gmB;
void faceZipImpulse(const float* n0,std::int64_t now){
  { unsigned zr = gfZipReq.load(std::memory_order_relaxed);
      if(gfL.stopHop) gfL.zipSeen=zr; // stop hop has zero planar velocity, never an injected A/zip
      // M21bb (owner log 20261208-112636 02:27:52-54, VERIFIED-RUNTIME): two Space presses 160 ms apart in one face air
      // gave two 18 m/s zips (12.7-13.2 m per jump, owner: far more than on the ground). The vanilla air zip is one per air
      // (log 20261208-130328 04:07:10: one 0xB45E2B0 -> 0xB45D6B0 for 0.76 s). One MOD zip per face air.
      if (zr != gfL.zipSeen && gfL.zipUsedAir) { gfL.zipSeen = zr; static unsigned ign=0; if(ign++<40) msm2::writeLog("WS_FACE_ZIP event=ignored reason=one_per_air"); }
      if (zr != gfL.zipSeen) { gfL.zipSeen = zr; gfL.zipUsedAir = true; float z[3]{}, velocity[3];
        for(int i=0;i<3;++i) velocity[i]=(gfL.walkoff.active ? gfL.vg[i] : gfL.airVel[i])+gfL.dash[i];
        bool fallback=false;
        // M21ec (run 20261209-222634 13:28:42.770 / 47.887, VERIFIED-RUNTIME): the camera view (manager +0xD44) projected on
        // the face gave f; stick right D matched the fresh walk model at 0.999 with right = f x n, stick up W matched +f
        // (0.947), while the model itself flipped its handedness between the two zips (h 1 -> -1) and can be seconds stale.
        // Like the vanilla ground controls, the zip now goes sy*f + sx*(f x n) from the live camera when the view is not
        // square to the face (projection >= 0.35); otherwise the old sources are used.
        bool viewDir=false;
        { const std::uintptr_t m=ws_camref_this; float v[3]{}; const float sx=wgiLx.load(),sy=wgiLy.load();
          float nn[3]={n0[0],n0[1],n0[2]};
          // M21ec-r1 (run 20261209-224039 13:42:58.8-59.1, VERIFIED-RUNTIME): +0xD44 read 0,0,0 in that session (14 of 16
          // samples). Then the view comes from the camera setter mover (setter rcx): yaw +0x2CC and reference rows +0x210 with
          // the M21dt fit view = cos(p)sin(y) r0 - sin(p) r1 + cos(p)cos(y) r2 (its in-face part is sin(y) r0 + cos(y) r2).
          // M21ey (run 20261210-153441 06:37:07.728, VERIFIED-RUNTIME): W walk up the lamp wall n 0,0,1 with the camera looking
          // mostly into the wall (+0xD44 view 0.499,-0.174,-0.849). The walk took off up 0.988 / side 0.157; the +0xD44
          // projection gave the zip up -0.328 / side -0.945 (dot with the walk -0.47), while yaw +0x2CC (-2.981) with rows
          // +0x210 gave -0.158,0.987,0 (dot 1.000, as in the r1 runs 225432 / 225745). The yaw/rows view (the frame the walk
          // uses) is now read first; +0xD44 is only the fallback.
          bool vOk=false;
          {const std::uintptr_t mv=setRcx.load();float ya[2],rr[9];
            if(mv&&mv<UINTPTR_MAX-0x400&&msm2::readMemory(mv+0x2CC,ya,sizeof ya)&&msm2::readMemory(mv+0x210,rr,sizeof rr)&&std::isfinite(ya[0])&&std::fabs(ya[0])<100.f){
              bool rowsOk=true;for(int k=0;k<3;++k){const float l=std::hypot(rr[3*k],rr[3*k+1],rr[3*k+2]);rowsOk=rowsOk&&l>0.95f&&l<1.05f;}
              if(rowsOk){for(int i=0;i<3;++i)v[i]=std::sin(ya[0])*rr[i]+std::cos(ya[0])*rr[6+i];vOk=true;
                static std::atomic<unsigned> vaLogs{0};if(vaLogs.fetch_add(1)<40)msm2::writeLog("WS_ZIP_VIEW event=from_angles yaw=%.4f view_in_face=%.3f,%.3f,%.3f",ya[0],v[0],v[1],v[2]);}}}
          if(!vOk){vOk=m&&m<UINTPTR_MAX-0x1000&&msm2::readMemory(m+0xD44,v,12)&&std::isfinite(v[0]+v[1]+v[2]);
            if(vOk){const float vl=std::hypot(v[0],v[1],v[2]);vOk=vl>0.9f&&vl<1.1f;}}
          if(std::hypot(sx,sy)>0.2f&&vOk&&FaceAirFacing::unit(nn)){
            const float vn=FaceAirFacing::dot(v,nn); float f[3]; for(int i=0;i<3;++i)f[i]=v[i]-vn*nn[i]; const float fl=std::hypot(f[0],f[1],f[2]);
            if(fl>=0.35f&&fl<1.2f){ for(float& c:f)c/=fl; float r[3]; FaceAirFacing::cross(f,nn,r);
              for(int i=0;i<3;++i){z[i]=sy*f[i]+sx*r[i];}
              viewDir=FaceAirFacing::unit(z); } } }
        bool live=!viewDir&&cameraLiveDirection(n0,wgiLx.load(),wgiLy.load(),z);
        bool impulse=viewDir||live||faceZipDirection(gfL.airMapping,wgiLx.load(),wgiLy.load(),n0,velocity,z,fallback);
        const char* source=impulse ? (viewDir ? "camera_view" : live ? "camera_live" : fallback ? gfL.airSource : "model") : "none";
        // M21ai (log 01:17:35 WS_FACE_ZIP source=none): a standing jump with a neutral stick had no direction and the zip did
        // nothing; like the ground web zip it now goes where the hero faces (Transform+0x20 in the face plane).
        if(!impulse){float fw[2]{},wk[2]{},none[3]{},up[3],side[3];bool ok=false;facingComponents(none,fw,wk,ok);float h=std::hypot(fw[0],fw[1]);
          if(ok&&h>0.3f&&faceBasis(n0,up,side)){for(int i=0;i<3;++i)z[i]=(up[i]*fw[0]+side[i]*fw[1])/h;impulse=true;source="facing";}}
        // M21ai-r2 (log 20261208-013121 01:33:42.214): the zip 80 ms before the arc landing moved the hero only 1.4 m because
        // the landing ended the air; like the ground web zip it also lifts (0.8 m along the face normal) in the face-jump air.
        if(impulse&&gfL.faceAir&&!gfL.walkoff.active){float vn=0,lift=std::sqrt(2.f*kGfG*0.8f);for(int i=0;i<3;++i)vn+=gfL.vg[i]*n0[i];
          if(vn<lift)for(int i=0;i<3;++i)gfL.vg[i]+=(lift-vn)*n0[i];}
        if(impulse){for(int i=0;i<3;++i){gfL.dash[i]=z[i]*ws::settings::faceZipSpeed.load(std::memory_order_relaxed);gfZipDir[i].store(z[i]);}
          if(airFacingRun.load())gfL.airFacing.target(z,n0);else airFacingBegin(z,n0);}
        faceFacingLog("zip");
        faceInputLog("WS_FACE_ZIP",n0,impulse ? gfL.dash : z,source,qpcSec(now),fallback);
        // M21eb WS_ZIP_VIEW comparison (+0xD44 view vs the zip direction) removed in M21fb: M21ec/M21ey settled the direction.
      } }
}
std::atomic<std::uint64_t> ffLandMs{0};   // M21af-r8: GetTickCount64 of the MOD's last face landing (contact)
// M21cr (owner spec 2026-12-09: WS keeps the surface the hero stands on level for camera and player; a shallow change of
// surface (< 45 deg) is followed automatically, a near right angle only while LB is held - without LB gravity and camera
// stay): GetTickCount64 of a face-gravity fall contact landing.
std::atomic<std::uint64_t> gfRepinArmMs{0};
std::atomic<std::uint64_t> gfProbeSideMs{0}, gfProbeStandMs{0};   // M21ki-r1
// M21cx: end of the window in which the game's fall request is refused around a re-pin transfer blend.
std::atomic<std::uint64_t> gfRepinBlendUntilMs{0};
float gfRestRing[8][3]{}; bool gfRestOk[8]{};   // M21ag-r2: positions written by the last 8 gravity ticks (tick thread only)
double gfRestWalkT[8]{}; float gfRestWalkV[8][3]{};
// M21am: the last in-plane walking direction/speed while pinned (tick thread), for the LB wrap direction at a walk-off.
bool faceFallContact(const float* actual,const float* desired,float* out,std::int64_t now){
  if(!gfL.walkoff.active||!faceFacingNativeTransform)return false;
  float up[3];for(int i=0;i<3;++i){auto bits=sgSubBits[i].load();std::memcpy(up+i,&bits,4);}
  float along=0;for(int i=0;i<3;++i)along+=(desired[i]-actual[i])*up[i];
  gfL.probe.observe(qpcSec(now));
  float distance=facePlaneDistance(actual,gfL.probe.plane,gfL.probe.normal);int contact=gfL.probe.contact(along,distance);if(!contact)return false;
  // M21ca (owner spec M21al: without LB the hero walks past the edge and falls along the face gravity; log 20261208-235703
  // 15:14:25.492-523, VERIFIED-RUNTIME): with the game's edge jump refused (M21bw/bx) the D+Shift sprint (9.6 m/s) reached the
  // top edge, the game fell, and the face under the hero's back pushed it out 31 ms later (contact_abort): the hero stayed
  // at the edge in a 1.8 s landing/fall loop and could not move. While the walk still carries the hero along the face
  // (> 2 m/s) in the first 0.35 s of the fall, that push does not land it, so it carries past the edge like on a roof.
  // M21fl (run 20261210-215206 12:57:35.8-12:58:08.1, VERIFIED-RUNTIME): pinned on the flat cornice underside (n 0,-1,0)
  // the hero walked off its edge. The game's own world-down fall moves the hero along +up on a downward-facing face, which
  // read as a push from the surface: with LB the release ended in contact_abort 2-3 ms later (game_push_u 0.24/0.76), so the
  // LB ledge wrap never ran; without LB each release "landed" (contact) 1.7 m higher, and the hero rose from y 9.8 to ~35 in
  // 27 cycles until the M21fg-r1 stuck cancel. On a face with up.y < -0.2 that push is no contact: with LB the fall goes on
  // (the ledge wrap takes it); without LB the hold ends like B.
  // M21hb (run 20261211-161355 07:21:44.579-52.53, VERIFIED-RUNTIME): a hold on a nearly vertical face that leans out 14 deg
  // (up 0.972,-0.236,0) fell past the top edge toward the next building (ground_h 14.7) and this rule threw every contact
  // away: the hero flew 220 m through the buildings at 30 m/s. In the samples the push was the game's world fall alone
  // (game_step_u = game_step_y * up.y to 1e-5), so that share is taken off and the rest is a real push from a surface. On a
  // flat underside (0,-1,0) nothing is left and the rule works as before.
  const float worldDy=desired[1]-actual[1],surfacePush=along-(worldDy<0.f?worldDy*up[1]:0.f);
  // M21hb-r1 (run 20261211-181634 09:20:00.013-06.702, VERIFIED-RUNTIME): falling past the leaning top (up 0.972,-0.236,0) the hero
  // grazed the low parapet on the roof side (push 0.08 m in one frame); that "landed" him on a plane with nothing under it
  // (game ground 5.2 m away, flag 2), and he swapped fall / landing for 6.6 s until the hang cancel. While the game says air and
  // its ground along the face gravity is still > 1.5 m away, such a push is a graze and the fall goes on.
  bool graze=false; if(up[1]< -0.2f&&surfacePush>0.02f&&gbAddr>0x5F4){ float gh=-1.f; std::uint8_t gfl=0xFF;
    msm2::readMemory(gbAddr-0x5F4+0x440,&gh,4); msm2::readMemory(gbAddr-0x5F4+0x45C,&gfl,1); graze=gfl==2&&std::isfinite(gh)&&gh>1.5f;
    static std::atomic<unsigned> gzLogs{0}; if(gzLogs.fetch_add(1)<60)msm2::writeLog("WS_FACE_FALL event=down_face_hit graze=%d ground_h=%.3f flag=%u surface_push=%.4f t=%.3f plane_d=%.3f",int(graze),gh,unsigned(gfl),surfacePush,gfL.walkoff.elapsed,distance); }
  if(up[1]< -0.2f&&surfacePush>0.02f&&!graze){ static std::atomic<unsigned> hbLogs{0};
    if(hbLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_FALL event=down_face_contact up=%.3f,%.3f,%.3f push_u=%.4f surface_push=%.4f t=%.3f plane_d=%.3f",up[0],up[1],up[2],along,surfacePush,gfL.walkoff.elapsed,distance); }
  else if(up[1]< -0.2f){ static std::atomic<unsigned> upLogs{0};
    static std::uint64_t upCancelMs=0;
    // M21gj (owner spec 2026-12-11, edges without LB): without LB the hero is not stopped at an edge; he steps off and falls
    // along the face gravity, which stays until a new WS (new face entry, wrap or landing re-pin) or B. The former
    // no-LB cancel like B here is replaced by the fall going on (no contact landing from this push), as the M21dy face fall.
    if(!wgiLbDown.load()){ const std::uint64_t um=GetTickCount64(); if(um-upCancelMs>=500){ upCancelMs=um; if(upLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_FALL event=down_face_push lb=0 up=%.3f,%.3f,%.3f game_push_u=%.4f action=face_fall",up[0],up[1],up[2],along); } }
    // M21fq (run 20261210-235829 15:03:04.125-04.784, VERIFIED-RUNTIME): with LB and no wrap direction the face fall went on
    // upward through the cornice (y 8.4 -> 19). With LB the fall goes on only 0.35 s (time for the ledge wrap); then the hold
    // ends like B.
    // M21fz (run 20261211-060418 21:10:00.760, VERIFIED-RUNTIME): the walk-off pivot onto the billboard front started at
    // t 0.26 s and the face fall was still running at 0.35 s, so the B-like cancel fired inside the wrap (it was absorbed by
    // the next entry only by timing). While a wrap pivot or a transfer request is running the fall goes on.
    else if(gfL.walkoff.elapsed<0.35f||gePivot.on.load()||geTransfer.load()){ if(upLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_FALL event=down_face_push lb=1 up=%.3f,%.3f,%.3f game_push_u=%.4f action=fall_on",up[0],up[1],up[2],along); }
    else { const std::uint64_t um=GetTickCount64(); if(um-upCancelMs>=500){ upCancelMs=um; wgiBTaps.fetch_add(1); if(upLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_FALL event=down_face_push lb=1 t=%.3f action=cancel_like_b",gfL.walkoff.elapsed); } }
    return false; }
  // M21na (logs 20261217-051340 20:17:29.804-34.953 and 20261217-041238 19:17:05.348-08.561 UTC, VERIFIED-RUNTIME): after a face
  // fall the hero landed on a thin object (game push 0.43-0.67 m) whose top the game's ground probe along the face gravity
  // misses (ground 6.3 m, flag 2): pinned -> game fall -> release -> contact again in 0.05 s, 20+ cycles (visible jitter) until
  // the stuck / hang cancel like B. A second landing within 1.5 s and 0.5 m of the last one, while the game says air and its
  // ground along the face gravity is 1.5-500 m away, is a graze like M21hb-r1: the face fall goes on past the object.
  // With no ground at all (9999999, the 041238 case) the hang cancel stays: an endless face fall is not wanted there.
  if(up[1]>=-0.2f&&gbAddr>0x5F4){ const std::uint64_t lm=gfLastLandMs.load(), um=GetTickCount64();
    if(lm&&um-lm<1500&&std::hypot(actual[0]-gfLastLandP[0],actual[1]-gfLastLandP[1],actual[2]-gfLastLandP[2])<0.5f){ float gh=-1.f; std::uint8_t gfl=0xFF;
      msm2::readMemory(gbAddr-0x5F4+0x440,&gh,4); msm2::readMemory(gbAddr-0x5F4+0x45C,&gfl,1);
      if(gfl==2&&std::isfinite(gh)&&gh>1.5f&&gh<500.f){ static std::atomic<unsigned> tcLogs{0}; static std::uint64_t tcLast=0;
        if(um-tcLast>300&&tcLogs.fetch_add(1)<40){ tcLast=um; msm2::writeLog("WS_FACE_FALL event=thin_contact_pass ground_h=%.3f push_u=%.4f since_land_ms=%llu plane_d=%.3f",gh,along,(unsigned long long)(um-lm),distance); }
        // M21na-r1 (logs 20261217-060146 21:14:49.751-54.588 and 20261217-075115 22:56:41.175-44.365 UTC, VERIFIED-RUNTIME): at
        // street level with a level face gravity the hero lay against the street / a street obstacle; the passes did not move
        // him (< 0.5 m) and the pass/landing cycles shook him 3.5-5 s until the hang or abort-repeat cancel. The third pass
        // episode within 1.5 s and 0.5 m now ends WS like B at once (he is already lying on what stopped him).
        // M21na-r2 (log 20261217-092313 00:55:03.397-.971 UTC, VERIFIED-RUNTIME): on a building top the passes were taking the
        // hero through a thin object (face ground 18.01 -> 17.69 -> 17.47 m, 0.34 m per pass) and r1 cut it short. Only a
        // pass episode whose face ground is not >= 0.1 m closer than the previous one counts; three in a row (each within
        // 1.5 s of the last) end WS like B. The street case had 2.80, 2.56, 2.37, then 2.48, 2.54, 2.61 (ends at the sixth).
        { static std::uint64_t epMs=0; static unsigned eps=0; static float epGh=0.f;
          if(um-epMs>200){ const bool progress=epMs&&um-epMs<=1500&&gh<=epGh-0.1f; if(!epMs||um-epMs>1500||progress)eps=0; else ++eps;
            epMs=um; epGh=gh; if(eps>=3){ eps=0; epMs=0; wgiBTaps.fetch_add(1); static std::atomic<unsigned> tsLogs{0};
              if(tsLogs.fetch_add(1)<20) msm2::writeLog("WS_FACE_FALL event=thin_pass_stuck action=cancel_like_b ground_h=%.3f p=%.3f,%.3f,%.3f",gh,actual[0],actual[1],actual[2]); } } }
        return false; } } }
  { static std::atomic<unsigned> carryLogs{0}; const float planar=gfFallPlanar.load();
    if(!wgiLbDown.load()&&gfL.walkoff.elapsed<0.35&&std::isfinite(planar)&&planar>2.f){
      if(carryLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_FALL event=contact_carried t=%.3f v_plane=%.3f plane_d=%.4f game_push_u=%.4f",gfL.walkoff.elapsed,planar,distance,along);
      return false; } }
  if(contact==2 && !wgiLbDown.load() && !geTransfer.load() && !gePivot.on.load()){
    float hit[3]{};
    // M21ki-r5 diagnostic: why a side contact after a refly did not slide (log 20261214-050928, no side_slide).
    { static std::atomic<unsigned> shLogs{0}; if(shLogs.fetch_add(1)<60){ const bool probed=probeFace(hit,nullptr); const float dx=desired[0]-actual[0],dz=desired[2]-actual[2];
      msm2::writeLog("WS_FACE_FALL event=side_check probed=%u hit=%.3f,%.3f,%.3f c=%.3f up=%.3f,%.3f,%.3f d=%.4f,%.4f,%.4f push=%.4f flat=%.4f clean=%u t=%.3f",
        unsigned(probed),hit[0],hit[1],hit[2],up[0]*hit[0]+up[1]*hit[1]+up[2]*hit[2],up[0],up[1],up[2],dx,desired[1]-actual[1],dz,dx*hit[0]+dz*hit[2],std::hypot(dx,dz),unsigned(gfL.probe.clean),gfL.walkoff.elapsed); } }
    // M21ki-r8 (log 20261214-061536 21:18:01.231 UTC, VERIFIED-RUNTIME): the probe found the next
    // building's face (1,0,0), 21 deg from up, but the remembered side (0,0,-1) slid the hero
    // on for 40 m. The remembered side is used only when the probe finds nothing.
    const bool sideProbed=probeFace(hit,nullptr);
    if((sideProbed && gfL.probe.sideHit(up,hit,actual,desired)) || (!sideProbed && gfL.probe.sideHitRemembered(up,actual,desired))){
      static std::atomic<unsigned> sideLogs{0};
      static std::int64_t lastSide{};
      if(qpcSec(now-lastSide)>0.1 && sideLogs.fetch_add(1)<40){
        lastSide=now;
        msm2::writeLog("WS_FACE_FALL event=side_slide t=%.3f n=%.3f,%.3f,%.3f push=%.4f plane_d=%.3f",gfL.walkoff.elapsed,gfL.probe.side[0],gfL.probe.side[1],gfL.probe.side[2],gfL.probe.sidePush,distance);
      }
      return false;
    }
  }
  // M21fk (run 20261210-213340 12:35:33.672-40.140, VERIFIED-RUNTIME): a zip landed 1.4 m past the lamp wall's side edge
  // low on the wall (x -159.7, y 5.8); each face fall release was pushed back within 0.1 m (contact_abort at 33.791,
  // 35.278, 37.092, 38.725, 40.123) and the hero hovered there 6.5 s until the M21dd hang cancel dropped it to the street.
  // The third contact_abort within 5 s and 0.5 m now ends the hold like B at once (same end, ~3 s sooner).
  if(contact==1){ static double abT[3]{}; static float abP[3][3]{}; static unsigned abN=0; const double tn=qpcSec(now);
    const unsigned k=abN%3; abT[k]=tn; for(int i=0;i<3;++i)abP[k][i]=actual[i]; ++abN;
    if(abN>=3){ bool same=true; for(int j=0;j<3;++j){ if(tn-abT[j]>5.0||std::hypot(actual[0]-abP[j][0],actual[1]-abP[j][1],actual[2]-abP[j][2])>0.5f) same=false; }
      if(same){ abN=0; wgiBTaps.fetch_add(1); static std::atomic<unsigned> abLogs{0};
        if(abLogs.fetch_add(1)<20) msm2::writeLog("WS_FACE_FALL event=contact_abort_repeat count=3 window_s=5 action=cancel_like_b p=%.3f,%.3f,%.3f",actual[0],actual[1],actual[2]); } } }
  airFacingStep();airFacingEnd(contact==1 ? "contact_abort":"contact");
  for(int i=0;i<3;++i)out[i]=contact==1 ? actual[i] : gfL.probe.before[i];
  if(contact==1)setFaceDistance(out,gfL.probe.plane,gfL.probe.normal,0.f);
  for(int i=0;i<3;++i){gfP0[i].store(contact==1 ? gfL.probe.plane[i]:out[i]);gfN0[i].store(contact==1 ? gfL.probe.normal[i]:up[i]);gfL.vg[i]=gfL.dash[i]=0;gfL.pLast[i]=out[i];gfL.lastCorr[i]=out[i]-desired[i];}
  gfL.walkoff.active=false;gfL.walkoff.historyReset();gfL.pinned=true;gfL.vy=0;gfL.pinPresses=wgiPresses.load();gfL.walkFrame={};gfL.follow={};gfL.reapproach={};gfL.fallGuard.resetMotion();gfL.last=now;
  if(contact==1)gfL.fallIgnoreUntil=qpcSec(now)+1.0;
  gfWalkoffActive.store(false);gfPinnedNow.store(true);gfFaceAirNow.store(false);gfAir.store(false);gfPlaneFromWall.store(false);gfStandoff.store(-1);
  // M21ce (log 20261209 16:44:59.878, VERIFIED-RUNTIME): this walk-off contact landing did not set the face landing time, so the
  // M21ba/M21cd settle window never opened on the parapet (game ground 0.23-0.37 m in, flag 2, 1.9 s landing/fall loop).
  gfFaceLandingTime.store(qpcSec(now));
  if(contact!=1)gfL.refly.landed(qpcSec(now),out);   // M21ki; M21ki-r2: every face fall, not only flights
  ffLandMs.store(GetTickCount64());
  gfLastLandMs.store(GetTickCount64()); for(int i=0;i<3;++i)gfLastLandP[i]=out[i];   // M21na
  gfRepinArmMs.store(GetTickCount64());
  msm2::writeLog("WS_FACE_FALL event=land reason=%s t=%.3f v_u=0 v_plane=0 plane_d=0 original_plane_d=%.4f game_push_u=%.4f probe_used_m=%.4f",contact==1 ? "contact_abort":"contact",qpcSec(now)-gfL.probe.start,distance,along,gfL.probe.used);
  gfLogPlane(contact==1 ? "contact_abort_original_plane":"contact_before_penetration");return true;
}
// M21v read-only: the hero gravity up row and whether the setter substitution is active, at our face-jump landing and
// while the landing hold waits for the game (the game left its air state after 0.06-0.09 s in some jumps and after
// 0.6-0.74 s in most; HYPOTHESIS: the game's landing check follows the gravity it sees at that moment).
void faceJumpGravityLog(const char* event,double t) { static unsigned n=0; if(n>=200)return; ++n; float u[3]{};
  bool ok=gbAddr&&gbAddr<=UINTPTR_MAX-24&&msm2::readMemory(gbAddr+12,u,12);
  msm2::writeLog("WS_FACE_JUMP_GRAVITY event=%s t=%.3f up=%.3f,%.3f,%.3f read=%u sub_active=%u air_phase=%u hold_a=%u class_state=0x%llx read_only=1",event,t,u[0],u[1],u[2],unsigned(ok),
    unsigned(sgSubActive.load()),unsigned(sgAirPhase.load()),unsigned(gbHoldA.load()),(unsigned long long)gHeroClassStateRva.load()); }
// M21cr (log 20261209-071159, M21cq-r1 OBSERVED-CORRELATION): after a face-gravity fall the hero lands on another surface
// and stayed pinned to the old face normal. The mover's ground probe (X+0x1C0 hit point, X+0x1CC.. 9 hit normals) gives the
// surface under the feet. Within 1.5 s of such a landing, a probe normal that is consistent over its 9 entries, unchanged
// for 150 ms and 10-45 deg from the hold normal (>= 45 deg: only with LB held) starts the existing no-hop face transfer onto
// it (walls, |n.y| < 0.3), or a wrap-style transfer to world up that ends the hold after the blend (n.y > 0.99, M21an).
// Other slopes stay as they are (next step).
// M21km (owner spec 2026-12-14 "air steep transfer without LB, landing-motion version"): in the WS air (swing, swing
// jump, jump, wings, fall) a hit on a face more than 50 deg off the gravity face makes it the new ground without LB.
// Exception: within 0.5 s or 2 m of running off an edge (natural walk-off or the game's edge leap) the face beyond that
// edge still needs LB. Velocity along the new face (< 35 deg to it) with RT/Shift held -> sprint (the landing carries
// the speed into the game's run); otherwise the game's own landing. Roof-like faces (n.y >= 0.7) keep the old landing.
std::atomic<std::uint64_t> airLeaveMs{0}, edgeLeapMs{0}, gfFallVelMs{0}, atSprintMs{0}; std::atomic<bool> airLeaveRunOff{false};
std::atomic<float> airLeaveP[3]{}, gfFallVel[3]{}, atSprintVel[3]{};
std::atomic<std::uint64_t> faceAirHitMs{0};   // M21km-r2 (set by faceAirHitRay)
std::atomic<std::uint64_t> airTransferMs{0};   // M21km-r11: GetTickCount64 of the last no-LB air transfer
std::atomic<float> faceAirHitVn{0.f};   // M21km-r4: the jump's speed along the hit normal (<= 0, toward the face)
// M21km-r5: blend lock after a jump hit: the hero keeps its in-plane position and moves onto the new face along its normal.
struct FaceHitLock { std::atomic<std::int64_t> qpc0{0}; float p0[3]{}, n[3]{}, hp[3]{}, d0{}; std::atomic<unsigned> edits{0}; std::atomic<bool> holdStarted{false}, landAsked{false}; };
FaceHitLock fhLock;
constexpr double kFhLockSec = 0.25, kFhLockMaxSec = 0.8;
// M21km-r7: the lock ends this far off the hit plane, measured from the plane itself (r5 measured from the ray-frame
// position, one frame old: the hero ended 0.19 m inside the cornice). It holds until the game leaves its jump state.
constexpr float kFhLockStandoff = 0.03f;
constexpr float kAirTransferAlongDeg = 35.f, kAirTransferSprintMax = 11.5f;
bool faceSmallRecent(const float* n, const float* p, std::uint64_t ms);   // M21kq
bool airSteepTransfer(const float* n, const float* b, float c, std::uint64_t ms, bool jump = false) {
  static std::atomic<unsigned> logs{0};
  const float n0[3] = {gfN0[0].load(), gfN0[1].load(), gfN0[2].load()};
  if (n[1] >= 0.7f) return false;
  const float lp[3] = {airLeaveP[0].load(), airLeaveP[1].load(), airLeaveP[2].load()};
  const float ld = std::hypot(b[0] - lp[0], b[1] - lp[1], b[2] - lp[2]); const std::uint64_t lm = airLeaveMs.load();
  if (!wgiLbDown.load() && faceSmallRecent(n, b, ms)) {   // M21kq
    if (logs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_AIR_TRANSFER event=skipped reason=small_object n_to=%.3f,%.3f,%.3f", n[0], n[1], n[2]);
    return false; }
  if (!jump && airLeaveRunOff.load() && lm && (ms - lm < 500 || ld < 2.f)) {
    if (logs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_AIR_TRANSFER event=skipped reason=run_off_edge since_leave_ms=%llu leave_dist=%.2f n_to=%.3f,%.3f,%.3f", (unsigned long long)(ms - lm), ld, n[0], n[1], n[2]);
    return false; }
  float v[3] = {gfFallVel[0].load(), gfFallVel[1].load(), gfFallVel[2].load()}; const std::uint64_t vm = gfFallVelMs.load();
  if (!vm || ms - vm > 300 || !std::isfinite(v[0] + v[1] + v[2])) v[0] = v[1] = v[2] = 0.f;
  const float vl = std::hypot(v[0], v[1], v[2]), vn = v[0] * n[0] + v[1] * n[1] + v[2] * n[2];
  const float inc = vl > 0.5f ? std::asin(std::fmin(1.f, std::fabs(vn) / vl)) * 57.2958f : 90.f;
  const bool rt = wgiRt.load() >= 0.5 || (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
  const bool sprint = rt && inc < kAirTransferAlongDeg && vl > 1.f && gfMoveMag() >= 0.5f;
  if (sprint) { float t[3], tl; for (int i = 0; i < 3; ++i) t[i] = v[i] - vn * n[i]; tl = std::hypot(t[0], t[1], t[2]);
    const float k = tl > kAirTransferSprintMax ? kAirTransferSprintMax / tl : 1.f;
    for (int i = 0; i < 3; ++i) { atSprintVel[i].store(t[i] * k); } atSprintMs.store(ms); }
  else atSprintMs.store(0);
  if (logs.fetch_add(1) < 80) msm2::writeLog("WS_FACE_AIR_TRANSFER event=%s angle_deg=%.1f incidence_deg=%.1f rt=%u v_in=%.2f n_from=%.3f,%.3f,%.3f n_to=%.3f,%.3f,%.3f point=%.3f,%.3f,%.3f",
    sprint ? "sprint" : "land", std::acos(std::fmax(-1.f, std::fmin(1.f, c))) * 57.2958f, inc, unsigned(rt), vl, n0[0], n0[1], n0[2], n[0], n[1], n[2], b[0], b[1], b[2]);
  airTransferMs.store(ms);   // M21km-r11
  return true;
}
extern std::atomic<std::uint64_t> vaultArmMs;   // M21lt
void repinStep() {
  // M21cs (owner spec 2026-12-09): also while walking. Grounded (air flag 0/1) and pinned outside a landing window, a
  // stable probe normal 10-45 deg from the hold normal (shallow convex edge or shallow concave step) re-pins automatically;
  // steeper ones stay with the edge wrap (LB) and the concave transfer. 1 s cooldown after any transfer (no ping-pong).
  const std::uint64_t arm = gfRepinArmMs.load(), ms = GetTickCount64();
  static std::uint64_t seenArm = 0, stableSince = 0; static float lastN[3]{}; static std::atomic<unsigned> logs{0}, walkLogs{0};
  if (arm != seenArm) { seenArm = arm; stableSince = 0; }
  const bool landing = arm != 0;
  auto stop = [&](const char* why, const float* n) { if (landing) gfRepinArmMs.store(0); stableSince = 0;
    if (landing ? logs.fetch_add(1) < 40 : walkLogs.fetch_add(1) < 20) msm2::writeLog("WS_FACE_REPIN event=%s mode=%s n=%.3f,%.3f,%.3f since_land_ms=%llu", why, landing ? "landing" : "walk", n ? n[0] : 0.f, n ? n[1] : 0.f, n ? n[2] : 0.f, landing ? (unsigned long long)(ms - arm) : 0ULL); };
  if (killed.load() || !ws::drive::wsGroundEntry.load(std::memory_order_relaxed)) { if (landing) stop("disabled", nullptr); return; }
  // M21ka (log 20261213-085349 23:56:45.341-.356 UTC, VERIFIED-RUNTIME):
  // a walk re-pin turned gravity 10 degrees during a swing and ended it
  // with no_hold. Swing and glide keep pinned for the release handoff.
  // Discard old support samples until the native air move finishes.
  const int flightKind = nativeMoveNow.load(std::memory_order_relaxed);
  if (flightKind == 2 || flightKind == 3) {
    if (landing) stop("flight_takeover", nullptr);
    stableSince = 0;
    return;
  }
  // M21lk (run 20261215-163505 07:41:16.270-.584 UTC, VERIFIED-RUNTIME): a walk re-pin onto the 20 deg slope ran in the
  // middle of a face VaultDismount; 250 ms later its hold started writing positions and the hero dropped 4.7 m along the
  // wall in two frames. No re-pin while the game's own parkour runs; the landing arm is kept for afterwards.
  if (flightKind == 1) { stableSince = 0; return; }
  if (landing && ms - arm > 1500) { stop("expired", nullptr); return; }
  if (!gfPinnedNow.load() || gfFaceAirNow.load() || gbAddr <= 0x5F4) return;
  // M21db: walking with the game's ground near but air flag 2 (M21da wait), the stable wait is one frame.
  bool nearAir = false;
  // M21db diagnostic: why a near-ground walk frame did not re-pin (rate limited).
  auto diag = [&](const char* why, const float* dn, float dc) { static std::uint64_t dMs = 0; static std::atomic<unsigned> dLogs{0};
    if ((nearAir || landing) && ms - dMs > 100 && dLogs.fetch_add(1) < 60) { dMs = ms; msm2::writeLog("WS_FACE_REPIN event=near_skip why=%s n=%.3f,%.3f,%.3f c=%.3f", why, dn ? dn[0] : 0.f, dn ? dn[1] : 0.f, dn ? dn[2] : 0.f, dc); } };
  if (!landing) { const std::uint64_t tr = geTransferMs.load(), hs = geHoldStartMs.load();
    // M21fc (run 20261210-165702 07:58:22.289-23.904, VERIFIED-RUNTIME): an LB sprint wrap round the lamp wall's left edge
    // went onto the guessed side normal -0.997,0,-0.072 (square to the old face); the real side face is -0.939,0,0.344
    // (24 deg off, a 66 deg corner). The walk re-pin waited the M21cs 1 s after the hold start (22.695) and moved there
    // only at 23.904: 1.2 s on the wrong plane while the follow dragged it 1.3 m. The wait is now 450 ms after the transfer
    // and 300 ms after the hold start (the blend itself is still excluded, and the normal must stay 150 ms).
    if ((tr && ms - tr < 450) || (hs && ms - hs < 300) || sbBlendQpc.load() || gfWalkoffActive.load()) { stableSince = 0; return; }
    // M21cv (log 20261209-091702 00:19:57-20:05): at a shallow convex edge (face -> 45 deg chamfer) the game kept a 1.9 s
    // fall/landing loop with air flag 2 and its ground 0.33-0.57 m away along the gravity, so the grounded-only check never
    // ran. A near ground (< 0.75 m) counts as standing for this check.
    std::uint8_t fl = 0xFF; float gh = -1.f; msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &fl, 1); msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4);
    if (fl > 1 && !(fl == 2 && std::isfinite(gh) && gh > 0.f && gh < 0.75f)) { stableSince = 0; return; }
    nearAir = fl == 2; }
  float b[30]; if (!msm2::readMemory(gbAddr - 0x5F4 + 0x1C0, b, sizeof b)) return;
  { const float up0[3] = {gfN0[0].load(), gfN0[1].load(), gfN0[2].load()}; const int sm = probeSideMajority(b, up0);   // M21ki-r1
    if (sm == 1) gfProbeSideMs.store(ms); else if (sm == 0) gfProbeStandMs.store(ms); }
  const float* n = b + 3; const float l = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
  if (!std::isfinite(l) || std::fabs(l - 1.f) > 0.02f || !std::isfinite(b[0] + b[1] + b[2])) { stableSince = 0; return; }
  // M21fm (run 20261210-220856 13:14:05-26, VERIFIED-RUNTIME): an LB+A walk along the post face (n 0,0,1, y 7.9) stopped at
  // the 45 deg chamfer corner x -182.18 for 20+ s. The probe held 4x the chamfer -0.71,0,0.71, 2x the bevel -0.66,-0.35,0.66
  // and 3x 0.71,0,0.71, so every frame was `near_skip mixed_normals` and no re-pin ran. In walk mode the largest group of
  // matching normals (>= 4 of 9, strictly larger than any other group) is now used; the distance/angle/stable checks
  // below still apply. Landing re-pins still need all 9 to match.
  static float nMaj[3]; bool allSame = true, corner = false;
  for (int k = 1; k < 9; ++k) { const float* m = b + 3 + 3 * k; if (!(n[0] * m[0] + n[1] * m[1] + n[2] * m[2] >= 0.996f)) { allSame = false; break; } }
  if (!allSame) {
    int best = -1, bestC = 0, secondC = 0;
    for (int k = 0; k < 9; ++k) { const float* m = b + 3 + 3 * k; int c = 0; bool dup = false;
      for (int j = 0; j < 9; ++j) { const float* o = b + 3 + 3 * j; if (m[0] * o[0] + m[1] * o[1] + m[2] * o[2] >= 0.996f) { ++c; if (j < k) dup = true; } }
      if (dup) continue;
      if (c > bestC) { secondC = bestC; bestC = c; best = k; } else if (c > secondC) secondC = c; }
    // M21hh (run 20261211-184320 09:46:59.868-47:00.974, VERIFIED-RUNTIME): a face fall with up 0.876,-0.482,0 landed on the window wall
    // n 1,0,0; the landing re-pin came 1.11 s later and the landing settle meanwhile slid the hero 4 m up the wall (the tilted
    // gravity pushes him up there). HYPOTHESIS: the probe was mixed on the window frames and the landing needed 9 of 9. A landing
    // now takes a group of >= 5 of 9 that is shallow (c >= 0.6428, others wait), and from a face leaning down (up.y < -0.2) the
    // normal has to stay only 60 ms instead of 150 ms.
    const float* hm = b + 3 + 3 * (best < 0 ? 0 : best); const bool landMaj = landing && best >= 0 && bestC >= 5 && hm[0] * gfN0[0].load() + hm[1] * gfN0[1].load() + hm[2] * gfN0[2].load() >= 0.6428f;
    // M21km-r1 (log 20261214-134739 05:01:49.5-51.5 UTC, VERIFIED-RUNTIME): a face fall along -z hit the building side
    // n -0.94,0,0.35 (70 deg) next to the street; the probe held 3-7 of 9 on the side and the rest on the street, so every
    // frame was mixed_normals and the landing re-pin expired. A steep, non-roof group of >= 5 of 9 is also a landing target.
    const float hmc = hm[0] * gfN0[0].load() + hm[1] * gfN0[1].load() + hm[2] * gfN0[2].load();
    const bool steepMaj = landing && !landMaj && best >= 0 && bestC >= 5 && bestC > secondC && hmc < 0.6428f && hm[1] < 0.7f;
    // M21jy: use the same 150 ms stability and near-plane checks as other landings.
    if (landing && !landMaj && bestC >= 5 && bestC <= 7 && !wgiLbDown.load() &&
        !gePivot.on.load() && !geTransfer.load() && !sbBlendQpc.load()) {
      float lc[3], up[3]={gfN0[0].load(),gfN0[1].load(),gfN0[2].load()};
      if (msm2::readMemory(gbAddr - 0x5F4 + 0x190, lc, sizeof lc)) {
        const int support = cornerSupport(b,lc,up,hm);
        if (support >= 0) { best = support; corner = true; }
      }
    }
    if ((landing && !landMaj && !steepMaj && !corner) || best < 0 || bestC < 4 || bestC <= secondC) { const float* m = b + 3 + 3 * (best < 0 ? 1 : best); diag("mixed_normals", m, float(bestC)); stableSince = 0; return; }
    for (int i = 0; i < 3; ++i) { nMaj[i] = b[3 + 3 * best + i]; }
    // M21fv (diagnostic): at the post chamfer corner the majority picked n=0.672,-0.018,0.740 (a face facing back along
    // the walk) before the pivot onto the chamfer -0.741,0,0.672. Log every normal group, its count, its dot with the
    // last walk direction and the capsule's signed distance to it, to tell a real surface from a back-face hit.
    { static std::uint64_t grpMs = 0; static unsigned grpLogs = 0; float lc[3];
      if (ms - grpMs > 200 && grpLogs < 80 && msm2::readMemory(gbAddr - 0x5F4 + 0x190, lc, sizeof lc)) { grpMs = ms; ++grpLogs;
        char buf[512]; int at = 0;
        for (int k = 0; k < 9 && at < 440; ++k) { const float* m = b + 3 + 3 * k; int c = 0; bool dup = false;
          for (int j = 0; j < 9; ++j) { const float* o = b + 3 + 3 * j; if (m[0] * o[0] + m[1] * o[1] + m[2] * o[2] >= 0.996f) { ++c; if (j < k) dup = true; } }
          if (dup) continue;
          const float wd = m[0] * gfLastWalk.dir[0] + m[1] * gfLastWalk.dir[1] + m[2] * gfLastWalk.dir[2];
          const float sd = (lc[0] - b[0]) * m[0] + (lc[1] - b[1]) * m[1] + (lc[2] - b[2]) * m[2];
          at += std::snprintf(buf + at, sizeof buf - at, "%s%.3f,%.3f,%.3f:%d:wd=%.2f:sd=%.2f", at ? ";" : "", m[0], m[1], m[2], c, wd, sd); }
        msm2::writeLog("WS_FACE_REPIN event=groups best=%.3f,%.3f,%.3f point=%.3f,%.3f,%.3f capsule=%.3f,%.3f,%.3f groups=%s",
          hm[0], hm[1], hm[2], b[0], b[1], b[2], lc[0], lc[1], lc[2], buf); } }
    n = nMaj;
    if (steepMaj && bestC >= 7 && n[1] < 0.7f) { for (int i = 0; i < 3; ++i) { gSteepMajN[i] = n[i]; gSteepMajP[i] = b[i]; } gSteepMajMs.store(ms); }   // M21nb
    diag(corner ? "corner_support" : "majority", n, float(corner ? secondC : bestC)); }
  // M21cz (log 20261209-100555 01:42:48.61): after a 123 m face fall the landing re-pin took a probe hit 33 m from the hero
  // (standoff 33.05), the transfer found no wall and WS was cancelled. The probe hit must be near the capsule's
  // low centre (X+0x190). M21cz-r1 (log 20261209-105517 01:57:33.77): the walk re-pin at the chamfer -> face step read
  // 1.51 m. M21cz-r2 (log 20261209-110713, walk re-pin there still blocked with 3 m): the check is the capsule's distance
  // to the target plane (the transfer standoff), < 1.5 m.
  { float lc[3]; const bool lok = msm2::readMemory(gbAddr - 0x5F4 + 0x190, lc, sizeof lc);
    const float pd = lok ? std::fabs((lc[0] - b[0]) * n[0] + (lc[1] - b[1]) * n[1] + (lc[2] - b[2]) * n[2]) : 1e9f;
    if (!(pd < 1.5f)) { diag("probe_far", n, pd); static std::atomic<unsigned> farLogs{0}; static std::uint64_t farLogMs = 0;
      if (ms - farLogMs > 1000 && farLogs.fetch_add(1) < 20) { farLogMs = ms; msm2::writeLog("WS_FACE_REPIN event=probe_far mode=%s plane_dist=%.2f", landing ? "landing" : "walk", pd); }
      stableSince = 0; return; } }
  if (!stableSince || !(n[0] * lastN[0] + n[1] * lastN[1] + n[2] * lastN[2] >= 0.9995f)) { stableSince = ms; std::memcpy(lastN, n, sizeof lastN); return; }
  // M21lt (log 20261216-040654 19:12:38.355-.688 UTC): a granted step vault (rise 0.52) did not start because the walk re-pin
  // put the hero onto the step's sloped top 333 ms later. While a MOD vault request waits to start (400 ms) no walk re-pin.
  { const std::uint64_t va = vaultArmMs.load(std::memory_order_relaxed); if (!landing && va && ms >= va && ms - va < 400) return; }
  // M21lp (log 20261215-185459 10:01:04.011-06.211 UTC, VERIFIED-RUNTIME): at the 43.5 deg edge between a wall (n 1,0,0) and
  // its sloped top the walk re-pin went slope -> wall -> slope -> wall every 0.7 s and the hero stood there. A walk re-pin
  // back onto the face the last walk re-pin left, within 3 s, now needs the probe stable for 1 s (was 0.15 s).
  static float backN[3]{}, backP[3]{}; static std::uint64_t backMs = 0;
  const bool back = !landing && backMs && ms - backMs < 3000 && n[0] * backN[0] + n[1] * backN[1] + n[2] * backN[2] >= 0.995f;
  // M21mg (log 20261216-105252 01:59:36.562-43.573 UTC, VERIFIED-RUNTIME): standing still on the crease between a wall
  // (n 0,0,-1) and a 15 deg overhang (n 0,-0.266,-0.964) the walk re-pin went back and forth at the same point every 1.57 s
  // (5 transfers), then the hero stepped onto a third face and was cancelled. Going back to the face just left now also
  // needs the hero 0.5 m away from where he left it.
  if (back && std::hypot(b[0] - backP[0], b[1] - backP[1], b[2] - backP[2]) < 0.5f) { stableSince = 0; return; }
  if (ms - stableSince < (nearAir ? 1u : landing && gfN0[1].load() < -0.2f ? 60u : back ? 1000u : 150u)) return;
  const float c = n[0] * gfN0[0].load() + n[1] * gfN0[1].load() + n[2] * gfN0[2].load();
  // M21gv: a hold normal 0.5-10 deg off the wall under the feet is levelled to the probe normal, at any time in the hold.
  if (c >= 0.985f && c < 0.99996f && !landing) { static std::uint64_t pubMs = 0; float pn[3], hp[3]{}; const auto htr = gfTransform.load();
    if (ms - pubMs >= 500 && std::fabs(n[1]) < 0.2f && std::fabs(gfN0[1].load()) < 0.2f && probeFace(pn, nullptr) && pn[0] * n[0] + pn[1] * n[1] + pn[2] * n[2] > 0.9995f &&
        htr && msm2::readMemory(htr + 0x30, hp, 12) && std::isfinite(hp[0] + hp[1] + hp[2])) { pubMs = ms;
      for (int i = 0; i < 3; ++i) { geRefN[i].store(pn[i]); geRefP[i].store(hp[i]); } geRefProbe.store(true); geRefSeq.fetch_add(1); } }
  if (c >= 0.985f && !corner) { if (landing) stop("same_surface", n); else diag("same_surface", n, c); return; }
  // M21ct (log 20261209-074422 22:46:41.99): a 45 deg building chamfer next to a face read c just below cos 45 and the
  // landing kept the old gravity on the face (10 fall/landing swaps, slow slide). Shallow now means <= 50 deg.
  // M21fo (run 20261210-230108 14:07:07-16, VERIFIED-RUNTIME): on the cornice slope (n 0,-0.351,0.936) an LB+W walk slid
  // 1.75 m out along the flat underside (the game slides the hero there; M21fh capped the plane step at 0.64 m) and stood
  // under it in the M21ew walk-off wait, probe 8x 0,-1,0. The LB blocked wrap needs the hero blocked, which it was not, and
  // the walk re-pin stopped at 50 deg (the turn is 67 deg). Owner spec: near right angles only with LB. While LB is held
  // the walk re-pin now also takes a stable probe surface 50-90 deg from the hold.
  // M21fp (owner 2026-12-10: "with LB the turn may be more than 90 deg; after it gravity straight under the player and the
  // camera level"): the M21fo 90 deg cap is removed; with LB any stable probe surface is taken.
  if (c < 0.6428f) { if (landing) { if (!wgiLbDown.load() && !airSteepTransfer(n, b, c, ms)) { stop("steep_lb_not_held", n); return; } } else if (!wrapWantedBig()) { stableSince = 0; return; } }
  // M21cw (log 20261209-092918 00:31:56-32:18): a shallow surface tilted 23 deg down from the face (n 0,-0.391,0.920) was
  // `slope_kept` and the hero looped fall/landing on it. The owner spec follows every shallow change, so any normal is a
  // target; one within ~45 deg of world up (n.y >= 0.7) is ordinary ground: world up, and the hold ends after the blend.
  const bool top = n[1] >= 0.7f; const float worldUp[3] = {0.f, 1.f, 0.f}; const float* tn = top ? worldUp : n;
  if (!geTransfer.exchange(true)) { for (int i = 0; i < 3; ++i) { geP[i].store(b[i]); geN[i].store(tn[i]); }
    if (top) { geWrapHold.store(true); geLedgeWrapMs.store(ms); }
    geVetoUntilMs.store(ms + 1500); geReqSeq.fetch_add(1); gfRepinBlendUntilMs.store(ms + 600); }
  if (landing) { gfRepinArmMs.store(0); }
  if (!landing) { for (int i = 0; i < 3; ++i) { backN[i] = gfN0[i].load(); backP[i] = b[i]; } backMs = ms; }   // M21lp, M21mg
  stableSince = 0;
  if (logs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_REPIN event=request mode=%s kind=%s n=%.3f,%.3f,%.3f point=%.3f,%.3f,%.3f angle_deg=%.1f since_land_ms=%llu",
    landing ? "landing" : "walk", top ? "world_up" : std::fabs(n[1]) < 0.3f ? "wall" : "slope", n[0], n[1], n[2], b[0], b[1], b[2], std::acos(std::fmax(-1.f, std::fmin(1.f, c))) * 57.2958f, landing ? (unsigned long long)(ms - arm) : 0ULL);
}
float swingDist(); std::atomic<unsigned> nativeEndLogs{0};
void gfStep(const float* mvA = nullptr, float* mvB = nullptr) {
  auto tr = gfTransform.load(std::memory_order_relaxed);
  if (!gfOn.load(std::memory_order_relaxed) && sbBlendQpc.load(std::memory_order_relaxed) && !mvB) {   // M10z-r11: orientation only
    sbBlendStep(); float u2[3]; for (int i = 0; i < 3; ++i) { std::uint32_t b = sgSubBits[i].load(std::memory_order_relaxed); std::memcpy(&u2[i], &b, 4); }
    float want[9] = {-u2[0], -u2[1], -u2[2], u2[0], u2[1], u2[2], u2[0], u2[1], u2[2]}; gbWrite(want); return; }
  if (!tr || !gfOn.load(std::memory_order_relaxed) || killed.load(std::memory_order_relaxed)) return;
  if(gfL.walkoff.active&&!gfWalkoffActive.load()){gfL.walkoff={};gfL.init=false;return;}
  if (!mvB && gmActive()) return;   // the mover drives this hold
  unsigned gen = gfGen.load(); if (gen != gfL.gen) { gfL = {}; gfL.gen = gen; gfMaxIntraMs.store(0);gfMinFrameMs.store(0);
    // M21km: an air transfer classed as sprint carries its in-plane speed into the run on the new face.
    faceAirHitMs.store(0);   // M21km-r2
    const std::uint64_t sm = atSprintMs.exchange(0); if (sm && GetTickCount64() - sm < 2500) { const float nn[3] = {gfN0[0].load(), gfN0[1].load(), gfN0[2].load()};
      for (int i = 0; i < 3; ++i) { gfL.airVel[i] = atSprintVel[i].load(); } landCarryArm(nn, qpcSec(qpcNow())); } }
  float p[4]{}; if (mvB) { std::memcpy(p, mvB, 12); p[3] = 1.f; } else if (!msm2::readMemory(tr + 0x30, p, 16) || !std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) { gfReadFails.fetch_add(1); return; }
  // M10t (log 20261108-130228): the force ran while the hero was still on a wall (vanilla WallRun/crawl) and froze its
  // height there (shaking, re-attach failed). Pause while WallRun updates arrive.
  { auto wn = ws::drive::wallNMs.load(std::memory_order_relaxed); auto ms = GetTickCount64(); if (!stopEndReady.load()&&!gfL.stopHop&&wn && (wn >= ms || ms - wn < 80)) { gfL.init = false; return; } }
  auto now = qpcNow();
  gfCheckPlane();
  if (!gfL.init || qpcSec(now - gfL.last) > 0.1) { gfL.init = true; gfL.last = now; gfL.callLast = now; gfL.frameClock.rebase(qpcSec(now),mvB!=nullptr); gfL.fallGuard = {}; gfL.reapproach.offTime=0.f; gfL.follow = {}; gfL.walkFrame = {}; std::memcpy(gfL.pLast, mvA ? mvA : p, 12); if(!gfL.walkoff.active){gfL.vy = gfVy0.load();gfL.vg[0]=gfL.vg[1]=gfL.vg[2]=0;}else gfL.vy=0;
    // M10t: launch along the wall normal (wall = down): v = sqrt(2 g h) for the released jump height.
    auto jm = gfJumpMs.load(); auto ms = GetTickCount64();
    // M10z-r6 (log 20261109-022301): the stop was never detected (the WS ended within 120 ms of the stick release), so
    // every hold that starts without a jump release while the hero is near the face (< 0.8 m) gets the push.
    { bool jumped = jm && ms >= jm && ms - jm < 600; float n0i[3] = {gfN0[0].load(), gfN0[1].load(), gfN0[2].load()};
      float di = (p[0] - gfP0[0].load()) * n0i[0] + (p[1] - gfP0[1].load()) * n0i[1] + (p[2] - gfP0[2].load()) * n0i[2];
      if (!gfL.launched && gfEntryNoHop.exchange(false)) { gfL.launched = true; gfL.fallIgnoreUntil = qpcSec(now) + 0.5; { float gh = -1.f; std::uint8_t gfl = 0xFF; if (gbAddr > 0x5F4) { msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &gfl, 1); }
        // M21cm diagnostic (log 20261209-053727 20:39:41-45, VERIFIED-RUNTIME): chained wraps round a thin body; the game ground
        // along the new face gravity at the hold decides whether a wall was there.
        msm2::writeLog("WS_GROUND_ENTRY event=hold_no_hop plane_d=%.3f fall_ignore_s=0.5 ground_h=%.3f air_flag=%u state=0x%llx", di, gh, unsigned(gfl), (unsigned long long)gHeroClassStateRva.load());
        // M21gz (run 20261211-153420 06:36:23.02-.05, VERIFIED-RUNTIME): after a walk re-pin onto a 27 deg bevel the game had the
        // hero on its ground (h 0.007, flag 0) but the hold plane lay 0.46 m in front of him; the correction, repeated in the
        // three position calls of that frame, pushed him 1.5 m off the wall (20 deg on the screen in one frame). A grounded
        // hero is on the real surface: the plane is moved to him.
        if (geTransferMs.load() && GetTickCount64() - geTransferMs.load() < 1000 && gfl == 0 && std::isfinite(gh) && std::fabs(gh) < 0.35f && std::isfinite(di) && std::fabs(di) > 0.05f && std::fabs(di) < 3.0f) {   // M21id: 0.15 -> 0.35 (h 0.239 at the billboard step: 1.48 m in one frame)   // M21gz-r1: 1.740 m at a set-back wall (run 20261211-160802 07:11:18.309)
          for (int i = 0; i < 3; ++i) { gfP0[i].store(p[i]); } gfStandoff.store(0.f);
          static std::atomic<unsigned> gzLogs{0}; if (gzLogs.fetch_add(1) < 40) msm2::writeLog("WS_GROUND_ENTRY event=plane_to_ground plane_d=%.3f ground_h=%.3f", di, gh); }
        // M21km-r11 (log 20261214-181016 09:19:50.98-51.75 UTC, VERIFIED-RUNTIME): after the no-LB fall transfer onto the
        // lamp building's side the re-pin plane lay 0.55 m off the game's ground (hold start plane_d 0.966, ground_h 1.513,
        // flag 2): after touching the plane the game swapped fall / JumpLand 7 times in 0.5 s until the landing settles
        // closed the gap. Right after an air transfer the hold plane now starts on the game's ground (0.1-0.8 m deeper).
        else if (airTransferMs.load() && GetTickCount64() - airTransferMs.load() < 1500 && gfl == 2 && std::isfinite(gh) && std::isfinite(di) && di > -0.1f && gh - di > 0.1f && gh - di < 0.8f) {
          const float sh = gh - di; for (int i = 0; i < 3; ++i) { gfP0[i].store(gfP0[i].load() - sh * n0i[i]); }
          static std::atomic<unsigned> atgLogs{0}; if (atgLogs.fetch_add(1) < 40) msm2::writeLog("WS_GROUND_ENTRY event=plane_to_game_ground shift=%.3f plane_d=%.3f ground_h=%.3f", sh, di, gh); }
        // M21cn (log 20261209-054959 20:52:16-20, VERIFIED-RUNTIME): chained LB wraps round a thin sign use the face transfer,
        // which never arms the M21bd no-wall settle. Holds after transfers 1-2 saw a wall (h 0.000 flag 1, h -0.015 flag 0);
        // after transfer 3 h was 9.582 with flag 2 (no wall), the hero hung there 1.2 s, the game fell and the next transfer
        // started inside that fall (5.2 m world drop in the 328 ms blend). Same rule as M21bd: no wall seen within 1 s of a
        // face transfer -> cancel like B.
        const std::uint64_t tms = geTransferMs.load(), nowMs = GetTickCount64();
        if (tms && nowMs - tms < 1000 && nowMs - geSettleStartMs.load() < 150 && geSettleUntilMs.load() && gpUntil.load() == 0 && ((gfl == 2 && gh > 0.03f && gh < 1.5f) || (gfl != 2 && gfl != 0xFF && std::fabs(gh) > 0.03f && std::fabs(gh) < 0.3f)) && std::fabs(n0i[1]) < 0.3f) {   // M21gp
          // M21hk (run 20261211-190311 10:05:03.07-.39, VERIFIED-RUNTIME): the pivot ended 0.146 m outside the wall with the game
          // already grounded (flag 0), so no glide ran; the hero swung 0.1 m across the wall normal in every frame for 0.3 s
          // (2.8 deg on the screen) between the game's ground and the hold plane. The glide now also takes that small gap.
          // M21gp-r1 (run 20261211-150317 06:04:58.33): the glide started at the game's desired position, 0.05 m inside the pivot's
          // last one (one 0.056 m step). It starts at the hero's current position now; the target plane is unchanged.
          const float* gs = mvA ? mvA : p; const float lead = (gs[0] - p[0]) * n0i[0] + (gs[1] - p[1]) * n0i[1] + (gs[2] - p[2]) * n0i[2];
          glideStart(gs, n0i, gh + (std::isfinite(lead) && std::fabs(lead) < 0.3f ? lead : 0.f)); }
        else if (tms && nowMs - tms < 1000 && geSettleStartMs.load() < tms && !gePivot.on.load() && gpUntil.load() == 0 && (!ggQpc.load() || ggN[0] * n0i[0] + ggN[1] * n0i[1] + ggN[2] * n0i[2] < 0.99f) && std::fabs(n0i[1]) < 0.3f && ((gfl == 2 && gh > 0.05f && gh < 1.0f) || (gfl != 2 && std::fabs(gh) < 0.15f))) {   // M21hc
          // M21hc-r1 (run 20261211-170237 08:04:07.894-08.06, VERIFIED-RUNTIME): after an inner corner the hero was on the wall
          // (h -0.032, flag 0) but not pinned for 0.16 s; he came off by 0.17 m and the landing pulled him back (0.30 m in one
          // frame). The glide also runs with a wall already at his feet and keeps him on it until the landing.
          // M21hc-r2 (run 20261211-171755 08:19:42.95, VERIFIED-RUNTIME): right after a pivot (0.36 s) the next face change got no
          // glide: the pivot's own settle time and its still running glide blocked it. Only a pivot of this transfer counts.
          const float* gs = mvA ? mvA : p; const float lead = (gs[0] - p[0]) * n0i[0] + (gs[1] - p[1]) * n0i[1] + (gs[2] - p[2]) * n0i[2];
          glideStart(gs, n0i, gh + (std::isfinite(lead) && std::fabs(lead) < 0.3f ? lead : 0.f)); ggCamQpc.store(ggQpc.load());
          static std::atomic<unsigned> hcLogs{0}; if (hcLogs.fetch_add(1) < 40) msm2::writeLog("WS_GROUND_ENTRY event=repin_glide ground_h=%.3f plane_d=%.3f lead=%.3f flag=%u", gh, di, lead, unsigned(gfl)); }
        // M21il (run 20261212-014155 16:50:29.065-.277, 1 kHz position samples, and 11 earlier logs, VERIFIED-RUNTIME): a walk onto a level underside starts the
        // hold with the hero 0.23-0.41 m off the face, game height about -0.1, flag 1. The fall onto the face was added three times per frame on top of the game's
        // own position, 0.13 m past the face, and the landing gave him back to the game 0.51 m away (5.1 deg on the screen). He glides to the face instead; the
        // distance is the measured one to the face (the game's height still belongs to the turn).
        else if (tms && nowMs - tms < 1000 && !gePivot.on.load() && gpUntil.load() == 0 && !ggQpc.load() && n0i[1] < -0.9f && gfl == 1 && std::isfinite(gh) && std::fabs(gh) < 0.25f && std::isfinite(di) && di > 0.05f && di < 0.6f) {
          const float* gs = mvA ? mvA : p; const float lead = (gs[0] - p[0]) * n0i[0] + (gs[1] - p[1]) * n0i[1] + (gs[2] - p[2]) * n0i[2];
          glideStart(gs, n0i, di + (std::isfinite(lead) && std::fabs(lead) < 0.3f ? lead : 0.f)); ggCamQpc.store(ggQpc.load());
          static std::atomic<unsigned> ilLogs{0}; if (ilLogs.fetch_add(1) < 40) msm2::writeLog("WS_GROUND_ENTRY event=underside_glide ground_h=%.3f plane_d=%.3f lead=%.3f", gh, di, lead); }
        // M21ic (run 20261211-212624 12:53:32.391-.552, 1 kHz position samples, VERIFIED-RUNTIME): after a walk onto a sloped or level face the
        // new hold counted as "not landed" for 0.16 s. Its 0.05 m stand-off and its own position stores replaced the game's ground smoothing
        // (the drawn hero is moved by at most 0.5 m/s onto the real surface): 0.21 m off the face in one frame, 2.4 deg on the screen. A hero
        // whom the game reports grounded in its walk or idle state is landed from the first frame on; no position is written for him.
        else if (const auto icState = gHeroClassStateRva.load(); tms && nowMs - tms < 1000 && !gePivot.on.load() && !ggQpc.load() && gfl == 0 && std::isfinite(gh) && std::fabs(gh) < 0.35f && std::isfinite(di) && std::fabs(di) < 3.0f && (icState == 0xB4519A0 || icState == 0xB4595E0)) {
          gfL.pinned = true; gfL.left = true; gfL.pinT = 0.f; gfL.vy = 0.f; for (float& c : gfL.vg) c = 0.f; gfL.pinPresses = wgiPresses.load(); gfL.fallGuard.resetMotion(); gfL.stop.landed(qpcSec(now));
          static std::atomic<unsigned> icLogs{0}; if (icLogs.fetch_add(1) < 60) msm2::writeLog("WS_GROUND_ENTRY event=walk_pin ground_h=%.3f plane_d=%.3f state=0x%llx", gh, di, (unsigned long long)icState); }
        // M21mb (log 20261216-073007 22:37:03.322-11.5 UTC): a ground entry out of the game's wall crawl above a ledge top held
        // the hero 0.764 m off the wall (game: airborne, its ground 0.764 m away along the face gravity, the same distance); the
        // fall was ignored for the entry's 0.5 s, the land check pinned him there and he hovered 0.76-0.82 m off the wall for
        // 8 s. With no transfer, a hero in the air whose game ground is the hold plane glides onto it.
        // M21mb-r1 (log 20261216-103511 01:42:26.902-36.046 UTC): entered from the game's wall crawl 0xB455650 the glide put the hero
        // on the plane, but the game never left that state (no fall, no landing of its own): W moved nothing for 9 s, stuck
        // cancel, re-entry, the same again every 3.5 s. Only a hero in the game's fall / jump / swing jump glides.
        if (const auto mbSt = gHeroClassStateRva.load(); (mbSt == 0xB44E0B0 || mbSt == 0xB44F0A0 || mbSt == 0xB45D6B0) && !(tms && nowMs - tms < 1000) && !gePivot.on.load() && gpUntil.load() == 0 && !ggQpc.load() && gfl == 2 && std::isfinite(gh) && std::isfinite(di) && di > 0.15f && di < 1.5f && std::fabs(gh - di) < 0.15f) {
          glideStart(p, n0i, di); ggCamQpc.store(ggQpc.load());
          static std::atomic<unsigned> mbLogs{0}; if (mbLogs.fetch_add(1) < 40) msm2::writeLog("WS_GROUND_ENTRY event=air_entry_glide ground_h=%.3f plane_d=%.3f", gh, di); }
        // M21ef (runs 20261209-232120 14:23:35.4 h 1.736 and 233447 14:37:01.579 h 1.515, VERIFIED-RUNTIME): an underside
        // wrap starts while the hero is still falling (vy -5.8), so the underside is 1.5-1.8 m away at the check; after the
        // way back the hero had risen to it (y 8.85 under the panel). For an underside target the limit is 3 m.
        const float wallMax = gfN0[1].load() < -0.9f ? 3.f : 1.5f;
        // M21et (run 20261210-115429 02:56:25.026, VERIFIED-RUNTIME): 330 ms after a walk re-pin onto the post chamfer the
        // check read h -0.059 flag 1 (the feet 6 cm into the surface: a wall right there) and cancelled like B as "no wall".
        // A slightly negative height is a wall at the feet.
        // M21mu (log 20261216-211459 12:33:07.657-.914 and 12:19:56.563-58.270 UTC, VERIFIED-RUNTIME): a jump pressed 51-80 ms
        // into a face transfer took the hero up before the hold started; at the 250 ms check his game ground was 1.91 m away
        // (the jump height over the new face, flag 2) and the transfer ended like B as `no wall`. In a jump/trick state
        // started by a press within 0.6 s, a wall within 6 m along the new gravity is the jumped-off face.
        const std::uint64_t jpKb = kbJumpMs.load(), jpPad = xgPress.load(), jpPress = jpKb > jpPad ? jpKb : jpPad; const auto jpSt = gHeroClassStateRva.load();
        const bool jumpedOff = jpPress && nowMs - jpPress < 600 && (jpSt == 0xB44F0A0 || jpSt == 0xB44C120) && gfl == 2 && std::isfinite(gh) && gh >= wallMax && gh < 6.f;
        if (jumpedOff && tms && nowMs - tms < 1000) { static std::atomic<unsigned> joLogs{0};
          if (joLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=transfer_jumped_off ground_h=%.3f press_age_ms=%llu state=0x%llx", gh, (unsigned long long)(nowMs - jpPress), (unsigned long long)jpSt); }
        const bool wallSeen = gfl == 0 || (std::isfinite(gh) && gh >= -0.5f && gh < wallMax) || jumpedOff;
        // M21do (log 20261209-152046 06:23:58.411-59.490, VERIFIED-RUNTIME): walking up-right (dir 0.715,0.699,0) the edge type
        // was guessed from the walk direction (top only above 0.7): side wrap -> no wall (h 17.888) -> cancel; the hero then
        // landed on the top 1.1 s later (y 34.30), so it was a top edge. A side ledge wrap whose walk direction rose more
        // than 0.3 now tries the top (world up, same request as a top ledge wrap) once instead of the cancel.
        if (tms && nowMs - tms < 1000 && nowMs - geSettleStartMs.load() < 150 && wallSeen && gpUntil.load() == 0 && gePivot.v > 1.f) carryStart(mvA ? mvA : p);   // M21gt
        gePivot.v = 0.f;
        if (tms && nowMs - tms < 1000 && gfl != 0xFF && !wallSeen) {
          static std::uint64_t topTryMs = 0; const float ey = gfEdgeDir[1].load();
          if (nowMs - geLedgeWrapMs.load() < 1500 && ey > 0.3f && ey <= 0.7f && nowMs - topTryMs > 3000 && !geTransfer.load() && !(geSbDoneMs.load() && nowMs - geSbDoneMs.load() < 1500)) { topTryMs = nowMs;
            for (int i = 0; i < 3; ++i) { geP[i].store(gfEdgeP[i].load()); geN[i].store(i == 1 ? 1.f : 0.f); }
            geWrapHold.store(true); geLedgeWrapMs.store(nowMs); geTransfer.store(true); geVetoUntilMs.store(nowMs + 1500); geReqSeq.fetch_add(1);
            msm2::writeLog("WS_FACE_EDGE_WRAP event=transfer_no_wall h=%.3f flag=%u since_transfer_ms=%llu action=top_retry dir_y=%.3f p=%.3f,%.3f,%.3f", gh, unsigned(gfl), (unsigned long long)(nowMs - tms), ey, gfEdgeP[0].load(), gfEdgeP[1].load(), gfEdgeP[2].load()); }
          // M21dx (run 20261209-201114 10:13:27.326-27.675, VERIFIED-RUNTIME): a M21dw downward_side wrap at the bottom of
          // the post face (diagonal-down sprint) found no wall (h 42.142) and was cancelled like B (street fall); before M21dw
          // that edge was skipped as downward and the hero stayed in WS. Such a wrap now goes back to the face it left
          // (same transfer request), and downward_side stays off for 3 s so the old downward rule applies there.
          else if (nowMs - geDsMs.load() < 1500 && nowMs - geDsBackMs.load() > 3000 && !geTransfer.load()) { geDsBackMs.store(nowMs);
            for (int i = 0; i < 3; ++i) { geP[i].store(geDsP[i].load()); geN[i].store(geDsN[i].load()); }
            geWrapHold.store(true); geLedgeWrapMs.store(nowMs); geTransfer.store(true); geVetoUntilMs.store(nowMs + 1500); geReqSeq.fetch_add(1);
            msm2::writeLog("WS_FACE_EDGE_WRAP event=transfer_no_wall h=%.3f flag=%u since_transfer_ms=%llu action=back_to_face n=%.3f,%.3f,%.3f", gh, unsigned(gfl), (unsigned long long)(nowMs - tms), geDsN[0].load(), geDsN[1].load(), geDsN[2].load()); }
          // M21dy (run 20261209-202436 10:26:49.761-50.206, VERIFIED-RUNTIME): at the post face bottom corner the way back
          // found no wall either (h 1.598) and was cancelled like B (world gravity, street landing). Before M21dw that spot
          // was a downward skip and the hero fell along the face gravity (run 183656 09:39:14.727), which the owner's must-have
          // keeps until a new WS or B. A failed way back now leaves that face-gravity fall instead of the B cancel.
          else if (nowMs - geDsBackMs.load() < 1500) { static std::atomic<unsigned> ffLogs{0};
            if (ffLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=transfer_no_wall h=%.3f flag=%u since_transfer_ms=%llu action=face_fall", gh, unsigned(gfl), (unsigned long long)(nowMs - tms)); }
          // M21fe (run 20261210-173720 08:47:55.691-57.398, VERIFIED-RUNTIME, owner: the hero ended inside the building): an LB
          // side ledge wrap at the vertical edge between the post chamfer (-0.707,0,0.707) and the post face (0,0,1), 45 deg,
          // took the square guess 0.707,0,0.707 (no face there): `transfer_no_wall h 7.723 flag 2` -> cancel like B; the
          // face gravity of the guess pulled the hero 1 m into the post and the world fall ended on the floor inside it. A
          // side ledge wrap with no wall now retries once onto the half turn (old normal + guess, here exactly 0,0,1)
          // through the hero position before any cancel.
          else if (nowMs - geLedgeWrapMs.load() < 1500 && std::fabs(ey) <= 0.3f && !geTransfer.load() && [&] {
                     static std::uint64_t halfTryMs = 0; if (nowMs - halfTryMs < 3000) return false;
                     float o[3] = {geFromN[0].load(), geFromN[1].load(), geFromN[2].load()}, g[3] = {gfN0[0].load(), gfN0[1].load(), gfN0[2].load()}, h2[3];
                     for (int i = 0; i < 3; ++i) { h2[i] = o[i] + g[i]; } const float hl = std::hypot(h2[0], h2[1], h2[2]);
                     if (!(hl > 0.5f) || std::fabs(h2[1] / hl) >= 0.3f) { return false; } for (float& c : h2) { c /= hl; }
                     if (!(o[0] * h2[0] + o[1] * h2[1] + o[2] * h2[2] < 0.985f)) return false;   // under 10 deg: no half turn to try
                     halfTryMs = nowMs; for (int i = 0; i < 3; ++i) { geRealFromN[i].store(o[i]); geRealFromP[i].store(geFromP[i].load()); } geHalfKeepFrom.store(true);   // M21ks
                     for (int i = 0; i < 3; ++i) { geP[i].store(p[i]); geN[i].store(h2[i]); }
                     geWrapHold.store(true); geLedgeWrapMs.store(nowMs); geTransfer.store(true); geVetoUntilMs.store(nowMs + 1500); geReqSeq.fetch_add(1);
                     msm2::writeLog("WS_FACE_EDGE_WRAP event=transfer_no_wall h=%.3f flag=%u since_transfer_ms=%llu action=half_retry n=%.3f,%.3f,%.3f from=%.3f,%.3f,%.3f", gh, unsigned(gfl), (unsigned long long)(nowMs - tms), h2[0], h2[1], h2[2], o[0], o[1], o[2]);
                     return true; }()) {}
          // M21gf (run 20261211-084008 23:39:40.427-.837, VERIFIED-RUNTIME): falling off the cornice bevel (-0.629,-0.456,0.629)
          // the walk re-pin took the cornice wall -0.707,0,0.707 at y 11.1, just under its bottom edge; 328 ms later there
          // was no wall (h 4.165) and WS was cancelled like B. Before the cancel the M21en way back to the face the shallow
          // transfer came from (within 1 m of it, 2.5 m of the transfer point, once per 10 s) is tried.
          // M21gi (run 20261211-092600 00:31:34.759-35.557, VERIFIED-RUNTIME): after top_from_side the up blend found no top
          // (ground 11.554, vy -7.98: the hero fell 2 m in the blend) and the set-back transfer started 2.6 m off the
          // billboard chamfer face, below its bottom: no wall (h 7.997), cancel like B. A no-wall within 1.5 s of a set-back
          // transfer now goes once onto the face the hero walked on (edge point, old normal) and holds that edge (no-top
          // memory), as the M21fy way back.
          else if (geSbDoneMs.load() && nowMs - geSbDoneMs.load() < 1500) { geSbDoneMs.store(0);
            for (int i = 0; i < 3; ++i) { geP[i].store(geSbOldP[i].load()); geN[i].store(geSbOldN[i].load()); geNoTopP[i].store(geSbOldP[i].load()); }
            geNoTopMs.store(nowMs); gfNoTakeoff.store(true);
            geWrapHold.store(true); geLedgeWrapMs.store(nowMs); geTransfer.store(true); geVetoUntilMs.store(nowMs + 1500); geReqSeq.fetch_add(1);
            msm2::writeLog("WS_FACE_EDGE_WRAP event=transfer_no_wall h=%.3f flag=%u since_transfer_ms=%llu action=set_back_undo n=%.3f,%.3f,%.3f", gh, unsigned(gfl), (unsigned long long)(nowMs - tms), geSbOldN[0].load(), geSbOldN[1].load(), geSbOldN[2].load()); }
          // M21hj (run 20261211-190528 10:09:23.364-.658, VERIFIED-RUNTIME): walking up a leaning wall without LB the re-pin took its
          // 20 deg steeper top strip, the hero walked past its end during the blend and WS was cancelled like B. The M21gf way back
          // has never fired in any log: at the first frame of a hold the pinned flag is not set yet. It no longer needs that flag
          // here; with the stick held the hero has walked off the face and falls along the face gravity instead (M21dy rule).
          else if (nowMs - geLedgeWrapMs.load() >= 1500 && walkedJustNow()) { static std::atomic<unsigned> hjLogs{0}; geWalkedOffTr.store(tms);
            if (hjLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=transfer_no_wall h=%.3f flag=%u since_transfer_ms=%llu action=walk_off_face_fall", gh, unsigned(gfl), (unsigned long long)(nowMs - tms)); }
          else if (faceWayBack(p, nowMs, 1500, false)) {
            msm2::writeLog("WS_FACE_EDGE_WRAP event=transfer_no_wall h=%.3f flag=%u since_transfer_ms=%llu action=way_back n=%.3f,%.3f,%.3f", gh, unsigned(gfl), (unsigned long long)(nowMs - tms), geFromN[0].load(), geFromN[1].load(), geFromN[2].load()); }
          // M21nd (log 20261217-060146 21:12:19.459-.890 UTC, VERIFIED-RUNTIME): after a face jump the hero walked off the side edge
          // of a wall (n -1,0,0); the auto edge wrap onto the side (0,0,1) found no wall (something 3.3 m away along its gravity)
          // and every fallback above declined (90 deg turn, stick released), so WS ended like B. Owner must-have 2: the changed
          // gravity stays in the air until a new WS or B. With a finite game ground along the new gravity (< 500 m) the hold
          // now goes on and the hero falls along it (as walk_off_face_fall, M21dy). No ground at all still cancels like B.
          else if (gfl == 2 && std::isfinite(gh) && gh < 500.f) { static std::atomic<unsigned> kfLogs{0}; geWalkedOffTr.store(tms);
            if (kfLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=transfer_no_wall h=%.3f flag=%u since_transfer_ms=%llu action=face_fall_kept", gh, unsigned(gfl), (unsigned long long)(nowMs - tms)); }
          else { wgiBTaps.fetch_add(1);
            msm2::writeLog("WS_FACE_EDGE_WRAP event=transfer_no_wall h=%.3f flag=%u since_transfer_ms=%llu action=cancel_like_b", gh, unsigned(gfl), (unsigned long long)(nowMs - tms)); } } } }
      if (!gfL.launched && !jumped && di < 0.8f && gfL.hopArc.solve(di)) {
        gfL.launched=true;gfL.stop.start();gfL.stopHop=true;stopHopRun.store(true);gfL.stopHopTakeoff=qpcSec(now);gfL.stopEpisode.begin(qpcSec(now)-double(ms>=lastWsMs.load() ? ms-lastWsMs.load():0)/1000.0,wgiPresses.load());++gfL.stopTraceId;stopTraceStarted.store(true);gfL.stopTrace={};
        gfL.pinned=true;gfL.faceAir=true;gfL.faceAirT=0.f;gfL.pinPresses=wgiPresses.load();
        float speed=launchStopHop(gfL.hopArc,n0i,gfL.vg,gfL.airVel,gfL.dash);
        float carry[3]{};bool carryValid=stopEndSnapshot.transform==tr&&stopEndSnapshot.carryValid;
        if(carryValid)std::memcpy(carry,stopEndSnapshot.velocity,12);
        float planeSpeed=gfL.stopDecel.begin(carry);
        gfL.zipSeen=gfZipReq.load();gfStopMs.store(0);gfFaceLandingTime.store(0);gfFaceTakeoffTime.store(qpcSec(now));gfFaceAirNow.store(true);gfAir.store(true);
        float facingDirection[3]{};
        if(stopEndSnapshot.transform==tr&&stopEndSnapshot.forwardValid){std::memcpy(facingDirection,stopEndSnapshot.forward,12);airFacingBegin(facingDirection,n0i);
          if(airFacingRun.load()){gfL.stopRotation.begin(gfL.airFacing.forward,gfL.airFacing.up);stopMaxUp.store(0);stopMaxFwd.store(0);stopExtended.store(0);stopFacingRun.store(true);}}
        msm2::writeLog("WS_GRAVITY_FORCE_STOP_HOP event=takeoff apex_m=0.8 airtime_s=0 launch_v=%.3f d0=%.3f v=%.3f g_hop=%.3f v_plane0=%.3f carry_valid=%u",speed,gfL.hopArc.d0,gfL.hopArc.v,gfL.hopArc.gravity,planeSpeed,unsigned(carryValid));
      } }
    if (!gfL.launched && jm && ms >= jm && ms - jm < 600) { gfL.launched = true; float h = gfJumpH.load(), v = std::sqrt(2.f * kGfG * h);
      for (int i = 0; i < 3; ++i) gfL.vg[i] = gfN0[i].load() * v;
      msm2::writeLog("WS_GRAVITY_FORCE_LAUNCH height_m=%.1f speed=%.1f since_release_ms=%llu", h, v, (unsigned long long)(ms - jm)); }
    return; }
  // M14: 2.0-2.2ms-separated later calls remain in one frame; dt spans its first calls.
  bool newFrame=gfL.frameClock.step(qpcSec(now),mvB!=nullptr);
  gfMaxIntraMs.store(gfL.frameClock.maxIntra*1000.0,std::memory_order_relaxed);
  gfMinFrameMs.store(gfL.frameClock.minDt*1000.0,std::memory_order_relaxed);
  float dt=float(gfL.frameClock.dt);
  if (newFrame) gfL.stopPushFrame = gfL.pushT > 0.f;
  if (newFrame) gfL.fallGuard.begin(dt, gfL.pinned && !gfL.faceAir && gfMoveMag() > 0.25f);
  if(mvA&&mvB&&faceFacingNativeTransform==tr&&faceFallContact(mvA,p,mvB,now))return;
  if (!newFrame) {
    if (mvB && mvA && gfL.pinned && !gfL.faceAir) {
      // M21ke (20261213-094728 00:50:38 and 00:52:02 UTC, VERIFIED-RUNTIME):
      // subsequent movement calls undid 5.15 and 4.28 m of downward glide.
      // Match the native flight path on the first call, including after a turn.
      const int owner = nativeMoveNow.load(std::memory_order_relaxed);
      const bool flying = ws::swing::sameFlight(owner, nativeMoveKind(gHeroClassStateRva.load()),
                                                sbBlendQpc.load() != 0);
      mvB[1] = flying ? p[1] : faceGuardY(mvA,p);
      faceMoveSample(mvA, p, mvB, "same"); }
    else if (mvB && mvA && (gfL.faceAir || gfL.walkoff.active)) { for (int i = 0; i < 3; ++i) mvB[i] = mvA[i]; }   // M10z-r18: our model owns the face jump
    else if (mvB) for (int i = 0; i < 3; ++i) mvB[i] = p[i] + gfL.lastCorr[i];
    if (mvB) {
      float plane[3] = {gfP0[0].load(),gfP0[1].load(),gfP0[2].load()}, n[3] = {gfN0[0].load(),gfN0[1].load(),gfN0[2].load()};
      if(gfL.stopPushFrame) clampStopPush(mvB, plane, n);
      if(!gfL.walkoff.active)gfL.stop.limit(mvB,plane,n,gfL.pinned,gfL.faceAir,gfL.stopPushFrame,qpcSec(now));
    }
    if (mvB) gfL.walkFrame.applied(p,mvB,gfL.pinned && !gfL.faceAir);
    return; }
  // One sample per completed frame; include all game calls and remove our own corrections.
  float walkN[3]={gfN0[0].load(),gfN0[1].load(),gfN0[2].load()};
  gfL.walkFrame.advance(qpcSec(now),mvA ? mvA : p,gfL.pinned && !gfL.faceAir,wgiLx.load(),wgiLy.load(),walkN,gfL.walk,faceFacingNativeTransform==tr&&mvA&&mvB);
  if(faceFacingNativeTransform==tr||(gfL.standProbe.active&&qpcSec(now)-gfL.standProbe.start>=1.0&&!gmActive())){
    int suspect=gfL.standProbe.sample(qpcSec(now),faceFacingNativeTransform==tr&&gfL.walkFrame.gameValid,std::hypot(wgiLx.load(),wgiLy.load())<0.2f,gfL.pinned&&!gfL.faceAir,std::hypot(gfL.walkFrame.gameStep[0],gfL.walkFrame.gameStep[1],gfL.walkFrame.gameStep[2]));
    if(suspect>=0)msm2::writeLog("WS_GRAVITY_FORCE_STOP_HOP event=post_landing apex_m=0.8 crawl_suspect=%s neutral_window_s=%.3f native_samples=%u metric=raw_game_step threshold_m=0.00001",suspect==2 ? "unknown" : suspect==1 ? "1":"0",qpcSec(now)-gfL.standProbe.start,gfL.standProbe.samples);
  }
  gfL.takeoffHistory.track(gfL.walk);
  if(gfL.walk.hasWalk && gfL.walk.lastWalk==qpcSec(now)) {
    bool steadyPair=gfL.takeoffHistory.remember(gfL.walk);gfL.frameDt=dt;cameraMapObserve(steadyPair,walkN,qpcSec(now));
    float speed=std::sqrt(gfL.walk.velocity[0]*gfL.walk.velocity[0]+gfL.walk.velocity[1]*gfL.walk.velocity[1]+gfL.walk.velocity[2]*gfL.walk.velocity[2]);
    for(int i=0;i<3;++i) { gfL.moveVel[i]=gfL.walk.velocity[i]; gfL.moveDir[i]=gfL.walk.velocity[i]/speed; }
    gfL.moveDirT=0.f;
    gfFacingWalkSeq.fetch_add(1,std::memory_order_acq_rel);
    for(int i=0;i<3;++i)gfFacingWalk[i].store(gfL.moveDir[i],std::memory_order_relaxed);
    gfFacingWalkGen.store(gfL.gen);gfFacingWalkSeq.fetch_add(1,std::memory_order_release);
  } else gfL.moveDirT+=dt;
  gfL.last = now; gfL.t += dt;
  if (mvA) std::memcpy(gfL.pLast, mvA, 12);   // mover: the step is desired - current
  ++gfL.frames;   // M10z: no cap (the face stays the ground)
  float n0[3] = {gfN0[0].load(), gfN0[1].load(), gfN0[2].load()}, p0[3] = {gfP0[0].load(), gfP0[1].load(), gfP0[2].load()};
  if(gfL.facing.sample(qpcSec(now),mvA ? mvA : p,n0))faceFacingLog("takeoff_plus_0.1");
  float u[3]; for (int i = 0; i < 3; ++i) { std::uint32_t b = sgSubBits[i].load(std::memory_order_relaxed); std::memcpy(&u[i], &b, 4); }
  bool stopBlocked=gfL.stopReleaseBlocked=gfL.stopEpisode.block(qpcSec(now),std::hypot(wgiLx.load(),wgiLy.load()),wgiPresses.load());
  if(gfL.stopEpisode.report(qpcSec(now)))msm2::writeLog("WS_STOP_TRACE event=release_blocked blocked_frames=%u",gfL.stopEpisode.blocked);
  { bool wasDown=gfL.locoDown.active;
    bool locoDown=gfL.locoDown.update(gfL.pinned&&!gfL.faceAir&&!gfL.stopHop&&!gfL.stopPushFrame&&!gfL.walkoff.active,gfL.walkFrame.gameValid,gfMoveMag(),gfL.walkFrame.gameStep,dt,u,qpcSec(now));
    gfLocoDownNow.store(locoDown,std::memory_order_relaxed);
    if(locoDown)gfLocoDownFrames.fetch_add(1,std::memory_order_relaxed);
    if(locoDown!=wasDown&&gfLocoDownLogs.fetch_add(1)<60)
      msm2::writeLog("WS_FACE_LOCOMOTION_DOWN event=%s speed=%.3f dir_cos=%.3f stick=%.2f limit=%.1f",locoDown ? "start":"end",gfL.locoDown.lastSpeed,gfL.locoDown.lastCos,gfL.locoDown.lastStick,FaceLocomotionDown::kLimit); }
  // M21da (owner report "many falls through the floor" 2026-12-09; logs 20261209-100555 01:41:19.8 ground 0.39 m and
  // 01:41:43.4 ground 1.17 m, 20261209-111818 02:20:36.45 ground 0.23 m): the walk-off fired ~0.17 s after the game lost
  // ground although a surface was right under the hero along the face gravity, before the walk re-pin (150 ms stable
  // probe) could follow it. While the game's ground (air flag 2) is < 0.75 m away the walk-off waits, at most 1 s.
  bool nearGroundWait=false;
  { static std::uint64_t ngSince=0; static std::atomic<unsigned> ngLogs{0}; std::uint8_t fl=0xFF; float gh=-1.f; const std::uint64_t ngMs=GetTickCount64();
    if(gbAddr>0x5F4){msm2::readMemory(gbAddr-0x5F4+0x45C,&fl,1);msm2::readMemory(gbAddr-0x5F4+0x440,&gh,4);}
    const bool ngNear=fl==2&&std::isfinite(gh)&&gh>0.f&&gh<0.75f&&gfL.pinned&&!gfL.faceAir;
    if(!ngNear)ngSince=0;else{if(!ngSince){ngSince=ngMs;if(ngLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_FALL event=near_ground_wait ground_h=%.3f",gh);}nearGroundWait=ngMs-ngSince<1000;}
    // M21ew-r2 (run 20261210-134917 04:52:55.6-04:53:04.4, VERIFIED-RUNTIME): standing on the cornice underside (ny -0.457)
    // with its fall refused (M21ew) the game kept moving the hero world-down 0.21 m per frame (FALL_UNDO speed_over_9, flag
    // 1, ground_h -0.29) and after 9 s the walk-off fired (world-down window acceleration). On a downward-facing face with
    // the game's ground near (flag 0/1, |h| < 0.6 m) the walk-off waits (no time limit); a real edge has no ground near.
    { static std::atomic<unsigned> ohLogs{0}; static bool ohWas=false;
      const bool oh=gfL.pinned&&!gfL.faceAir&&n0[1]< -0.2f&&fl<=1&&std::isfinite(gh)&&std::fabs(gh)<0.6f;
      if(oh&&!ohWas&&ohLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_OVERHANG event=walkoff_wait ground_h=%.3f flag=%u",gh,unsigned(fl));
      ohWas=oh;if(oh)nearGroundWait=true; }
    // M21gr (run 20261211-105621 02:05:11-12, VERIFIED-RUNTIME): at the corner held by M21gd (`top_side_far`) the walk-off
    // fired 0.4 s later (armed source=walk, dir.y 0.710) and started the world-up try M21gd avoids: no top, no wall, WS
    // cancelled, street fall. With LB held the walk-off waits within 2 m of such a corner for 1.5 s after its last hold.
    { const float* sp=mvA ? mvA : p; static bool sfWas=false; static std::atomic<unsigned> sfwLogs{0};
      const bool sf=wrapWanted()&&gfL.pinned&&geSideFarMs.load()&&ngMs-geSideFarMs.load()<1500&&std::hypot(sp[0]-geSideFarP[0].load(),sp[1]-geSideFarP[1].load(),sp[2]-geSideFarP[2].load())<2.f;
      if(sf&&!sfWas&&sfwLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_EDGE_WRAP event=walkoff_wait reason=top_side_far");
      sfWas=sf;if(sf)nearGroundWait=true; } }
  // M21ia
  // M21iq-r2: a glide leaves the plane at once (log 20261212-041716: end and start again 0.12 s later)
  const int nmKind=(gfL.pinned||gfL.walkoff.active||(nativeMove.kind&&nativeMoveKind(gHeroClassStateRva.load())==nativeMove.kind))&&!sbBlendQpc.load() ? nativeMoveKind(gHeroClassStateRva.load()) : 0; bool nmLand=false, nmRelease=false;
  { const float* np=mvA ? mvA : p; const double nt=qpcSec(now); NativeMove& nm=nativeMove;
    if(nmKind&&nm.kind!=nmKind){ nm={};nm.kind=nmKind;nm.start=nm.t=nt;std::memcpy(nm.from,np,12);std::memcpy(nm.last,np,12);nmLand=gfL.walkoff.active;
      if(gfL.faceAir){airFacingEnd("native_move");gfL.faceAir=false;gfL.faceJumpT=-1.f;for(int i=0;i<3;++i)gfL.vg[i]=gfL.dash[i]=0;}
      gfL.landHold=false;gfL.landCarryOn=false;gfL.stop.active=false;
      if(nativeMoveLogs.fetch_add(1)<200)msm2::writeLog("WS_FACE_NATIVE_MOVE event=start kind=%s state=0x%llx walkoff=%u p=%.3f,%.3f,%.3f n=%.3f,%.3f,%.3f",nativeMoveName(nmKind),(unsigned long long)gHeroClassStateRva.load(),unsigned(gfL.walkoff.active),np[0],np[1],np[2],n0[0],n0[1],n0[2]); }
    // M21kd (20261213-093132 00:34:06.501-.516 UTC, VERIFIED-RUNTIME):
    // measured and native lateral speeds were zero at exit, then -3.6 m/s
    // in the carry. Keep measured motion so collisions still limit release.
    if (nm.kind) {
      const double dts = nt - nm.t;
      const bool swingJumpExit = nm.kind == 2 && !nmKind && gHeroClassStateRva.load() == 0xB45D6B0;
      if (ws::swing::sampleMotion(dts, swingJumpExit, nm.sampled, np, nm.last, nm.vel))
        nm.sampled = true;
      if (dts > 0.004) { nm.t=nt; std::memcpy(nm.last,np,12); }
    }
    // M21jj (log 20261212-092919 00:32:43.46-47.50, VERIFIED-RUNTIME): a swing that began in the pinned hold, with its plane moved out to the hero at the end
    // of the swing before, hung for 4 s: the hold kept him on or above that plane every frame and stepped the plane out after him, so the game's swing
    // could not fall (game v.y about -0.3 m/s; 7 m/s in a swing from a jump). During a swing or glide the hold's plane is kept on the real face, at the
    // game's ground height below the hero.
    if(nmKind>=2&&gbAddr>0x5F4){ float gh=-1.f; const float nn=n0[0]*n0[0]+n0[1]*n0[1]+n0[2]*n0[2];
      if(msm2::readMemory(gbAddr-0x5F4+0x440,&gh,4)&&std::isfinite(gh)&&gh>=0.f&&gh<60.f&&nn>0.8f&&nn<1.2f)for(int i=0;i<3;++i){p0[i]=np[i]-gh*n0[i];gfP0[i].store(p0[i]);} }
    if(nmKind){ nearGroundWait=true;gfL.fallIgnoreUntil=std::max(gfL.fallIgnoreUntil,nt+(nmKind==1 ? 0.25 : 0.0));gfL.fallGuard.resetMotion();gfL.pinPresses=wgiPresses.load(std::memory_order_relaxed);
      if(nt-nm.logT>0.1&&nativeMoveLogs.fetch_add(1)<200){nm.logT=nt;msm2::writeLog("WS_FACE_NATIVE_MOVE event=sample t=%.2f p=%.3f,%.3f,%.3f v=%.2f,%.2f,%.2f v_n=%.2f",nt-nm.start,np[0],np[1],np[2],nm.vel[0],nm.vel[1],nm.vel[2],nm.vel[0]*n0[0]+nm.vel[1]*n0[1]+nm.vel[2]*n0[2]);} }
    else if(nm.kind){ std::uint8_t nf=0xFF;float ng=-1.f;if(gbAddr>0x5F4){msm2::readMemory(gbAddr-0x5F4+0x45C,&nf,1);msm2::readMemory(gbAddr-0x5F4+0x440,&ng,4);}
      if(gfL.pinned)for(int i=0;i<3;++i){p0[i]=np[i];gfP0[i].store(p0[i]);}
      // M21kl (owner Freeze.mp4; log 20261214-082823 23:32:07.414-11.246, VERIFIED-RUNTIME): a face swing ran round a
      // building corner into the next wall (121 deg off the face) and stopped there 22.98 m off the swing's face. At its end
      // the hold was not pinned, so it gave no release; the hold's plane had followed the hero (game ground height 0 against
      // that wall), so the landing check pinned him in the air on the old gravity, running into the wall for 3 s until the
      // stuck cancel. A swing that ends more than 2 m off its face is a release flight (along the face gravity) whatever the
      // pin and the game's air flag say.
      const float realD=nm.kind==2 ? swingDist() : -1.f; const bool farSwing=nm.kind==2&&nf==2&&std::isfinite(realD)&&realD>2.f;   // M21kl-r2: only while the game is in the air (a swing that lands on a roof stays a landing)
      nmRelease=nm.kind>=2&&((gfL.pinned&&nf==2)||farSwing);   // out of a swing the hero flies on with the swing's speed and falls toward the face
      if(nativeEndLogs.fetch_add(1)<400)msm2::writeLog("WS_FACE_NATIVE_MOVE event=end kind=%s state=0x%llx t=%.2f moved=%.2f flag=%u ground_h=%.3f v=%.2f,%.2f,%.2f release=%u pinned=%u face_d=%.2f",nativeMoveName(nm.kind),(unsigned long long)gHeroClassStateRva.load(),nt-nm.start,std::hypot(np[0]-nm.from[0],np[1]-nm.from[1],np[2]-nm.from[2]),unsigned(nf),ng,nm.vel[0],nm.vel[1],nm.vel[2],unsigned(nmRelease),unsigned(gfL.pinned),realD);
      if (nmRelease) gfL.walkoff.fromSwing = nm.kind == 2;
      nm.kind=0; }
    nativeMoveNow.store(nmKind,std::memory_order_relaxed); }
  // M21nh (log 20261217-084806 23:59:22.584-26.481 UTC, VERIFIED-RUNTIME): at a window opening on a wall (face ground 14 m)
  // each face fall was held at 0.1 m by the contact probe for its first 0.2 s, the game moved nothing world-down (the hero
  // rested on the sill), and the quiet landing ended the fall at 0.2 s (`game_fall_ended`); seven cycles crept 0.7 m and
  // the contact-abort repeat ended WS like B. The quiet landing now waits while the game's face ground is > 1.5 m away.
  { float wgh=-1.f; std::uint8_t wfl=0; gfL.walkoff.farGround=gfL.walkoff.active&&gbAddr>0x5F4&&msm2::readMemory(gbAddr-0x5F4+0x440,&wgh,4)&&msm2::readMemory(gbAddr-0x5F4+0x45C,&wfl,1)&&wfl==2&&std::isfinite(wgh)&&wgh>1.5f; }
  int walkoffEvent=gfL.walkoff.step(!nearGroundWait&&!gfL.locoDown.active&&!stopBlocked&&ws::drive::wsFaceWalkoff.load()&&gfL.pinned&&!gfL.faceAir&&!gfL.stopHop&&!gfL.stopPushFrame&&!sbBlendQpc.load()&&qpcSec(now)>=gfL.fallIgnoreUntil,
    gfL.walkFrame.gameValid,gfMoveMag(),gfL.walkFrame.gameStep,dt,u,facePlaneDistance(mvA ? mvA : p,p0,n0),qpcSec(now));
  // M21kn: the game entered its fall while pinned with no ground under the hero: start the face fall now, carrying the
  // last in-plane game step (at most 12 m/s) instead of waiting ~0.7 s for the locomotion-down limit and the window.
  // M21mp diagnostic (log 20261216-203959 11:43:38.946-40.001 UTC): after a face jump that landed with no wall the game fell with
  // no ground (mark set) but no release_now came for 1.06 s. Log once per mark which condition held it back.
  { const std::uint64_t ngd=gfNoGroundFallMs.load(),tmd=GetTickCount64(); static std::uint64_t loggedMark=0;
    if(ngd&&ngd!=loggedMark&&tmd-ngd>=300&&gHeroClassStateRva.load()==0xB44E0B0&&!gfL.walkoff.active){ loggedMark=ngd; static std::atomic<unsigned> hbLogs{0};
      if(hbLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_FALL event=release_held since_ms=%llu walkoff_event=%d walkoff_active=%u pinned=%u face_air=%u stop_hop=%u blend=%u transfer=%u pivot=%u fall_ignore_left=%.3f",
        (unsigned long long)(tmd-ngd),walkoffEvent,unsigned(gfL.walkoff.active),unsigned(gfL.pinned),unsigned(gfL.faceAir),unsigned(gfL.stopHop),unsigned(sbBlendQpc.load()!=0),unsigned(geTransfer.load()),unsigned(gePivot.on.load()),gfL.fallIgnoreUntil-qpcSec(now)); } }
  bool nwRelease=false;   // M21np
  if(walkoffEvent==0&&!gfL.airHandoffOn&&!gfL.walkoff.active&&gfL.pinned&&!gfL.faceAir&&!gfL.stopHop&&!sbBlendQpc.load()&&!geTransfer.load()&&!gePivot.on.load()&&ws::drive::wsFaceWalkoff.load()&&(qpcSec(now)>=gfL.fallIgnoreUntil||(geWalkedOffTr.load()&&geWalkedOffTr.load()==geTransferMs.load()))){
    // M21kn-r1 (log 20261214-235445 15:02:50.260-.962 UTC, VERIFIED-RUNTIME): after a walk re-pin onto the lamp chamfer the
    // hero walked off its side at once (transfer_no_wall action=walk_off_face_fall); the game fell with no ground at .427
    // but the 0.5 s fall-ignore of the new hold hid it until the flag was stale, and the face fall began 0.53 s later. A
    // walk-off the MOD itself saw for this transfer does not wait for the fall-ignore.
    const std::uint64_t ngMs=gfNoGroundFallMs.load(),tm=GetTickCount64();
    // M21mp: the mark stays while the game is still in that fall (up to 1.5 s), so a fall that begins inside the 0.5 s
    // fall-ignore of a new hold (21:24:34.687, 156 ms after the hold start) starts when the fall-ignore ends, not 0.4 s later.
    // M21np (25 logs of 2026-12-17/26, log 20261226-150501 06:22:29.149-30.370 UTC, VERIFIED-RUNTIME): after a transfer that found no
    // wall (face_fall_kept, 17 cases) the hero stood in the air for 0.71 s (median, up to 4.3 s): this release also waited for the
    // game's own fall. The MOD knows there is no wall, so the face fall starts at once unless the game is in a jump; the wrap
    // that just failed is not armed again by it.
    { static std::uint64_t nwDone=0; const std::uint64_t wt=geWalkedOffTr.load(); const auto wst=gHeroClassStateRva.load(); float wh=-1.f; std::uint8_t wf=0;
      if(wt&&wt!=nwDone&&wt==geTransferMs.load()&&wst!=0xB44F0A0&&wst!=0xB44F4C0&&gbAddr>0x5F4&&msm2::readMemory(gbAddr-0x5F4+0x440,&wh,4)&&msm2::readMemory(gbAddr-0x5F4+0x45C,&wf,1)&&wf==2&&std::isfinite(wh)&&wh>0.75f){ nwDone=wt; nwRelease=true; } }
    if(nwRelease||(ngMs&&tm-ngMs<1500&&gHeroClassStateRva.load()==0xB44E0B0)){ gfNoGroundFallMs.store(0);
      float tv[3]{}; const float* st=gfL.walkFrame.gameStep; const bool okStep=gfL.walkFrame.gameValid&&dt>=0.005f&&dt<=0.1f&&std::isfinite(st[0]+st[1]+st[2]);
      if(okStep){const float sn=st[0]*u[0]+st[1]*u[1]+st[2]*u[2];for(int i=0;i<3;++i){tv[i]=(st[i]-sn*u[i])/dt;}}
      const float tl=std::hypot(tv[0],tv[1],tv[2]),k=tl>12.f ? 12.f/tl : 1.f;
      gfL.walkoff.historyReset();gfL.walkoff.active=true;gfL.walkoff.flight=false;gfL.walkoff.frames=0;gfL.walkoff.elapsed=0;
      for(int i=0;i<3;++i){gfL.walkoff.carry[i]=tv[i]*k;} walkoffEvent=1;
      static std::atomic<unsigned> ngLogs{0};
      if(ngLogs.fetch_add(1)<60)msm2::writeLog("WS_FACE_FALL event=release_now reason=%s since_ms=%llu carry=%.2f step_ok=%u",nwRelease ? "transfer_no_wall":"game_fall_no_ground",(unsigned long long)(nwRelease ? tm-geTransferMs.load() : tm-ngMs),tl*k,unsigned(okStep)); } }
  // M21jq (log 20261213-021917 17:25:26.840-.867 UTC, VERIFIED-RUNTIME):
  // swing 2 took over 4.09 m above the face. Treating that as a landing moved
  // the plane to the hero for one frame. Keep the measured plane and hand off
  // movement to the native swing. Its eventual release still requires pinned.
  // M21jt (log 20261213-031537 18:22:20.244 UTC, VERIFIED-RUNTIME):
  // WingsuitGlide started during an edge fall. The landing path moved the
  // plane to the airborne hero. Both air moves take over without landing.
  // M21ki: a face-fall contact landing with no support flies on.
  // M21ki-r3: decided before the native-move chain below; inside it the
  // `else if` branches (swing release, refly) became unreachable.
  bool reflyNow=false,reflyStarted=false;
  if(!nmLand&&!nmRelease&&nmKind==0){ std::uint8_t rf=0xFF; float rh=-1.f; const float* rp=mvA ? mvA : p;
    if(gbAddr>0x5F4){msm2::readMemory(gbAddr-0x5F4+0x45C,&rf,1);msm2::readMemory(gbAddr-0x5F4+0x440,&rh,4);}
    const std::uint64_t sideMs=GetTickCount64(),sideAt=gfProbeSideMs.load(),standAt=gfProbeStandMs.load();
    const bool sideOnly=sideAt&&sideMs-sideAt<100&&(!standAt||sideMs-standAt>250);   // M21ki-r1
    reflyNow=walkoffEvent==0&&gfL.refly.step(qpcSec(now),gfL.pinned&&!gfL.faceAir&&!gfL.walkoff.active&&!gfL.stopHop,rf,rh,rp,sideOnly,std::hypot(wgiLx.load(),wgiLy.load())>=0.3f);
    { // M21ki-r9 diagnostic (log 20261214-062709 21:29:36.257-40.458 UTC): a side-majority landing never reflew.
      static std::uint64_t rdMs=0; static std::atomic<unsigned> rdLogs{0}; const double rt=qpcSec(now);
      if(!reflyNow&&rt-gfL.refly.landT<=3.0&&rt>=gfL.refly.landT&&sideMs-rdMs>=100&&rdLogs.fetch_add(1)<80){ rdMs=sideMs;
        const float mv=std::hypot(rp[0]-gfL.refly.landP[0],rp[1]-gfL.refly.landP[1],rp[2]-gfL.refly.landP[2]);
        msm2::writeLog("WS_FACE_FALL event=refly_wait t=%.3f pinned=%u face_air=%u walkoff=%u stop_hop=%u ev=%d side_age=%lld stand_age=%lld side_only=%u flag=%u ground_h=%.3f far_since=%.3f moved=%.3f count=%u",
          rt-gfL.refly.landT,unsigned(gfL.pinned),unsigned(gfL.faceAir),unsigned(gfL.walkoff.active),unsigned(gfL.stopHop),int(walkoffEvent),
          sideAt ? (long long)(sideMs-sideAt) : -1LL,standAt ? (long long)(sideMs-standAt) : -1LL,unsigned(sideOnly),unsigned(rf),rh,gfL.refly.farSince<0 ? -1.0 : rt-gfL.refly.farSince,mv,gfL.refly.count); } }
    if(reflyNow){ static std::atomic<unsigned> rfLogs{0};
      if(rfLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_FALL event=refly reason=%s ground_h=%.3f flag=%u count=%u p=%.3f,%.3f,%.3f",sideOnly ? "side_only":"no_ground",rh,unsigned(rf),gfL.refly.count,rp[0],rp[1],rp[2]); } }
  if (nmLand && (nmKind == 2 || nmKind == 3)) {
    const char* reason = nmKind == 2 ? "swing_takeover" : "wings_takeover";
    gfL.walkoff.active = false;
    gfL.walkoff.historyReset();
    walkoffEvent = 0;
    airFacingEnd(reason);
    walkoffEnd(reason);
    gfL.pinned = true;
    gfL.follow = {};
    gfL.walkFrame = {};
    gfL.reapproach = {};
  }
  else if(nmLand){gfL.walkoff.active=false;gfL.walkoff.historyReset();walkoffEvent=2;}
  else if(nmRelease&&walkoffEvent==0&&!gfL.walkoff.active){const float sp=std::hypot(nativeMove.vel[0],nativeMove.vel[1],nativeMove.vel[2]),k=sp>30.f ? 30.f/sp : 1.f;
    gfL.walkoff.historyReset();gfL.walkoff.active=true;gfL.walkoff.flight=true;gfL.walkoff.frames=0;gfL.walkoff.elapsed=0;for(int i=0;i<3;++i)gfL.walkoff.carry[i]=std::isfinite(sp) ? nativeMove.vel[i]*k : 0.f;walkoffEvent=1;}
  else if(reflyNow&&!gfL.walkoff.active){
    gfL.walkoff.historyReset();gfL.walkoff.active=true;gfL.walkoff.flight=true;gfL.walkoff.frames=0;gfL.walkoff.elapsed=0;for(int i=0;i<3;++i)gfL.walkoff.carry[i]=0.f;walkoffEvent=1;reflyStarted=true;}
  else if(gfL.airHandoffOn&&!gfL.walkoff.active&&!gfL.faceAir&&walkoffEvent==0){   // M21kj: face jump air handover
    gfL.airHandoffOn=false;gfL.walkoff.historyReset();gfL.walkoff.active=true;gfL.walkoff.flight=true;gfL.walkoff.frames=0;gfL.walkoff.elapsed=0;
    for(int i=0;i<3;++i){gfL.walkoff.carry[i]=std::isfinite(gfL.airHandoff[i]) ? gfL.airHandoff[i] : 0.f;}
    walkoffEvent=1;reflyStarted=true;}
  const bool jumpFlight=reflyStarted&&gfL.airHandoffJump&&!gfL.airHandoffOn;   // M21nj
  if(walkoffEvent==1){ gfL.airHandoffOn=false; gfL.airHandoffJump=false;
    gfL.probe.begin(qpcSec(now),p0,n0,mvA ? mvA : p);
    // M21no (30 logs of 2026-12-16/17, VERIFIED-RUNTIME): every face fall stood in this probe for 0.2 s; 398 falls had no contact in
    // that time, and 124 of 141 contacts came within 0.1 s. With the game's face ground > 1.5 m away (flag 2) it lasts 0.1 s.
    { float ph=-1.f; std::uint8_t pf=0; if(gbAddr>0x5F4&&msm2::readMemory(gbAddr-0x5F4+0x440,&ph,4)&&msm2::readMemory(gbAddr-0x5F4+0x45C,&pf,1)&&pf==2&&std::isfinite(ph)&&ph>1.5f)gfL.probe.wait=0.10; }
    { const float* lp=mvA ? mvA : p; const std::uint64_t lm=GetTickCount64(), el=edgeLeapMs.load();   // M21km
      for(int i=0;i<3;++i){airLeaveP[i].store(lp[i]);} airLeaveMs.store(lm); airLeaveRunOff.store(!gfL.walkoff.flight||(el&&lm-el<1500)); }
    // M21ki-r4 (log 20261214-045540 19:58:09.700-10.486 UTC, VERIFIED-RUNTIME): after
    // each refly the 0.1 m release probe held the hero (v_u 0, plane_d -0.150) and the
    // first push back 0.21-0.31 s later was another landing, 1 m further each time.
    // A refly already knows there is no support: the fall starts at once, and a push
    // from the side goes to the M21jx side slide.
    if(reflyStarted){gfL.probe.clean=true;gfL.probe.sideOnly=!jumpFlight;}   // M21ki-r6: and side contacts slide
    else gfL.probe.haveLastSide=false;   // M21ki-r7: a new flight forgets the side
    // M21gg (run 20261211-084008 23:45:07.359-08.373, VERIFIED-RUNTIME): on the cornice underside the first LB release
    // (carry) did not leave the plane by 0.08 m; 0.42 s later a second release re-armed the wrap from the hero's new point,
    // 2 m past the real edge (pivot k z 122.30, front face z 119.27): no wall (h 3.425), cancel like B, street fall. A
    // re-arm within 1 s with LB, not yet requested, keeps the first release point (the edge is there).
    float keepP[3]{}; const bool keepRel=gfWrap.armed&&!gfWrap.requested&&wrapWanted()&&qpcSec(now)-gfWrap.t<1.0&&std::isfinite(gfWrap.p[0]+gfWrap.p[1]+gfWrap.p[2]);
    if(keepRel)for(int i=0;i<3;++i)keepP[i]=gfWrap.p[i];
    gfWrap={};gfWrap.armed=true;gfWrap.t=qpcSec(now);gfWrap.delay=gfL.walkoff.detector.delay;for(int i=0;i<3;++i)gfWrap.p[i]=(mvA ? mvA : p)[i];
    // M21ma (log 20261216-054706 21:01:10.651-12.265 UTC): a face swing that carried the hero 27 m along the wall plane past
    // the wall's end released into the swing jump; the walk-off armed the edge wrap with the swing's travel as "walk"
    // (42 m/s), it fired when the fall crossed the plane where no wall was, then a top retry 5 m off and WS ended like B.
    // The walk-off of a swing release is not a walk over an edge: no edge wrap from it.
    // M21my (log 20261217-043103 19:38:13.788-15.331 UTC, VERIFIED-RUNTIME): the swing jump went into the game's fall 0.59 s
    // later and a second walk-off armed the wrap with the swing's release speed as "walk" (18.3 m/s); it went to a side face
    // with no wall, a half retry found none either and WS ended like B. A walk-off within 1.5 s of a face-swing end counts
    // as the swing release too, and the walk model no longer records the swing states.
    { const std::uint64_t cs=gHeroClassStateRva.load(); if(cs==0xB45D6B0||cs==0xB454950||(gSwingEndMs.load()&&GetTickCount64()-gSwingEndMs.load()<1500)){ gfWrap.armed=false; static unsigned swLogs=0;
        if(swLogs++<40)msm2::writeLog("WS_FACE_EDGE_WRAP event=arm_skipped reason=swing_release state=0x%llx",(unsigned long long)cs); } }
    // M21nj: a jump arc past the edge is not a walk over it: in the last 40 logs the wrap armed by such a release fired 5
    // times and found no wall each time (03:06:17 UTC: six transfers in a row, then world up).
    if(jumpFlight||nwRelease)gfWrap.armed=false;
    if(keepRel){ static unsigned keepLogs=0; if(keepLogs++<40)msm2::writeLog("WS_FACE_EDGE_WRAP event=rearm_keep_point p=%.3f,%.3f,%.3f now=%.3f,%.3f,%.3f",keepP[0],keepP[1],keepP[2],gfWrap.p[0],gfWrap.p[1],gfWrap.p[2]);
      for(int i=0;i<3;++i)gfWrap.p[i]=keepP[i]; }
    { float c[3]={gfL.walkoff.carry[0],gfL.walkoff.carry[1],gfL.walkoff.carry[2]};float cn=c[0]*n0[0]+c[1]*n0[1]+c[2]*n0[2];
      for(int i=0;i<3;++i)c[i]-=cn*n0[i];
      gfWrap.speed=std::hypot(c[0],c[1],c[2]);
      if(gfWrap.speed>1e-3f&&std::isfinite(gfWrap.speed))for(int i=0;i<3;++i)gfWrap.dir[i]=c[i]/gfWrap.speed;
      // M21am (log 20261208-021527 02:17:48-49, right mouse held, walking up to the top edge): the carry at the release was
      // the game's own fall step (v_plane 0, later dir -0.41,-0.91: "downward"), so the wrap never fired. With LB held the
      // wrap takes the walk direction/speed of the last 1.5 s on the face instead.
      // M21fr (run 20261211-001527 15:20:45.194, VERIFIED-RUNTIME): on the cornice underside the last walk was the slope's
      // (dir 0,0.936,0.351, 1.21 s old): the LB wrap went off along it, ended as world-up ground and the hero dropped to the
      // street. The walk direction counts only if it was taken on the current face (stored normal within ~8 deg).
      const bool lbWalk=wrapWanted()&&qpcSec(now)-gfLastWalk.t<1.5&&gfLastWalk.speed>1.f&&gfLastWalk.speed<20.f&&gfEdgeN[0].load()*n0[0]+gfEdgeN[1].load()*n0[1]+gfEdgeN[2].load()*n0[2]>0.99f;
      if(lbWalk){for(int i=0;i<3;++i)gfWrap.dir[i]=gfLastWalk.dir[i];gfWrap.speed=gfLastWalk.speed;}
      // M21fq (run 20261210-235829 15:03:03.912, VERIFIED-RUNTIME): after the LB re-pin onto the cornice underside (n 0,-1,0)
      // W walked the hero 4.3 m out to the cornice front edge, but the walk model gave no direction there (walk_age 6.79 s)
      // and the release armed with speed 0, so the LB ledge wrap never ran. With LB and no usable direction the travel of
      // the last 6 written positions (pinned ticks) is used.
      const char* armSrc=lbWalk ? "walk":"carry";
      // M21mx (log 20261217-041238 19:19:52.243-53.411 UTC, VERIFIED-RUNTIME): after a 64 m face fall the hero landed by contact
      // and settled 0.2 m on an unsteady spot (contact/release cycles, stick neutral); the 6-tick travel armed the wrap
      // ("ring", 1.7 m/s, walk 67 s old), it fired to a side face with no wall and WS ended like B. The position travel counts
      // only while the stick is pushed (M21fq walked with W).
      const bool ringStick=wgiLx.load()*wgiLx.load()+wgiLy.load()*wgiLy.load()>=0.09f;
      if(!lbWalk&&wrapWanted()&&!(gfWrap.speed>1.f)&&ringStick){ const unsigned tk=gfTickNo.load(); const unsigned a1=(tk-1)&7,a0=(tk-7)&7;
        if(gfRestOk[a1]&&gfRestOk[a0]){ float d[3]; for(int i=0;i<3;++i){d[i]=gfRestRing[a1][i]-gfRestRing[a0][i];}
          const float dn=d[0]*n0[0]+d[1]*n0[1]+d[2]*n0[2];
          for(int i=0;i<3;++i){d[i]-=dn*n0[i];}
          const float dl=std::hypot(d[0],d[1],d[2]);
          if(dl>0.15f&&std::isfinite(dl)&&dt>0.f){ for(int i=0;i<3;++i){gfWrap.dir[i]=d[i]/dl;} gfWrap.speed=dl/(6.f*dt); armSrc="ring"; } } }
      static unsigned armedLogs=0;if(armedLogs++<60)msm2::writeLog("WS_FACE_EDGE_WRAP event=armed source=%s lb=%u speed=%.2f dir=%.3f,%.3f,%.3f walk_age_s=%.2f",armSrc,unsigned(wgiLbDown.load()),gfWrap.speed,gfWrap.dir[0],gfWrap.dir[1],gfWrap.dir[2],qpcSec(now)-gfLastWalk.t); }
    msm2::writeLog("WS_FACE_FALL_DETECT window_speed=%.3f previous_window_speed=%.3f detect_delay_s=%.3f native_window_s=0.1",gfL.walkoff.detector.speed,gfL.walkoff.detector.previous,gfL.walkoff.detector.delay);
    gfL.pinned=false;gfL.vy=0;gfL.model=false;gfL.airSource="walkoff";gfL.stop={};gfL.fallGuard.resetMotion();
    for(int i=0;i<3;++i){gfL.vg[i]=gfL.walkoff.carry[i];gfL.dash[i]=0;}
    // M21e (log 20261126-170335 07:43:59.4): the carried 13.7 m/s took the hero 4.7 m past the edge before the wrap.
    // With LB held the in-plane carry stops at the release; only the normal part stays.
    if(!jumpFlight&&!nwRelease&&wrapWanted()&&ws::drive::wsEdgeWrap.load(std::memory_order_relaxed)&&ws::drive::wsGroundEntry.load(std::memory_order_relaxed)){float vn=gfL.vg[0]*n0[0]+gfL.vg[1]*n0[1]+gfL.vg[2]*n0[2];for(int i=0;i<3;++i)gfL.vg[i]=vn*n0[i];gfWrap.stopped=true;}
    gfL.takeoffHistory.freeze(gfL.airMapping,gfL.walk,qpcSec(now),"none",wgiLx.load(),wgiLy.load(),n0,gfL.vg);
    gfL.zipSeen=gfZipReq.load();gfLastReleaseMs.store(double(GetTickCount64()));gfWalkoffActive.store(true);airFacingBegin(gfL.walkoff.carry,n0);
  }else if(walkoffEvent==2){
    airFacingStep();airFacingEnd("game_fall_ended");ffLandMs.store(GetTickCount64());   // M21mq
    gfL.pinned=true;gfL.vy=0;gfL.pinPresses=wgiPresses.load();gfL.follow={};gfL.walkFrame={};gfL.fallGuard.resetMotion();gfL.reapproach={};
    for(int i=0;i<3;++i){p[i]=mvA ? mvA[i] : p[i];p0[i]=p[i];n0[i]=u[i];gfP0[i].store(p0[i]);gfN0[i].store(n0[i]);gfL.vg[i]=gfL.dash[i]=0;}
    gfWalkoffActive.store(false);gfPlaneFromWall.store(false);gfStandoff.store(-1.f);gfLogPlane("game_fall_ended");
  }
  bool faceAirFrame=gfL.pinned && !sbBlendQpc.load() && (gfL.faceAir || wgiPresses.load()!=gfL.pinPresses);
  generalGravityStep(gfL.vg,u,kGfG,dt,faceAirFrame);
  // M21kl: SwingJump after a face swing keeps the game's own upward push, along the face up (ws::swing::swingJumpLift).
  if(gfL.walkoff.active&&gfL.walkoff.fromSwing&&gfL.walkoff.elapsed<1.5f&&gHeroClassStateRva.load(std::memory_order_relaxed)==0xB45D6B0&&gfL.walkFrame.gameValid){
    const float lift=ws::swing::swingJumpLift(gfL.vg,u,gfL.walkFrame.gameStep,gfL.walkFrame.gameDt); static std::atomic<unsigned> sjlLogs{0};
    if(lift>0.f&&sjlLogs.fetch_add(1)<200)msm2::writeLog("WS_FACE_FALL event=swing_jump_lift t=%.3f game_vy=%.2f lift=%.2f v_u=%.2f",gfL.walkoff.elapsed,gfL.walkFrame.gameStep[1]/gfL.walkFrame.gameDt,lift,gfL.vg[0]*u[0]+gfL.vg[1]*u[1]+gfL.vg[2]*u[2]); }
  if(gfL.stop.active && !gfL.pinned && !gfL.faceAir && gfL.pushT<=0.f) capStopVelocity(gfL.vg,n0);
  float dyGame = p[1] - gfL.pLast[1];
  if (p[0] != gfL.pLast[0] || p[1] != gfL.pLast[1] || p[2] != gfL.pLast[2]) {   // the game stepped since our last store
    if (gfL.stepQpc) { float st = float(qpcSec(now - gfL.stepQpc)); if (st > 0.005f && st < 0.1f) { float v = dyGame / st;
        if (std::isfinite(v)) { gfL.vyEma = gfL.vyEma == 0.f ? v : 0.6f * gfL.vyEma + 0.4f * v; gfVyGame.store(gfL.vyEma); gfVyGameQpc.store(now); } } }
    gfL.stepQpc = now; }
  if (gfL.frames <= 4) { float v = dyGame / dt;   // first 4 frames follow the game (takeoff), then the speed is kept
    gfL.vy = std::isfinite(v) ? std::fmax(-25.f, std::fmin(25.f, v)) : gfVy0.load();   // launch vertical speed
    gfL.vh[0] = (p[0] - gfL.pLast[0]) / dt; gfL.vh[1] = (p[2] - gfL.pLast[2]) / dt;
    float hl = std::sqrt(gfL.vh[0] * gfL.vh[0] + gfL.vh[1] * gfL.vh[1]); if (!std::isfinite(hl)) { gfL.vh[0] = gfL.vh[1] = 0; } else if (hl > 30.f) { gfL.vh[0] *= 30.f / hl; gfL.vh[1] *= 30.f / hl; } }
  // M21ft-r3 (run 20261211-021936 17:25:50.84-51.55, VERIFIED-RUNTIME): after the walk-off pivot the hold started as a face
  // fall onto the cornice front face (M21ft-r2, 0.80 m), but the first 4 frames took the game's world fall (~20 m/s, from
  // its fall state during the edge and the pivot) as a takeoff speed and kept it: the hero went 2.1 m down past the 0.4 m
  // high face before reaching it. After a pivot (not a jump) the face fall starts with no carried speed.
  if (gfNoTakeoff.load(std::memory_order_relaxed)) { if (gfL.frames <= 4) { gfL.vy = 0.f; gfL.vh[0] = gfL.vh[1] = 0.f; } else gfNoTakeoff.store(false); }
  else if (false) { // M10v: removed (log 20261108-172911: misfired and carried up to 30 m/s for the whole hold; direct stores keep the game velocity)
    float hl = std::sqrt(gfL.vh[0] * gfL.vh[0] + gfL.vh[1] * gfL.vh[1]), dx = p[0] - gfL.pLast[0], dz = p[2] - gfL.pLast[2];
    if (hl > 2.f && std::sqrt(dx * dx + dz * dz) / dt < 0.2f * hl) { gfL.model = true; gfModelUsed.store(true); } }
  float bx = gfL.model ? gfL.pLast[0] + gfL.vh[0] * dt : p[0], bz = gfL.model ? gfL.pLast[2] + gfL.vh[1] * dt : p[2];
  alignas(16) float q[4] = {bx + gfL.vg[0] * dt, gfL.pLast[1] + (gfL.vy + gfL.vg[1]) * dt, bz + gfL.vg[2] * dt, 1.f};
  if(gfL.walkoff.active){
    const float* actual=mvA ? mvA : p;
    for(int i=0;i<3;++i)q[i]=actual[i]+gfL.vg[i]*dt;
  }
  // M13: the resting game's own local wall replaces the old distant plane gradually.
  const float* current=mvA ? mvA : p;
  float follow=gfL.follow.step(gfL.pinned && !gfL.faceAir && !sbBlendQpc.load() && !nmKind,gfL.walkFrame.normalValid,gfL.walkFrame.normalStep,facePlaneDistance(current,p0,n0));
  if(follow!=0.f) {
    float nn=n0[0]*n0[0]+n0[1]*n0[1]+n0[2]*n0[2];
    if(nn>0.8f && std::isfinite(nn)) {
      for(int i=0;i<3;++i) { p0[i]+=follow*n0[i]/nn; gfP0[i].store(p0[i]); }
      if(gfL.planeHistory.changed(p0)) gfLogPlane("follow");
    }
  }
  // M21av (log 20261208-100754 01:10:18-21): after a ground wrap the guessed plane (walk position + 0.4 m) lay ~0.7 m
  // outside the real wall; the game's own fall toward the face gravity moved the hero inward 0.1-0.6 m per frame (its
  // speed growing because the fall request is refused) and the clamp put it back on the plane each frame, so it never
  // reached the wall nor the face idle (slow slide, x jitter). While the post-wrap refusal runs, a pinned hero moved
  // inward by the game takes the plane with it: the game's collision finds the wall.
  // M21ax (logs 20261208-102121 / -103400, roof edge at x~-186): with 1.0 / 2.5 m caps the game kept moving the hero
  // inward at a steady 0.85 m per frame and the plane followed to 1.8 m inside the roof edge: there was no wall to land
  // on (setback / no collision below that edge); the MOD's fall detector then released the hold into a stuck fall pose.
  // The follow is now capped at 0.8 m (the walk-position guess error); a hero still moved > 0.15 m inward in one frame
  // after that has no wall: the wrap is cancelled like B (gravity back to world up over 1 s, the game falls normally).
  if((gfL.pinned || ggQpc.load()) && !gfL.faceAir && !sbBlendQpc.load() && gbAddr>0x5F4) {   // M21be grounded tracker; M21hm: also in the glide
    std::uint8_t gf=0xFF; msm2::readMemory(gbAddr-0x5F4+0x45C,&gf,1);
    if(gf==0 && std::isfinite(current[0]+current[1]+current[2])) { for(int i=0;i<3;++i) geGroundedP[i].store(current[i]); geGroundedT.store(qpcSec(now)); for(int i=0;i<3;++i) geGroundedN[i].store(n0[i]); trailStep(current,n0); }
    // M21bg (log 20261208-151502 06:18:24-32): the ground-wrap normal is the walk direction at the roof edge (HYPOTHESIS that
    // the wall is square to it) and the face pivot turns that guess; here it was ~16 deg off the real wall. Walking 8.7 m on,
    // the game kept the grounded hero on the real wall (x const) and the followed plane drifted 2.4 m away from him: REAPPROACH
    // every 1 s and the hero rocked. For 10 s after a wrap the grounded horizontal walk (flag 0) is the real wall's tangent:
    // every 0.8 m the drift off the plane gives the tilt; 1.5-20 deg is published to the face relevel (half-way per 0.5 s).
    // M21bg-r1 (log 20261208-153208 06:34:38.9): in the first 1 s the M21bd settle pulled the hero inward and that was
    // read as an 8.4 deg tilt; the measurement starts 1 s after the pivot end (settle over) and needs 1.0 m of walk.
    const std::uint64_t mlSs=geSettleStartMs.load(), mlTk=GetTickCount64();
    if(gf==0 && mlSs && mlTk-mlSs>=1000 && mlTk-mlSs<10000 && std::fabs(n0[1])<0.2f && std::isfinite(current[0]+current[1]+current[2])) {
      static float mlA[3]{}, mlN[3]{}; static double mlT=-1.0; const double ts=qpcSec(now);
      float n2[2]={n0[0],n0[2]}; const float n2l=std::hypot(n2[0],n2[1]); n2[0]/=n2l; n2[1]/=n2l;
      const float nc=mlN[0]*n0[0]+mlN[1]*n0[1]+mlN[2]*n0[2];
      if(mlT<0.0 || ts-mlT>0.3 || nc<0.99996f) { for(int i=0;i<3;++i){mlA[i]=current[i];mlN[i]=n0[i];} }
      else { const float v2[2]={current[0]-mlA[0],current[2]-mlA[2]}, h=v2[0]*n2[0]+v2[1]*n2[1], t2[2]={v2[0]-h*n2[0],v2[1]-h*n2[1]}, s=std::hypot(t2[0],t2[1]);
        if(s>=1.0f && std::isfinite(h+s)) {
          const float ang=std::atan2(h,s)*57.29578f;
          float pf[3]; const bool probeHere=probeFace(pf,nullptr) && pf[0]*n0[0]+pf[1]*n0[1]+pf[2]*n0[2]>0.94f;   // M21gv: the real normal is known
          if(std::fabs(ang)>=1.5f && std::fabs(ang)<=20.f && !probeHere) {
            float m[3]={n2[0]-h*t2[0]/(s*s),0.f,n2[1]-h*t2[1]/(s*s)}; const float ml=std::hypot(m[0],m[2]);
            if(ml>0.5f) { for(int i=0;i<3;++i){geRefN[i].store(m[i]/ml);geRefP[i].store(current[i]);} geRefProbe.store(false); geRefSeq.fetch_add(1);
              static std::atomic<unsigned> mlLogs{0};
              if(mlLogs.fetch_add(1)<60) msm2::writeLog("WS_FACE_MOTION_LEVEL tilt_deg=%.2f drift=%.3f along=%.3f n_old=%.3f,%.3f,%.3f n_meas=%.3f,0,%.3f since_wrap_ms=%llu",ang,h,s,n0[0],n0[1],n0[2],m[0]/ml,m[2]/ml,(unsigned long long)(mlTk-mlSs)); } }
          for(int i=0;i<3;++i) mlA[i]=current[i]; } }
      mlT=ts;
    }
  }
  if(geSettleUntilMs.load(std::memory_order_relaxed) && gfL.pinned && !gfL.faceAir && !sbBlendQpc.load()) {
    float dIn=facePlaneDistance(current,p0,n0), used=geSettleShift.load(std::memory_order_relaxed);
    float nn=n0[0]*n0[0]+n0[1]*n0[1]+n0[2]*n0[2];
    // M21ay (log 20261208-105107 01:53:25.003): walking on with LB held, the hero reached the real top edge of the new face
    // 4.3 s after the wrap; going over it was read as "no wall" and the B-like cancel beat the chained wrap (world up).
    // Follow and no-wall only run in the first 1.0 s after the pivot end; later an inward step > 0.15 m is a real edge:
    // the refusal ends and the game's fall request goes to the edge wrap / vanilla.
    const bool early=GetTickCount64()-geSettleStartMs.load(std::memory_order_relaxed)<1000;
    // M21bd (log 20261208-133641 04:40:08, owner logs 02:28:16/02:28:53): the walk moved the hero ~1 m inward in 0.35 s after
    // the pivot and the 0.8 m cap cancelled WS, but an inward step alone cannot tell a deeper wall from no wall. The game's
    // gravity block (M21aa, VERIFIED-RUNTIME) gives the height above ground along the face gravity (X+0x440) and the
    // airborne flag (X+0x45C, 0 = grounded): a grounded flag or a height below 1.5 m means a wall is under the hero, so the
    // plane keeps following (cap 2.0 m) and WS stays; only with no wall seen is the wrap cancelled like B.
    float gh=-1.f; std::uint8_t gfl=0xFF;
    if(early && gbAddr>0x5F4){msm2::readMemory(gbAddr-0x5F4+0x440,&gh,4);msm2::readMemory(gbAddr-0x5F4+0x45C,&gfl,1);}
    const bool wallSeen=gfl==0 || (std::isfinite(gh) && gh>=0.f && gh<1.5f);
    const float cap=wallSeen ? 2.0f : 0.8f;
    if(dIn<-0.15f && (!early || used>=cap) && nn>0.8f && std::isfinite(dIn+nn) && geSettleUntilMs.exchange(0)) {
      // M21bd-r1 (log 20261208-133641 04:56:54.773): the plane followed 1.68 m to the real wall (h 1.22 -> 0, flag 2 -> 0),
      // then the next real edge hit the 2.0 m cap and was cancelled like B; with a wall seen it ends the settle instead.
      if(early && !wallSeen) { wgiBTaps.fetch_add(1); msm2::writeLog("WS_FACE_EDGE_WRAP event=settle_no_wall step_in=%.3f total=%.3f h=%.3f flag=%u wall_seen=%u action=cancel_like_b",-dIn,used,gh,unsigned(gfl),unsigned(wallSeen)); }
      else msm2::writeLog("WS_FACE_EDGE_WRAP event=settle_end reason=%s step_in=%.3f refusals=%u total=%.3f",early ? "cap_wall_seen":"edge",-dIn,geSettleRefusals.load(),used);
    } else if(early && dIn<-0.01f && used<cap && nn>0.8f && std::isfinite(dIn+nn)) {
      float sft=std::fmin(-dIn,cap-used);
      for(int i=0;i<3;++i) { p0[i]-=sft*n0[i]/nn; gfP0[i].store(p0[i]); }
      geSettleShift.store(used+sft,std::memory_order_relaxed);
      unsigned sl=geSettleShiftLogs.fetch_add(1);
      if(sl<60 && (sl<4 || sl%10==0)) msm2::writeLog("WS_FACE_EDGE_WRAP event=settle_plane_in step=%.3f total=%.3f h=%.3f flag=%u wall_seen=%u",sft,used+sft,gh,unsigned(gfl),unsigned(wallSeen));
    }
  }
  gfL.stop.beginFrame(dt,facePlaneDistance(current,p0,n0));
  // A pinned hero displaced away from the followed plane must fall back toward it, never hover there.
  float restD = facePlaneDistance(current, p0, n0);
  repinStep();
  // M21bh (log 20261208-155646 06:58:47.5-50.6): walking down the wall the hero stepped onto a part 0.64 m further out (x,z
  // constant, d = 0.64 for 2 s) and REAPPROACH fired every 1 s: the M13 follow only works at rest (2 mm / 5 frames) and
  // REAPPROACH unpins first. Grounded (gravity block flag 0) 0.3-1.5 m outside the plane is a real step out, like a curb
  // on the ground: the plane moves out to the hero and REAPPROACH is not used.
  if (gfL.pinned && !gfL.faceAir && !sbBlendQpc.load() && restD > 0.3f && restD < 1.5f && gbAddr > 0x5F4) {
    std::uint8_t sf = 0xFF; msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &sf, 1);
    const float nn = n0[0] * n0[0] + n0[1] * n0[1] + n0[2] * n0[2];
    // M21ew-r1 (run 20261210-132925 04:31:29-38, VERIFIED-RUNTIME): with the overhang fall refused (M21ew) the hero stood on
    // the cornice underside (ny -0.391) with the game in its landing state, flag 1, ground_h -0.18, 0.71 m outside the
    // followed plane; REAPPROACH unpinned him every 1 s and the fall got through each time (1 Hz fall/landing cycle). On a
    // downward-facing face flag 1 with the game's ground within 0.3 m also counts as standing there.
    float sgh = 99.f; if (sf == 1 && n0[1] < -0.2f) msm2::readMemory(gbAddr - 0x5F4 + 0x440, &sgh, 4);
    // M21fh (run 20261210-192653 10:32:57.787-57.925, VERIFIED-RUNTIME): on the cornice slope (n 0,-0.391,0.920) a held W
    // slid the hero along the flat underside; four flag-1 steps (0.34-0.37 m) moved the plane 1.43 m out with him, and the
    // game then stayed in its landing under the underside for 20+ s. M21ew-r1 needed 0.71 m. The flag-1 step-outs of one
    // hold now stop at 0.8 m in total (flag 0 steps are unchanged).
    static unsigned f1Gen = 0; static float f1Out = 0.f;
    if (f1Gen != gfContactGen.load()) { f1Gen = gfContactGen.load(); f1Out = 0.f; }
    const bool f1Cap = sf == 1 && f1Out + restD > 0.8f;
    if (f1Cap) { static std::atomic<unsigned> capLogs{0}; if (capLogs.fetch_add(1) < 20) msm2::writeLog("WS_FACE_PLANE_STEP event=flag1_cap d=%.3f total=%.3f", restD, f1Out); }
    if (!f1Cap && (sf == 0 || (sf == 1 && n0[1] < -0.2f && std::isfinite(sgh) && std::fabs(sgh) < 0.3f)) && nn > 0.8f && std::isfinite(nn)) {
      if (sf == 1) f1Out += restD;
      for (int i = 0; i < 3; ++i) { p0[i] += restD * n0[i] / nn; gfP0[i].store(p0[i]); }
      static std::atomic<unsigned> stepLogs{0};
      if (stepLogs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_PLANE_STEP event=out d=%.3f flag=%u", restD, unsigned(sf));
      restD = 0.f;
    }
  }
  // M21jg (log 20261212-083426 23:38:10.791, VERIFIED-RUNTIME): 0.2 s into a face swing (2.1 m off the followed plane) REAPPROACH unpinned the hero and
  // the hold's own fall then pulled him into the face along -n, 0.02 m/tick more each tick (0.30 m in the last tick), outside the swing's step. During a
  // native move (climb, swing, wings) the game's move owns the distance to the face, so REAPPROACH waits.
  if (gfL.reapproach.step(gfL.pinned && !gfL.faceAir && !sbBlendQpc.load() && nmKind == 0, restD, dt, qpcSec(now))) {
    gfL.pinned = false; gfL.pinT = 0.f; gfL.fallGuard.resetMotion(); gfL.left = true;
    msm2::writeLog("WS_GRAVITY_FORCE_REAPPROACH d=%.3f reason=off_followed_plane_gt_0.3m_0.2s cooldown_s=1", restD);
  }
  if(!gfL.walkoff.active)gfL.stop.limit(q,p0,n0,gfL.pinned,gfL.faceAir,gfL.stopPushFrame,qpcSec(now));
  float d = (q[0] - p0[0]) * n0[0] + (q[1] - p0[1]) * n0[1] + (q[2] - p0[2]) * n0[2];
  gfPlaneDNow.store(d, std::memory_order_relaxed);
  if (d > 0.4f || gfL.t > 0.15f) gfL.left = true;   // M10t: back at the wall after 150 ms = landed on it
  bool locked = sgLocked.load(std::memory_order_relaxed);
  if (!gfL.walkoff.active && !gfL.faceAir && !gfL.stopPushFrame && (d < 0.f || (gfL.left && d < 0.05f))) {
    float want = locked ? 0.f : 0.05f; if (d < want) { for (int i = 0; i < 3; ++i) q[i] += (want - d) * n0[i]; gfClamps.fetch_add(1); }
    float vn = gfL.vg[0] * n0[0] + gfL.vg[1] * n0[1] + gfL.vg[2] * n0[2]; if (vn < 0) for (int i = 0; i < 3; ++i) gfL.vg[i] -= vn * n0[i];
    if (locked) gfL.vy = 0.f;
    else if (gfL.left) {   // M10u: landed back on the wall: stay there (no world gravity) for 1.5 s so a new WS can start
      if (!gfL.pinned) { gfL.pinned = true; gfL.pinT = 0; gfL.fallGuard.resetMotion(); gfL.pinPresses = wgiPresses.load(); gfL.stop.landed(qpcSec(now)); gfLogPlane("WALL_LANDED"); msm2::writeLog("WS_GRAVITY_FORCE_WALL_LANDED t=%.2f plane=%s ws_standoff=%.2f", gfL.t, gfStandoff.load() >= -0.5f ? "wall_point_0x338" : "ws_position", gfStandoff.load()); }
      gfL.vy = 0.f; for (float& c : gfL.vg) c = 0.f; }
  }
  // M10y (owner: after landing the hero fell to the ground after a few seconds): stay on the wall until a new WS starts
  // (worker), A is pressed (jump off; vanilla gravity resumes) or 30 s.
  if (gfL.pushT > 0.f) { gfL.pushT -= dt; gfL.left = false; gfL.pinned = false; gfL.t = 0; for (float& c : gfL.vg) c = 0.f; gfL.vy = 0.f;
    clampStopPush(q, p0, n0); }
  if (gfL.pinned) gfL.pinT += dt;   // M10z: stays on the wall; B (worker) ends it
  gfAir.store((!gfL.pinned || gfL.faceAir) && gfL.pushT <= 0.f, std::memory_order_relaxed);   // M10z-r14: also face jumps
  gfFaceAirNow.store(gfL.faceAir, std::memory_order_relaxed);
  { unsigned dr = gfDashReq.load(std::memory_order_relaxed); if (gfL.dashSeen == 0) gfL.dashSeen = dr;
    if (dr != gfL.dashSeen) { gfL.dashSeen = dr; float f[3]{}; auto m = engagedManager.load();
      // M10z-r13: both logged dashes had the same direction -> that camera row was not the view forward; the hero facing
      // (Transform+0x20, the yaw row used by the template GetRotation) is used.
      // M10z-r14: Transform+0x20 is the game's horizontal yaw only (always the wall side axis on a face); the WS travel
      // direction (ws::drive::dir, on the face) is used.
      (void)m; f[0] = ws::drive::dir[0].load(); f[1] = ws::drive::dir[1].load(); f[2] = ws::drive::dir[2].load();
      if (gfL.moveDirT < 0.5f) { f[0] = gfL.moveDir[0]; f[1] = gfL.moveDir[1]; f[2] = gfL.moveDir[2]; }   // recent walk on the face
      if (std::isfinite(f[0]) && std::isfinite(f[1]) && std::isfinite(f[2])) {
        float fn = f[0] * n0[0] + f[1] * n0[1] + f[2] * n0[2]; for (int i = 0; i < 3; ++i) f[i] -= fn * n0[i];
        float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        if (fl > 0.2f) { for (int i = 0; i < 3; ++i) gfL.dash[i] = f[i] / fl * 15.f; msm2::writeLog("WS_GRAVITY_FORCE_AIR_DASH dir=%.2f,%.2f,%.2f", f[0] / fl, f[1] / fl, f[2] / fl); } } } }
  if(gfL.walkoff.active){
    if(gfL.probe.advance(qpcSec(now)))msm2::writeLog("WS_FACE_FALL event=probe_clean reason=no_pushback t=%.3f probe_used_m=%.4f",qpcSec(now)-gfL.probe.start,gfL.probe.used);
    // M21d (log 20261126-162138 07:26:00.645): past an outer edge the walk-off fell along the old face gravity (plane_d
    // -0.36 m 0.23 s after the release, -171 m at the end). With B held, the face around the edge is taken as the face
    // whose normal is the travel direction; its plane is put at the earliest possible edge (release point moved back by
    // the detector delay) so the hero meets the real face first. Without B the game keeps its own ledge behaviour.
    if(gfWrap.armed&&!gfWrap.requested&&ws::drive::wsEdgeWrap.load(std::memory_order_relaxed)&&ws::drive::wsGroundEntry.load(std::memory_order_relaxed)){
      double since=qpcSec(now)-gfWrap.t;float dist=facePlaneDistance(mvA ? mvA : p,p0,n0);
      // M21e: the face around an edge is snapped: a mostly vertical travel (|y| > 0.7) up -> world up (roof), down ->
      // no wrap; otherwise the horizontal part of the travel direction (building corner). Log 170335: an unsnapped
      // direction gave n=(0.929,0.370,0) and (-0.178,-0.853,-0.490).
      float d[3]={gfWrap.dir[0],gfWrap.dir[1],gfWrap.dir[2]};const char* why=nullptr;
      // M21fr: the snap assumed a vertical face. On the cornice underside (n0 0,-1,0) a direction with y 0.936 snapped to
      // world up. On a non-vertical face the travel is first put in the face plane (the new face's normal is the in-plane
      // travel direction at a convex edge).
      if(std::fabs(n0[1])>=0.3f){const float dn=d[0]*n0[0]+d[1]*n0[1]+d[2]*n0[2];for(int i=0;i<3;++i){d[i]-=dn*n0[i];}
        const float dl=std::hypot(d[0],d[1],d[2]);if(dl>0.2f&&std::isfinite(dl)){for(int i=0;i<3;++i){d[i]/=dl;}}}
      if(d[1]>0.7f){d[0]=0;d[1]=1;d[2]=0;}else if(d[1]<-0.7f)why="downward";else{d[1]=0;float h=std::hypot(d[0],d[2]);if(h>0.3f){d[0]/=h;d[2]/=h;}else why="no_direction";}
      if(since>1.0||!(gfWrap.speed>1.f)||!std::isfinite(gfWrap.speed))gfWrap.armed=false;
      // M21j: with LB held a walk-off that already left the plane by 0.08 m after 0.05 s is the edge (false releases
      // stayed within 0.02 m and ended by contact in 9-40 ms); no 0.2 s probe wait, so the hero does not fly out first.
      else if((gfL.probe.clean&&dist<-0.3f)||(wrapWanted()&&since>=0.05&&dist<-0.08f)){
        gfWrap.armed=false;
        if(!wrapWanted())why="lb_not_held";
        if(why){if(gfWrapLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_EDGE_WRAP event=skipped reason=%s since_s=%.3f plane_d=%.3f dir=%.3f,%.3f,%.3f",why,since,dist,gfWrap.dir[0],gfWrap.dir[1],gfWrap.dir[2]);}
        else{
          gfWrap.requested=true;float back=gfWrap.speed*std::fmin(0.2f,std::fmax(0.f,gfWrap.delay));
          for(int i=0;i<3;++i){geP[i].store(gfWrap.p[i]-gfWrap.dir[i]*back);geN[i].store(d[i]);}
          // M21fs (run 20261211-003158 15:37:23.874-24.263, VERIFIED-RUNTIME): the LB wrap from the cornice underside (n 0,-1,0)
          // to its front face (n 0,0,1) had no pivot on this walk-off path: during the 328 ms up blend nothing held the hero
          // and the game's world fall dropped him 4.4 m (y 9.06 -> 4.63, vy -16), below the thin front face; the M21cn no-wall
          // check then cancelled (h 4.216). From a non-vertical face the M21ar pivot now swings the hero round the edge
          // (axis n0 x d through the release point on the old plane, real face assumed 0.3 m further out, end standoff 0.4).
          if(std::fabs(n0[1])>=0.3f&&ws::drive::wsWrapPivot.load(std::memory_order_relaxed)&&!gePivot.on.load()){
            const float e[3]={n0[1]*d[2]-n0[2]*d[1],n0[2]*d[0]-n0[0]*d[2],n0[0]*d[1]-n0[1]*d[0]};const float el=std::hypot(e[0],e[1],e[2]);
            float so=(gfWrap.p[0]-p0[0])*n0[0]+(gfWrap.p[1]-p0[1])*n0[1]+(gfWrap.p[2]-p0[2])*n0[2];so=std::fmin(0.6f,std::fmax(0.f,std::isfinite(so)?so:0.f));
            if(el>0.3f&&std::isfinite(el)){
              // M21ft (run 20261211-011951 16:32:53.42-55.0, VERIFIED-RUNTIME): the pivot ended on the edge line itself, 0.12 m
              // below the real underside (y 9.06; hero 8.94): no front face under the feet (game ground 1.37 m, flag 2), the
              // game's world fall took him 2.8 m down and the face gravity then pulled him to the post face. The end point is now
              // lifted 0.35 m onto the new face (along -n0, blended in over the swing).
              // M21ft-r1 (run 20261211-014412 16:50:07.175-08.5, VERIFIED-RUNTIME): with the M21ar +0.3 m the pivot ended 1.35 m
              // off the front face (game ground 1.35, flag 2) and the hero fell 4.6 m along it. On this path the edge lies behind
              // the release point by the detector delay (back_m 0.23, the same pull-back as the plane), not 0.3 m out. The corner
              // is now the pulled-back release point; the lift is 0.5 m (the corner was 0.21 m below the real underside).
              for(int i=0;i<3;++i){gePivot.k[i]=gfWrap.p[i]-gfWrap.dir[i]*back-so*n0[i];gePivot.e[i]=e[i]/el;gePivot.from[i]=n0[i];gePivot.to[i]=d[i];geP[i].store(gePivot.k[i]+0.4f*d[i]-0.5f*n0[i]);}
              gePivot.so=0.4f;gePivot.so0=so;gePivot.back=0.f;gePivot.lift=0.5f;gePivot.v=0.f;gePivot.qpc0.store(0);gePivot.edits.store(0);gePivot.on.store(true,std::memory_order_release);
              camWrapTurnUntilMs.store(GetTickCount64()+2000);camWrapTurnCalls.store(0);camFwdArm.store(true);
              msm2::writeLog("WS_FACE_EDGE_WRAP event=pivot_start source=walkoff k=%.3f,%.3f,%.3f edge=%.3f,%.3f,%.3f standoff=%.3f",gePivot.k[0],gePivot.k[1],gePivot.k[2],gePivot.e[0],gePivot.e[1],gePivot.e[2],so); } }
          geWrapHold.store(true);geLedgeWrapMs.store(GetTickCount64());
          if(!geTransfer.exchange(true)){geVetoUntilMs.store(GetTickCount64()+1500);geReqSeq.fetch_add(1);}
          for(int i=0;i<3;++i)gfL.vg[i]=0.f;
          if(gfWrapLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_EDGE_WRAP event=request since_s=%.3f plane_d=%.3f speed=%.2f back_m=%.2f carry_stopped=%u dir=%.3f,%.3f,%.3f n=%.3f,%.3f,%.3f",since,dist,gfWrap.speed,back,unsigned(gfWrap.stopped),gfWrap.dir[0],gfWrap.dir[1],gfWrap.dir[2],d[0],d[1],d[2]);
        }
      }
    }
    faceZipImpulse(n0,now);releasedAirStep(q,mvA ? mvA : p,gfL.vg,gfL.dash,dt);
    gfL.probe.slide(mvA ? mvA : p,q,gfL.vg);
    gfL.probe.limit(mvA ? mvA : p,q,u);
  }
  if (!gfL.pinned && !gfL.walkoff.active) { float k = std::exp(-dt / 0.4f); for (int i = 0; i < 3; ++i) { q[i] += gfL.dash[i] * dt; gfL.dash[i] *= k; } }
  else if (gfL.pinned && !gfL.faceAir) for (float& c : gfL.dash) c = 0.f;
  // M10z-r4 (owner C: jumps from the face barely rose): the pin capped the distance at 0.6 m. A on the face now releases
  // the pin and launches along the normal like the WS jump (1.8 m); the landing check restarts.
  // M10z-r15: a press in the air (dash) re-triggered the face jump (log 20261109-154640 06:48:44): only from the face.
  if (gfL.faceAir) gfL.pinPresses = wgiPresses.load(std::memory_order_relaxed);
  // M21ag (log 20261207-225543, VERIFIED-RUNTIME): a keyboard jump does not pass the pad (WGI) A press, so the face jump
  // below never started; the game's own jump then rose 1.95 m in world y along the face with no input (the slide). The
  // game's own jump start (hero class state entering HeroStateJump 0xB44F0A0) on the face now starts the same face jump.
  static std::uintptr_t kbPrevCs = 0; const std::uintptr_t kbCs = gHeroClassStateRva.load(std::memory_order_relaxed);
  // M21ak (log 20261208-014653 01:51:26.592): 14 ms after a sprint-jump landing at the top edge the game entered its jump
  // again; the landing hold (0.5 s after the game's air end) blocked this edge and the game's own jump moved the hero 7.4 m
  // in the world frame. A new entry (the class state left the jump in between) starts the face jump during the hold too.
  // M21mw (log 20261217-033029 18:34:09.505-10.924 UTC, VERIFIED-RUNTIME): the game's jump came 74 ms after a ground-entry hold
  // started, before the hold had pinned the hero; the change into the jump was seen only on that tick, so no face jump started:
  // the hero flew 12 m on the game's own jump, a trick followed, the walk-armed edge wrap found no wall, cancel like B. The
  // change into the jump now stays pending for 400 ms while the game is still in it and starts the face jump once pinned.
  static std::uint64_t kbJumpPendMs = 0;
  // M21mw-r1 (log 20261217-041238 19:17:49.304-.555 UTC): a jump that began 19 ms into a walk-off (released) started a second
  // face jump at the contact landing 235 ms later. Only a jump that begins on the face (no walk-off, no face air) waits.
  if (kbCs == 0xB44F0A0 && kbPrevCs != 0xB44F0A0 && !gfL.stopHop) kbJumpPendMs = (gfL.walkoff.active || gfL.faceAir) ? 0 : GetTickCount64();
  if (kbCs != 0xB44F0A0) kbJumpPendMs = 0;
  // M21mw-r2 (log 20261217-043103 19:39:08.226-.752 UTC): a jump off a face top 252 ms before an M21mu transfer onto a slope
  // started a second (face) jump from the slope after the transfer. Only a jump that began in the current hold waits.
  if (kbJumpPendMs && kbJumpPendMs + 30 < gHoldAnyStartMs.load()) kbJumpPendMs = 0;
  const bool kbJump = kbJumpPendMs && GetTickCount64() - kbJumpPendMs < 400 && !gfL.stopHop && (gfL.pinned || kbPrevCs != 0xB44F0A0); kbPrevCs = kbCs;
  if (kbJump && gfL.pinned && !gfL.faceAir) { if (GetTickCount64() - kbJumpPendMs > 20) { static std::atomic<unsigned> pjLogs{0};
      if (pjLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_JUMP_START event=pending_jump age_ms=%llu", (unsigned long long)(GetTickCount64() - kbJumpPendMs)); }
    kbJumpPendMs = 0; }
  // M21kl (owner 2026-12-14 "no charge jump from WS"; log 20261214-082823 23:31:43.906-.984, VERIFIED-RUNTIME): with the pad,
  // A with RT held on the face started the face jump at the press; the game entered IdleChargeJump 0xB4596D0 78 ms later and
  // was in the air 26 ms after that, so no charge could build. On the street the same input charges until A is let go. A
  // pad press with RT >= 0.5 now waits up to 200 ms: if the game enters IdleChargeJump the press is the game's (the hero
  // stays pinned while it charges; its Jump at the release starts the face jump with the M21cp charge height), else the
  // face jump starts as before.
  bool chargeWait = false;
  if (gfL.pinned && !gfL.faceAir && !kbJump && wgiPresses.load(std::memory_order_relaxed) != gfL.pinPresses && wgiRt.load(std::memory_order_relaxed) >= 0.5) {
    const std::uint64_t cm = GetTickCount64(); if (!gfL.chargeWaitMs) gfL.chargeWaitMs = cm; static std::atomic<unsigned> cwLogs{0};
    if (kbCs == 0xB4596D0) { gfL.pinPresses = wgiPresses.load(std::memory_order_relaxed); chargeWait = true;
      if (cwLogs.fetch_add(1) < 60) { msm2::writeLog("WS_FACE_CHARGE_JUMP event=charging wait_ms=%llu", (unsigned long long)(cm - gfL.chargeWaitMs)); }
      gfL.chargeWaitMs = 0; }
    else if (cm - gfL.chargeWaitMs < 200) chargeWait = true;
    else { if (cwLogs.fetch_add(1) < 60) { msm2::writeLog("WS_FACE_CHARGE_JUMP event=no_charge_state wait_ms=%llu state=0x%llx", (unsigned long long)(cm - gfL.chargeWaitMs), (unsigned long long)kbCs); }
      gfL.chargeWaitMs = 0; } }
  else gfL.chargeWaitMs = 0;
  if (gfL.pinned && !gfL.faceAir && !chargeWait && !sbBlendQpc.load(std::memory_order_relaxed) && (wgiPresses.load(std::memory_order_relaxed) != gfL.pinPresses || kbJump)) {
    { const bool padA = wgiPresses.load(std::memory_order_relaxed) != gfL.pinPresses;
      // M21ag-r2 (log 20261207-231325): the game's first jump step (+0.145-0.152 m world y, along the face) came before
      // the state edge was seen and the arc started from it. A keyboard takeoff starts from the position the MOD wrote in
      // the last tick before the game entered HeroStateJump (at most 6 ticks back, only if it was a face-standing tick).
      unsigned e = gJumpEntryTick.load(), cur = gfTickNo.load(); float back = -1.f;
      if (!padA && e > 0 && cur - e < 6 && gfRestOk[(e - 1) & 7]) { const float* r = gfRestRing[(e - 1) & 7]; const float* tp = mvA ? mvA : p;
        back = std::sqrt((tp[0]-r[0])*(tp[0]-r[0])+(tp[1]-r[1])*(tp[1]-r[1])+(tp[2]-r[2])*(tp[2]-r[2])); std::memcpy(gfL.pLast, r, 12);
        // M21ah-r2 (log 20261208-000246 15:06:12.544): a running keyboard jump down the face took off up the face
        // (dir_up 0.905): the game's first jump step had already been recorded as the newest walk sample. The walk model
        // goes back to that same tick: its velocity/time are restored and later samples are dropped.
        const unsigned ri = (e - 1) & 7; const double wt = gfRestWalkT[ri]; gfL.walk.lastWalk = wt; std::memcpy(gfL.walk.velocity, gfRestWalkV[ri], 12);
        for (unsigned j = 0; j < gfL.walk.used; ++j) if (gfL.walk.ring[j].time > wt) gfL.walk.ring[j].time = -1e9; }
      static unsigned kbLogs = 0; if (kbLogs++ < 200) msm2::writeLog("WS_FACE_JUMP_START trigger=%s class_state=0x%llx ticks_since_entry=%u rest_back_m=%.3f", padA ? "pad_a" : "game_jump_state", (unsigned long long)kbCs, cur - e, back); }
    gfL.landHold=false;gfL.stop.active=false;gfL.cameraLiveUsed=false;gfL.landCarryOn=false;gfL.cameraReason="takeoff_frozen";
    gfL.airSource=gfL.walk.takeoff(qpcSec(now),wgiLx.load(),wgiLy.load(),n0,gfL.airVel);
    // M21w (logs 1/2 of 20261128 14:31-14:34, ids 9-10): a takeoff from standing used the learned stick mapping ("model")
    // and flew toward the ground while the stick pointed to the roof. Without a recent walk the jump goes straight out.
    if(ws::drive::wsFaceJumpHold.load()&&gfL.airSource[0]=='m'){for(float& c:gfL.airVel)c=0.f;gfL.airSource="none_model_off";}
    // M21ab (log 20261129-012930): those straight jumps still went 3.3 m toward the ground: the air steering started a
    // 5 m/s velocity in the (wrong) learned stick direction from zero. A jump without a walk velocity is not steered.
    gfL.airNoSteer=ws::drive::wsFaceJumpHold.load()&&gfL.airSource[0]=='n';
    { const float* tp=mvA ? mvA : p; float d=(tp[0]-p0[0])*n0[0]+(tp[1]-p0[1])*n0[1]+(tp[2]-p0[2])*n0[2]; gfL.jumpRestD=std::fmax(-0.1f,std::fmin(0.1f,d)); }
    gfL.takeoffHistory.freeze(gfL.airMapping,gfL.walk,qpcSec(now),gfL.airSource,wgiLx.load(),wgiLy.load(),n0,gfL.airVel);
    // M21x (log 2 of 14:49-14:50): the M21w "no model takeoff" was undone here, the mapping refilled the velocity and the
    // roofward stick flew 3.3 m toward the ground (14 jumps). Not for "none_model_off".
    if(gfL.airSource[0]!='w' && std::strcmp(gfL.airSource,"none_model_off")!=0 && gfL.airMapping.mappingSource[0]=='w') {
      float direction[3]{};bool mapped=gfL.airMapping.direction(wgiLx.load(),wgiLy.load(),n0,direction);
      float speed=std::fmax(5.f,gfL.walk.meanSpeed(qpcSec(now)));
      for(int i=0;i<3;++i)gfL.airVel[i]=mapped ? direction[i]*speed : 0.f;
    }
    unsigned facingId=gfFacingPressGen.load()==gfL.gen ? gfFacingPressId.load(std::memory_order_acquire) : 0;
    // M21u (owner, log 20261128-225853 ids 1-3): a standing jump facing the roof turned the hero sideways: with no takeoff
    // velocity the facing came from the last walk velocity (12.8 s old, sideways). A standing jump keeps the facing it has.
    { float keep[3]{}; float fu=gfFacingFwdUp.load(),fs=gfFacingFwdSide.load(),up3[3],side3[3];
      bool still=std::hypot(gfL.airVel[0],gfL.airVel[1],gfL.airVel[2])<=0.1f;
      bool useFwd=still&&gfFacingFwdValid.load()&&std::hypot(fu,fs)>0.3f&&faceBasis(n0,up3,side3);
      if(useFwd)for(int i=0;i<3;++i)keep[i]=up3[i]*fu+side3[i]*fs;
      airFacingBegin(!still ? gfL.airVel : useFwd ? keep : gfL.moveVel,n0); }
    gfL.facing.begin(facingId,qpcSec(now),mvA ? mvA : p,gfFacingPressUp.load(),gfFacingPressSide.load());
    // M21cp (R5; log 20261209-062214 21:24:33.16, VERIFIED-RUNTIME): after M21co the face charge release took off with the
    // fixed 1.8 m arc (takeoff_v_n 10.9, plane_d max 1.75 m) after a 1.2 s hold; the same hold on the street rose 40.3 m.
    // A launch within 200 ms of a charge release uses the vanilla ground curve h(hold) (chargeK: 15 m at 0.5 s to 39 m at 1.1 s).
    { float h = 1.8f; const std::uint64_t cr = gfChargeReleaseMs.exchange(0), cms = GetTickCount64();
      if (cr && cms - cr < 200) { const std::uint64_t hold = gfChargeHoldMs.load(); const float k = chargeK(hold); h = 1.8f * k * k;
        msm2::writeLog("WS_FACE_CHARGE_JUMP event=launch hold_ms=%llu height_m=%.1f v_n=%.2f", (unsigned long long)hold, h, std::sqrt(2.f * kGfG * h)); }
      float v = std::sqrt(2.f * kGfG * h); for (int i = 0; i < 3; ++i) gfL.vg[i] = n0[i] * v; for (float& c : gfL.dash) c = 0.f; }
    { float v[3]; for(int i=0;i<3;++i) v[i]=gfL.airVel[i]+gfL.vg[i];
      gfL.jumpTrace.start(qpcSec(now),mvA ? mvA : p,v,wgiLx.load(),wgiLy.load(),gfL.airSource);
      faceJumpTrace("takeoff",mvA ? mvA : p,n0,qpcSec(now)); }
    gfL.zipSeen=gfZipReq.load(std::memory_order_relaxed); // zero is a valid request count, not an uninitialized sentinel
    faceInputLog("WS_FACE_JUMP_INPUT",n0,gfL.airVel,gfL.airSource,qpcSec(now));
    // M10z-r13 (owner irregular run: with no stores the game's own face jump was smooth): the face jump is the game's;
    // the hero stays in the face state (no unpin, no launch, no dash), only world-y drop undo and the wall bound remain.
    gfL.pinPresses = wgiPresses.load(std::memory_order_relaxed);
    gfL.zipUsedAir=false;faAirZipMs.store(0);
    gfFaceJumps.fetch_add(1); gfL.faceJumpT = 0.f; gfL.faceAir = true; gfL.airHandoffOn = false; gfL.airHandoffJump = false; gfL.faceAirT = 0.f; gfFaceLandingTime.store(0);gfFaceTakeoffTime.store(qpcSec(now));
    msm2::writeLog("WS_GRAVITY_FORCE_FACE_JUMP mode=arc_to_normal_own_air_control"); }
  if (gfL.faceJumpT >= 0.f) { gfL.faceJumpT += dt; if (gfL.faceJumpT > 1.6f) gfL.faceJumpT = -1.f;
    else if ((gfL.frames % 10) == 0 && gfFaceJumpLogs.fetch_add(1) < 400)
      msm2::writeLog("WS_FACE_JUMP_SAMPLE t=%.2f game_pos=%.3f,%.3f,%.3f set_pos=%.3f,%.3f,%.3f vg=%.2f,%.2f,%.2f plane_d=%.2f stick=%.2f pinned=%u", gfL.faceJumpT, p[0], p[1], p[2], q[0], q[1], q[2], gfL.vg[0], gfL.vg[1], gfL.vg[2], d, wgiStick.load(), unsigned(gfL.pinned)); }
  // M10z-r3 (log 20261109-000226): on the wall the game treats the face as ground (stand/walk/stairs motions, dy_game 0 on
  // most steps) but drops the hero ~0.5 m on some steps (shaking); the full height freeze also blocked up/down moves.
  // While pinned the game's own position is used; only steps that drop more than 0.1 m in world y are undone, and the
  // hero is kept between the wall (d >= -0.05) and 0.6 m off it.
  // M10z-r14 (log 20261109-103331): the game's own face jump rises in world y along the face (plane_d constant) with world
  // gravity; the drop undo kept only the rise (pulled toward the roof). During a face jump the game's step is rotated
  // from its frame into the face frame (world up -> face normal; R(v) = a x v + a (a.v), a = unit(y x n)), so the jump
  // keeps the game's own arc (height/timing) but leaves the face and comes back; no drop undo while in the air.
  if (gfL.pinned && gfL.faceAir && faceAirHitMs.load() && GetTickCount64() - faceAirHitMs.load() < 600) { for (int i = 0; i < 3; ++i) { q[i] = gfL.pLast[i]; } }   // M21km-r2: the hit ends the arc; the transfer takes over
  else if (gfL.pinned && gfL.faceAir && !sbBlendQpc.load(std::memory_order_relaxed)) {
    // M10z-r18 (log 20261109-174347): during face jumps the game's SetPosition steps were all zero (it does not move the hero),
    // so the face jump is fully ours: launch along the normal (1.8 m), gravity toward the face, in-plane velocity = takeoff
    // walk velocity steered by the learned face mapping (faceAirDir), air A = web zip impulse. The game animates.
    bool takeoffFrame=gfL.faceAirT==0.f;
    float airDt=gfL.stopHop ? std::fmax(0.f,std::fmin(dt,0.35f-gfL.faceAirT)) : dt;
    gfL.faceAirT += dt;
    float st[3]{}; bool mapped=!gfL.stopHop && faceAirDir(n0, st);
    // M21bu (owner item: air input; log 13:19:31, VERIFIED-RUNTIME): a standing face jump (airNoSteer, M21ab) ignored an A
    // pressed only in the air (0.5 s held, 0 m in the plane). M21ab's case was a stick held from the takeoff; once the stick
    // has been neutral in this air, a new input steers like a walking jump.
    if (gfL.airNoSteer && !takeoffFrame && gfMoveMag() < 0.2f) { gfL.airNoSteer = false; static unsigned ul = 0; if (ul++ < 40) msm2::writeLog("WS_FACE_AIR_STEER event=unlocked reason=stick_neutral t=%.3f", gfL.faceAirT); }
    if (mapped && !takeoffFrame && !gfL.airNoSteer) { gfL.airSource=gfL.cameraLiveUsed ? "camera_live":"model"; steerFaceVelocity(gfL.airVel,st,dt,n0); }
    faceZipImpulse(n0,now);
    { const std::uint64_t bm = gfBlockMs.load(), bnow = GetTickCount64();   // M21kv
      if (bm && bnow >= bm && bnow - bm < 250) { const float bn[3] = {gfBlockN[0].load(), gfBlockN[1].load(), gfBlockN[2].load()};
        faceAirBlock(gfL.vg, bn); faceAirBlock(gfL.airVel, bn); faceAirBlock(gfL.dash, bn); } }
    faceAirStep(q,gfL.pLast,gfL.vg,n0,gfL.airVel,gfL.dash,gfL.stopHop ? gfL.hopArc.gravity : kGfG,airDt);
    if(gfL.stopHop)gfL.stopDecel.integrate(q,gfL.pLast,double(gfL.faceAirT-dt),airDt);
    float dq = (q[0] - p0[0]) * n0[0] + (q[1] - p0[1]) * n0[1] + (q[2] - p0[2]) * n0[2];
    float vn = gfL.vg[0] * n0[0] + gfL.vg[1] * n0[1] + gfL.vg[2] * n0[2];
    // M21w (logs 1/2 14:31-14:34): the game ended its air state 0.1 s after our landing only when its own gravity moved the
    // hero the last ~6 cm onto the surface (log 2: plane 6 cm above the surface); where our plane was at/below the surface
    // the hero touched it at once, the game never fell and stayed airborne for ~0.7 s (log 1). Our arc now ends 8 cm above
    // the takeoff rest height and the hold lets the game's own step bring the hero down.
    // M21x (log 1 of 14:45): the game itself moved the hero the last 8 cm onto the surface within 0.1 s and still stayed
    // airborne 0.68 s (10/10 jumps): a small fall is not the landing condition (REJECTED). The arc ends at the plane again.
    // M21y (log 20261129-000210): on a stepped facade (A-2) the game ended its air state 0.07 s after our landing (5/5)
    // while its own gravity was still carrying the hero 0.22 m further onto the real surface over ~0.4 s; on the flat
    // facade (A-1) our landing put the hero on the surface at once and the game stayed airborne 0.72-0.74 s (5/5).
    // Experiment: end the arc 0.25 m above the takeoff rest height and let the game's own fall finish the landing.
    // M21z: the 0.25 m experiment (log 20261129-001745) did not help: the game's own position never moved toward the face
    // during the hold (air end 301 ms into ground locomotion, or still airborne at the 0.8 s cap). Back to the plane.
    float landAt = 0.f;
    // M21nj (owner log 20261217-120254 03:04:03, 03:06:03, 03:06:16, 03:06:31 UTC, VERIFIED-RUNTIME): a face jump past the wall's
    // edge was "landed" on the old plane in empty air and stood there ~1 s: the hold for the game's own air state (~0.3 s),
    // the 0.5 s fall-ignore set again at game_air_end (it undid M21fi), then the 0.2 s contact probe. In the last 40 logs 41 of
    // 44 such landings fell only 0.54-1.74 s later. The arc is no longer landed while the game's face ground is > 1 m away
    // with flag 2: it goes on as a face fall with its own velocity, in the same tick order as the M21kj handover.
    bool noWallArc = false; float nwH = -1.f;
    if (!gfL.stopHop && gfL.faceAirT > 0.1f && dq < landAt + 0.02f && vn <= 0.f && gbAddr > 0x5F4) { std::uint8_t nwF = 0;
      noWallArc = msm2::readMemory(gbAddr-0x5F4+0x440,&nwH,4) && msm2::readMemory(gbAddr-0x5F4+0x45C,&nwF,1) && nwF==2 && std::isfinite(nwH) && nwH>1.f; }
    if (noWallArc) {
      airFacingStep(); airFacingEnd("no_wall"); faceJumpTrace("no_wall",q,n0,qpcSec(now),true); gfL.faceAir = false;
      const float an = gfL.airVel[0]*n0[0]+gfL.airVel[1]*n0[1]+gfL.airVel[2]*n0[2]; float hv[3];
      for (int i = 0; i < 3; ++i) { hv[i] = gfL.vg[i] + gfL.airVel[i] - an*n0[i] + gfL.dash[i]; }
      const float hs = std::hypot(hv[0],hv[1],hv[2]), hk = hs > 30.f ? 30.f/hs : 1.f;
      for (int i = 0; i < 3; ++i) { gfL.airHandoff[i] = std::isfinite(hs) ? hv[i]*hk : 0.f; gfL.dash[i] = 0.f; }
      gfL.airHandoffOn = true; gfL.airHandoffJump = true; const bool nwZip = gfL.zipUsedAir || faAirZipMs.load() != 0; gfL.zipUsedAir=false; faAirZipMs.store(0);
      static std::atomic<unsigned> njLogs{0};
      if (njLogs.fetch_add(1) < 80) msm2::writeLog("WS_FACE_JUMP_LAND event=no_wall_flight ground_h=%.3f zip=%u v=%.2f,%.2f,%.2f air_s=%.2f",nwH,unsigned(nwZip),gfL.airHandoff[0],gfL.airHandoff[1],gfL.airHandoff[2],gfL.faceAirT); }
    else if (dq < landAt && !(ws::drive::wsFaceJumpHold.load() && !gfL.stopHop)) for (int i = 0; i < 3; ++i) q[i] -= dq * n0[i];
    else if (dq < landAt) for (int i = 0; i < 3; ++i) q[i] += (landAt - dq) * n0[i];
    if (gfL.stopHop ? gfL.faceAirT>=0.35f : (!noWallArc && gfL.faceAirT > 0.1f && dq < landAt + 0.02f && vn <= 0.f)) {
      airFacingStep(); const bool zipLanding = !gfL.stopHop && (gfL.zipUsedAir || faAirZipMs.load() != 0);
      if(gfL.stopHop){float landingD=facePlaneDistance(q,p0,n0);for(int i=0;i<3;++i)q[i]-=landingD*n0[i];} gfFaceLandingTime.store(qpcSec(now));gfL.fallIgnoreUntil=qpcSec(now)+0.5;gfL.faceAir = false; gfL.pinT = 0.f; gfL.fallGuard.resetMotion(); for (float& c : gfL.vg) c = 0.f; for (float& c : gfL.dash) c = 0.f;
      // M21fi (run 20261210-205208 11:54:01.8-03.1, VERIFIED-RUNTIME): an A zip from x -155.6 on the lamp wall carried the hero
      // 11.5 m sideways, 8.7 m past the side edge; the arc landed on the plane with no wall there (game ground 22.9 m, flag 2)
      // and the hero hovered 0.7 s (the 0.5 s fall-ignore window, then the fall detector) before the face fall. A landing
      // whose game ground is > 2 m away with flag 2 now lets the walk-off check run at once.
      if(!gfL.stopHop&&gbAddr>0x5F4){ float lgh=-1.f; std::uint8_t lfl=0; msm2::readMemory(gbAddr-0x5F4+0x440,&lgh,4); msm2::readMemory(gbAddr-0x5F4+0x45C,&lfl,1);
        if(lfl==2&&std::isfinite(lgh)&&lgh>2.f){ gfL.fallIgnoreUntil=qpcSec(now); static std::atomic<unsigned> nwLogs{0};
          if(nwLogs.fetch_add(1)<40) msm2::writeLog("WS_FACE_JUMP_LAND event=no_wall ground_h=%.3f flag=2 zip=%u action=no_fall_ignore",lgh,unsigned(zipLanding)); } }
      landCarryArm(n0,qpcSec(now));
      if(gfL.stopHop) { gfL.stopEpisode.landing=qpcSec(now);gfL.stopRotation.landing=qpcSec(now);gfL.stop.landed(qpcSec(now));gfL.stopHop=false;stopHopRun.store(false);gfL.standProbe.begin(qpcSec(now));
        msm2::writeLog("WS_GRAVITY_FORCE_STOP_HOP event=landing apex_m=0.8 airtime_s=%.3f d0=%.3f v=%.3f g_hop=%.3f in_plane_distance=%.4f",qpcSec(now)-gfL.stopHopTakeoff,gfL.hopArc.d0,gfL.hopArc.v,gfL.hopArc.gravity,gfL.stopDecel.distance); }
      gfL.zipUsedAir=false;faAirZipMs.store(0);
      gfFaceMaskLatched.store(false);gfFaceMaskUntil.store(GetTickCount64()+100);
      // M21ag (log 20261207-225543 14:00:46, pad A jump): this arc landing did not set the r8 hand-off time, so the game
      // stayed airborne 294 ms longer. The arc landing is the MOD's face landing as well.
      if(!gfL.stopHop)ffLandMs.store(GetTickCount64());
      // M21t (log 20261128-224113): after this landing the game stayed in its air state 0xB44F0A0 for ~0.30 s (6/6 jumps)
      // and moved the hero world-down (B: 1.6 m slide in 0.2 s, then a growing fall until the walk-off release).
      {std::uintptr_t cs=gHeroClassStateRva.load(),hs=gHeroStateRva.load();
        if(ws::drive::wsFaceJumpHold.load()&&!gfL.stopHop&&(cs==0xB44F0A0||hs==0xB44F0A0)){gfL.landHold=true;std::memcpy(gfL.landP,q,12);gfL.landHoldStart=qpcSec(now);gfL.landAirEnd=0;}
        static unsigned holdLogs=0; if(holdLogs++<60)msm2::writeLog("WS_FACE_JUMP_HOLD event=%s class_state=0x%llx hero_state=0x%llx",gfL.landHold&&!gfL.landAirEnd ? "start":"not_started",(unsigned long long)cs,(unsigned long long)hs);
        faceJumpGravityLog("landing",0.0); if(gfL.landHold){lc::holdMs.store(GetTickCount64()); lc::x000Ms.store(GetTickCount64());}}
      faceFacingLog("landing",true);
      // M21de (owner video 13-29-24, log 20261209-132518 04:26:12.7/18.5/20.7/25.7; runtime 20261209-134805 04:52:04 and
      // 20261209-140157 04:04:46, VERIFIED-RUNTIME): after a landing whose air had the zip, the game turned the hero within
      // ~0.2-0.7 s to face sideways along the face (forward -> +-side, up component 0) and kept it; normal jump landings kept
      // their facing. HYPOTHESIS: the game's zip air action keeps a world-horizontal heading, which on a wall is only +-side.
      // The landing facing is now held (no blend to the game) until stick input, a face change or the pin ends.
      if(zipLanding&&!stopFacingRun.load()&&airFacingRun.load()){gfL.stopRotation.begin(gfL.airFacing.forward,gfL.airFacing.up);stopMaxUp.store(0);stopMaxFwd.store(0);stopExtended.store(0);stopFacingRun.store(true);zipLandHold.store(true);
        static unsigned zlLogs=0;if(zlLogs++<40)msm2::writeLog("WS_FACE_ZIP_LAND_FACING event=hold_start fwd=%.3f,%.3f,%.3f up=%.3f,%.3f,%.3f",gfL.airFacing.forward[0],gfL.airFacing.forward[1],gfL.airFacing.forward[2],gfL.airFacing.up[0],gfL.airFacing.up[1],gfL.airFacing.up[2]);}
      else if(!stopFacingRun.load()){airFacingEnd("face_landing");}
      faceJumpTrace("landing",q,n0,qpcSec(now),true); gfLogPlane("FACE_JUMP_LANDED"); msm2::writeLog("WS_GRAVITY_FORCE_FACE_JUMP_LANDED t=%.2f", gfL.faceAirT); }
    // M21kj (owner rule 2026-12-14): after 6 s the face jump air no longer stops the hero in the air; it hands over to the
    // face fall (walk-off flight) with the jump's current velocity, which keeps the face gravity until a landing or B.
    if (gfL.faceAir && gfL.faceAirT > 6.f) { airFacingEnd("air_timeout"); faceJumpTrace("timeout",q,n0,qpcSec(now),true); gfL.faceAir = false;
      for (int i = 0; i < 3; ++i) { gfL.airHandoff[i] = gfL.vg[i]; }
      gfL.airHandoffOn = true; msm2::writeLog("WS_GRAVITY_FORCE_FACE_JUMP_TIMEOUT action=face_fall v=%.2f,%.2f,%.2f", gfL.vg[0], gfL.vg[1], gfL.vg[2]); }
  } else
  if (gfL.pinned && nmKind) { q[0] = p[0]; q[1] = p[1]; q[2] = p[2]; gfL.vy = 0.f; for (float& c : gfL.vg) c = 0.f;   // M21ia
    const auto vo = vaultOverPlane.ms.load(std::memory_order_acquire); const auto vst = gHeroClassStateRva.load(std::memory_order_relaxed);
    if (vo && nmKind == 1 && GetTickCount64() - vo < 3000 && (vst == 0xB4536F0 || vst == 0xB454C50)) {   // M21li
      const float d = facePlaneDistance(q, vaultOverPlane.p, vaultOverPlane.n);
      if (d < 0.f) { for (int i = 0; i < 3; ++i) q[i] -= d * vaultOverPlane.n[i]; static std::atomic<unsigned> voLogs{0};
        if (voLogs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_VAULT event=over_plane_hold below=%.3f state=0x%llx q=%.3f,%.3f,%.3f", -d, (unsigned long long)vst, q[0], q[1], q[2]); } } }
  else if (gfL.pinned && !sbBlendQpc.load(std::memory_order_relaxed)) {
    q[0] = p[0]; q[1] = p[1]; q[2] = p[2];
    // M13: ordinary downward walking has no speed budget; only a detected fall is undone.
    q[1]=faceGuardY(gfL.pLast,p);
    // M21t: while the game is still airborne after our face-jump landing, the hero stays at the landing point and the game
    // gets a neutral stick (no air control); for 0.5 s after the game's air state ends, world-down steps are undone and
    // the walk-off release is held back. Cap 0.8 s of game air.
    if(gfL.landHold){double tn=qpcSec(now);bool gameAir=gHeroClassStateRva.load()==0xB44F0A0;
      if(gameAir&&!gfL.landAirEnd&&tn-gfL.landHoldStart<0.8){
        // in-plane: the landing point; along the normal: the game's own step toward the surface (never away, never more
        // than 5 cm below the takeoff rest height)
        float dl=(gfL.landP[0]-p0[0])*n0[0]+(gfL.landP[1]-p0[1])*n0[1]+(gfL.landP[2]-p0[2])*n0[2];
        float dg=(p[0]-p0[0])*n0[0]+(p[1]-p0[1])*n0[1]+(p[2]-p0[2])*n0[2];
        float du=std::fmin(dl,std::fmax(dg,gfL.jumpRestD-0.30f));
        for(int i=0;i<3;++i)q[i]=gfL.landP[i]+(du-dl)*n0[i];
        gfFaceMaskUntil.store(GetTickCount64()+60);gfL.fallIgnoreUntil=tn+0.5;
        // M21aa (log 20261129-011730, VERIFIED-RUNTIME): in the gravity component X (block - 0x5F4) the game keeps the
        // height above the ground (X+0x440, measured along the face gravity) and an airborne flag (X+0x45C: 2 in the air,
        // 0 on the ground). On the street it leaves the air state ~4 ms after height ~0.07 / flag 0, with X+0x438 = 0.
        // On the face both read "grounded" at our landing (height 0, flag 0) but X+0x438 stays 0.031 and decays; the game
        // left the air state only when it reached ~0.0085 (494 ms). Experiment: hold X+0x438 at 0 while our hold waits.
        if(ws::drive::wsFaceLandAssist.load()&&gbAddr>0x5F4){ std::uintptr_t xa=gbAddr-0x5F4+0x438; MEMORY_BASIC_INFORMATION mb{};
          float hgt=1.f; std::uint8_t fl=2; float x43c=0; msm2::readMemory(gbAddr-0x5F4+0x440,&hgt,4); msm2::readMemory(gbAddr-0x5F4+0x45C,&fl,1); msm2::readMemory(gbAddr-0x5F4+0x43C,&x43c,4);
          gfL.laFrames++; if(fl!=0)gfL.laFlagBlocked++; if(hgt>=0.05f)gfL.laHeightBlocked++;
          if(fl==0&&hgt<0.05f&&VirtualQuery(reinterpret_cast<void*>(xa),&mb,sizeof mb)&&(mb.Protect&0xff)==PAGE_READWRITE){ float old=0;
            msm2::readMemory(xa,&old,4); *reinterpret_cast<volatile float*>(xa)=0.f; gfL.laWrites++; if(std::fabs(old)>std::fabs(gfL.laMaxOld))gfL.laMaxOld=old; }
          gfL.laLastH=hgt; gfL.laLastFlag=fl; gfL.laLast43c=x43c; }
        static double lastG=0; if(tn-lastG>=0.1){lastG=tn;faceJumpGravityLog("hold",tn-gfL.landHoldStart);}}
      else{if(!gfL.landAirEnd){gfL.landAirEnd=tn;gfL.fallIgnoreUntil=gfL.laFrames&&gfL.laLastFlag==2&&std::isfinite(gfL.laLastH)&&gfL.laLastH>1.f ? tn : tn+0.5;   // M21nj: no ignore without a wall
          
          msm2::writeLog("WS_FACE_JUMP_HOLD event=game_air_end air_after_landing_ms=%.0f state=0x%llx capped=%u assist_frames=%u writes=%u flag_blocked=%u height_blocked=%u max_old_438=%.4f last_height=%.4f last_flag=%u last_43c=%.4f",(tn-gfL.landHoldStart)*1000.0,(unsigned long long)gHeroClassStateRva.load(),unsigned(gameAir),
            gfL.laFrames,gfL.laWrites,gfL.laFlagBlocked,gfL.laHeightBlocked,gfL.laMaxOld,gfL.laLastH,unsigned(gfL.laLastFlag),gfL.laLast43c);
          gfL.laFrames=gfL.laWrites=gfL.laFlagBlocked=gfL.laHeightBlocked=0;gfL.laMaxOld=0;
          faceJumpGravityLog("game_air_end",tn-gfL.landHoldStart);}
        if(tn-gfL.landAirEnd<0.5){if(q[1]<gfL.pLast[1])q[1]=gfL.pLast[1];}
        else{gfL.landHold=false;msm2::writeLog("WS_FACE_JUMP_HOLD event=end state=0x%llx",(unsigned long long)gHeroClassStateRva.load());}}}
    landCarryStep(q,n0,dt,qpcSec(now));
    landFallSettle(q,p0,n0,dt,qpcSec(now));
    fallWrapKick();   // M21ea
    float dq = (q[0] - p0[0]) * n0[0] + (q[1] - p0[1]) * n0[1] + (q[2] - p0[2]) * n0[2];
    // M10z-r13: no 0.6 m cap (game-native face jump)
    float want = dq < -0.05f ? -0.05f : dq > 40.f ? 40.f : dq; for (int i = 0; i < 3; ++i) q[i] += (want - dq) * n0[i];
    gfL.vy = 0.f; for (float& c : gfL.vg) c = 0.f;
  }
  if (sbBlendQpc.load(std::memory_order_relaxed)) { sbBlendStep(); float u2[3]; for (int i = 0; i < 3; ++i) { std::uint32_t b = sgSubBits[i].load(std::memory_order_relaxed); std::memcpy(&u2[i], &b, 4); }
    float want[9] = {-u2[0], -u2[1], -u2[2], u2[0], u2[1], u2[2], u2[0], u2[1], u2[2]}; gbWrite(want); }   // M10z: smooth return per tick
  if (auto ta = gvTestAddr.load(std::memory_order_relaxed)) { FloatStore fs{ta, gfL.vy + gfL.vg[1]}; if (ws_guarded_call(floatStoreCb, &fs)) gvTestWrites.fetch_add(1, std::memory_order_relaxed); }
  if (gfL.stopPushFrame) clampStopPush(q, p0, n0); // also after any impulse; later calls cannot add another normal correction
  if(!gfL.walkoff.active)gfL.stop.limit(q,p0,n0,gfL.pinned,gfL.faceAir,gfL.stopPushFrame,qpcSec(now));
  if(gfL.walkoff.active||walkoffEvent){
    const float* actual=mvA ? mvA : p;float vu=0,total=0;
    for(int i=0;i<3;++i){float v=gfL.walkoff.active ? (q[i]-actual[i])/dt : 0.f;vu+=v*u[i];total+=v*v;if(gfL.walkoff.active&&std::isfinite(v))gfFallVel[i].store(v);}
    if(gfL.walkoff.active&&total>0.f&&std::isfinite(total))gfFallVelMs.store(GetTickCount64());   // M21km
    float planar=std::sqrt(std::fmax(0.f,total-vu*vu)),distance=facePlaneDistance(q,p0,n0);
    gfFallUp.store(vu);gfFallPlanar.store(planar);gfFallTime.store(gfL.walkoff.elapsed);
    gfWalkoffSpeed.store(std::sqrt(total));gfWalkoffDistance.store(distance);gfWalkoffFrames.store(gfL.walkoff.frames);
    if(walkoffEvent)msm2::writeLog("WS_FACE_FALL event=%s reason=%s t=%.3f v_u=%.3f v_plane=%.3f plane_d=%.3f frames=%u",walkoffEvent==1 ? "release":"land",walkoffEvent==1 ? "world_down_window_acceleration" : walkoffEvent==2 ? "game_fall_ended":"original_face_plane",gfL.walkoff.elapsed,vu,planar,distance,gfL.walkoff.frames);
    // M21gx (run 20261211-153420 06:36:27.4-37:22, VERIFIED-RUNTIME): a face fall past a building corner (up 0.943,-0.332,0)
    // met nothing and went on for 55 s at 30 m/s: 1.5 km out of the map and 540 m up. A face fall of > 3 s with no game
    // ground in reach (height > 1000 = none) for its last second is cancelled like B (world gravity back over 1 s).
    // M21hb: the same run kept passing under buildings, so the ground was never out of reach for 1 s until 224.9 m. A face
    // fall of more than 150 m is cancelled the same way.
    // M21kj (owner rule 2026-12-14): a fall, flight or swing keeps the face gravity until it lands on another face or the
    // ground, or until B, however far or long it goes. M21gx (3 s without game ground) and M21hb (150 m) no longer cancel;
    // they only log, so a long flight can still be read in the log.
    { static double groundT=0; static std::atomic<unsigned> gxLogs{0}; const double ts=qpcSec(now); float gh=0.f;
      static bool farLogged=false; if(!gfL.walkoff.active)farLogged=false;
      else if(!farLogged&&distance< -150.f){farLogged=true;if(gxLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_FALL event=far_continue t=%.2f plane_d=%.1f",gfL.walkoff.elapsed,distance);}
      if(!gfL.walkoff.active||gbAddr<=0x5F4||!msm2::readMemory(gbAddr-0x5F4+0x440,&gh,4)||(std::isfinite(gh)&&gh<1000.f))groundT=ts;
      else if(gfL.walkoff.elapsed>3.f&&ts-groundT>1.0){
        groundT=ts;
        if(gxLogs.fetch_add(1)<40)msm2::writeLog("WS_FACE_FALL event=no_ground_continue t=%.2f plane_d=%.1f ny=%.3f",gfL.walkoff.elapsed,distance,n0[1]);
      } }
    if(gfL.walkoff.active&&gfL.walkFrame.gameValid&&gfL.walkoff.frames%5==0&&gfL.walkoff.logs<300){++gfL.walkoff.logs;
      float along=0;for(int i=0;i<3;++i)along+=gfL.walkFrame.gameStep[i]*u[i];float tangent[3];for(int i=0;i<3;++i)tangent[i]=gfL.walkFrame.gameStep[i]-along*u[i];
      msm2::writeLog("WS_FACE_FALL event=sample reason=fall t=%.3f v_u=%.3f v_plane=%.3f plane_d=%.3f game_step_y=%.6f game_step_u=%.6f game_step_plane=%.6f game_step_valid=%u",gfL.walkoff.elapsed,vu,planar,distance,gfL.walkFrame.gameStep[1],along,std::hypot(tangent[0],tangent[1],tangent[2]),unsigned(gfL.walkFrame.gameValid));}
  }
  bool positionApplied=mvB!=nullptr;
  if (mvB) {   // M10z-r9: landing also when the sweep stops our motion into the face for 3 calls
    float an = (mvA[0] - p0[0]) * n0[0] + (mvA[1] - p0[1]) * n0[1] + (mvA[2] - p0[2]) * n0[2];
    float vn = gfL.vg[0] * n0[0] + gfL.vg[1] * n0[1] + gfL.vg[2] * n0[2];
    // M10z-r19 (log 20261111-165651 test 2: landed at d = 0.87 m, hero kept the fall state): only the mover path may use it.
    if (!gfL.walkoff.active && ws::drive::wsGravityMover.load(std::memory_order_relaxed) && !gfL.pinned && gfL.left && vn < -1.f && std::fabs(an - gmB.lastAn) < 0.005f) { if (++gmB.n >= 3) { gfL.pinned = true; gfL.pinT = 0; gfL.fallGuard.resetMotion(); gfL.pinPresses = wgiPresses.load(); for (float& c : gfL.vg) c = 0.f; gfL.vy = 0.f;
        gfL.stop.landed(qpcSec(now)); gfLogPlane("WALL_LANDED"); msm2::writeLog("WS_GRAVITY_FORCE_WALL_LANDED t=%.2f plane=mover_sweep_blocked d=%.2f", gfL.t, an); } }
    else gmB.n = 0;
    gmB.lastAn = an;
    for (int i = 0; i < 3; ++i) gfL.lastCorr[i] = q[i] - p[i];
    std::memcpy(mvB, q, 12); }
  // M10z-r12 (owner irregular run: after a hold ended without restoring the block the hero walked and jumped on the
  // face with no snag or shaking): stores without a correction raced with the game's own write (read old -> game step ->
  // our store of the old position). Only positions that differ from the read one are stored.
  else if (std::fabs(q[0] - p[0]) + std::fabs(q[1] - p[1]) + std::fabs(q[2] - p[2]) < 1e-4f) { gfSkippedStores.fetch_add(1, std::memory_order_relaxed); }
  else { if (!gfWritePos(tr, q)) { gfReadFails.fetch_add(1); return; } positionApplied=true; }
  gfWrites.fetch_add(1, std::memory_order_relaxed); gfFrames.fetch_add(1, std::memory_order_relaxed);
  gfDyGameSum.store(gfDyGameSum.load(std::memory_order_relaxed) + dyGame, std::memory_order_relaxed);
  gfPinnedNow.store(gfL.pinned,std::memory_order_relaxed);
  { float mv=std::hypot(gfL.moveVel[0],gfL.moveVel[1],gfL.moveVel[2]);bool ok=gfL.pinned&&!gfL.faceAir&&gfL.moveDirT<0.3f&&mv>1.f&&std::isfinite(mv)&&gHeroClassStateRva.load()!=0xB45D6B0&&gHeroClassStateRva.load()!=0xB454950;
    if(ok){float d[3]={gfL.moveDir[0],gfL.moveDir[1],gfL.moveDir[2]};float dn=d[0]*n0[0]+d[1]*n0[1]+d[2]*n0[2];for(int i=0;i<3;++i)d[i]-=dn*n0[i];
      float l=std::hypot(d[0],d[1],d[2]);if(l>0.5f){for(int i=0;i<3;++i){gfEdgeP[i].store(q[i]);gfEdgeDir[i].store(d[i]/l);gfEdgeN[i].store(n0[i]);gfLastWalk.dir[i]=d[i]/l;}gfLastWalk.speed=mv;gfLastWalk.t=qpcSec(now);}else ok=false;}
    // M21hu (run 20261211-212624 12:53:33.515-34.419, VERIFIED-RUNTIME): the walk model measures against the face's up direction. A level
    // face (cornice underside 0,-1,0) has none, so no walk was ever recorded there: at its edge the LB wrap found no direction (`fall_kick
    // started=0`), started 0.64 s late after a 1 m fall, found no wall and WS was cancelled. On a level face the travel now comes
    // from the game's own steps (walk state, stick held, averaged over about 4 frames, kept for 0.3 s like the model's).
    // M21hu-r1 (run 20261211-221701 13:34:17.550, VERIFIED-RUNTIME: no level_face_walk line): gfL.frameDt is only set with a model walk and is 0 after
    // every re-pin, so the rule never ran; it now uses this frame's dt.
    if(!ok&&gfL.pinned&&!gfL.faceAir&&std::fabs(n0[1])>0.95f){ static float lv[3]{}; static double lt=-1; const double tn=qpcSec(now);
      if(gfL.walkFrame.gameValid&&dt>0.002f&&gHeroClassStateRva.load()==0xB4519A0&&gfMoveMag()>0.25f){ const float* g=gfL.walkFrame.gameStep; const float gn=g[0]*n0[0]+g[1]*n0[1]+g[2]*n0[2];
        const float k=tn-lt>0.2?1.f:0.25f; for(int i=0;i<3;++i)lv[i]+=k*((g[i]-gn*n0[i])/dt-lv[i]); lt=tn; }
      const float l=std::hypot(lv[0],lv[1],lv[2]); static std::atomic<unsigned> lvLogs{0}; static double lvLog=0;
      if(lt>=0&&tn>=lt&&tn-lt<0.3&&l>1.f&&l<12.f){ ok=true; for(int i=0;i<3;++i){gfEdgeP[i].store(q[i]);gfEdgeDir[i].store(lv[i]/l);gfEdgeN[i].store(n0[i]);gfLastWalk.dir[i]=lv[i]/l;} gfLastWalk.speed=l; gfLastWalk.t=lt;
        if(tn-lvLog>2&&lvLogs.fetch_add(1)<20){lvLog=tn;msm2::writeLog("WS_FACE_EDGE_WRAP event=level_face_walk dir=%.3f,%.3f,%.3f speed=%.2f",lv[0]/l,lv[1]/l,lv[2]/l,l);} } }
    gfEdgeValid.store(ok,std::memory_order_relaxed); }
  gfFaceAirNow.store(gfL.faceAir,std::memory_order_relaxed);
  gfAir.store(!gfL.pinned || gfL.faceAir,std::memory_order_relaxed);
  gfL.walkFrame.applied(p,positionApplied ? q : p,gfL.pinned && !gfL.faceAir);
  if (gfL.pinned && !gfL.faceAir) faceMoveSample(gfL.pLast, p, q, "first");
  if ((gfL.frames % 25) == 1 && gfL.holdLogs < 60 && gfSampleLogs.fetch_add(1) < 2000 && ++gfL.holdLogs)   // M10z-r5: 60 per hold
    msm2::writeLog("WS_GRAVITY_FORCE_SAMPLE frame=%u dt_ms=%.1f game_pos=%.3f,%.3f,%.3f dy_game=%.4f set_pos=%.3f,%.3f,%.3f vg=%.2f,%.2f,%.2f vy=%.2f plane_d=%.2f up=%.3f,%.3f,%.3f locked=%u model=%u",
      gfL.frames, dt * 1000.f, p[0], p[1], p[2], dyGame, q[0], q[1], q[2], gfL.vg[0], gfL.vg[1], gfL.vg[2], gfL.vy, d, u[0], u[1], u[2], unsigned(locked), unsigned(gfL.model));
  std::memcpy(gfL.pLast, q, 12);
  { unsigned k = gfTickNo.load(); std::memcpy(gfRestRing[k & 7], q, 12); gfRestOk[k & 7] = gfL.pinned && !gfL.faceAir;
    gfRestWalkT[k & 7] = gfL.walk.lastWalk; std::memcpy(gfRestWalkV[k & 7], gfL.walk.velocity, 12); gfTickNo.store(k + 1); }
}
// M10u: velocity search (one hold): phase 1 sweeps committed private read-write regions (<= 512 MiB each, <= 3 s) for
// floats within 0.6 of the game's current vertical speed (< -6 m/s); phase 2 re-reads them 3 times at 100 ms and keeps
// those that changed and still match (0.4). Later holds test one survivor each (gvTestAddr). Read-only search.
std::atomic<int> gvState{0};   // 0 idle, 1 searching, 2 have candidates, 3 done
std::uintptr_t gvCand[16]{}; std::atomic<unsigned> gvCandN{0}, gvNext{0};
std::atomic<std::uintptr_t> gvHero{0};
std::mutex gvMu; std::vector<std::uintptr_t> gvP1; std::vector<float> gvP1Last; int gvRounds = 0;
// M10u-r2 (log 20261108-165727): phase 1 took 1.7-2.3 s and every hold ended before a check ran (rounds=0). Checks now
// continue in later holds: each needs a fresh game vertical speed < -6 m/s; 3 checks (100 ms apart) in total.
bool gvFallStep(float a, float b, double dt) { if (!(a < -1.f && a > -60.f && b < -1.f && b > -60.f)) return false; float e = float(-33.0 * dt), d = b - a; return std::fabs(d - e) < 0.35f + 0.3f * std::fabs(e); }
DWORD WINAPI gvVerify(void*) {
  std::lock_guard<std::mutex> g(gvMu);
  gvState.store(5);
  // M10v: refresh the values first (they may come from an earlier hold), then up to 3 fall-rule checks ~100 ms apart.
  auto tl = qpcNow(); for (std::size_t i = 0; i < gvP1.size(); ++i) msm2::readMemory(gvP1[i], &gvP1Last[i], 4);
  while (gvRounds < 3 && !gvP1.empty()) { Sleep(100); if (!gfOn.load()) break; auto tn = qpcNow(); double dt = qpcSec(tn - tl); tl = tn; ++gvRounds;
    std::vector<std::uintptr_t> keep; std::vector<float> kl;
    for (std::size_t i = 0; i < gvP1.size(); ++i) { float f; if (!msm2::readMemory(gvP1[i], &f, 4)) continue; if (gvFallStep(gvP1Last[i], f, dt)) { keep.push_back(gvP1[i]); kl.push_back(f); } }
    gvP1.swap(keep); gvP1Last.swap(kl);
    msm2::writeLog("WS_VELOCITY_SEARCH phase=2 check=%d dt_ms=%.0f remaining=%zu", gvRounds, dt * 1000.0, gvP1.size()); }
  if (gvP1.empty()) { gvState.store(0); return 0; }   // nothing left: a new search in a later hold (<= 4)
  if (gvRounds < 3) { gvState.store(4); return 0; }   // continue in the next hold
  auto hero = gvHero.load(), tr = gfTransform.load();
  unsigned n = 0; for (std::size_t i = 0; i < gvP1.size() && n < 16; ++i) { gvCand[n++] = gvP1[i];
    msm2::writeLog("WS_VELOCITY_CANDIDATE idx=%u addr=0x%llx hero_off=%lld transform_off=%lld value=%.3f", n - 1, (unsigned long long)gvP1[i], (long long)(gvP1[i] - hero), (long long)(gvP1[i] - tr), gvP1Last[i]); }
  msm2::writeLog("WS_VELOCITY_SEARCH survivors=%zu listed=%u", gvP1.size(), n);
  gvCandN.store(n); gvState.store(2);
  return 0;
}
// M10v (log 20261108-172911): the step-based speed estimate jumped (e.g. -9.7 -> -19.7 m/s in 0.1 s) and every check
// emptied the list. Search without the estimate: while the hero falls inside the game, its vertical speed changes by
// about -g * dt. Batches of <= 32 MiB are read twice ~40 ms apart (QPC-timed); floats in [-60, -1] whose change matches
// -33 m/s^2 * dt (tolerance 0.35 + 30 %) are kept. Checks: the same rule over ~100 ms steps.
// M10w (logs 20261108 A/B): one hold covered only 68-755 MB before it ended; the sweep now resumes at the next address
// in later holds until the whole address space was read once, collecting candidates; regions > 512 MiB are no longer
// skipped; the two reads are 25 ms apart.
std::uintptr_t gvResume = 0; std::vector<std::uintptr_t> gvAcc; std::size_t gvAccBytes = 0;
DWORD WINAPI gvSearch(void*) {
  std::vector<std::uintptr_t> cand; cand.reserve(20000); std::vector<float> last;
  auto t0 = qpcNow(); std::size_t bytes = 0; unsigned regions = 0; std::vector<void*> stacks;   // allocations with a guard page = thread stacks
  struct Piece { std::uintptr_t a; std::size_t n; }; std::vector<Piece> pieces;
  for (std::uintptr_t a = 0x10000; a < 0x7FFFFFFF0000ull;) {
    MEMORY_BASIC_INFORMATION mb{}; if (!VirtualQuery(reinterpret_cast<void*>(a), &mb, sizeof mb)) break;
    auto base = reinterpret_cast<std::uintptr_t>(mb.BaseAddress); auto end = base + mb.RegionSize; a = end;
    if (mb.State == MEM_COMMIT && (mb.Protect & PAGE_GUARD)) { stacks.push_back(mb.AllocationBase); continue; }
    if (std::find(stacks.begin(), stacks.end(), mb.AllocationBase) != stacks.end()) continue;
    if (mb.State != MEM_COMMIT || mb.Type != MEM_PRIVATE || (mb.Protect & 0xff) != PAGE_READWRITE) continue;
    ++regions; for (std::uintptr_t c = base; c < end; c += (32u << 20)) pieces.push_back({c, std::min<std::size_t>(32u << 20, end - c)}); }
  std::vector<float> A, B;
  std::size_t pi0 = 0; while (pi0 < pieces.size() && pieces[pi0].a < gvResume) ++pi0;
  std::size_t pi = pi0;
  for (; pi < pieces.size() && gvAcc.size() + cand.size() < 20000 && gfOn.load() && qpcSec(qpcNow() - t0) < 4.0;) {
    std::size_t first = pi, total = 0; while (pi < pieces.size() && total + pieces[pi].n <= (32u << 20)) total += pieces[pi++].n;
    if (pi == first) total = pieces[pi++].n;
    A.resize(total / 4); B.resize(total / 4);
    auto ta = qpcNow(); std::size_t off = 0; for (std::size_t k = first; k < pi; ++k) { if (!msm2::readMemory(pieces[k].a, A.data() + off / 4, pieces[k].n)) std::memset(A.data() + off / 4, 0, pieces[k].n); off += pieces[k].n; }
    Sleep(25);
    auto tb = qpcNow(); off = 0; for (std::size_t k = first; k < pi; ++k) { if (!msm2::readMemory(pieces[k].a, B.data() + off / 4, pieces[k].n)) std::memset(B.data() + off / 4, 0, pieces[k].n); off += pieces[k].n; }
    double dt = qpcSec(tb - ta); bytes += total; off = 0;
    for (std::size_t k = first; k < pi && cand.size() < 20000; ++k) { std::size_t n = pieces[k].n / 4;
      for (std::size_t i = 0; i < n; ++i) if (gvFallStep(A[off / 4 + i], B[off / 4 + i], dt)) { cand.push_back(pieces[k].a + i * 4); if (cand.size() >= 20000) break; }
      off += pieces[k].n; } }
  std::vector<float>().swap(A); std::vector<float>().swap(B);
  bool complete = pi >= pieces.size(); gvResume = complete ? 0 : pieces[pi].a; gvAccBytes += bytes;
  gvAcc.insert(gvAcc.end(), cand.begin(), cand.end());
  msm2::writeLog("WS_VELOCITY_SEARCH sweep regions=%u this_hold_mb=%zu total_mb=%zu new=%zu collected=%zu complete=%u next=0x%llx ms=%.0f", regions, bytes >> 20, gvAccBytes >> 20, cand.size(), gvAcc.size(), unsigned(complete), (unsigned long long)gvResume, qpcSec(qpcNow() - t0) * 1000.0);
  if (!complete && gvAcc.size() < 20000) { gvState.store(0); return 0; }   // continue the sweep in the next hold
  cand.swap(gvAcc); gvAcc.clear(); gvAccBytes = 0; gvResume = 0;
  unsigned p1 = unsigned(cand.size());
  last.resize(cand.size()); for (std::size_t i = 0; i < cand.size(); ++i) msm2::readMemory(cand[i], &last[i], 4);
  msm2::writeLog("WS_VELOCITY_SEARCH phase=1 rule=fall_step regions=%u bytes_mb=%zu candidates=%u game_vy_est=%.2f ms=%.0f", regions, bytes >> 20, p1, gfVyGame.load(), qpcSec(qpcNow() - t0) * 1000.0);
  { std::lock_guard<std::mutex> g(gvMu); gvP1.swap(cand); gvP1Last.swap(last); gvRounds = 0; }
  gvState.store(gvP1.empty() ? 0 : 4);   // M10u-r2: the checks run during this or a later hold (address stays valid for the hero)
  if (!gvP1.empty()) gvVerify(nullptr);
  return 0;
}
// M10s (log 20261108-113806): the hero setter is called only in bursts (17 calls in tests 1-6, substituted_calls=0),
// so the force never ran from the detour. It now runs on its own thread (~500 Hz high-resolution waitable timer, only
// while a hold has the force on). Each tick re-bases on the current position, so a tick lost to the game's own write
// only drops that tick's correction.
// M21bl (R6, M21bj scan in log 20261208-183531, VERIFIED-RUNTIME): three copies of one follow point in the camera manager
// (+0x88, +0xDC, +0x1F0) stay within 0.17 m of the hero on the ground, lag 0.6-1.1 m in a face jump (3-5 m travel) and up
// to 7.9 m in the face zip (10.9 m at 18 m/s): the camera follows that point with a speed-dependent lag, so the zip and fast
// MOD air leave the hero behind / out of view. During MOD air (face air, released fall) the point is pulled to at most
// 1.0 m from the final hero position of each SetPosition frame (the face-jump lag is kept). F8 stops it.
extern std::atomic<std::uintptr_t> gmHero;
namespace m21bl { constexpr float kLag = 1.0f, kLagN = 0.35f; constexpr unsigned kOffs[5] = {0x88, 0x94, 0xDC, 0xE8, 0x1F0};   // M21bl-r3: +0x94/+0xE8 held the game's value (r2)
std::atomic<unsigned> frames{0}, writes{0}, modeForces{0}; std::atomic<float> maxLag{0.f}; std::uintptr_t okMgr{}; }
void camFollowClamp(const float* hp) {
  using namespace m21bl;
  // M21in (run 20261212-023748 17:43:36.66-.94, VERIFIED-RUNTIME): the game's climb over an obstacle uses follow mode 3 too. On a wall the point ran 1.37 m ahead along the
  // world's up and went back to the hero in one frame at the end of the climb (4.8 degrees on the screen, 1.0 m nearer). The climb on a face uses the same rule as MOD air.
  const bool climb = nativeMoveNow.load(std::memory_order_relaxed) == 1 && gfOn.load(std::memory_order_relaxed);
  if (!(gfFaceAirNow.load(std::memory_order_relaxed) || gfAir.load(std::memory_order_relaxed) || climb) || killed.load(std::memory_order_relaxed)) return;
  if (!std::isfinite(hp[0] + hp[1] + hp[2])) return;
  const std::uintptr_t m = ws_camref_this; if (!m || m > UINTPTR_MAX - 0x400) return;
  if (m != okMgr) { MEMORY_BASIC_INFORMATION mb{};
    if (!VirtualQuery(reinterpret_cast<void*>(m), &mb, sizeof mb) || mb.State != MEM_COMMIT || (mb.Protect & 0xff) != PAGE_READWRITE || (mb.Protect & PAGE_GUARD) ||
        reinterpret_cast<std::uintptr_t>(mb.BaseAddress) + mb.RegionSize < m + 0x200) return;
    okMgr = m; }
  const unsigned fr = frames.fetch_add(1, std::memory_order_relaxed);
  // M21bp (R6, VERIFIED-STATIC + M21bo runtime): air follow mode 3 keeps the follow point at a held world height (the
  // function at 0x1065E50 blends it only while mode 3/4), so a fast face jump or zip leaves the hero out of view. During
  // MOD air the mode is set back to 0 (ground/hold follow, the value seen on the face hold) before the camera update.
  { std::uint32_t md = 0xFFFFFFFF;
    if (msm2::readMemory(m + 0x80, &md, 4) && md == 3) { *reinterpret_cast<volatile std::uint32_t*>(m + 0x80) = 0; modeForces.fetch_add(1, std::memory_order_relaxed); } }
  // M21bl-r1 diagnostic: every 4th MOD-air frame (<= 240 lines) the point before our write, our last write, and the hero
  // mover's current/desired positions (obj+0x110/+0x11C): overwritten by the game or not, and what it chases.
  { static float lastW[3]{NAN, NAN, NAN}; static unsigned lines = 0;
    if ((fr & 3) == 0 && lines < 240) { float p[3]{NAN, NAN, NAN}, mc[3]{NAN, NAN, NAN}, md[3]{NAN, NAN, NAN}; msm2::readMemory(m + 0x88, p, 12);
      const std::uintptr_t mo = gmHero.load(std::memory_order_relaxed); if (mo) { msm2::readMemory(mo + 0x110, mc, 12); msm2::readMemory(mo + 0x11C, md, 12); }
      // M21bn (VERIFIED-STATIC): the follow point is written at RVA 0x106620E (M21bm watch) from the output of 0x105F4D0,
      // whose base value is the translation (+0x30) of the matrix at [[manager+0x10]], then adjusted by mode [manager+0x80].
      std::uintptr_t q = 0, mx = 0; float sp[3]{NAN, NAN, NAN}; std::uint32_t mode = 0xFFFFFFFF;
      if (msm2::readMemory(m + 0x10, &q, 8) && q > 0x10000 && msm2::readMemory(q, &mx, 8) && mx > 0x10000) msm2::readMemory(mx + 0x30, sp, 12);
      msm2::readMemory(m + 0x80, &mode, 4);
      ++lines; msm2::writeLog("WS_CAM_FOLLOW_TRACE f=%u hero=%.2f,%.2f,%.2f p=%.2f,%.2f,%.2f last_w=%.2f,%.2f,%.2f src=0x%llx src_pos=%.2f,%.2f,%.2f mode=%u transform=0x%llx",
        fr, hp[0], hp[1], hp[2], p[0], p[1], p[2], lastW[0], lastW[1], lastW[2], (unsigned long long)mx, sp[0], sp[1], sp[2], mode, (unsigned long long)gfTransform.load()); (void)mc; (void)md; }
    // M21bl-r2: when the point no longer holds our last write (the game copied its own value in), search the manager
    // (0x2000 bytes), its depth-1 objects (64 x 0x400) and the setter camera object (0x1000) for the same vector:
    // that is the game's internal follow state (<= 16 searches, <= 24 hits each).
    { static unsigned searches = 0; float g[3]; const std::uintptr_t cam = setRcx.load(std::memory_order_relaxed);
      if (searches < 16 && std::isfinite(lastW[0]) && msm2::readMemory(m + 0x88, g, 12) && std::isfinite(g[0] + g[1] + g[2]) &&
          std::fabs(g[0] - lastW[0]) + std::fabs(g[1] - lastW[1]) + std::fabs(g[2] - lastW[2]) > 0.5f) {
        ++searches; unsigned hits = 0; static float buf[0x2000 / 4];
        auto look = [&](const char* where, unsigned idx, std::uintptr_t base, const float* f, unsigned count) {
          for (unsigned k = 0; k + 2 < count && hits < 24; ++k) {
            if (std::fabs(f[k] - g[0]) < 0.05f && std::fabs(f[k + 1] - g[1]) < 0.05f && std::fabs(f[k + 2] - g[2]) < 0.05f) { ++hits;
              msm2::writeLog("WS_CAM_SRC search=%u where=%s%u base=0x%llx off=0x%x v=%.3f,%.3f,%.3f hero=%.2f,%.2f,%.2f", searches, where, idx, (unsigned long long)base, k * 4, f[k], f[k + 1], f[k + 2], hp[0], hp[1], hp[2]); } } };
        if (msm2::readMemory(m, buf, sizeof buf)) { look("mgr", 0, m, buf, 0x2000 / 4);
          unsigned o = 0; for (unsigned k = 0; k < 0x400 / 8 && o < 64; ++k) { std::uintptr_t q; std::memcpy(&q, reinterpret_cast<const char*>(buf) + k * 8, 8);
            if (q < 0x10000 || q > 0x7FFFFFFFFFFFull || (q & 7)) continue;
            float ob[0x400 / 4]; if (msm2::readMemory(q, ob, sizeof ob)) { look("obj", k * 8, q, ob, 0x400 / 4); }
            ++o; } }
        if (cam && cam < UINTPTR_MAX - 0x1000) { static float cb[0x1000 / 4]; if (msm2::readMemory(cam, cb, sizeof cb)) look("cam", 0, cam, cb, 0x1000 / 4); }
        msm2::writeLog("WS_CAM_SRC search=%u done hits=%u game=%.3f,%.3f,%.3f last_w=%.3f,%.3f,%.3f", searches, hits, g[0], g[1], g[2], lastW[0], lastW[1], lastW[2]); } }
    float w0[3]; if (msm2::readMemory(m + 0x88, w0, 12)) { const float d0[3] = {w0[0] - hp[0], w0[1] - hp[1], w0[2] - hp[2]}; const float l0 = std::sqrt(d0[0] * d0[0] + d0[1] * d0[1] + d0[2] * d0[2]);
      const float s0 = l0 > kLag && l0 <= 30.f ? kLag / l0 : 1.f; for (int i = 0; i < 3; ++i) lastW[i] = hp[i] + d0[i] * s0; } }
  for (unsigned o : kOffs) { float t[3]; if (!msm2::readMemory(m + o, t, 12) || !std::isfinite(t[0] + t[1] + t[2])) continue;
    const float d[3] = {t[0] - hp[0], t[1] - hp[1], t[2] - hp[2]}; const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (l > maxLag.load(std::memory_order_relaxed)) maxLag.store(l, std::memory_order_relaxed);
    if (l > 30.f) continue;   // > 30 m: not the follow point (other use of the field), leave it
    // M21ds (owner videos WEBZIP.mp4 0.4-0.7 s / ZIP-CAMERACONTROL.mp4 0.8-1.1 s, reproduced in run 20261209-183656
    // 09:43:21.75-22.09 with screen captures, VERIFIED-RUNTIME): at the face-jump peak (1.8 m off the face) where the
    // air zip starts, the point lagged 1.0 m (our clamp) to 1.8 m (game frames) below the hero along the face normal and
    // the hero left the top of the screen. The lag along the face normal is now clamped to 0.35 m (in-plane lag 1.0 m kept).
    float c[3] = {d[0], d[1], d[2]}; bool changed = false;
    const float fn[3] = {gfN0[0].load(std::memory_order_relaxed), gfN0[1].load(std::memory_order_relaxed), gfN0[2].load(std::memory_order_relaxed)};
    const float fl = std::sqrt(fn[0] * fn[0] + fn[1] * fn[1] + fn[2] * fn[2]);
    if (gfOn.load(std::memory_order_relaxed) && std::fabs(fl - 1.f) < 0.05f) { const float dn = c[0] * fn[0] + c[1] * fn[1] + c[2] * fn[2];
      if (std::fabs(dn) > kLagN) { const float cut = dn - std::copysign(kLagN, dn); for (int i = 0; i < 3; ++i) c[i] -= cut * fn[i]; changed = true; } }
    const float lc = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
    if (lc > kLag) { const float s = kLag / lc; for (int i = 0; i < 3; ++i) c[i] *= s; changed = true; }
    if (!changed) continue;
    volatile float* w = reinterpret_cast<volatile float*>(m + o);
    for (int i = 0; i < 3; ++i) w[i] = hp[i] + c[i];
    writes.fetch_add(1, std::memory_order_relaxed); }
}
void camModeLog() {   // M21bo diagnostic: transitions of the follow mode [manager+0x80] with the MOD/game state (<= 120 lines)
  static std::uint32_t last = 0xFFFFFFFF; static unsigned lines = 0; const std::uintptr_t m = ws_camref_this; if (!m || lines >= 120) return;
  std::uint32_t mode = 0xFFFFFFFF; std::uint8_t f50 = 0, f51 = 0;
  if (!msm2::readMemory(m + 0x80, &mode, 4)) { return; }
  msm2::readMemory(m + 0xD0, &f50, 1); msm2::readMemory(m + 0xD1, &f51, 1);
  if (mode == last) { return; }
  last = mode; ++lines;
  msm2::writeLog("WS_CAM_MODE mode=%u flags50=0x%02x flags51=0x%02x face_air=%u air=%u gf_on=%u pinned=%u ws=%u state=0x%llx", mode, unsigned(f50), unsigned(f51), unsigned(gfFaceAirNow.load()), unsigned(gfAir.load()),
    unsigned(gfOn.load()), unsigned(gfPinnedNow.load()), unsigned(engagedManager.load() != 0 && GetTickCount64() - lastWsMs.load() < 150), (unsigned long long)gHeroClassStateRva.load());
}
void camFollowLog() {   // worker: one line per MOD air
  static bool was = false; const bool air = gfFaceAirNow.load() || gfAir.load();
  if (was && !air) { static unsigned n = 0; const unsigned f = m21bl::frames.exchange(0), w = m21bl::writes.exchange(0); const float ml = m21bl::maxLag.exchange(0.f); const unsigned mf = m21bl::modeForces.exchange(0);
    if (f && n++ < 60) msm2::writeLog("WS_CAM_FOLLOW event=air_end frames=%u writes=%u mode_forces=%u max_lag_m=%.2f clamp_m=%.1f", f, w, mf, ml, m21bl::kLag); }
  was = air;
}
std::atomic<bool> gfThreadRunning{false};
DWORD WINAPI gfThread(void*) {
  HANDLE t = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
  while ((gfOn.load() || sbBlendQpc.load()) && !killed.load()) {   // M10z-r11: also the orientation-only blend after B
    gfStep();
    if (t) { LARGE_INTEGER due; due.QuadPart = -10000; if (SetWaitableTimer(t, &due, 0, nullptr, nullptr, FALSE)) { WaitForSingleObject(t, 20); continue; } }
    Sleep(1);
  }
  if (t) CloseHandle(t);
  gfThreadRunning.store(false);
  return 0;
}
// M10z-r15: Transform::SetPosition (RVA 0x2CFC900, VERIFIED-STATIC) is hooked; for the hero Transform during a hold the
// written position is computed there (current = Transform+0x30 before the write, desired = the game's value), on the game
// thread, so no un-corrected position is ever written or rendered. The thread idles while these calls arrive (< 50 ms).
constexpr std::uintptr_t kSetPosRva = 0x2CFC900;
constexpr char kSetPosSha[] = "dd430faca4c8564914096244a42d4e5caff91ee98a2d2b9e66caf2df702b88b9";   // first 64 bytes
using SetPos2Fn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t);
SetPos2Fn sp2Orig{}; std::atomic<std::uint64_t> sp2HeroCalls{0}, sp2Edits{0};
extern std::atomic<std::int64_t> gmQpc;
void postPivotClamp(float* b) noexcept {
  const double until = gpUntil.load(std::memory_order_relaxed); if (until == 0) return;
  // M21ig (run 20261212-001443 15:20:50.87-51.14, VERIFIED-RUNTIME): 0.35 s after a pivot the hero walked on to the next face (72 deg) and 1.6 m up it; the anchor of the
  // pivot was still on and put him back in one frame. A new face request ends it.
  const bool next = gpSeq.load() != geReqSeq.load();
  if (next || qpcSec(qpcNow()) >= until) { gpUntil.store(0); msm2::writeLog("WS_FACE_EDGE_WRAP event=pivot_anchor_end clamps=%u next_face=%u", gpClamps.load(), unsigned(next)); return; }
  float a[3], n[3]; for (int i = 0; i < 3; ++i) { a[i] = gpAnchor[i].load(); n[i] = gpN[i].load(); }
  const float rn = (b[0] - a[0]) * n[0] + (b[1] - a[1]) * n[1] + (b[2] - a[2]) * n[2]; if (!std::isfinite(rn)) return;
  for (int i = 0; i < 3; ++i) { b[i] = a[i] + rn * n[i]; }
  gpClamps.fetch_add(1, std::memory_order_relaxed);
}
// M21gm trace (read-only): per hero SetPosition call from the wrap request for 1.2 s: written position, hero Transform up,
// requested up, camera up (degrees turned from the old normal), camera yaw/pitch and the follow point distance.
struct WrapTraceRec { float t, p[3], upA, wantA, camA, yaw, pitch, follow; unsigned phase; };
constexpr unsigned kWtCap = 400; WrapTraceRec wtRec[kWtCap]; std::atomic<std::int64_t> wtQpc{0}; std::atomic<unsigned> wtN{0}; unsigned wtOut{}, wtWraps{}; float wtFrom[3]{};
void wrapTraceArm(const float* from) { if (wtQpc.load() || wtWraps >= 12) return; ++wtWraps; std::memcpy(wtFrom, from, sizeof wtFrom); wtN.store(0); wtOut = 0; wtQpc.store(qpcNow(), std::memory_order_release); }
void wrapTraceSample(std::uintptr_t tr, const float* p, unsigned phase) noexcept {
  const auto q0 = wtQpc.load(std::memory_order_acquire); if (!q0) return;
  const double t = qpcSec(qpcNow() - q0); const unsigned n = wtN.load(std::memory_order_relaxed); if (t > 1.2 || n >= kWtCap) return;
  auto deg = [](const float* v) { const float l = std::hypot(v[0], v[1], v[2]); if (!(l > 0.1f)) return -1.f; return std::acos(std::fmax(-1.f, std::fmin(1.f, (v[0] * wtFrom[0] + v[1] * wtFrom[1] + v[2] * wtFrom[2]) / l))) * 57.29578f; };
  WrapTraceRec& r = wtRec[n]; r.t = float(t); r.phase = phase; std::memcpy(r.p, p, 12);
  float v[3]{}, a[2]{NAN, NAN}; r.upA = msm2::readMemory(tr + 0x10, v, 12) ? deg(v) : -1.f;
  for (int i = 0; i < 3; ++i) { std::uint32_t b = sgSubBits[i].load(std::memory_order_relaxed); std::memcpy(&v[i], &b, 4); } r.wantA = deg(v);
  r.camA = deg(camUp);
  const auto mv = setRcx.load(std::memory_order_relaxed); if (mv > 0x10000 && mv < UINTPTR_MAX - 0x400) msm2::readMemory(mv + 0x2CC, a, 8); r.yaw = a[0]; r.pitch = a[1];
  const auto m = ws_camref_this; r.follow = -1.f; if (m > 0x10000 && m < UINTPTR_MAX - 0x400 && msm2::readMemory(m + 0x88, v, 12)) r.follow = std::hypot(v[0] - p[0], v[1] - p[1], v[2] - p[2]);
  wtN.store(n + 1, std::memory_order_release);
}
void wrapTraceDump() {   // worker tick: <= 8 lines per tick, after the window closed
  const auto q0 = wtQpc.load(); if (!q0 || qpcSec(qpcNow() - q0) < 1.3) return;
  const unsigned n = wtN.load(std::memory_order_acquire);
  for (unsigned k = 0; k < 8 && wtOut < n; ++k) { char b[1200]; int at = 0;
    for (unsigned j = 0; j < 8 && wtOut < n; ++j, ++wtOut) { const auto& r = wtRec[wtOut];
      at += std::snprintf(b + at, sizeof b - at, "%s%.4f,%u,%.3f,%.3f,%.3f,%.1f,%.1f,%.1f,%.3f,%.3f,%.2f", j ? ";" : "", r.t, r.phase, r.p[0], r.p[1], r.p[2], r.upA, r.wantA, r.camA, r.yaw, r.pitch, r.follow); if (at > 1050) { ++wtOut; break; } }
    msm2::writeLog("WS_WRAP_TRACE wrap=%u of=%u r=%s", wtWraps, n, b); }
  if (wtOut >= n) wtQpc.store(0);
}
// M21gt: after the pivot the hero is kept at least on the carried run (half speed -> full in 0.1 s, 0.3 s in all) while the
// stick is held and the game sees a wall under him; the game's own walk takes over as soon as it is ahead.
// M21hd (run 20261211-170237 08:04:20.58-22.14, VERIFIED-RUNTIME): an LB sprint wrap onto a 2 m wide face with an inner corner
// at its end: 0.15 s after the pivot the game reported the wall ahead (WR request, normal 0,0,1) and then set the hero back
// by 0.1-0.25 m per frame, but the carry put him forward again and through that wall; the next edge was found inside the
// building (no wall, WS cancelled). The carry now ends at such a request or when the game sets the hero back.
std::atomic<std::int64_t> gcyQpc{0}; float gcyA[3]{}, gcyF[3]{}, gcyV{}, gcyAdd{}, gcyLast{};
void carryStart(const float* p) {
  for (int i = 0; i < 3; ++i) { gcyA[i] = p[i]; gcyF[i] = gePivot.f[i]; } gcyV = gePivot.v; gcyAdd = 0.f; gcyLast = 0.f; gcyWallAhead.store(false); for (int i = 0; i < 3; ++i) gcyDir[i].store(gcyF[i]); gcyQpc.store(qpcNow(), std::memory_order_release);
}
void carryStep(float* b) noexcept {
  const auto q0 = gcyQpc.load(std::memory_order_acquire); if (!q0) return;
  const float t = float(qpcSec(qpcNow() - q0)); const char* why = nullptr; std::uint8_t fl = 0xFF; float gh = -1.f;
  if (gbAddr > 0x5F4) { msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &fl, 1); msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); }
  const float same = gfN0[0].load() * gcyF[0] + gfN0[1].load() * gcyF[1] + gfN0[2].load() * gcyF[2];
  if (t >= 0.3f) why = "done"; else if (!gfOn.load() || gfFaceAirNow.load() || std::fabs(same) > 0.2f) why = "hold_changed";
  else if (std::hypot(wgiLx.load(), wgiLy.load()) < 0.3f) why = "stick_released"; else if (fl == 2 && !(gh < 1.f)) why = "no_ground";
  const float bf = (b[0] - gcyA[0]) * gcyF[0] + (b[1] - gcyA[1]) * gcyF[1] + (b[2] - gcyA[2]) * gcyF[2];
  if (!why && gcyWallAhead.load()) why = "wall_ahead"; else if (!why && bf < gcyLast - 0.05f) why = "pushed_back";   // M21hd
  if (why) { gcyQpc.store(0); msm2::writeLog("WS_FACE_EDGE_WRAP event=carry_end reason=%s t=%.3f speed=%.2f added_m=%.3f", why, t, gcyV, gcyAdd); return; }
  const float c = gcyV * (t < 0.1f ? kCarryStart * t + (1.f - kCarryStart) * 5.f * t * t : 0.05f * (1.f + kCarryStart) + (t - 0.1f));
  const float add = std::fmin(c - bf, 0.25f); gcyLast = bf + std::fmax(add, 0.f);
  if (!(add > 0.f)) return;
  for (int i = 0; i < 3; ++i) b[i] += add * gcyF[i];
  gcyAdd += add;
}
// M21ho (run 20261211-193617 10:54:20.146-.489, VERIFIED-RUNTIME): stick released in the acute corner between the cornice slope and its
// underside; the game's idle (ground_h -0.152, flag 1: the capsule inside its ground) pushed the hero 1.07 m up the slope through the
// underside in 0.35 s. No ground in there: pinned fall, stuck cancel after 3 s (the same push as in M21gu). While a pinned hero is in
// the face idle 0xB4595E0 with a neutral stick and no MOD movement runs, he stays within 0.1 m of where the idle began (in the face
// plane; along the normal nothing changes).
void idleAnchor(float* b) noexcept {
  static bool on = false; static float a[3]{}; static bool logged = false; static std::atomic<unsigned> logs{0};
  if (!gfOn.load() || !gfPinnedNow.load() || gfFaceAirNow.load() || gfWalkoffActive.load() || stopHopRun.load() || geTransfer.load() || gePivot.on.load() || ggQpc.load() || gcyQpc.load() || rgQpc.load() || killed.load()
      || gHeroClassStateRva.load() != 0xB4595E0 || gfMoveMag() > 0.1f || !std::isfinite(b[0] + b[1] + b[2])) { on = false; return; }
  if (!on) { on = true; logged = false; for (int i = 0; i < 3; ++i) a[i] = b[i]; return; }
  const float n[3] = {gfN0[0].load(), gfN0[1].load(), gfN0[2].load()}; float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
  const float h = d[0] * n[0] + d[1] * n[1] + d[2] * n[2]; for (int i = 0; i < 3; ++i) d[i] -= h * n[i];
  const float l = std::hypot(d[0], d[1], d[2]); constexpr float kIdleMax = 0.1f; if (!(l > kIdleMax)) return;
  if (l > 3.f) { on = false; return; }   // moved by something else (load, script): not a push
  for (int i = 0; i < 3; ++i) b[i] -= d[i] * (1.f - kIdleMax / l);
  if (!logged) { logged = true; if (logs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_IDLE_ANCHOR event=held moved_m=%.3f dir=%.2f,%.2f,%.2f a=%.3f,%.3f,%.3f", l, d[0] / l, d[1] / l, d[2] / l, a[0], a[1], a[2]); }
}
void glideClamp(float* b) noexcept {   // M21gp
  const auto q0 = ggQpc.load(std::memory_order_acquire); if (!q0) return;
  const double t = qpcSec(qpcNow() - q0) / ggSec; const float x = t > 1.0 ? 1.f : t < 0.0 ? 0.f : float(t), in = ggH * x * x * (3.f - 2.f * x);
  const float same = gfN0[0].load() * ggN[0] + gfN0[1].load() * ggN[1] + gfN0[2].load() * ggN[2];
  if (!gfOn.load() || gfFaceAirNow.load() || !(same > 0.99f)) { ggQpc.store(0); msm2::writeLog("WS_FACE_EDGE_WRAP event=glide_end reason=hold_changed calls=%u", ggCalls); return; }
  float a[3]; for (int i = 0; i < 3; ++i) { a[i] = ggA[i] - in * ggN[i]; }
  const float rn = (b[0] - a[0]) * ggN[0] + (b[1] - a[1]) * ggN[1] + (b[2] - a[2]) * ggN[2]; if (!std::isfinite(rn)) return;
  for (int i = 0; i < 3; ++i) { b[i] -= rn * ggN[i]; gfP0[i].store(a[i]); }
  ++ggCalls; if (t >= 1.0) { ggQpc.store(0); msm2::writeLog("WS_FACE_EDGE_WRAP event=glide_end reason=done calls=%u", ggCalls); }
}
// M21gy (run 20261211-153420 06:35-06:36, camera node sampled outside the game, VERIFIED-RUNTIME; follow calculation at RVA
// 0x105F4D0, VERIFIED-STATIC): in mode 0 the camera follows the hero moved along his up to the height of the last ground
// point (X+0x6A0). In a wrap that point stays on the old wall while the up turns, so the follow point left the hero by up
// to 0.8 m (all of it along his up) and he went 10 deg over the screen and back within 0.35 s. During the pivot, and up to
// 0.6 s after it while the game still has him in the air, the point goes with the hero; its start offset fades out.
void camGroundPoint(const float* hp, float fade, std::int64_t key = 0) noexcept {
  static std::int64_t seen = 0; static float off[3]{}; if (gbAddr <= 0x5F4 || !std::isfinite(hp[0] + hp[1] + hp[2])) return;
  const std::uintptr_t a = gbAddr - 0x5F4 + 0x6A0; float v[3]; const std::int64_t q0 = key ? key : gePivot.qpc0.load();
  if (!msm2::readMemory(a, v, 12) || !std::isfinite(v[0] + v[1] + v[2]) || std::hypot(v[0] - hp[0], v[1] - hp[1], v[2] - hp[2]) > 8.f) return;
  if (q0 != seen) { seen = q0; for (int i = 0; i < 3; ++i) off[i] = v[i] - hp[i];
    static std::atomic<unsigned> gyLogs{0}; if (gyLogs.fetch_add(1) < 40) msm2::writeLog("WS_CAM_GROUND_POINT event=start off=%.3f,%.3f,%.3f", off[0], off[1], off[2]); }
  for (int i = 0; i < 3; ++i) { FloatStore fs{a + 4u * unsigned(i), hp[i] + off[i] * fade}; if (!ws_guarded_call(floatStoreCb, &fs)) return; }
}
void camGroundPointAfter(const float* hp) noexcept {
  if (const auto cq = ggCamQpc.load(std::memory_order_relaxed)) {   // M21hc
    const double ct = qpcSec(qpcNow() - cq) / ggSec; std::uint8_t cf = 0xFF;
    if (!gfOn.load() || gfFaceAirNow.load() || gePivot.on.load() || gbAddr <= 0x5F4 || ct > 1.5 || !msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &cf, 1) || cf != 2) ggCamQpc.store(0);
    else { const float x = ct > 1.0 ? 1.f : ct < 0.0 ? 0.f : float(ct); camGroundPoint(hp, 1.f - x * x * (3.f - 2.f * x), cq); return; } }
  const std::uint64_t ss = geSettleStartMs.load(), ms = GetTickCount64(); if (!ss || ms < ss || ms - ss > 600 || !gfOn.load() || gfFaceAirNow.load() || gbAddr <= 0x5F4) return;
  std::uint8_t fl = 0xFF; if (msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &fl, 1) && fl == 2) camGroundPoint(hp, 0.f);
}
// M21hz: rays on the game thread, at most one round per 8 ms while a face hold is on.
// (a) After every turn onto a new face (geReqSeq) three rays look for that face 2.2 / 3.5 / 5 m along the way the hero will go: all found = a
//     long face, the 3.5 m one missing = a short one (a step). The camera (CamStep) uses it.
// (b) While the hero walks on a face, two rays look ahead at 0.35 m and 1.3 m above the face: what stands in the way and how high it is (log only for now).
ws::rays::Queries rayQ; std::atomic<bool> raysOn{false};
struct RayObstacle { std::uint64_t ms{}; float dist{}, n[3]{}, p[3]{}; bool low{}, high{}; }; RayObstacle rayObs; std::atomic<unsigned> rayLogs{0}, rayFirst{0};
// M21ik: the last obstacle the hero can climb on the face he runs on (written on the hero thread in rayFrame, read in the game's parkour request)
struct VaultSeen { std::mutex mu; ws::vault::Step s; float foot[3]{}, speed{}, ah0{}; bool push{}; std::uint64_t ms{}, keepMs{}; } vaultSeen; std::atomic<unsigned> vaultLogs{0};
// M21ly: an obstacle of vault height (<= 2.2 m) was seen with its front edge within 1.5 m of p.
// M21md (log 20261216-081230 23:29:43.375 UTC): blocked under the east wall cornice (height 0.95) for 60 s after its sighting,
// the 5 s limit had passed and the automatic wrap took the 52 deg chamfer under it, where W gave no travel. A blocked hero
// does not see the obstacle again, so the sighting counts for 60 s (still within 1.5 m of its edge); LB still wraps.
// M21md-r1 (log 20261216-094522 00:54:29.672 UTC): blocked 99 s under it, the 60 s had passed and the wrap took the chamfer.
// While the blocked hero's contact stays near that edge, the sighting is kept alive (keepMs, not the vault request's age).
// M21md-r2: an idle hero has no contact (the push makes it), so idle time still ran the 60 s out; the edge distance tells the
// same obstacle, the limit is now 10 min.
// M21nr (36 skips in 45 logs of 2026-12-16..26, VERIFIED-RUNTIME): 12 of them stood against another surface than the seen obstacle (the
// street under a wall, a side wall; contact normal . obstacle direction -0.23 to 0.77, a real front gives -0.5 to -1.0): running down a
// wall the hero ran in place on the street for 1-1.6 s. A flat floor or a vertical face that is not that obstacle's front is no obstacle.
bool vaultObstacleNear(const float* p, std::uint64_t ms, const float* cn) { std::lock_guard<std::mutex> lk(vaultSeen.mu);
  if (cn && (std::fabs(cn[1]) < 0.3f || cn[1] >= 0.7f) && ws::vault::dot(cn, vaultSeen.s.dir) > -0.4f) return false;
  const std::uint64_t last = std::max(vaultSeen.ms, vaultSeen.keepMs);
  const bool isNear = vaultSeen.ms && ms >= last && ms - last < 600000 && vaultSeen.s.height <= 2.2f && std::hypot(p[0] - vaultSeen.s.edge[0], p[1] - vaultSeen.s.edge[1], p[2] - vaultSeen.s.edge[2]) < 1.5f;
  if (isNear) vaultSeen.keepMs = ms;
  return isNear; }
// M21ie (run 20261211-233734 14:41:39.7, VERIFIED-RUNTIME): the hero stood 0.9 m deep between two 45 deg walls after a wrap, the camera 4 m to the side: a wall in
// the line, and the game pulled the camera from 4.2 m to 0.7 m in four frames (43 deg on the screen). The line from the camera to the hero's coming place is now
// checked: at every turn onto a new face for the end of that turn, else every 150 ms for the place 0.35 s ahead. A blocked line turns the view (pitch first, yaw only
// with the stick released, because the walk follows the camera).
void mountProbe(const float* p, std::uint64_t ms); std::uintptr_t camClearImage = 0; std::atomic<unsigned> ccLogs{0};
void camClearCheck(const float* p, const float* vel, std::uint64_t ms, const float* turnEnd, const float* turnN) {
  using namespace ws::camclear; static ws::rays::Ray ray[kViews]; static float dist[kViews]{}, azS[3]{}, nS[3]{}, eS[3]{}, pitchS = 0; static bool wait = false, full = false, turn = false; static int cur = 0, freeRuns = 0, blocked = 0; static std::uint64_t next = 0, quiet = 0;
  auto drop = [&] { cur = 0; freeRuns = 0; wait = false; for (auto& r : ray) r.pending = false; camClear.wantPitch.store(0); camClear.wantYaw.store(0); camClear.gotYaw.store(0); };
  if (!ws::settings::cameraClear.load(std::memory_order_relaxed)) { if (cur) drop(); return; }
  if (camClear.player.exchange(false)) { if (ccLogs.fetch_add(1) < 200) msm2::writeLog("WS_CAMERA_CLEAR event=player_camera"); drop(); }
  if (ms < camClear.quietUntilMs.load()) return;
  const bool pivot = gePivot.on.load(); if (!gfOn.load() && !pivot && !turnEnd) { if (cur && !sbBlendQpc.load()) { drop(); } return; }
  const bool stick = gfMoveMag() > 0.25f;
  auto send = [&](int k) { const View v = kView[k]; dist[k] = -1.f; ray[k].pending = false; if ((k && v.yaw != 0.f && stick) || (k && pitchS + v.pitch > kMaxPitch)) return;
    float a[3], b[3]; line(eS, nS, azS, pitchS + v.pitch, v.yaw, a, b); if (rayQ.submit(ray[k], a, b, 20 + k)) dist[k] = -2.f; };
  if (wait && !turnEnd) {
    bool all = true; for (int k = 0; k < kViews; ++k) if (ray[k].pending) { ws::rays::Hit h; const int r = rayQ.collect(ray[k], h); if (r == -1) { all = false; continue; } dist[k] = r == 1 ? h.distance + kSkip : r == 0 ? kDistance : -1.f; }
    if (!all) return;
    wait = false; if (dist[0] < 0) return;
    if (!turn && cur == 0) { blocked = dist[0] < kFree ? blocked + 1 : 0; if (blocked == 1) { next = ms + 100; return; } }   // one blocked check may be a person or a car
    if (!turn && ms < quiet) { next = ms + 150; return; }
    if (!full && dist[0] < kFree) { full = true; wait = true; for (int k = 1; k < kViews; ++k) send(k); return; }
    const int was = cur; cur = pick(dist, cur, freeRuns);
    if (cur != was) { quiet = ms + 1000; blocked = 0; const View v = kView[cur]; camClear.gotYaw.store(0); camClear.wantPitch.store(v.pitch); camClear.wantYaw.store(v.yaw);
      if (ccLogs.fetch_add(1) < 200) msm2::writeLog("WS_CAMERA_CLEAR event=%s view=%d was=%d turn=%u pitch=%.2f free=%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f n=%.3f,%.3f,%.3f p=%.3f,%.3f,%.3f", cur ? "turn" : "restore", cur, was, unsigned(turn), pitchS, dist[0], dist[1], dist[2], dist[3], dist[4], dist[5], dist[6], nS[0], nS[1], nS[2], eS[0], eS[1], eS[2]); }
    next = ms + 150; return; }
  if (!turnEnd && (ms < next || pivot || camUpTurning.load(std::memory_order_relaxed))) return;
  float v[9]; if (!camClearImage || !msm2::readMemory(camClearImage + 0xC2F0FA0 - 0x18, v, sizeof v)) return; for (float x : v) if (!std::isfinite(x)) return;
  if (std::fabs(std::hypot(v[0], v[1], v[2]) - 1.f) > 0.02f || std::hypot(v[6] - p[0], v[7] - p[1], v[8] - p[2]) > 14.f || !camUpValid) return;
  float u[3] = {camUp[0], camUp[1], camUp[2]}, f[3]; for (int i = 0; i < 3; ++i) { nS[i] = turnEnd ? turnN[i] : gfN0[i].load(); eS[i] = turnEnd ? turnEnd[i] : p[i] + 0.35f * vel[i]; } if (!ws::rays::unit(nS) || !ws::rays::unit(u)) return;
  rotateMinimal(u, nS, v, f); const float s = -(f[0] * nS[0] + f[1] * nS[1] + f[2] * nS[2]); for (int i = 0; i < 3; ++i) azS[i] = f[i] + s * nS[i];
  const float l = std::hypot(azS[0], azS[1], azS[2]); if (!(l > 0.2f)) return; for (float& c : azS) c /= l;
  pitchS = std::asin(std::fmax(-1.f, std::fmin(1.f, s))) - camClear.gotPitch.load(); turn = turnEnd != nullptr;
  if (cur && kView[cur].yaw != 0.f && std::fabs(camClear.wantYaw.load() - camClear.gotYaw.load()) < 0.02f) { camClear.wantYaw.store(0); camClear.gotYaw.store(0); cur = 0; }   // a finished yaw turn is the new normal view
  full = turn; wait = true; for (int k = 0; k < kViews; ++k) { ray[k].pending = false; dist[k] = -1.f; } send(0); if (full) for (int k = 1; k < kViews; ++k) send(k); else if (cur) send(cur);
}
// M21km-r2 (log 20261214-131759 04:22:41.3-42.0 UTC, VERIFIED-RUNTIME): a face jump up the post face went through the
// cornice slope (y 6.65 -> 9.4 at z 115.3): the MOD arc writes the position and nothing checks it. During the face-jump arc
// a game ray from the body centre along the velocity looks for a face ahead; a steep (> 50 deg), non-roof face that faces
// the travel ends the arc and transfers there like an air landing (owner spec 2026-12-14).
std::atomic<unsigned> fahLogs{0};
// M21kq (owner 2026-12-14: small objects such as cars and awnings are excluded from the no-LB air transfer; only big faces).
// Before a jump/fall hit transfers, four rays 1.5 m out on the hit plane (both in-plane axes) must find the same plane
// (normal within 20 deg, within 0.35 m of it) at least three times. Fewer: a small object, no transfer for 1.5 s.
struct FaceSizeCheck { ws::rays::Ray r[4]; float n[3]{}, p[3]{}; std::uint64_t ms{}; int hits{}, done{}, verdict{}; } faceSize;
std::atomic<std::uint64_t> faceSmallMs{0}; std::atomic<float> faceSmallN[3]{}, faceSmallP[3]{};
constexpr float kFaceSizeOff = 1.5f;
bool faceSizeSame(const float* n, const float* p) {
  const auto& z = faceSize; const float c = n[0] * z.n[0] + n[1] * z.n[1] + n[2] * z.n[2];
  return c > 0.97f && std::hypot(p[0] - z.p[0], p[1] - z.p[1], p[2] - z.p[2]) < 3.f; }
// 1 = big face, -1 = small object, 0 = rays out, ask again next frame.
int faceSizeVerdict(const float* n, const float* p, std::uint64_t ms) {
  auto& z = faceSize;
  if (!rayQ.enabled()) return 1;
  if (z.ms && ms - z.ms < 1500 && faceSizeSame(n, p)) {
    if (z.verdict) return z.verdict;
    for (int k = 0; k < 4; ++k) { if (!z.r[k].pending) continue; ws::rays::Hit h; const int r = rayQ.collect(z.r[k], h);
      if (r == -1 && ms - z.ms < 120) continue;
      if (r == -1) z.r[k].pending = false;
      ++z.done; if (r == 1) { const float c = h.n[0] * z.n[0] + h.n[1] * z.n[1] + h.n[2] * z.n[2];
        const float d = (h.p[0] - z.p[0]) * z.n[0] + (h.p[1] - z.p[1]) * z.n[1] + (h.p[2] - z.p[2]) * z.n[2];
        if (c > 0.94f && std::fabs(d) < 0.35f) ++z.hits; } }
    if (z.done < 4) return 0;
    z.verdict = z.hits >= 3 ? 1 : -1;
    if (z.verdict < 0) { faceSmallMs.store(ms); for (int i = 0; i < 3; ++i) { faceSmallN[i].store(z.n[i]); faceSmallP[i].store(z.p[i]); } }
    if (fahLogs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_AIR_HIT event=size verdict=%s hits=%d of=4 off=%.1f n=%.3f,%.3f,%.3f point=%.3f,%.3f,%.3f wait_ms=%llu", z.verdict > 0 ? "big" : "small", z.hits, kFaceSizeOff, z.n[0], z.n[1], z.n[2], z.p[0], z.p[1], z.p[2], (unsigned long long)(ms - z.ms));
    return z.verdict; }
  for (int k = 0; k < 4; ++k) z.r[k].pending = false;
  z = FaceSizeCheck{}; for (int i = 0; i < 3; ++i) { z.n[i] = n[i]; z.p[i] = p[i]; } z.ms = ms;
  const float ref[3] = {std::fabs(n[1]) < 0.9f ? 0.f : 1.f, std::fabs(n[1]) < 0.9f ? 1.f : 0.f, 0.f};
  float a[3] = {n[1] * ref[2] - n[2] * ref[1], n[2] * ref[0] - n[0] * ref[2], n[0] * ref[1] - n[1] * ref[0]}; const float al = std::hypot(a[0], a[1], a[2]);
  if (!(al > 0.1f)) return 1;
  for (int i = 0; i < 3; ++i) a[i] /= al;
  const float b[3] = {n[1] * a[2] - n[2] * a[1], n[2] * a[0] - n[0] * a[2], n[0] * a[1] - n[1] * a[0]};
  const float* ax[4] = {a, a, b, b}; const float sg[4] = {1.f, -1.f, 1.f, -1.f}; int sent = 0;
  for (int k = 0; k < 4; ++k) { float f[3], t[3]; for (int i = 0; i < 3; ++i) { const float o = p[i] + sg[k] * kFaceSizeOff * ax[k][i]; f[i] = o + 0.8f * n[i]; t[i] = o - 0.8f * n[i]; }
    if (rayQ.submit(z.r[k], f, t, 30 + k)) { ++sent; } else { ++z.done; } }
  if (!sent) { z.verdict = 1; return 1; }
  return 0;
}
bool faceSmallRecent(const float* n, const float* p, std::uint64_t ms) {
  const std::uint64_t sm = faceSmallMs.load(); if (!sm || ms - sm > 1500) return false;
  const float m[3] = {faceSmallN[0].load(), faceSmallN[1].load(), faceSmallN[2].load()}, q[3] = {faceSmallP[0].load(), faceSmallP[1].load(), faceSmallP[2].load()};
  return n[0] * m[0] + n[1] * m[1] + n[2] * m[2] > 0.94f && std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]) < 4.f; }
// M21kr (log 20261214-210834 12:16:21.9-22.9 UTC, VERIFIED-RUNTIME): at the foot of the lamp building side (n 0.344,0,0.939)
// the written positions took the hero through the street (y 0.85 -> -3.645) and the face fall flew him 2.8 km under the
// city; the street never stopped him. Owner 2026-12-14: in the face air the hero passes through other buildings. While the
// gravity is a wall's (|n.y| < 0.3), a downward crossing of a floor (r1 below) glides the hero back onto it in 0.25 s (the
// ground restore) and WS ends like B (world gravity, standing on it).
void vaultNoStartCheck(std::uint64_t ms);
std::uint64_t ufCancelAt = 0; void underFloorCancelAt(std::uint64_t ms) { ufCancelAt = ms; }
void underFloorGuard(const float* p, std::uint64_t ms) {
  // M21kr-r1 (log 20261214-215642 13:08:09.9 and 13:08:55.7 UTC, VERIFIED-RUNTIME): the first rule (floor 0.25-1.0 m above
  // the feet, two rays) fired at a wall foot under an overhang (floor y 2.50 over feet y 2.30, n 0,1,0) and ended WS like B.
  // It now looks for a crossing instead: one game ray from the feet at the last check (+0.05 m up) to the feet now; an
  // up-facing hit (n.y > 0.7) that the feet are now 0.15 m or more below means the hero went down through that floor.
  static ws::rays::Ray r; std::uint64_t& cancelAt = ufCancelAt; static float prev[3]{}, from[3]{}, to[3]{}; static bool havePrev = false; static std::atomic<unsigned> logs{0};
  if (rgHoldEnd.load() && !gfOn.load()) { rgQpc.store(0); rgHoldEnd.store(false); }
  if (cancelAt) { if (!rgQpc.load() || ms - cancelAt >= 270) { cancelAt = 0; havePrev = false; if (gfOn.load() && !killed.load()) wgiBTaps.fetch_add(1);
      if (logs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_UNDER_FLOOR event=cancel_like_b"); } return; }
  // M21ng (log 20261217-072412 22:37:43.317-47.701 UTC, VERIFIED-RUNTIME): held under an underside (gravity up, n 0,-1,0) the
  // hero jumped and swung off it; that motion is downward and went 14 m through the street (y 4.9 -> -11.3), then the upward
  // gravity pulled him back up through it and 60 m into the sky. The guard now runs for every gravity except a floor-like
  // one (n.y > 0.3, where a downward crossing is an ordinary landing), so a ceiling hold is covered too.
  if (!gfOn.load() || killed.load() || gfN0[1].load() > 0.3f || sbBlendQpc.load() || geTransfer.load() || gePivot.on.load() || rgQpc.load() || nativeMoveNow.load() != 0) { r.pending = false; havePrev = false; return; }
  if (r.pending) { ws::rays::Hit h; const int k = rayQ.collect(r, h); if (k == -1) return;
    if (k == 1 && h.n[1] > 0.7f && from[1] - to[1] > 0.f) { float hp[3]; const auto htr = gfTransform.load(std::memory_order_relaxed);
      if (htr && msm2::readMemory(htr + 0x30, hp, 12) && std::isfinite(hp[0] + hp[1] + hp[2]) && h.p[1] - hp[1] >= 0.15f && h.p[1] - hp[1] < 6.f) {
        // M21ln (log 20261215-173204 08:37:59.596-08:38:00.286 UTC, VERIFIED-RUNTIME): 0.4 s after the wall-cross guard had glided
        // the hero 1 m down from a ledge underside (n 0.52,-0.85,0.06) this guard found him 0.31 m under the band's top and
        // ended WS like B. Under the floor because of our own glide is not a fall through it: lift onto it, keep WS.
        const std::uint64_t gb = gGlideBackMs.load(std::memory_order_relaxed); const bool afterGlide = gb && ms >= gb && ms - gb < 1500;
        // M21ml (log 20261216-054706 20:53:11.108-.666 UTC, VERIFIED-RUNTIME): standing pinned on the east wall (up -1,0,0) the hero
        // walked down into a ledge that stands 0.85 m out of the wall (top y 9.25, 0.6 m below the feet); 0.3 s later this guard
        // found the feet 0.18 m under its top and ended WS like B. On the face that top is a wall in the way (as a waist-high
        // wall on the street), not a fall through a floor. A pinned walk (no face air, no walk-off fall) now stops on it: the
        // glide puts the feet 0.35 m in front of it (above it) and WS stays on. A step seen by the vault rays within 0.6 s and
        // under 1.2 m deep is left to the vault (as M21lo).
        const bool walk = gfPinnedNow.load() && !gfFaceAirNow.load() && !gfWalkoffActive.load();
        const std::uint64_t vs = gVaultSeenMs.load(std::memory_order_relaxed);
        if (walk && vs && ms >= vs && ms - vs < 600 && h.p[1] - hp[1] < 1.2f) { if (logs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_UNDER_FLOOR event=skip_vault depth=%.3f seen_ms=%llu", h.p[1] - hp[1], (unsigned long long)(ms - vs)); return; }
        const bool ours = afterGlide || walk;
        for (int i = 0; i < 3; ++i) { rgA[i] = hp[i]; rgB[i] = h.p[i]; } rgB[1] = h.p[1] + (walk ? 0.35f : 0.03f); rgWalkGlide.store(walk); rgHoldEnd.store(!ours); if (walk) gGlideBackMs.store(ms, std::memory_order_relaxed); rgQpc.store(qpcNow(), std::memory_order_release); if (!ours) cancelAt = ms;
        if (logs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_UNDER_FLOOR event=lift walk=%u after_glide=%u depth=%.3f floor=%.3f,%.3f,%.3f n=%.3f,%.3f,%.3f from=%.3f,%.3f,%.3f hero=%.3f,%.3f,%.3f walkoff=%u face_air=%u", unsigned(walk), unsigned(afterGlide), h.p[1] - hp[1], h.p[0], h.p[1], h.p[2], h.n[0], h.n[1], h.n[2], from[0], from[1], from[2], hp[0], hp[1], hp[2], unsigned(gfWalkoffActive.load()), unsigned(gfFaceAirNow.load()));
        return; } } }
  if (!havePrev) { for (int i = 0; i < 3; ++i) prev[i] = p[i]; havePrev = true; return; }
  if (prev[1] - p[1] < 0.05f) { if (p[1] > prev[1]) { for (int i = 0; i < 3; ++i) prev[i] = p[i]; } return; }
  for (int i = 0; i < 3; ++i) { from[i] = prev[i]; to[i] = p[i]; prev[i] = p[i]; } from[1] += 0.05f;
  if (!rayQ.submit(r, from, to, 42)) r.pending = false;
}
// M21nc (log 20261217-060146 21:05:06.357-08.696 UTC, VERIFIED-RUNTIME): at a wall foot (n -1,0,0) the wall-cross guard was
// gliding the hero back up from a downward-facing lip when a face jump (stick down-right) took off; the jump went 4.4 m down
// through the street and M21kr's crossing ray (started at the wall/street junction) saw nothing. He stood pinned on the
// wall's plane below the street with the game's ground along the face gravity at 9999999 (no wall collision there at all),
// then an edge wrap found no wall, WS ended like B and he fell under the city (y -14.8). While held on a wall with no game
// ground at all for 0.3 s while pinned (no face air), a ray from 4 m above the feet straight down finds a floor 0.15-4 m above them: under the world
// floor, glide onto it (held end, M21mz) and end WS like B standing there (as M21kr).
// M21ne (log 20261217-063209 21:36:42-55, 21:39:11-27, 21:40:52-21:42:25 UTC, VERIFIED-RUNTIME): face falls along a level
// gravity (walk-offs and a swing release past a wall's end) flew the hero 400 m, 380 m and 2.3 km at 30 m/s in a straight
// line through the city and out over the water (x -1066 -> -3722, y -3.2), the written positions passing the buildings. A
// face fall along a gravity within 60 deg of level that has gone 60 m along it with no game ground at all (9999999, flag 2)
// now ends like B (world gravity). HYPOTHESIS for the owner: the must-have keeps the gravity in the air; this caps only
// the fall that finds nothing ahead.
// M21ne-r1 (log 20261217-065813 22:09:41.505-55.765 UTC, VERIFIED-RUNTIME): a swing release under a downward-facing face fell
// up 411 m into the sky for 14 s (y 459, until an air dodge). Every gravity except one within 30 deg of world down counts.
void endlessFallGuard(const float* p, std::uint64_t) {
  static bool on = false, done = false; static float start[3]{}; static std::atomic<unsigned> logs{0};
  if (!gfOn.load() || killed.load() || !gfWalkoffActive.load() || gfN0[1].load() > 0.866f || gbAddr <= 0x5F4) { on = false; done = false; return; }
  if (!on) { on = true; done = false; for (int i = 0; i < 3; ++i) start[i] = p[i]; return; }
  if (done) return;
  const float n[3] = {gfN0[0].load(), gfN0[1].load(), gfN0[2].load()}; const float along = -((p[0] - start[0]) * n[0] + (p[1] - start[1]) * n[1] + (p[2] - start[2]) * n[2]);
  if (!(along > 60.f)) return;
  float gh = -1.f; std::uint8_t gfl = 0xFF; msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &gfl, 1);
  if (!(gfl == 2 && std::isfinite(gh) && gh > 1000.f)) return;
  done = true; wgiBTaps.fetch_add(1);
  if (logs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_FALL event=endless_fall action=cancel_like_b along_m=%.1f n=%.3f,%.3f,%.3f p=%.3f,%.3f,%.3f", along, n[0], n[1], n[2], p[0], p[1], p[2]);
}
void underWorldGuard(const float* p, std::uint64_t ms) {
  static ws::rays::Ray r; static std::uint64_t noGroundSince = 0, lastTry = 0; static float at[3]{}; static std::atomic<unsigned> logs{0};
  if (!gfOn.load() || killed.load() || std::fabs(gfN0[1].load()) > 0.3f || !gfPinnedNow.load() || gfFaceAirNow.load() || sbBlendQpc.load() || geTransfer.load() || gePivot.on.load() || rgQpc.load() || gbAddr <= 0x5F4) { r.pending = false; noGroundSince = 0; return; }
  if (r.pending) { ws::rays::Hit h; const int k = rayQ.collect(r, h); if (k == -1) return;
    float hp[3]; const auto htr = gfTransform.load(std::memory_order_relaxed);
    if (k == 1 && h.n[1] > 0.7f && htr && msm2::readMemory(htr + 0x30, hp, 12) && std::isfinite(hp[0] + hp[1] + hp[2]) && h.p[1] - hp[1] >= 0.15f && h.p[1] - hp[1] < 4.f &&
        std::hypot(hp[0] - at[0], hp[2] - at[2]) < 1.f) {
      for (int i = 0; i < 3; ++i) { rgA[i] = hp[i]; rgB[i] = hp[i]; } rgB[1] = h.p[1] + 0.03f; rgWalkGlide.store(false); rgHoldEnd.store(true); rgQpc.store(qpcNow(), std::memory_order_release);
      underFloorCancelAt(ms);
      if (logs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_UNDER_FLOOR event=under_world depth=%.3f floor=%.3f,%.3f,%.3f n=%.3f,%.3f,%.3f hero=%.3f,%.3f,%.3f", h.p[1] - hp[1], h.p[0], h.p[1], h.p[2], h.n[0], h.n[1], h.n[2], hp[0], hp[1], hp[2]); }
    return; }
  float gh = -1.f; std::uint8_t gfl = 0xFF; msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &gfl, 1);
  if (!(gfl == 2 && std::isfinite(gh) && gh > 1000.f)) { noGroundSince = 0; return; }
  if (!noGroundSince) noGroundSince = ms;
  if (ms - noGroundSince < 300 || ms - lastTry < 300) return;
  lastTry = ms; float from[3] = {p[0], p[1] + 4.f, p[2]}, to[3] = {p[0], p[1], p[2]}; for (int i = 0; i < 3; ++i) at[i] = p[i];
  if (!rayQ.submit(r, from, to, 46)) r.pending = false;
}
// M21lb (log 20261215-024234 17:48:02.354-02.878 UTC, VERIFIED-RUNTIME): the wrap pivot and the M21gt carry round a street
// alcove jamb wrote the hero 1.4 m along the jamb, through the alcove's glass door (z 113.5 -> 113.2, later 110.4); the
// written positions are not swept, and the pinned obstacle rays do not run during a pivot. The rays do see that door
// (log 20261215-031932 18:27:35.144 re-pinned onto it). While WS is on and not in the face air, one game ray follows the
// hero's movement (last checked point -> now); a hit face that stands across the movement (cos < -0.7), is not parallel
// to the held face (|cos| < 0.5) and that the hero is now 0.1-3 m behind is a crossing: once no pivot or transfer runs,
// the restore glide (0.25 s) puts the hero back 0.35 m in front of it. WS stays on.
extern std::atomic<std::uint64_t> vaultArmMs;   // M21ll
void wallCrossGuard(const float* p, std::uint64_t ms) {
  // M21lb-r1 (log 20261215-042439 19:29:50.719-52.822 UTC, VERIFIED-RUNTIME): walking along the south street wall the guard glided the
  // hero back 0.6-0.7 m three times from small trim on the wall (n 0.90,0.33,0.27 / 1,0,0, hit 0.1 m off the wall). A crossing
  // now needs a second ray, the same movement 0.8 m out from the held face, to hit the same face (cos > 0.9): only an
  // obstacle that stands out from the face (the alcove door) counts.
  static ws::rays::Ray r, cr; static float prev[3]{}, mv[3]{}, tgt[3]{}, hn[3]{}, cfrom[3]{}, cto[3]{}; static bool havePrev = false, pend = false, conf = false; static std::uint64_t pendMs = 0; static std::atomic<unsigned> logs{0};
  if (!gfOn.load() || killed.load() || gfFaceAirNow.load()) { r.pending = false; cr.pending = false; conf = false; havePrev = false; pend = false; return; }
  // M21ll (run 20261215-170716 08:13:42.461-.498 UTC): 37 ms after a granted face vault the guard glided the hero 1 m back
  // from the obstacle being vaulted; nothing started. No glide while a MOD vault is pending (400 ms) or the game's parkour runs.
  { const std::uint64_t va = vaultArmMs.load(std::memory_order_relaxed); if ((va && ms >= va && ms - va < 400) || nativeMoveNow.load(std::memory_order_relaxed) == 1) { pend = false; havePrev = false; return; } }
  if (conf) { ws::rays::Hit h; const int k = cr.pending ? rayQ.collect(cr, h) : 0; if (k == -1) return; conf = false;
    // M21ld (log 20261215-055440 21:00:20.079/.330 UTC): climbing into a sign and a sloped glass canopy (0.42-0.45 m deep) the
    // confirm ray hit them with other normals (big=0) and the hero went through. Any confirm hit that faces the movement counts.
    const float cn = h.n[0] * hn[0] + h.n[1] * hn[1] + h.n[2] * hn[2], cm = h.n[0] * mv[0] + h.n[1] * mv[1] + h.n[2] * mv[2];
    const bool big = k == 1 && (cn > 0.9f || cm < -0.5f);
    if (logs.fetch_add(1) < 150) msm2::writeLog("WS_FACE_WALL_CROSS event=confirm big=%u hit=%d n=%.3f,%.3f,%.3f cos_first=%.2f cos_move=%.2f", unsigned(big), k, h.n[0], h.n[1], h.n[2], cn, cm);
    if (big) { pend = true; pendMs = ms; } else havePrev = false;
    return; }
  if (pend) { if (ms - pendMs > 1500) { pend = false; return; }
    if (gePivot.on.load() || geTransfer.load() || rgQpc.load()) return;
    float hp[3]; const auto htr = gfTransform.load(std::memory_order_relaxed);
    const bool held = hn[0] * gfN0[0].load() + hn[1] * gfN0[1].load() + hn[2] * gfN0[2].load() > 0.9f;   // re-pinned onto it: no glide
    if (!held && htr && msm2::readMemory(htr + 0x30, hp, 12) && std::isfinite(hp[0] + hp[1] + hp[2])) { float b = 0.f; for (int i = 0; i < 3; ++i) b += (hp[i] - tgt[i]) * hn[i];
      // M21lo (log 20261215-183108 09:36:49.208-.356 UTC): the vault rays had seen a 0.53 m step 2.8 m ahead; 150 ms later the body
      // ray crossed its chamfer (0.76 m) and the glide took the hero back, so no vault was asked. Within 0.6 s of a seen step
      // a crossing under 1.2 m is left to the vault (the glide check runs again on the next crossing).
      const std::uint64_t vs = gVaultSeenMs.load(std::memory_order_relaxed);
      if (b + 0.35f < -0.05f && vs && ms >= vs && ms - vs < 600 && -b < 1.2f) { if (logs.fetch_add(1) < 150) msm2::writeLog("WS_FACE_WALL_CROSS event=glide_skip_vault depth=%.3f seen_ms=%llu", -b, (unsigned long long)(ms - vs)); }
      else if (b + 0.35f < -0.05f) { for (int i = 0; i < 3; ++i) { rgA[i] = hp[i]; rgB[i] = hp[i] - b * hn[i]; } rgWalkGlide.store(true); rgHoldEnd.store(false); rgQpc.store(qpcNow(), std::memory_order_release);
        gGlideBackMs.store(GetTickCount64(), std::memory_order_relaxed);
        if (logs.fetch_add(1) < 150) msm2::writeLog("WS_FACE_WALL_CROSS event=glide_back depth=%.3f n=%.3f,%.3f,%.3f hero=%.3f,%.3f,%.3f to=%.3f,%.3f,%.3f", -b, hn[0], hn[1], hn[2], hp[0], hp[1], hp[2], rgB[0], rgB[1], rgB[2]); } }
    pend = false; havePrev = false; return; }
  if (r.pending) { ws::rays::Hit h; const int k = rayQ.collect(r, h); if (k == -1) return;
    if (k == 1) { const float c = h.n[0] * mv[0] + h.n[1] * mv[1] + h.n[2] * mv[2], f = h.n[0] * gfN0[0].load() + h.n[1] * gfN0[1].load() + h.n[2] * gfN0[2].load();
      float beyond = 0.f; for (int i = 0; i < 3; ++i) beyond += (p[i] + 0.4f * gfN0[i].load() - h.p[i]) * h.n[i];
      if (c < -0.7f && std::fabs(f) < 0.5f && beyond < -0.1f && beyond > -3.f) { for (int i = 0; i < 3; ++i) { hn[i] = h.n[i]; tgt[i] = h.p[i] + 0.35f * h.n[i]; }
        // M21ld-r1 (log 20261215-062510 21:30:49.344-.590 UTC): the entry climb went 0.22-0.55 m into three sign undersides that stand
        // out less than 1 m (confirm hit=0). The confirm ray now runs 0.7 m off the feet (0.3 m beyond the crossing ray).
        for (int i = 0; i < 3; ++i) { const float o = 0.3f * gfN0[i].load(); cfrom[i] = r.from[i] + o; cto[i] = r.to[i] + o; } conf = true; if (!rayQ.submit(cr, cfrom, cto, 45)) cr.pending = false;
        if (logs.fetch_add(1) < 150) msm2::writeLog("WS_FACE_WALL_CROSS event=crossed beyond=%.3f n=%.3f,%.3f,%.3f hit=%.3f,%.3f,%.3f face=%.3f,%.3f,%.3f pivot=%u transfer=%u", -beyond, h.n[0], h.n[1], h.n[2], h.p[0], h.p[1], h.p[2], gfN0[0].load(), gfN0[1].load(), gfN0[2].load(), unsigned(gePivot.on.load()), unsigned(geTransfer.load()));
        return; } } }
  if (!havePrev) { for (int i = 0; i < 3; ++i) prev[i] = p[i]; havePrev = true; return; }
  const float d = std::hypot(p[0] - prev[0], p[1] - prev[1], p[2] - prev[2]); if (d < 0.03f) return;
  if (d > 2.f || rgQpc.load()) { for (int i = 0; i < 3; ++i) prev[i] = p[i]; return; }
  // M21lb-r2 (log 20261215-043925 19:51:05.136-06.196 UTC, VERIFIED-RUNTIME): the feet walk 0.12 m inside the wall plane, so a ray at
  // the feet crossed every window frame of the wall (2 m apart, hit on the wall's own plane). The ray now runs 0.4 m out from the
  // held face (body), the confirm ray 1.0 m out.
  float from[3], to[3]; for (int i = 0; i < 3; ++i) { const float o = 0.4f * gfN0[i].load(); mv[i] = (p[i] - prev[i]) / d; from[i] = prev[i] + o; to[i] = p[i] + 0.05f * mv[i] + o; prev[i] = p[i]; }
  if (!rayQ.submit(r, from, to, 44)) r.pending = false;
}
void faceAirHitRay(const float* p, const float* vel, std::uint64_t ms) {
  static ws::rays::Ray ray; static float sentN[3]{}, sentV[3]{}, sentA[3]{};
  { const std::uint64_t hm = faceAirHitMs.load(); if (hm && ms - hm > 1000) faceAirHitMs.store(0); }
  // M21km-r3 (log 20261214-143200 05:36:50.021 UTC, VERIFIED-RUNTIME): 13 ms into a face jump up the post the ray hit
  // n -0.709,-0.590,-0.387 (facing into the wall) 0.12 m from its start, under the cornice: a hit from inside geometry. The
  // gravity went onto it and the hero flew 50 m to another building. Now: no hit in the first 0.1 s of the arc or closer
  // than 0.3 m to the ray start, and two hits in a row with the same normal (within 8 deg).
  // A shallow face (10-50 deg, e.g. the 20 deg cornice slope above the post) is a hit too: the arc must not enter it.
  // M21km-r4 (log 20261214-144942 05:54:28.96-29.27 UTC, VERIFIED-RUNTIME): the hit 0.8 m ahead put the hold 1.7 m off the underside
  // with vy 0 while the game's own jump fell world-down at 8 m/s: the hero dipped 0.37 m away before rising onto it. The
  // transfer now waits until the hit is within 0.4 m + 0.05 s of travel, and the hold starts with the jump's speed toward it.
  // M21km-r5 (log 20261214-152806 06:36:36.42-37.40 UTC, VERIFIED-RUNTIME): a jump from the post face hit the 20 deg cornice
  // slope at y 7.4; during the 250 ms ground-entry blend nothing held the hero and the game's world-down fall slid it 3.1 m
  // down the near-vertical slope (y 3.76 at the hold start), the next probe found the post face again and the hero ended at
  // the post foot. The r3 underside dip was the same blend gap.
  // r6 (log 20261214-154720 06:52:04.47-06.1 UTC, VERIFIED-RUNTIME): with the lock the hero stayed (57 edits), but feet on
  // the ray-hit plane were 0.2 m inside the game's collision surface: no ground below (9999999), fall release, the hero
  // went through the cornice into the building. The lock now stops kFhLockStandoff short and the hold closes the rest.
  // r7 (log 20261214-160145 07:06:08.50-09.19 UTC, VERIFIED-RUNTIME): the lock held the hero 0.3 m under the cornice
  // underside, but the game's jump state kept its own world-down speed (j25c -13 to -14 m/s); at the lock end that speed
  // moved the hero 1.6 m away in 0.2 s before the hold pulled it back. The lock now lasts until the game leaves its jump
  // state 0xB44F0A0 (or 0.8 s) and ends 0.03 m off the hit plane.
  // r8 (log 20261214-161756 07:22:17.84-18.69 UTC, VERIFIED-RUNTIME): on the slope (ground_h 0.027) the game stayed in its
  // jump state for the whole 0.8 s lock (no landing request), then its world-down speed slid the hero down the post face.
  // Once on the face after the hold start, the lock now sets ffLandMs so the landing hand-off (lpDetour) lands the game. Now the hero's SetPosition is locked for the blend: in-plane
  // position kept, standoff to the hit plane closed by smoothstep in 0.25 s (sp2Detour, fhLock); the hold starts at rest.
  static std::uint64_t airSince = 0, lastHitMs = 0; static float lastHitN[3]{};
  if (!gfOn.load() || !gfFaceAirNow.load() || nativeMoveNow.load() != 0 || killed.load() || sbBlendQpc.load() || geTransfer.load() || faceAirHitMs.load()) { ray.pending = false; airSince = 0; lastHitMs = 0; return; }
  if (!airSince) airSince = ms;
  if (ray.pending) { ws::rays::Hit h; const int r = rayQ.collect(ray, h); if (r == -1) return;
    if (r == 1) { const float c = h.n[0] * sentN[0] + h.n[1] * sentN[1] + h.n[2] * sentN[2], vn = h.n[0] * sentV[0] + h.n[1] * sentV[1] + h.n[2] * sentV[2];
      const float dist = std::hypot(h.p[0] - sentA[0], h.p[1] - sentA[1], h.p[2] - sentA[2]);
      const bool early = ms - airSince < 100 || dist < 0.3f;
      const bool same = lastHitMs && ms - lastHitMs < 150 && h.n[0] * lastHitN[0] + h.n[1] * lastHitN[1] + h.n[2] * lastHitN[2] > 0.99f;
      // M21ku (owner 2026-12-14: in face-gravity air the hero passes through other buildings): an up-facing hit (a roof, n.y >= 0.7)
      // was always ignored ("roof"), so with a wall's gravity the arc went through roofs and the building below them. With a
      // wall's gravity (|n.y| < 0.7) a roof in the way is now a landing like any other face hit (no size check: a small top is
      // still a floor).
      // r1 (log 20261214-230707 14:15:26.162-.442 UTC, VERIFIED-RUNTIME): 125 ms into a jump off the lamp wall the ray hit the
      // lamp head top (n -0.058,0.817,-0.574, 0.45 m): the landing found no wall, cancel like B. A roof must be near flat
      // (n.y >= 0.94, 20 deg) and big (the size check like walls).
      const bool roofOk = h.n[1] >= 0.94f && std::fabs(sentN[1]) < 0.7f;
      if (c < 0.985f && (h.n[1] < 0.7f || roofOk) && vn < 0.f && !early && !same) { lastHitMs = ms; for (int i = 0; i < 3; ++i) { lastHitN[i] = h.n[i]; } }
      else if (c < 0.985f && (h.n[1] < 0.7f || roofOk) && vn < 0.f && !early && dist > 0.4f + 0.05f * std::hypot(sentV[0], sentV[1], sentV[2])) {
        lastHitMs = ms; for (int i = 0; i < 3; ++i) { lastHitN[i] = h.n[i]; }   // M21km-r4: confirmed but still far: wait until close
        if (fahLogs.fetch_add(1) < 60) { msm2::writeLog("WS_FACE_AIR_HIT event=wait reason=far dist=%.2f n=%.3f,%.3f,%.3f", dist, h.n[0], h.n[1], h.n[2]); }
        return; }
      else if (c < 0.985f && (h.n[1] < 0.7f || roofOk) && vn < 0.f && !early) {
        { const int sv = wgiLbDown.load() ? 1 : faceSizeVerdict(h.n, h.p, ms);   // M21kq
          if (sv == 0) { lastHitMs = ms; for (int i = 0; i < 3; ++i) { lastHitN[i] = h.n[i]; } return; }
          if (sv < 0) { lastHitMs = 0; for (int i = 0; i < 3; ++i) gfBlockN[i].store(h.n[i]); gfBlockMs.store(ms);   // M21kv
            if (fahLogs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_AIR_HIT event=block reason=small dist=%.2f n=%.3f,%.3f,%.3f vn=%.2f", dist, h.n[0], h.n[1], h.n[2], vn);
            return; } }
        faceAirHitVn.store(std::fmax(-15.f, vn));
        if (!geTransfer.load()) { float d0 = 0.f; for (int i = 0; i < 3; ++i) { fhLock.p0[i] = p[i]; fhLock.n[i] = h.n[i]; fhLock.hp[i] = h.p[i]; d0 += (p[i] - h.p[i]) * h.n[i]; }
          fhLock.d0 = std::fmin(2.f, std::fmax(kFhLockStandoff, d0)); fhLock.edits.store(0); fhLock.holdStarted.store(false); fhLock.landAsked.store(false); fhLock.qpc0.store(qpcNow(), std::memory_order_release); }
        for (int i = 0; i < 3; ++i) { gfFallVel[i].store(sentV[i]); } gfFallVelMs.store(ms);
        airSteepTransfer(h.n, h.p, c, ms, true);
        if (!geTransfer.exchange(true)) { for (int i = 0; i < 3; ++i) { geP[i].store(h.p[i]); geN[i].store(h.n[i]); }
          geVetoUntilMs.store(ms + 1500); geReqSeq.fetch_add(1); gfRepinBlendUntilMs.store(ms + 600); faceAirHitMs.store(ms); }
        if (fahLogs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_AIR_HIT event=transfer dist=%.2f n=%.3f,%.3f,%.3f angle_deg=%.1f point=%.3f,%.3f,%.3f", dist, h.n[0], h.n[1], h.n[2], std::acos(std::fmax(-1.f, std::fmin(1.f, c))) * 57.2958f, h.p[0], h.p[1], h.p[2]);
        return; }
      if (fahLogs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_AIR_HIT event=%s reason=%s dist=%.2f n=%.3f,%.3f,%.3f c=%.3f air_ms=%llu", lastHitMs == ms ? "first" : "ignored", lastHitMs == ms ? "confirm_next" : h.n[1] >= 0.7f ? "roof" : vn >= 0.f ? "not_facing" : early ? "early_or_close" : "shallow", dist, h.n[0], h.n[1], h.n[2], c, (unsigned long long)(ms - airSince)); } }
  const float sp = std::hypot(vel[0], vel[1], vel[2]); if (!(sp > 1.f)) return;
  float a[3], b[3]; const float len = 0.6f + 0.1f * sp;
  for (int i = 0; i < 3; ++i) { sentN[i] = gfN0[i].load(); sentV[i] = vel[i]; a[i] = p[i] + 0.9f * sentN[i]; b[i] = a[i] + vel[i] / sp * len; sentA[i] = a[i]; }
  rayQ.submit(ray, a, b, 30);
}
// M21ns (45 logs, 20 spells of running in place on a face, 20.8 s of 557 s; log 20261226-153934 06:46:18.99-20.02 UTC, VERIFIED-RUNTIME): the
// obstacle rays need more than 1 m/s, the vault rays 3 m/s and the request 0.5 m of room, so a hero stopped at an obstacle never got
// over it. On the street the game mounts from a stand (same log 06:46:16.313-.326). Stopped in the run state for 150 ms with the
// stick pushed into the contact at X+0x160: true, dir = straight into that contact in the face's plane.
bool blockedPush(const float* p, const float* n, float sp, std::uint64_t ms, float* dir) {
  static std::uint64_t since = 0; static std::atomic<unsigned> logs{0}; static std::uint64_t logMs = 0;
  if (sp >= 0.6f || gfMoveMag() < 0.5f || gHeroClassStateRva.load() != 0xB4519A0 || geTransfer.load() || gePivot.on.load() || nativeMoveNow.load() || wgiLbDown.load() || gbAddr <= 0x5F4) { since = 0; return false; }
  if (!since) since = ms;
  if (ms - since < 150) return false;
  float cp[6]; if (!msm2::readMemory(gbAddr - 0x5F4 + 0x160, cp, sizeof cp) || !std::isfinite(cp[0] + cp[1] + cp[2]) || !ws::rays::unit(cp + 3)) return false;
  const float* cn = cp + 3; const float c = ws::vault::dot(cn, n); float l = 0.f, st[3], sl = 0.f, a = 0.f, away = 0.f;
  for (int i = 0; i < 3; ++i) { dir[i] = -(cn[i] - c * n[i]); l += dir[i] * dir[i]; st[i] = atStickWorld[i].load(std::memory_order_relaxed); }
  const float sn = ws::vault::dot(st, n), pn = (cp[0] - p[0]) * n[0] + (cp[1] - p[1]) * n[1] + (cp[2] - p[2]) * n[2];
  for (int i = 0; i < 3; ++i) { st[i] -= sn * n[i]; sl += st[i] * st[i]; const float q = cp[i] - p[i] - pn * n[i]; away += q * q; }
  l = std::sqrt(l); sl = std::sqrt(sl); if (!(l > 0.55f) || !(sl > 0.05f) || std::sqrt(away) > 1.2f) return false;
  for (int i = 0; i < 3; ++i) { dir[i] /= l; a += dir[i] * st[i] / sl; }
  const bool ok = a > 0.6f;
  if (ms - logMs > 700 && logs.fetch_add(1) < 80) { logMs = ms; msm2::writeLog("WS_FACE_VAULT event=blocked_push ok=%u for_ms=%llu cos=%.2f contact=%.3f,%.3f,%.3f dir=%.3f,%.3f,%.3f stick=%.3f,%.3f,%.3f p=%.3f,%.3f,%.3f", unsigned(ok), (unsigned long long)(ms - since), a, cn[0], cn[1], cn[2], dir[0], dir[1], dir[2], st[0] / sl, st[1] / sl, st[2] / sl, p[0], p[1], p[2]); }
  return ok; }
void rayFrame(const float* p) {
  static std::int64_t last = 0; static ws::rays::Ray ahead[3], obs[2]; static unsigned seq = 0; static int got[3]{}; static std::uint64_t aheadMs = 0; static float an[3]{}, obsDir[3]{}, prev[3]{}, face[3]{0, 1, 0}; static double prevT = 0; static float vel[3]{};
  if (!raysOn.load(std::memory_order_relaxed) || !rayQ.enabled() || !std::isfinite(p[0] + p[1] + p[2])) return;
  const std::int64_t now = qpcNow(); if (last && qpcSec(now - last) < 0.008) return; last = now; const std::uint64_t ms = GetTickCount64();
  const double t = qpcSec(now), dts = t - prevT; if (dts > 0.001 && dts < 0.1) { for (int i = 0; i < 3; ++i) vel[i] += 0.3f * ((p[i] - prev[i]) / float(dts) - vel[i]); } else if (dts >= 0.1) { for (float& c : vel) c = 0; }
  prevT = t; std::memcpy(prev, p, 12);
  static float wayV[3]{}; static std::uint64_t wayMs = 0; if (gfOn.load() && std::hypot(vel[0], vel[1], vel[2]) > 1.f) { std::memcpy(wayV, vel, 12); wayMs = ms; }   // M21ih
  ws::rays::Hit h; unsigned count = 0; unsigned char raw[64]{};
  const unsigned rs = geReqSeq.load();
  // M21ib (run 20261211-225031 14:15:14.13-.60, VERIFIED-RUNTIME): the wrap off the underside ended on the guessed plane, 0.79 m outside the real wall: the hero then fell
  // onto it and the landing moved him 0.19 m in one frame. A ray at the pivot's end point now finds the wall and the rest of the swing leads onto it.
  static ws::rays::Ray pivRay; static float pivT[3]{}, pivTo[3]{};
  if (pivRay.pending) { const int r = rayQ.collect(pivRay, h); if (r != -1) { const bool on = gePivot.on.load(); float d = 0.f, c = 0.f;
      if (r == 1) for (int i = 0; i < 3; ++i) { d += (h.p[i] - pivT[i]) * pivTo[i]; c += h.n[i] * pivTo[i]; }
      const float add = d + 0.02f - gePivot.so; const bool use = r == 1 && on && c > 0.8f && std::fabs(add) > 0.03f && add > -1.6f && add < 1.2f;   // M21id: +0.611 at a billboard step was a true wall (cos 1.000)
      if (use) { const std::int64_t q0 = gePivot.qpc0.load(); gePivot.addT0.store(q0 ? std::fmin(0.95f, std::fmax(0.f, geTurnT(q0))) : 0.f); gePivot.soAdd.store(add, std::memory_order_release); }
      if (rayLogs.fetch_add(1) < 200) msm2::writeLog("WS_RAYS event=pivot_wall hit=%d wall_off=%.3f cos=%.3f n=%.3f,%.3f,%.3f add=%.3f used=%u pivot_on=%u t=%.2f", r, d, c, h.n[0], h.n[1], h.n[2], add, unsigned(use), unsigned(on), gePivot.addT0.load()); } }
  if (rs != seq) { seq = rs; camFaceAhead.store(0); aheadMs = 0;
    if (gePivot.on.load()) { gePivot.soAdd.store(0.f); float a = 0.f, f[3], b[3]; for (int i = 0; i < 3; ++i) a += (p[i] - gePivot.k[i]) * gePivot.e[i];
      for (int i = 0; i < 3; ++i) { pivTo[i] = gePivot.to[i]; pivT[i] = gePivot.k[i] + a * gePivot.e[i] - std::fmax(0.35f, gePivot.lift) * gePivot.from[i]; f[i] = pivT[i] + pivTo[i]; b[i] = pivT[i] - 1.6f * pivTo[i]; } rayQ.submit(pivRay, f, b, 9); }
    float n[3], q[3], o[3]; for (int i = 0; i < 3; ++i) { n[i] = geN[i].load(); q[i] = geP[i].load(); o[i] = face[i]; }
    if (ws::rays::unit(n)) { const float nl = std::hypot(n[0], n[1], n[2]); for (int i = 0; i < 3; ++i) camNextN[i].store(n[i] / nl); camNextMs.store(ms, std::memory_order_release); }   // M21ih
    { float e[3]; const float h0 = (p[0] - q[0]) * n[0] + (p[1] - q[1]) * n[1] + (p[2] - q[2]) * n[2]; for (int i = 0; i < 3; ++i) e[i] = gePivot.on.load() ? pivT[i] : p[i] - h0 * n[i]; camClearCheck(p, vel, ms, e, n); }   // M21ie
    // M21hz-r1 (run 20261211-225031 13:56-57, VERIFIED-RUNTIME): walking along the crease of two 40 deg faces gave no look-ahead, because the way was taken square to the
    // crease. The way is now the hero's own velocity, turned by the rotation from the old face to the new one.
    // M21ih: a hero stopped by the next face (speed 0.02) has no way; the last one of at least 1 m/s within 1.5 s is used.
    const float* way = std::hypot(vel[0], vel[1], vel[2]) > 1.f || ms - wayMs > 1500 ? vel : wayV;
    const float c = n[0] * o[0] + n[1] * o[1] + n[2] * o[2], vo = way[0] * o[0] + way[1] * o[1] + way[2] * o[2]; float w[3]; for (int i = 0; i < 3; ++i) w[i] = way[i] - vo * o[i];
    const float m = (w[0] * n[0] + w[1] * n[1] + w[2] * n[2]) / (c > -0.9f ? 1.f + c : 1.f); for (int i = 0; i < 3; ++i) w[i] -= m * (o[i] + n[i]);
    const float wl = std::hypot(w[0], w[1], w[2]), away = std::hypot(q[0] - p[0], q[1] - p[1], q[2] - p[2]); const bool ok = ws::rays::unit(n) && c > -0.9f && c < 0.985f && wl > 1.f && away < 4.f;
    if (!ok && rayLogs.fetch_add(1) < 200) msm2::writeLog("WS_RAYS event=face_ahead result=skipped cos=%.3f speed=%.2f point_away=%.2f n=%.3f,%.3f,%.3f", c, wl, away, n[0], n[1], n[2]);
    if (ok) {
      const float off = (p[0] - q[0]) * n[0] + (p[1] - q[1]) * n[1] + (p[2] - q[2]) * n[2]; static const float dist[3] = {2.2f, 3.5f, 5.f};
      for (int k = 0; k < 3; ++k) { float a[3], b[3]; for (int i = 0; i < 3; ++i) { const float base = p[i] - off * n[i] + w[i] / wl * dist[k]; a[i] = base + 1.0f * n[i]; b[i] = base - 1.8f * n[i]; } got[k] = rayQ.submit(ahead[k], a, b, k) ? -1 : -2; }
      std::memcpy(an, n, sizeof an); aheadMs = ms; } }
  if (aheadMs) { bool wait = false;
    for (int k = 0; k < 3; ++k) if (got[k] == -1) { const int r = rayQ.collect(ahead[k], h, &count, raw); if (r == -1) { wait = true; continue; }
      got[k] = r < 0 ? -2 : r == 1 && h.n[0] * an[0] + h.n[1] * an[1] + h.n[2] * an[2] > 0.85f ? 1 : 0; }
    if (!wait) { const int res = got[0] == -2 || got[1] == -2 ? 0 : got[0] == 1 && got[1] == 1 ? (got[2] == 1 ? 1 : 2) : 2; camFaceAhead.store(res);
      if (rayLogs.fetch_add(1) < 200) msm2::writeLog("WS_RAYS event=face_ahead result=%s found=%d,%d,%d n=%.3f,%.3f,%.3f took_ms=%llu", res == 1 ? "long" : res == 2 ? "short" : "unknown", got[0], got[1], got[2], an[0], an[1], an[2], (unsigned long long)(ms - aheadMs));
      aheadMs = 0; } }
  camClearCheck(p, vel, ms, nullptr, nullptr);   // M21ie
  mountProbe(p, ms);   // M21if
  faceAirHitRay(p, vel, ms);   // M21km-r2
  underFloorGuard(p, ms);   // M21kr
  underWorldGuard(p, ms);   // M21nc
  endlessFallGuard(p, ms);   // M21ne
  wallCrossGuard(p, ms);   // M21lb
  vaultNoStartCheck(ms);   // M21kt
  if (gfOn.load()) { for (int i = 0; i < 3; ++i) face[i] = gfN0[i].load(); } else if (!gePivot.on.load()) { face[0] = face[2] = 0.f; face[1] = 1.f; }
  // M21lc (log 20261215-043925 19:51:06.934 UTC): the wall-crossing ray met a face standing out 0.7 m from the wall but the low obstacle ray
  // logged no hit before it. Trace (every 300 ms while WS is on): why the obstacle rays did not see it.
  { static std::uint64_t trMs = 0; static std::atomic<unsigned> trLogs{0};
    if (gfOn.load() && ms - trMs >= 300 && trLogs.load() < 400) { trMs = ms; trLogs.fetch_add(1);
      msm2::writeLog("WS_RAYS event=obs_trace pinned=%u face_air=%u pend=%u,%u low=%u from=%.2f,%.2f,%.2f to=%.2f,%.2f,%.2f p=%.2f,%.2f,%.2f vel=%.2f,%.2f,%.2f", unsigned(gfPinnedNow.load()), unsigned(gfFaceAirNow.load()), unsigned(obs[0].pending), unsigned(obs[1].pending), unsigned(rayObs.low), obs[0].from[0], obs[0].from[1], obs[0].from[2], obs[0].to[0], obs[0].to[1], obs[0].to[2], p[0], p[1], p[2], vel[0], vel[1], vel[2]); } }
  if (!gfOn.load() || !gfPinnedNow.load() || gfFaceAirNow.load() || killed.load()) { rayObs.low = rayObs.high = false; return; }
  static bool vaultNew = false;
  for (int k = 0; k < 2; ++k) { if (!obs[k].pending) continue;
    const int r = rayQ.collect(obs[k], h, &count, raw); if (r == -1) continue;
    const bool hit = r == 1; bool& flag = k ? rayObs.high : rayObs.low; const bool was = flag; flag = hit;
    if (r >= 0 && rayFirst.fetch_add(1) < 6) { float f[16]; std::memcpy(f, raw, 64);
      msm2::writeLog("WS_RAYS event=raw result=%d count=%u f0=%.3f n=%.3f,%.3f,%.3f p=%.3f,%.3f,%.3f from=%.3f,%.3f,%.3f to=%.3f,%.3f,%.3f age_ms=%llu", r, count, f[0], f[3], f[4], f[5], f[6], f[7], f[8], obs[k].from[0], obs[k].from[1], obs[k].from[2], obs[k].to[0], obs[k].to[1], obs[k].to[2], (unsigned long long)(ms - obs[k].sentMs)); }
    if (hit && !k) { rayObs.ms = ms; rayObs.dist = h.distance; std::memcpy(rayObs.n, h.n, 12); std::memcpy(rayObs.p, h.p, 12); vaultNew = true; }
    if (hit != was && !k && rayLogs.fetch_add(1) < 200) msm2::writeLog("WS_RAYS event=obstacle low=%d high=%d dist=%.2f n=%.3f,%.3f,%.3f face=%.3f,%.3f,%.3f p=%.3f,%.3f,%.3f id=0x%x", int(hit), int(rayObs.high), hit ? h.distance : -1.f, h.n[0], h.n[1], h.n[2], gfN0[0].load(), gfN0[1].load(), gfN0[2].load(), h.p[0], h.p[1], h.p[2], h.id); }
  float n[3]{gfN0[0].load(), gfN0[1].load(), gfN0[2].load()}; const float vn = vel[0] * n[0] + vel[1] * n[1] + vel[2] * n[2]; float v[3]; for (int i = 0; i < 3; ++i) v[i] = vel[i] - vn * n[i]; const float sp = std::hypot(v[0], v[1], v[2]);
  float bd[3]{}; const bool push = blockedPush(p, n, sp, ms, bd);   // M21ns
  // M21ig: from beyond the edge, 0.25 m behind the face's plane, back against the walk: free air there means an edge, and the first hit is the wall behind it.
  static ws::rays::Ray edge; static float edgeN[3]{}, edgeV[3]{}; static std::uint64_t edgeNext = 0;
  if (edge.pending) { const int r = rayQ.collect(edge, h); if (r == 1 && std::fabs(h.n[0] * edgeN[0] + h.n[1] * edgeN[1] + h.n[2] * edgeN[2]) < 0.35f && h.n[0] * edgeV[0] + h.n[1] * edgeV[1] + h.n[2] * edgeV[2] > 0.2f && h.distance > 0.05f) {
      std::memcpy(rayEdge.n, h.n, 12); std::memcpy(rayEdge.p, h.p, 12); rayEdge.ms.store(ms, std::memory_order_release); } }
  if (!edge.pending && sp > 1.f && sp < 20.f && wrapWanted() && !gePivot.on.load() && ms >= edgeNext) { const float reach = std::fmin(1.8f, std::fmax(0.8f, 0.25f * sp)); float a[3], b[3], off = 0.f; for (int i = 0; i < 3; ++i) off += (p[i] - gfP0[i].load()) * n[i];
    if (std::fabs(off) < 0.8f) { for (int i = 0; i < 3; ++i) { edgeN[i] = n[i]; edgeV[i] = v[i] / sp; a[i] = p[i] - (off + 0.25f) * n[i] + reach * edgeV[i]; b[i] = a[i] - (reach + 0.5f) * edgeV[i]; } rayQ.submit(edge, a, b, 12); edgeNext = ms + 50; } }
  // M21ik: two rays down, 0.3 m and 2 m behind the obstacle's front: its height, and how deep it is behind it
  static ws::rays::Ray vTop, vFar; static float vHit[3]{}, vDir[3]{}, vN[3]{}, vDrop = 10.f; static bool vTopHit = false, vDone = true; static ws::rays::Hit vTopH;
  if (vTop.pending) { const int r = rayQ.collect(vTop, h); if (r != -1) { vTopHit = r == 1; vTopH = h; } }
  if (vFar.pending) { const int r = rayQ.collect(vFar, h); if (r != -1) { vDrop = 10.f; if (r == 1) { vDrop = 0.f; for (int i = 0; i < 3; ++i) vDrop += (p[i] - h.p[i]) * n[i]; } } }
  if (!vTop.pending && !vFar.pending) {
    if (!vDone) { vDone = true; ws::vault::Step st; if (vTopHit && ws::vault::top(vHit, vDir, vN, p, vTopH.p, vTopH.n, st)) { st.drop = vDrop; std::lock_guard<std::mutex> lk(vaultSeen.mu); const bool fresh = ms - vaultSeen.ms > 500;
        vaultSeen.s = st; vaultSeen.ms = ms; vaultSeen.ah0 = ws::vault::ahead(st, p); gVaultSeenMs.store(ms); if (fresh && vaultLogs.fetch_add(1) < 200) msm2::writeLog("WS_FACE_VAULT event=seen height=%.2f ahead=%.2f drop=%.2f speed=%.2f edge=%.3f,%.3f,%.3f dir=%.3f,%.3f,%.3f n=%.3f,%.3f,%.3f", st.height, ws::vault::ahead(st, p), st.drop, sp, st.edge[0], st.edge[1], st.edge[2], st.dir[0], st.dir[1], st.dir[2], st.n[0], st.n[1], st.n[2]); } }
    if (vaultNew && ms - gGlideBackMs.load(std::memory_order_relaxed) > 300 && (sp > 3.f || push) && sp < 20.f && !wgiLbDown.load() && nativeMoveNow.load(std::memory_order_relaxed) == 0 && ws::settings::faceParkour.load(std::memory_order_relaxed)) { const float w[3] = {push ? bd[0] : v[0] / sp, push ? bd[1] : v[1] / sp, push ? bd[2] : v[2] / sp};
      const bool fr = ws::vault::front(rayObs.n, n, w, vDir); static std::atomic<unsigned> frLogs{0};
      if (!fr && frLogs.fetch_add(1) < 150) msm2::writeLog("WS_FACE_VAULT event=not_front hn=%.3f,%.3f,%.3f n=%.3f,%.3f,%.3f way=%.3f,%.3f,%.3f p=%.3f,%.3f,%.3f speed=%.2f", rayObs.n[0], rayObs.n[1], rayObs.n[2], n[0], n[1], n[2], w[0], w[1], w[2], rayObs.p[0], rayObs.p[1], rayObs.p[2], sp);   // M21lg
      if (fr) { float a[3], b[3], c[3], d[3], f = 0; for (int i = 0; i < 3; ++i) { vHit[i] = rayObs.p[i]; vN[i] = n[i]; f += (vHit[i] - p[i]) * n[i]; }
        for (int i = 0; i < 3; ++i) { const float base = vHit[i] - f * n[i]; a[i] = base + 0.3f * vDir[i] + ws::vault::kTopLift * n[i]; b[i] = base + 0.3f * vDir[i] - 0.1f * n[i]; c[i] = base + 2.f * vDir[i] + ws::vault::kTopLift * n[i]; d[i] = base + 2.f * vDir[i] - 8.f * n[i]; }
        if (rayQ.submit(vTop, a, b, 13)) { vTopHit = false; vDrop = 10.f; vDone = false; rayQ.submit(vFar, c, d, 14); } } }
    vaultNew = false; }
  { std::lock_guard<std::mutex> lk(vaultSeen.mu); std::memcpy(vaultSeen.foot, p, 12); vaultSeen.speed = sp; vaultSeen.push = push; }
  // M21ld: the obstacle rays start 0.1 m ahead (was 0.45 m: a sign 0.4 m ahead at 9.9 m/s was never seen)
  if ((sp > 1.f || push) && sp < 20.f) { for (int i = 0; i < 3; ++i) obsDir[i] = push ? bd[i] : v[i] / sp;
    for (int k = 0; k < 2; ++k) if (!obs[k].pending) { const float lift = k ? 1.3f : 0.35f, reach = 0.95f + std::fmin(0.4f * sp, 3.5f); float a[3], b[3]; for (int i = 0; i < 3; ++i) { a[i] = p[i] + lift * n[i] + 0.1f * obsDir[i]; b[i] = a[i] + reach * obsDir[i]; } rayQ.submit(obs[k], a, b, k); } }
}
// M21ii (runs step6 / step7, DLL 9483ffe, VERIFIED-RUNTIME): at the start of a pivot off an underside the hero went back 0.083 m (one frame of his run) and stood
// for a frame; with the camera's own jump (M21ij) that was 3.2-3.7 deg on the screen in one frame.
ws::wrapjoin::Track wjTrack; ws::wrapjoin::Join wjJoin; float wjT0{}; std::atomic<unsigned> wjLogs{0};   // hero thread
std::uintptr_t sp2Detour(std::uintptr_t tr, std::uintptr_t pos, std::uintptr_t r8, std::uintptr_t r9) {
  if(tr&&tr==gfTransform.load(std::memory_order_relaxed)&&!killed.load())geTurnFrame();   // M21go
  if(tr&&pos&&tr==gfTransform.load(std::memory_order_relaxed)&&!killed.load()&&raysOn.load(std::memory_order_relaxed)){float rp[3];if(msm2::readMemory(pos,rp,12))rayFrame(rp);}   // M21hz
  if(tr&&pos&&gePivot.on.load(std::memory_order_acquire)&&tr==gfTransform.load(std::memory_order_relaxed)&&!killed.load()){std::int64_t q0=gePivot.qpc0.load();float B[3];
    if(q0&&msm2::readMemory(pos,B,12)&&std::isfinite(B[0])&&std::isfinite(B[1])&&std::isfinite(B[2])){
      float t=geTurnT(q0);float sm=t*t*(3.f-2.f*t),up[3];
      geTurnDir(gePivot.from,gePivot.to,sm,up);   // M21gm
      float ul=std::hypot(up[0],up[1],up[2]);
      if(ul>1e-3f){float a=(B[0]-gePivot.k[0])*gePivot.e[0]+(B[1]-gePivot.k[1])*gePivot.e[1]+(B[2]-gePivot.k[2])*gePivot.e[2];
        float rayAdd=0.f;if(const float ra=gePivot.soAdd.load(std::memory_order_acquire)){const float a0=gePivot.addT0.load(),x=std::fmin(1.f,std::fmax(0.f,(t-a0)/std::fmax(0.05f,1.f-a0)));rayAdd=ra*x*x*(3.f-2.f*x);}   // M21ib
        float Bn[4];for(int i=0;i<3;++i)Bn[i]=gePivot.k[i]+(1.f-sm)*gePivot.back*gePivot.to[i]-sm*gePivot.lift*gePivot.from[i]+a*gePivot.e[i]+(gePivot.so0*(1.f-sm)+gePivot.so*sm+rayAdd)*up[i]/ul;Bn[3]=1.f;for(int i=0;i<3;++i)Bn[i]+=gePivot.v*float(kGeTurnSec)*((t-2.f*t*t+t*t*t)*gePivot.to[i]+kCarryStart*(t*t*t-0.5f*t*t*t*t)*gePivot.f[i]);
        if(wjJoin.key!=q0){float own[3];for(int i=0;i<3;++i)own[i]=gePivot.v*(t<0.1f?gePivot.to[i]:0.f);wjJoin.start(q0,wjTrack,Bn,gePivot.e,own,float(kGeTurnSec)*(1.f-t),qpcSec(qpcNow()));wjT0=t;   // M21ii
          if(wjLogs.fetch_add(1)<80)msm2::writeLog("WS_FACE_EDGE_WRAP event=join off=%.3f,%.3f,%.3f speed=%.2f,%.2f,%.2f t=%.2f",wjJoin.d[0],wjJoin.d[1],wjJoin.d[2],wjTrack.v[0],wjTrack.v[1],wjTrack.v[2],t);}
        {const float x=std::fmin(1.f,(t-wjT0)/std::fmax(0.1f,1.f-wjT0));for(int i=0;i<3;++i)Bn[i]+=wjJoin.at(i,x);}
        wjTrack.note(Bn,qpcSec(qpcNow()));gePivot.edits.fetch_add(1,std::memory_order_relaxed);camGroundPoint(Bn,1.f-sm);wrapTraceSample(tr,Bn,1);
        return sp2Orig(tr,reinterpret_cast<std::uintptr_t>(Bn),r8,r9);}}}
  if(tr&&pos&&tr==gfTransform.load(std::memory_order_relaxed)&&!killed.load()){const std::int64_t q0=fhLock.qpc0.load(std::memory_order_acquire);   // M21km-r5
    if(q0){const double el=qpcSec(qpcNow()-q0);const bool landed=fhLock.holdStarted.load()&&gHeroClassStateRva.load()!=0xB44F0A0;
      if(el>=kFhLockMaxSec||landed){fhLock.qpc0.store(0);msm2::writeLog("WS_FACE_AIR_HIT event=lock_end reason=%s edits=%u el_ms=%.0f",landed?"game_left_jump":"timeout",fhLock.edits.load(),el*1000.0);}
      else{const float x=float(std::fmin(1.0,el/kFhLockSec)),sm=x*x*(3.f-2.f*x),st=fhLock.d0+(kFhLockStandoff-fhLock.d0)*sm;float pd=0.f,Bn[4];
        for(int i=0;i<3;++i){pd+=(fhLock.p0[i]-fhLock.hp[i])*fhLock.n[i];}for(int i=0;i<3;++i){Bn[i]=fhLock.p0[i]+(st-pd)*fhLock.n[i];}Bn[3]=1.f;
        // r8: on the face at the hold start: count it as the MOD's face landing so lpDetour lets the game land (JumpLand)
        if(x>=1.f&&fhLock.holdStarted.load()&&!fhLock.landAsked.exchange(true)){ffLandMs.store(GetTickCount64());msm2::writeLog("WS_FACE_AIR_HIT event=lock_land_request el_ms=%.0f",el*1000.0);}
        fhLock.edits.fetch_add(1,std::memory_order_relaxed);return sp2Orig(tr,reinterpret_cast<std::uintptr_t>(Bn),r8,r9);}}}
  bool force=tr&&pos&&tr==gfTransform.load(std::memory_order_relaxed)&&gfOn.load(std::memory_order_relaxed)&&ws::drive::wsGravitySetPos.load(std::memory_order_relaxed)&&!killed.load();
  bool diagnostic=tr&&pos&&stateDiagOn.load()&&tr==stateHeroTransform.load()&&!killed.load();
  bool stopSample=tr&&pos&&tr==gfTransform.load()&&gbHoldA.load()&&ws::drive::wsGravityForce.load()&&ws::drive::wsGravitySetPos.load()&&!killed.load();
  if(force||diagnostic||stopSample){float A[3],B[3];
    if(msm2::readMemory(tr+0x30,A,12)&&msm2::readMemory(pos,B,12)&&std::isfinite(A[0])&&std::isfinite(A[1])&&std::isfinite(A[2])&&std::isfinite(B[0])&&std::isfinite(B[1])&&std::isfinite(B[2])){
      if(stopSample)sampleStopMotion(tr,qpcSec(qpcNow()),A);
      std::unique_lock<std::mutex> frameLock(stateFramesMu,std::defer_lock);
      bool captured=diagnostic&&frameLock.try_lock();
      if(diagnostic&&!captured)stateDrops.fetch_add(1); // drop uncertain diagnostics, never block the game
      if(captured){auto epoch=stateEpoch.load(),drops=stateDrops.load();
        if(stateFrameTransform!=tr||stateFrameEpoch!=epoch||stateFrameDrops!=drops){stateFrames.reset();stateFrameTransform=tr;stateFrameEpoch=epoch;stateFrameDrops=drops;}
        bool hold=gfOn.load()&&!wsActiveNow(GetTickCount64());
        StateContext context{hold,gfPinnedNow.load(),gfFaceAirNow.load(),std::hypot(wgiLx.load(),wgiLy.load())>0.5f,stateVertical.load()};
        stateFrames.call(qpcSec(qpcNow()),A,context);
      }
      float Bn[4]={B[0],B[1],B[2],1.f};
      if(force){FaceFacingCallScope facingScope(tr);sp2HeroCalls.fetch_add(1,std::memory_order_relaxed);gmQpc.store(qpcNow(),std::memory_order_relaxed);static thread_local HeroFrameClock traceClock;static thread_local std::uintptr_t traceOwner=0;
        double traceNow=qpcSec(qpcNow());if(traceOwner!=tr){traceClock={};traceOwner=tr;}
        bool traceFrame=traceClock.step(traceNow,true);float gameRows[12]{};bool gameValid=msm2::readMemory(tr,gameRows,48);auto beforeWrites=airFacingWrites.load();
        gfStep(A,Bn);postPivotClamp(Bn);glideClamp(Bn);carryStep(Bn);restoreGroundClamp(Bn);idleAnchor(Bn);camGroundPointAfter(Bn);camFollowClamp(Bn);airFacingStep();blockedScanStep(A);stuckStateStep(A);wrapTraceSample(tr,Bn,2);if(traceFrame)stopTraceSample(Bn,gameRows,gameValid,airFacingWrites.load()>beforeWrites);faceWrPublish(traceFrame);}
      if(captured){stateFrames.applied(B,Bn);frameLock.unlock();}
      if(force)wjTrack.note(Bn,qpcSec(qpcNow()));   // M21ii
      if(force&&(Bn[0]!=B[0]||Bn[1]!=B[1]||Bn[2]!=B[2])){sp2Edits.fetch_add(1,std::memory_order_relaxed);return sp2Orig(tr,reinterpret_cast<std::uintptr_t>(Bn),r8,r9);}
    }
  }
  return sp2Orig(tr,pos,r8,r9);
}
void sp2Install(std::uintptr_t image, std::size_t imageSize) {
  if (!image || imageSize <= kSetPosRva + 64) return;
  auto t = image + kSetPosRva; unsigned char code[64]{}; char hash[65]{};
  DWORD64 fb = 0; auto* fe = RtlLookupFunctionEntry(t, &fb, nullptr);
  bool ok = fe && fb == image && fe->BeginAddress == kSetPosRva && msm2::readMemory(t, code, sizeof code) && sha256(code, sizeof code, hash) && !std::strcmp(hash, kSetPosSha);
  if (ok) ok = MH_CreateHook(reinterpret_cast<void*>(t), reinterpret_cast<void*>(&sp2Detour), reinterpret_cast<void**>(&sp2Orig)) == MH_OK && MH_EnableHook(reinterpret_cast<void*>(t)) == MH_OK;
  msm2::writeLog("WS_SETPOS_HOOK installed=%u rva=0x2cfc900 sha256=%s enabled=%u", unsigned(ok), hash[0] ? hash : "none", unsigned(ws::drive::wsGravitySetPos.load()));
}
// M21af-r6 (VERIFIED-STATIC r5, analysis/M21AF_JUMP_LANDING_STATIC_20261207.md): HeroStateJumpLocal slot 28 (0x12EC470)
// references HeroStateJumpLandIdle. Log-only hook (it only takes `this`): the caller, the hero state before/after the call,
// the hold flag, state+0x278 and TM+0x7C0 (both read by the function). Per air: first 6 calls, any call that changes the
// state or returns a non-zero low byte; at most 600 lines. Exact-build guard as the other hooks (pdata begin + SHA-256).
constexpr std::uintptr_t kJumpLandRva = 0x12EC470;
constexpr char kJumpLandSha[] = "934c83240afd79ecee21a1e7b521f69b7a6369650a3a5720a13f6ea4ae4c08e4";   // first 64 bytes
using JumpLandFn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t);
JumpLandFn jlOrig{}; std::atomic<std::uintptr_t> jlImage{0}; std::atomic<unsigned> jlLogs{0}, jlAirCalls{0}; std::atomic<std::uint64_t> jlAir{0};
std::uintptr_t jlDetour(std::uintptr_t s, std::uintptr_t a2, std::uintptr_t a3, std::uintptr_t a4) {
  auto before = gHeroClassStateRva.load();
  auto r = jlOrig(s, a2, a3, a4);
  if (killed.load(std::memory_order_relaxed) || jlLogs.load(std::memory_order_relaxed) >= 600) return r;
  auto after = gHeroClassStateRva.load(); auto am = lc::airMs.load();
  if (jlAir.exchange(am) != am) jlAirCalls.store(0);
  unsigned n = jlAirCalls.fetch_add(1) + 1;
  if (n > 6 && before == after && (r & 0xFF) == 0) return r;
  jlLogs.fetch_add(1);
  auto ret = reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)); auto img = jlImage.load();
  float s278 = -99.f; std::uintptr_t tm = 0; std::uint32_t c0 = 0xFFFFFFFFu;
  msm2::readMemory(s + 0x278, &s278, 4); bool okt = msm2::readMemory(s + 0x110, &tm, 8) && afPtr(tm) && msm2::readMemory(tm + 0x7C0, &c0, 4);
  msm2::writeLog("WS_JUMP_LAND_CALL n=%u since_air_ms=%lld caller_rva=0x%llx before=0x%llx after=0x%llx ret_lo=%u hold=%u s278=%.3f tm=%u tm7c0=0x%08x read_only=1",
    n, am ? (long long)(GetTickCount64() - am) : -1LL, (unsigned long long)(img && ret > img ? ret - img : 0), (unsigned long long)before, (unsigned long long)after,
    unsigned(r & 0xFF), unsigned(gbHoldA.load()), s278, unsigned(okt), c0);
  return r;
}
// M21af-r7 (log 20261207-222734, VERIFIED-RUNTIME): slot 28 runs exactly once per jump, at the landing, called from the jump
// update (0x12EBA3B) only after slot 26 (+0xD0, 0x12EC130) returned true; on the face that happens 220-520 ms later than on
// the roof. Slot 26 (VERIFIED-STATIC) compares the sign of state+0x25C with the sign of mover M+0x604 (M = [[state+0x128]+0xF8]),
// then reads state+0x278, a component flag (+0x474 bit 0x40), sub-state +0x354, state+0x24C and finally returns M+0x6DC >= 0.
// Log-only hook: per call in the air, its inputs and result; first 3 calls, every result change, every 10th call; <= 1500.
constexpr std::uintptr_t kLandPredRva = 0x12EC130;
constexpr char kLandPredSha[] = "57ad052dfa68cb683d6e91164a035641656b59508f6308a8119b1bcddc2888b1";   // first 64 bytes
JumpLandFn lpOrig{}; std::atomic<unsigned> lpLogs{0}, lpAirCalls{0}; std::atomic<std::uint64_t> lpAir{0}; std::atomic<unsigned> lpLast{2};
// M21af-r8 (log 20261207-224131, VERIFIED-RUNTIME): on the face the mover already reports support (M+0x6DC > 0 from 15 ms)
// and M+0x604 = 0, and slot 26 stays false until 1.09-1.23 s, while the MOD's own face landing (WS_FACE_FALL event=land,
// contact) came at 0.58-0.74 s: the 0.46-0.66 s gap is the landing lag. Landing hand-off: during our face hold (gbHoldA), in
// the game's jump state, after the MOD's face landing of this air, a false result becomes true; the game's own landing
// method (slot 28) then runs with its own checks. No memory write; F8 stops it; every override is logged (<= 200 lines).
std::atomic<unsigned> lpOverrides{0};
std::uintptr_t lpDetour(std::uintptr_t s, std::uintptr_t a2, std::uintptr_t a3, std::uintptr_t a4) {
  auto r = lpOrig(s, a2, a3, a4);
  if (killed.load(std::memory_order_relaxed)) return r;
  auto am = lc::airMs.load();
  // M21bq (log 20261208-202727, VERIFIED-RUNTIME): after a face zip (and long face airs) the game is already in its fall
  // state 0xB44E0B0 at the MOD landing, so the hand-off never ran (0 overrides): the game stayed airborne for up to 9.5 s
  // (state+0x25C down to -55 m/s), the MOD walk-off detector saw that fall and released the held hero (15 m false falls).
  // The same slot-26 predicate runs in the fall state; the hand-off now covers both states.
  const auto lpState = gHeroClassStateRva.load();
  // M21ch (log 20261209-030638 18:09:18.8-19.5, VERIFIED-RUNTIME): air start 29.7 s and face landing 12.4 s old, a real
  // walk-off fall (7 m along the face gravity) got the hand-off every frame: 26 fall/landing swaps in 0.66 s. During an
  // active walk-off the MOD has not landed this fall; no hand-off then.
  // M21dj (owner R4 "web zip: landing lag sometimes", video 13-29-24, log 20261209-132518, VERIFIED-RUNTIME): after the
  // MOD's zip landing the game stayed in its zip air 0xB45D6B0 for 14-221 ms; in the slow cases (04:26:12.700 -> 12.921,
  // 47.992 -> 48.138) this predicate kept returning false while the state's vertical speed (j25c) was still positive, then
  // true by itself. The predicate runs in 0xB45D6B0 (43 calls in that log), so the hand-off covers it too.
  // M21mc (log 20261216-050735 20:14:48.267-.431 UTC): after a cancel like B (face gravity already off, the hold restoring)
  // the hand-off still turned the falling hero's every fall into a landing: fall/landing swaps every 16 ms for 0.16 s in
  // mid-air. Only while the face gravity is on.
  // M21mq (log 20261216-205436 11:59:19.955-31.083 UTC, VERIFIED-RUNTIME): Shift+D, Space, X on the wall: run 0xB4519A0 ->
  // 0xB453400 -> edge leap 0xB44F4C0 (no 0xB44F0A0, so no air start); the MOD released the face fall at 21.591 and landed it
  // (game_fall_ended, which set no face landing time) at 21.803; the game stayed in 0xB44F4C0 with state+0x25C down to -55 m/s,
  // ground 0.14 m, the hero held still on the face for 9.3 s until the stuck-state cancel. The edge leap now starts the air
  // time, is covered by the hand-off, and the game_fall_ended landing sets the face landing time.
  if ((r & 0xFF) == 0 && am && gbHoldA.load() && gfOn.load() && !gfWalkoffActive.load() && (lpState == 0xB44F0A0 || lpState == 0xB44E0B0 || lpState == 0xB45D6B0 || lpState == 0xB44F4C0)) {
    auto fl = ffLandMs.load();
    // M21cl (log 20261209-044744 20:03:21.4-24.0, VERIFIED-RUNTIME): the hero held on the face plane past its real end had
    // the game's ground 6.8-7.1 m away (X+0x440, face-gravity height); the hand-off returned every fall to the landing
    // move within 13 ms (fall/landing-move cycle every ~130 ms) and a 2.5 s D hold moved the hero 0 m. At real face
    // landings that height is <= 0.31 m (M21ch runtime). No hand-off with the game's ground more than 1 m away.
    float lpGround = 0.f; if (gbAddr > 0x5F4) msm2::readMemory(gbAddr - 0x5F4 + 0x440, &lpGround, 4);
    if (std::isfinite(lpGround) && lpGround > 1.f) { static std::atomic<unsigned> farLogs{0};
      if (farLogs.fetch_add(1) < 40) msm2::writeLog("WS_LAND_HANDOFF event=skipped_far_ground ground_h=%.3f state=0x%llx", lpGround, (unsigned long long)lpState);
      fl = 0; }
    if (fl >= am) { r = (r & ~std::uintptr_t(0xFF)) | 1u;
      if (lpOverrides.fetch_add(1) < 200) { auto now = GetTickCount64();
        msm2::writeLog("WS_LAND_HANDOFF event=override since_air_ms=%lld since_face_land_ms=%lld state=0x%llx write=0", (long long)(now - am), (long long)(now - fl), (unsigned long long)lpState); } } }
  if (lpLogs.load(std::memory_order_relaxed) >= 1500) return r;
  if (lpAir.exchange(am) != am) { lpAirCalls.store(0); lpLast.store(2); }
  unsigned n = lpAirCalls.fetch_add(1) + 1; unsigned res = unsigned(r & 0xFF) ? 1u : 0u;
  if (!(n <= 3 || lpLast.exchange(res) != res || n % 10 == 0)) return r;
  lpLogs.fetch_add(1);
  float j24c = -99.f, j25c = -99.f, s278 = -99.f, m6[2]{-99.f, -99.f}, m6dc = -99.f; std::uint32_t sub = 0xFFFFFFFFu; std::uintptr_t m1 = 0, mv = 0;
  msm2::readMemory(s + 0x24C, &j24c, 4); msm2::readMemory(s + 0x25C, &j25c, 4); msm2::readMemory(s + 0x278, &s278, 4); msm2::readMemory(s + 0x354, &sub, 4);
  bool okm = msm2::readMemory(s + 0x128, &m1, 8) && afPtr(m1) && msm2::readMemory(m1 + 0xF8, &mv, 8) && afPtr(mv) && msm2::readMemory(mv + 0x600, m6, 8) && msm2::readMemory(mv + 0x6DC, &m6dc, 4);
  msm2::writeLog("WS_LAND_PRED n=%u since_air_ms=%lld ret=%u hold=%u state=0x%llx j24c=%.3f j25c=%.3f s278=%.3f sub=%u mv=%u m600=%.3f,%.3f m6dc=%.3f read_only=1",
    n, am ? (long long)(GetTickCount64() - am) : -1LL, res, unsigned(gbHoldA.load()), (unsigned long long)gHeroClassStateRva.load(), j24c, j25c, s278, sub, unsigned(okm), m6[0], m6[1], m6dc);
  return r;
}
// M21if probe (read-only): what the game's parkour sees on a face and on the ground. Static (2026-12-12): HeroTransitionManager slot 96 (0x1115320) asks for
// SprintMount / MountToVault from a target (normal +4, ledge point +0x10); its height is ledge.y - hero.y and its direction x/z only, so it assumes the world's up.
// Slot 97 (0x1115180) takes the best target of HeroFreeRunTargeting (component +0x240: best +0x5B30, valid +0x5B71, list +0x5D18 stride 0x50, count +0x5EE8).
constexpr std::uintptr_t kMountReqRva = 0x1115320, kMountBestRva = 0x1115180;
constexpr char kMountReqSha[] = "a7bb387e80f5a94ac5c72640b3339ec735d3dd18ae98752fe42d7bd0099563b1", kMountBestSha[] = "ff18afc3a1a9f77205573915e23e73c108a9cd69b6969a3b07c3e2a1a1a4fe13";
using MountReqFn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t);
using MountBestFn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, float, std::uintptr_t, std::uintptr_t);
MountReqFn mountReqOrig{}; MountBestFn mountBestOrig{}; std::atomic<std::uintptr_t> mountMgr{0}; std::atomic<unsigned> mountLogs{0}, mountBestCalls{0};
std::uintptr_t mountReqDetour(std::uintptr_t mgr, std::uintptr_t target, std::uintptr_t a, std::uintptr_t b, std::uintptr_t c) {
  float hp[3]{}, sp = 0; unsigned char t[0x50]{}; const bool ok = msm2::readMemory(mgr + 0x710, hp, sizeof hp) && msm2::readMemory(target, t, sizeof t); msm2::readMemory(mgr + 0x7D4, &sp, 4);
  // M21ik-r1 (run 20261212-014155 16:45:46.679, VERIFIED-RUNTIME): on a wall the game's own target (a flower pot, its top toward the world's up) started a climb 9 m
  // along the wall. On a face that is not a floor only the obstacles measured along the face count (vaultRequest).
  // M21kz (log 20261215-013934 16:47:06.838-.841 UTC, VERIFIED-RUNTIME): 2 ms after a walk re-pin onto the lamp chamfer (not pinned during
  // the transfer) the game's own target (world up, height 1.61, 6.06 m away) started SprintMount on the face. A face transfer counts as on the face.
  // M21kz-r1 (log 20261215-020500 17:17:12.352 UTC, VERIFIED-RUNTIME): 280 ms after a walk re-pin (transfer over, not yet pinned) the game's own
  // target (height -1.87, 5.31 m away) started SprintMount and carried the hero 15 m along the wall. Refused for the whole WS on a non-floor face.
  const bool off = ws::settings::faceParkour.load(std::memory_order_relaxed) && gfOn.load() && gfN0[1].load() < 0.7f;
  const auto r = off ? std::uintptr_t(0) : mountReqOrig(mgr, target, a, b, c); mountMgr.store(mgr, std::memory_order_relaxed);
  static std::uint64_t last = 0; static unsigned lastR = 9; const auto now = GetTickCount64(); const unsigned res = unsigned(r & 0xFF);
  if (ok && (res != lastR || now - last > 150) && mountLogs.fetch_add(1) < 600) { last = now; lastR = res; float n[3], q[3]; std::memcpy(n, t + 4, 12); std::memcpy(q, t + 0x10, 12);
    msm2::writeLog("WS_PARKOUR_PROBE event=request ret=%u hold=%u state=0x%llx d=%.2f,%.2f,%.2f n=%.2f,%.2f,%.2f hero=%.2f,%.2f,%.2f speed=%.2f args=%u,%u,%u flags=%02x,%02x,%02x b48=%02x,%02x,%02x,%02x refused=%u", res, unsigned(gfOn.load()), (unsigned long long)gHeroClassStateRva.load(),
      q[0] - hp[0], q[1] - hp[1], q[2] - hp[2], n[0], n[1], n[2], hp[0], hp[1], hp[2], sp, unsigned(a & 0xFF), unsigned(b & 0xFF), unsigned(c & 0xFF), t[0x44], t[0x45], t[0x46], t[0x48], t[0x49], t[0x4A], t[0x4B], unsigned(off)); }
  return r;
}
// M21kz-r2 (log 20261215-022627 17:31:39.549 UTC, VERIFIED-RUNTIME): with slot 96 refused the game still started SprintMount on the face while
// pinned (pick face=0, height -0.99, 5.35 m, no slot 96 request). Static (2026-12-15): HeroTransitionManager slot 105 (0x1117060) takes the best
// target of HeroFreeRunTargeting itself and always asks for SprintMount 0xB453400 (lea rdx at 0x11176C3). Refused the same way on a face.
constexpr std::uintptr_t kMountBestReqRva = 0x1117060; constexpr char kMountBestReqSha[] = "1b9b90234c31898e417f8f2ce220e64c7a6f5bef21a3086037f70575d89c1398";
using MountBestReqFn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t);
MountBestReqFn mountBestReqOrig{};
std::uintptr_t mountBestReqDetour(std::uintptr_t mgr, std::uintptr_t a, std::uintptr_t b, std::uintptr_t c, std::uintptr_t d, std::uintptr_t e, std::uintptr_t f, std::uintptr_t g) {
  if (ws::settings::faceParkour.load(std::memory_order_relaxed) && gfOn.load() && gfN0[1].load() < 0.7f && !killed.load()) {
    static std::atomic<unsigned> logs{0}; static std::uint64_t last = 0; const auto now = GetTickCount64();
    if (now - last > 500 && logs.fetch_add(1) < 60) { last = now; msm2::writeLog("WS_PARKOUR_PROBE event=best_request_refused slot=105 state=0x%llx pinned=%u", (unsigned long long)gHeroClassStateRva.load(), unsigned(gfPinnedNow.load())); }
    return 0; }
  return mountBestReqOrig(mgr, a, b, c, d, e, f, g);
}
// M21ik (owner 2026-12-12: parkour on a face as on the ground). Static (2026-12-12): the game's targets and heights use the world's up, so a run on a face never gets one.
// The whole SprintMount motion goes through one ledge frame, 0x121F000(state, out 4x4) = look(ledge point, way in, up (0,1,0)); the ledge point and normal are in [state+0x100]
// (+4, +0x10), filled in 0x121A590 at the start from an actor handle (an empty handle leaves them). The animation is chosen in 0x131BC30(state, in, out): in +4 distance,
// +8 height, +0x10 depth of the ground behind. So the obstacle found with rays is given to the game's own request (slot 96) as a target with no actor, in front of the hero
// and as high as the step, and the frame functions below answer with the real place and the face's up. The sprint button check is the game's own.
struct FaceVault { std::atomic<std::uintptr_t> state{0}, ctrl{0}; std::atomic<std::uint64_t> ms{0}; ws::vault::Step s; float hero[3]{}, dirW[3]{}, ahead{}, rise{}; } faceVault;
std::atomic<std::uint64_t> vaultArmMs{0}; std::uintptr_t vaultImage{}; std::atomic<float> gVaultGrantSpeed{0.f}, gVaultGrantRise{0.f};   // M21kt
constexpr std::uintptr_t kLedgeFillRva = 0x121A590, kLedgeFrameRva = 0x121F000, kMountPickRva = 0x131BC30, kLookRva = 0x3124360, kMountPickFrameRet = 0x131AAC4;
constexpr char kLedgeFillSha[] = "a871ef04b355022b3e56a4dc07c55c9d20d53babea7f5b1f3e55e94f8870a576", kLedgeFrameSha[] = "109a68498c9a5cebd15d70b1e5823a031dc3769a30a457b928e3649cd495df5e",
  kMountPickSha[] = "7888ca9ceb8cc41883a1639e70dee16cf6a0d76df23eccfe73b069d1c1eb9cd4", kLookSha[] = "eefc42b642efdd55f6a39307e3ec9407c14a00a5139b85f046bd9bcd1666bb7e";
using LedgeFillFn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t); using LedgeFrameFn = std::uintptr_t (*)(std::uintptr_t, float*); using MountPickFn = std::uintptr_t (*)(std::uintptr_t, float*, unsigned*);
using LookFn = float* (*)(float*, const float*, const float*, const float*);
LedgeFillFn ledgeFillOrig{}; LedgeFrameFn ledgeFrameOrig{}; MountPickFn mountPickOrig{}; LookFn vaultLook{};
bool vaultIs(std::uintptr_t state) { return state && state == faceVault.state.load(std::memory_order_acquire) && GetTickCount64() - faceVault.ms.load(std::memory_order_relaxed) < 4000; }
struct VaultFill { std::uintptr_t data; const float* p; float n[3]; }; void vaultFillCb(void* c) { auto& f = *static_cast<VaultFill*>(c); auto* d = reinterpret_cast<volatile float*>(f.data); for (int i = 0; i < 3; ++i) { d[1 + i] = f.p[i]; d[4 + i] = f.n[i]; } }
std::uintptr_t ledgeFillDetour(std::uintptr_t state, std::uintptr_t params) {
  const auto r = ledgeFillOrig(state, params);
  // M21ik-r1 (run 20261212-014155 16:45:30.176-.220, VERIFIED-RUNTIME): the request only queues the change; the state starts up to some frames later, outside the request.
  const std::uint64_t armed = vaultArmMs.load(std::memory_order_acquire), nowMs = GetTickCount64();
  if (armed && state && nowMs - armed < 400) { vaultArmMs.store(0); std::uintptr_t data = 0, handle = 0; if (params) msm2::readMemory(params + 0x23, &handle, 8);
    if (vaultLogs.fetch_add(1) < 400) msm2::writeLog("WS_FACE_VAULT event=start wait_ms=%llu state=0x%llx handle=0x%llx edge=%.3f,%.3f,%.3f", (unsigned long long)(nowMs - armed), (unsigned long long)state, (unsigned long long)handle, faceVault.s.edge[0], faceVault.s.edge[1], faceVault.s.edge[2]);
    if (msm2::readMemory(state + 0x100, &data, 8) && data) { VaultFill f{data, faceVault.s.edge, {-faceVault.s.dir[0], -faceVault.s.dir[1], -faceVault.s.dir[2]}}; ws_guarded_call(vaultFillCb, &f); }
    { float foot[3]; { std::lock_guard<std::mutex> lk(vaultSeen.mu); std::memcpy(foot, vaultSeen.foot, 12); } faceVault.ahead = std::fmax(0.3f, ws::vault::ahead(faceVault.s, foot)); if (const auto mgr = mountMgr.load()) msm2::readMemory(mgr + 0x710, faceVault.hero, 12); }   // he ran on while the change waited
    { std::uintptr_t owner = 0, ctrl = 0; if (!msm2::readMemory(state + 0xF0, &owner, 8) || !owner || !msm2::readMemory(owner + 0xF8, &ctrl, 8)) ctrl = 0; faceVault.ctrl.store(ctrl, std::memory_order_relaxed); }
    faceVault.ms.store(GetTickCount64(), std::memory_order_relaxed); faceVault.state.store(state, std::memory_order_release); }
  else if (state && state == faceVault.state.load(std::memory_order_relaxed)) faceVault.state.store(0);   // the same object starts an ordinary one
  return r;
}
std::uintptr_t ledgeFrameDetour(std::uintptr_t state, float* out) {
  const std::uintptr_t ret = reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)) - vaultImage;
  if (out && vaultLook && vaultIs(state)) { float p[3]; const auto& v = faceVault;
    if (ret == kMountPickFrameRet) { const float up[3] = {0.f, 1.f, 0.f}; for (int i = 0; i < 3; ++i) p[i] = v.hero[i] + v.ahead * v.dirW[i] + v.rise * up[i]; vaultLook(out, p, v.dirW, up); }   // the choice measures along the world's axes
    else { for (int i = 0; i < 3; ++i) p[i] = v.s.edge[i] + 0.15f * v.s.dir[i]; vaultLook(out, p, v.s.dir, v.s.n); }
    return reinterpret_cast<std::uintptr_t>(out); }
  return ledgeFrameOrig(state, out);
}
// M21im (run 20261212-021924 17:23:53, VERIFIED-RUNTIME): during the climb up a wall the hero turned 90 degrees to the side and then ran along the rim. Static: the ledge states
// (0x121FB70, 0x121FF90, 0x12201D0, 0x1220520, 0x1220810) send their facing through 0x351DC70(motion, displacement, facing, flag, flag), and 0x121FB70 flattens it onto the
// world's level plane; for a climb along the world's up nothing but noise is left. Their facing is the way in, so during a climb on a face it is the way in along the face.
constexpr std::uintptr_t kMotionSetRva = 0x351DC70; constexpr char kMotionSetSha[] = "9944ad6a139299a0f173b1caca76e535b96d6bc03c298f02be43d07c48d22baa";
using MotionSetFn = void (*)(std::uintptr_t, const float*, const float*, unsigned char, unsigned char); MotionSetFn motionSetOrig{};
void motionSetDetour(std::uintptr_t ctrl, const float* disp, const float* facing, unsigned char a, unsigned char b) {
  const std::uintptr_t ret = reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)) - vaultImage;
  if (facing && ctrl && ret > 0x121F000 && ret < 0x1221000 && ctrl == faceVault.ctrl.load(std::memory_order_relaxed) && vaultIs(faceVault.state.load(std::memory_order_acquire))) {
    const float f[3] = {faceVault.s.dir[0], faceVault.s.dir[1], faceVault.s.dir[2]}; static std::atomic<unsigned> logs{0}; static std::uint64_t seen = 0; const auto ms = faceVault.ms.load(std::memory_order_relaxed);
    if (seen != ms && logs.fetch_add(1) < 200) { seen = ms; msm2::writeLog("WS_FACE_VAULT event=facing game=%.3f,%.3f,%.3f used=%.3f,%.3f,%.3f ret=0x%llx", facing[0], facing[1], facing[2], f[0], f[1], f[2], (unsigned long long)ret); }
    return motionSetOrig(ctrl, disp, f, a, b); }
  motionSetOrig(ctrl, disp, facing, a, b);
}
std::uintptr_t mountPickDetour(std::uintptr_t state, float* in, unsigned* out) {
  const bool mine = vaultIs(state); if (mine && in) in[4] = faceVault.s.drop;
  const auto r = mountPickOrig(state, in, out); static std::atomic<unsigned> logs{0};
  if (in && out && logs.fetch_add(1) < 120) msm2::writeLog("WS_FACE_VAULT event=pick face=%u from=0x%08x dist=%.2f height=%.2f phase=%.2f drop=%.2f next=%.2f,%.2f,%.2f out=0x%08x,0x%08x,0x%08x,0x%08x,%.2f", unsigned(mine), reinterpret_cast<unsigned*>(in)[0], in[1], in[2], in[3], in[4], in[5], in[6], in[7], out[0], out[1], out[2], out[3], reinterpret_cast<float*>(out)[4]);
  return r;
}
struct VaultCall { std::uintptr_t mgr, target, ret; }; void vaultCallCb(void* c) { auto& k = *static_cast<VaultCall*>(c); k.ret = mountReqOrig(k.mgr, k.target, 0, 0, 0); }
bool vaultRequest(std::uintptr_t mgr) {
  if (!vaultLook || !ledgeFrameOrig || !ledgeFillOrig || !mountPickOrig || !mountReqOrig || killed.load() || !gfOn.load() || !gfPinnedNow.load() || gfFaceAirNow.load() || wgiLbDown.load() || geTransfer.load() || gePivot.on.load() || nativeMoveNow.load() || !ws::settings::faceParkour.load()) return false;
  const auto ms = GetTickCount64(); static std::uint64_t tryMs = 0; ws::vault::Step s; float foot[3], sp; bool push;
  if (ms - gGlideBackMs.load(std::memory_order_relaxed) < 300) return false;   // M21li
  // M21lx (log 20261216-052620 20:33:29.101-.578 UTC): running back at the thin obstacle the step was seen at 3.15 m, then
  // every front hit was on its chamfered corner (not_front) so the sighting was 250 ms old when it came due and the hero ran
  // into the obstacle with no request. A sighting stays usable for 700 ms while the hero has closed in on that edge since.
  { std::lock_guard<std::mutex> lk(vaultSeen.mu); const std::uint64_t age = ms - vaultSeen.ms;
    if (age > 700 || (age > 250 && !(ws::vault::ahead(vaultSeen.s, vaultSeen.foot) < vaultSeen.ah0 - 0.5f))) return false;
    s = vaultSeen.s; std::memcpy(foot, vaultSeen.foot, 12); sp = vaultSeen.speed; push = vaultSeen.push; }
  const float ah0 = ws::vault::ahead(s, foot), ah = push ? std::fmax(0.3f, ah0) : ah0, up = ws::vault::rise(s, foot); if (!(push ? ah0 > -0.2f && ah0 <= 1.2f : ws::vault::due(ah, sp)) || up < 0.3f || ms - tryMs < (push ? 500u : 50u) || vaultArmMs.load() + 150 > ms) return false; tryMs = ms;
  // M21lr (logs 20261215-183108 09:37:29.599 and 20261216-032544 18:31:41.236 UTC): granted step requests (rise 0.50 / 0.35, 8-10 m/s)
  // were dropped by the game with no refusal; the hero ran over the step. A request not started after 150 ms is asked again
  // while the step is still due ahead (was: one request per 400 ms).
  const unsigned retry = vaultArmMs.load() != 0;
  auto& v = faceVault; v.state.store(0); v.s = s; v.ahead = ah; v.rise = up; ws::vault::level(s.dir, v.dirW); if (!msm2::readMemory(mgr + 0x710, v.hero, 12)) return false;
  alignas(16) unsigned char t[0x50]{}; float tn[3] = {-v.dirW[0], 0.f, -v.dirW[2]}, tp[3]; for (int i = 0; i < 3; ++i) tp[i] = v.hero[i] + ah * v.dirW[i] + (i == 1 ? up : 0.f);
  std::memcpy(t + 4, tn, 12); std::memcpy(t + 0x10, tp, 12); const unsigned none = 0xFFFFFFFFu; std::memcpy(t + 0x38, &none, 4);
  // M21kx (owner logs 20261214-194457 10:46:26.110 rise 1.30 drop 10 and -195600 11:06:19.372 rise 0.50 drop -0.17: granted, never started;
  // all 12 face vaults that started were steps, drop = -rise). Static (2026-12-15, slot 96 0x1115320 at 0x1115a59-0x1115a6d): with no actor
  // the game asks for SprintMountToVault 0xB4536F0 first when the height is < 1.1 m, target byte +0x4B != 0 and +0x48 == 0; otherwise
  // SprintMount 0xB453400. The meaning of +0x4B ("can vault over") is a HYPOTHESIS. A low thin obstacle (ground found 2 m behind its front
  // within 0.35 m of the feet) is marked so.
  // M21lh (run 20261215-152923 06:35:13.020 UTC, sprint 9.1 m/s, step rise 0.56 drop -0.55: granted, no_start 406 ms later;
  // owner 20261214-195600 11:06:19.372 rise 0.50: the same). Every SprintMount that started was 1.08-1.49 m high. Experiment:
  // every obstacle under 1.1 m (also a step whose top goes on) asks for the low-obstacle path (+0x4B), which the game only
  // takes under 1.1 m. over = 1 thin obstacle, 2 step.
  // M21ll (same run 08:14:05.305): a 1.07 m obstacle at the building corner with nothing behind it (drop 10) was vaulted;
  // the hero ended 2.5 m off the corner over empty air in a fall/contact loop. With no ground behind, no low-obstacle path.
  const bool thin = up < 1.1f && s.drop < 9.f && s.drop > -0.35f, low = up < 1.1f && s.drop < 9.f; const unsigned over = thin ? 1u : (low ? 2u : 0u); if (low) t[0x4B] = 1;
  VaultCall c{mgr, reinterpret_cast<std::uintptr_t>(t), 0}; vaultArmMs.store(ms, std::memory_order_release); const bool ok = ws_guarded_call(vaultCallCb, &c); const bool got = ok && (c.ret & 0xFF);
  if (!got) { v.state.store(0); vaultArmMs.store(0); } else { gVaultGrantSpeed.store(sp); gVaultGrantRise.store(up);
    if (over != 0) { for (int i = 0; i < 3; ++i) { vaultOverPlane.p[i] = foot[i]; vaultOverPlane.n[i] = s.n[i]; } vaultOverPlane.ms.store(ms, std::memory_order_release); } else vaultOverPlane.ms.store(0); }
  if (vaultLogs.fetch_add(1) < 400) msm2::writeLog("WS_FACE_VAULT event=request blocked=%u retry=%u ret=%u over=%u guarded=%u ahead=%.2f rise=%.2f drop=%.2f speed=%.2f state=0x%llx obj=0x%llx", unsigned(push), retry, unsigned(got), over, unsigned(ok), ah, up, s.drop, sp, (unsigned long long)gHeroClassStateRva.load(), (unsigned long long)v.state.load());
  if (!ok) killed.store(true);
  return got;
}
// M21kt (owner logs 20261214-194457 10:46:26.110 and -195600 11:06:19.372 UTC): the request was granted (ret=1) but no climb
// started and the state stayed 0xB4519A0 (my runs: 10 of 12 grants started 0xB453400 within 50 ms). The state, stick,
// trigger and speed 400 ms after a grant that did not start are logged so that the owner's next log tells why.
void vaultNoStartCheck(std::uint64_t ms) {
  const std::uint64_t armed = vaultArmMs.load(std::memory_order_acquire); if (!armed || ms < armed || ms - armed < 400) return;
  std::uint64_t exp = armed; if (!vaultArmMs.compare_exchange_strong(exp, 0)) return; static std::atomic<unsigned> logs{0};
  if (logs.fetch_add(1) < 100) msm2::writeLog("WS_FACE_VAULT event=no_start wait_ms=%llu state=0x%llx speed=%.2f rise=%.2f stick=%.2f rt=%.2f lb=%u pinned=%u face_air=%u",
    (unsigned long long)(ms - armed), (unsigned long long)gHeroClassStateRva.load(), gVaultGrantSpeed.load(), gVaultGrantRise.load(), wgiStick.load(), wgiRt.load(), unsigned(wgiLbDown.load()), unsigned(gfPinnedNow.load()), unsigned(gfFaceAirNow.load()));
}
std::uintptr_t mountBestDetour(std::uintptr_t mgr, std::uintptr_t a, std::uintptr_t dir, float angle, std::uintptr_t b, std::uintptr_t c) {
  mountMgr.store(mgr, std::memory_order_relaxed); mountBestCalls.fetch_add(1, std::memory_order_relaxed); const auto r = mountBestOrig(mgr, a, dir, angle, b, c);
  return (r & 0xFF) ? r : (vaultRequest(mgr) ? (r | 1) : r); }
// hero thread, every 400 ms while the stick is held in the run state: the targets the game has right now
void mountProbe(const float* p, std::uint64_t ms) {
  static std::uint64_t next = 0; static unsigned logs = 0, lastCalls = 0; if (ms < next || logs >= 500 || gfMoveMag() < 0.25f || gHeroClassStateRva.load() != 0xB4519A0) return; next = ms + 400;
  const auto mgr = mountMgr.load(std::memory_order_relaxed); std::uintptr_t list = 0, comp = 0; if (!mgr || !msm2::readMemory(mgr + 0x658, &list, 8) || !list || !msm2::readMemory(list + 0x240, &comp, 8) || !comp) return;
  unsigned char valid = 0, best[0x50]{}, c[4][0x50]{}; std::uint32_t n = 0; if (!msm2::readMemory(comp + 0x5B71, &valid, 1) || !msm2::readMemory(comp + 0x5EE8, &n, 4) || !msm2::readMemory(comp + 0x5B30, best, sizeof best) || !msm2::readMemory(comp + 0x5D18, c, sizeof c)) return;
  char t[300]{}; int o = 0; for (unsigned i = 0; i < n && i < 4; ++i) { float q[3], m[3]; std::memcpy(q, c[i] + 0x10, 12); std::memcpy(m, c[i] + 4, 12); o += std::snprintf(t + o, sizeof t - o, " [%.1f,%.1f,%.1f n %.1f,%.1f,%.1f]", q[0] - p[0], q[1] - p[1], q[2] - p[2], m[0], m[1], m[2]); if (o >= int(sizeof t) - 1) break; }
  float q[3]; std::memcpy(q, best + 0x10, 12); const unsigned calls = mountBestCalls.load(); ++logs;
  msm2::writeLog("WS_PARKOUR_PROBE event=targets hold=%u best=%u best_d=%.2f,%.2f,%.2f count=%u calls=%u p=%.1f,%.1f,%.1f list=%s read_only=1", unsigned(gfOn.load()), unsigned(valid), valid ? q[0] - p[0] : 0.f, valid ? q[1] - p[1] : 0.f, valid ? q[2] - p[2] : 0.f, n, calls - lastCalls, p[0], p[1], p[2], t); lastCalls = calls;
}
void mountProbeInstall(std::uintptr_t image, std::size_t imageSize) {
  if (!image || imageSize <= kMountReqRva + 64) return;
  const struct { std::uintptr_t rva; const char* sha; void* to; void** orig; } h[7] = {{kMountBestReqRva, kMountBestReqSha, reinterpret_cast<void*>(&mountBestReqDetour), reinterpret_cast<void**>(&mountBestReqOrig)}, {kMountReqRva, kMountReqSha, reinterpret_cast<void*>(&mountReqDetour), reinterpret_cast<void**>(&mountReqOrig)}, {kMountBestRva, kMountBestSha, reinterpret_cast<void*>(&mountBestDetour), reinterpret_cast<void**>(&mountBestOrig)},
    {kLedgeFillRva, kLedgeFillSha, reinterpret_cast<void*>(&ledgeFillDetour), reinterpret_cast<void**>(&ledgeFillOrig)}, {kLedgeFrameRva, kLedgeFrameSha, reinterpret_cast<void*>(&ledgeFrameDetour), reinterpret_cast<void**>(&ledgeFrameOrig)}, {kMountPickRva, kMountPickSha, reinterpret_cast<void*>(&mountPickDetour), reinterpret_cast<void**>(&mountPickOrig)},
    {kMotionSetRva, kMotionSetSha, reinterpret_cast<void*>(&motionSetDetour), reinterpret_cast<void**>(&motionSetOrig)}};
  vaultImage = image; { unsigned char code[64]{}; char hash[65]{}; if (msm2::readMemory(image + kLookRva, code, sizeof code) && sha256(code, sizeof code, hash) && !std::strcmp(hash, kLookSha)) vaultLook = reinterpret_cast<LookFn>(image + kLookRva); }
  for (const auto& x : h) { auto* t = reinterpret_cast<void*>(image + x.rva); unsigned char code[64]{}; char hash[65]{}; DWORD64 fb = 0; auto* fe = RtlLookupFunctionEntry(image + x.rva, &fb, nullptr);
    bool ok = fe && fb == image && fe->BeginAddress == x.rva && msm2::readMemory(image + x.rva, code, sizeof code) && sha256(code, sizeof code, hash) && !std::strcmp(hash, x.sha);
    if (ok) ok = MH_CreateHook(t, x.to, x.orig) == MH_OK && MH_EnableHook(t) == MH_OK;
    msm2::writeLog("WS_PARKOUR_PROBE event=hook installed=%u rva=0x%llx sha256=%s read_only=1", unsigned(ok), (unsigned long long)x.rva, hash[0] ? hash : "none"); }
}
void jlInstall(std::uintptr_t image, std::size_t imageSize) {
  if (image && imageSize > kLandPredRva + 64) {
    auto t = image + kLandPredRva; unsigned char code[64]{}; char hash[65]{}; DWORD64 fb = 0; auto* fe = RtlLookupFunctionEntry(t, &fb, nullptr);
    bool ok = fe && fb == image && fe->BeginAddress == kLandPredRva && msm2::readMemory(t, code, sizeof code) && sha256(code, sizeof code, hash) && !std::strcmp(hash, kLandPredSha);
    if (ok) ok = MH_CreateHook(reinterpret_cast<void*>(t), reinterpret_cast<void*>(&lpDetour), reinterpret_cast<void**>(&lpOrig)) == MH_OK && MH_EnableHook(reinterpret_cast<void*>(t)) == MH_OK;
    msm2::writeLog("WS_LAND_PRED_HOOK installed=%u rva=0x12ec130 sha256=%s read_only=1", unsigned(ok), hash[0] ? hash : "none"); }
  if (!image || imageSize <= kJumpLandRva + 64) return;
  auto t = image + kJumpLandRva; unsigned char code[64]{}; char hash[65]{};
  DWORD64 fb = 0; auto* fe = RtlLookupFunctionEntry(t, &fb, nullptr);
  bool ok = fe && fb == image && fe->BeginAddress == kJumpLandRva && msm2::readMemory(t, code, sizeof code) && sha256(code, sizeof code, hash) && !std::strcmp(hash, kJumpLandSha);
  jlImage.store(image);
  if (ok) ok = MH_CreateHook(reinterpret_cast<void*>(t), reinterpret_cast<void*>(&jlDetour), reinterpret_cast<void**>(&jlOrig)) == MH_OK && MH_EnableHook(reinterpret_cast<void*>(t)) == MH_OK;
  msm2::writeLog("WS_JUMP_LAND_HOOK installed=%u rva=0x12ec470 sha256=%s read_only=1", unsigned(ok), hash[0] ? hash : "none");
}
// M21ij (run step7, VERIFIED-RUNTIME + VERIFIED-STATIC): the camera follows the hero through a CameraTargetBlender (component +0x48 = tracked place, about 0.05 s behind him).
// Its update 0x333DA80(component, out, target, force) goes there smoothly, or at once when `force` or the byte +0x12A (one request, set by 0x333D690) is set. At a change of surface
// the game asked for that, and the view jumped by the whole distance (0.18-0.23 m). While the hero is on a face, or was 0.4 s ago, and the tracked place is near him, it stays smooth.
constexpr std::uintptr_t kBlendRva = 0x333DA80; constexpr char kBlendSha[] = "f9aa8d75d35dd0364cc9b593777f042d77f4b05b6d9c62dfee50b4c474ad27f3";
using BlendFn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t);
BlendFn blendOrig{}; std::uintptr_t blendImage{}; std::atomic<unsigned> blendLogs{0};
struct ByteClear { std::uintptr_t a; }; void byteClearCb(void* c) { *reinterpret_cast<volatile unsigned char*>(static_cast<ByteClear*>(c)->a) = 0; }
std::uintptr_t blendDetour(std::uintptr_t comp, std::uintptr_t out, std::uintptr_t target, std::uintptr_t force) {
  static std::atomic<std::uint64_t> onMs{0}; const std::uint64_t ms = GetTickCount64(); if (gfOn.load(std::memory_order_relaxed) || gePivot.on.load(std::memory_order_relaxed)) onMs.store(ms, std::memory_order_relaxed);
  if (comp && target && !killed.load(std::memory_order_relaxed) && ms - onMs.load(std::memory_order_relaxed) < 400) {
    unsigned char f[3]{}; float at[3]{}, hp[3]{}; const std::uintptr_t tr = gfTransform.load(std::memory_order_relaxed);
    if (msm2::readMemory(comp + 0x128, f, 3) && (f[2] || (force & 0xFF)) && tr && msm2::readMemory(comp + 0x48, at, 12) && msm2::readMemory(tr + 0x30, hp, 12)) {
      const float d = std::hypot(at[0] - hp[0], at[1] - hp[1], at[2] - hp[2]); const bool keep = ws::settings::cameraKeepFollow.load(std::memory_order_relaxed) && !f[0] && std::isfinite(d) && d < 1.5f; bool done = keep;
      if (keep && f[2]) { ByteClear b{comp + 0x12A}; done = ws_guarded_call(byteClearCb, &b); }
      if (d > 0.02f && blendLogs.fetch_add(1, std::memory_order_relaxed) < 200) msm2::writeLog("WS_CAMERA_FOLLOW event=%s dist=%.3f force=%u flag=%u locked=%u caller=0x%llx", done ? "snap_kept_smooth" : "snap", d, unsigned(force & 0xFF), unsigned(f[2]), unsigned(f[0]), (unsigned long long)(reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)) - blendImage));
      if (done) force &= ~std::uintptr_t(0xFF); } }
  return blendOrig(comp, out, target, force);
}
// M21io (runs 20261212-023748 17:43:36.9 and -024743 17:53:57.0, VERIFIED-RUNTIME): after a climb and at a post corner the follow point went back to the hero in one frame
// (1.37 m and 1.57 m; 4.2-4.8 degrees on the screen). Static: the follow point of a frame comes from 0x105F4D0(manager, out, mode, ..), called twice by 0x1065E50 (the two
// modes it blends); the base is the translation of the matrix at [[manager+0x10]]. Mode 0 uses the hero's own up, the others the world's height. On a face (and until the offset has
// settled after it) the offset from that base is the mode 0 one, cut to 0.35 m along the normal and 1 m along the face, 0 in the other modes, and it changes smoothly.
constexpr std::uintptr_t kFollowRva = 0x105F4D0; constexpr char kFollowSha[] = "e2294c1e0c3bbc537239827e687506a5e7bdb319e95de3c43bfa7930ffaef582";
using FollowFn = std::uintptr_t (*)(std::uintptr_t, float*, unsigned, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t); FollowFn followOrig{};
std::uintptr_t followDetour(std::uintptr_t mgr, float* out, unsigned mode, std::uintptr_t a, std::uintptr_t b, std::uintptr_t c, std::uintptr_t d, std::uintptr_t e) {
  const auto r = followOrig(mgr, out, mode, a, b, c, d, e); const std::uintptr_t ret = reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)) - blendImage;
  const int k = ret == 0x1065F87 ? 0 : ret == 0x1065FD4 ? 1 : -1; if (k < 0 || !out || mgr != ws_camref_this) return r;
  std::uintptr_t q = 0, mx = 0; float base[3]; if (!msm2::readMemory(mgr + 0x10, &q, 8) || !q || !msm2::readMemory(q, &mx, 8) || !mx || !msm2::readMemory(mx + 0x30, base, 12)) return r;
  static ws::follow::Limit lim[2]; static std::uint64_t faceMs = 0; static bool held[2]{}; static std::atomic<unsigned> logs{0};
  const double now = qpcSec(qpcNow()); const std::uint64_t ms = GetTickCount64(); float o[3] = {out[0] - base[0], out[1] - base[1], out[2] - base[2]}; if (!std::isfinite(o[0] + o[1] + o[2])) return r;
  if (gfOn.load(std::memory_order_relaxed) || gePivot.on.load(std::memory_order_relaxed) || geTransfer.load()) faceMs = ms;
  const bool face = faceMs && ms - faceMs < 400, on = ws::settings::cameraKeepFollow.load(std::memory_order_relaxed) && !killed.load(std::memory_order_relaxed) && (face || (held[k] && ms - faceMs < 1500));
  if (!on) { lim[k].track(o, now); held[k] = false; return r; }
  float to[3] = {o[0], o[1], o[2]}; if (face) { const float n[3] = {gfN0[0].load(std::memory_order_relaxed), gfN0[1].load(std::memory_order_relaxed), gfN0[2].load(std::memory_order_relaxed)}; const float z[3]{}; ws::follow::cut(mode == 0 ? o : z, n, to); }
  const float left = lim[k].step(to, now); const float dx = lim[k].o[0] - o[0], dy = lim[k].o[1] - o[1], dz = lim[k].o[2] - o[2], moved = std::sqrt(dx * dx + dy * dy + dz * dz);
  held[k] = face || left > 0.02f; static std::uint64_t logMs[2]{};
  if (mode != 5 && moved > 0.25f && ms - logMs[k] > 200 && logs.fetch_add(1) < 200) { logMs[k] = ms; msm2::writeLog("WS_CAMERA_FOLLOW event=limited call=%d mode=%u face=%u game=%.3f,%.3f,%.3f used=%.3f,%.3f,%.3f", k, mode, unsigned(face), o[0], o[1], o[2], lim[k].o[0], lim[k].o[1], lim[k].o[2]); }
  for (int i = 0; i < 3; ++i) out[i] = base[i] + lim[k].o[i];
  return r;
}
void followInstall(std::uintptr_t image, std::size_t imageSize) {
  if (!image || imageSize <= kFollowRva + 64) return;
  blendImage = image; auto* t = reinterpret_cast<void*>(image + kFollowRva); unsigned char code[64]{}; char hash[65]{}; DWORD64 fb = 0; auto* fe = RtlLookupFunctionEntry(image + kFollowRva, &fb, nullptr);
  bool ok = fe && fb == image && fe->BeginAddress == kFollowRva && msm2::readMemory(image + kFollowRva, code, sizeof code) && sha256(code, sizeof code, hash) && !std::strcmp(hash, kFollowSha);
  if (ok) ok = MH_CreateHook(t, reinterpret_cast<void*>(&followDetour), reinterpret_cast<void**>(&followOrig)) == MH_OK && MH_EnableHook(t) == MH_OK;
  msm2::writeLog("WS_CAMERA_FOLLOW event=limit_hook installed=%u rva=0x105f4d0 sha256=%s", unsigned(ok), hash[0] ? hash : "none");
}
// M21ip (owner, part E: a stable web swing under a face's gravity). Static (2026-12-12): HeroStateSwing (visible side, 0x132A970 at the start) and HeroStateSwingLocal
// (motion, 0x13315D0 at the start, 0x133D620 per tick) take the same attach point from the request (+0x2C local, +0x38 target, in the frame of the object at +0x160 / +0x490),
// and the motion uses the world's up everywhere. The attach point is turned once about the hero into the face's frame, so the web is drawn there. The motion goes on in the
// world's up: before a tick the object's matrix, the hero, the camera and the stick are turned into that frame about the hero's place, and what the tick gives out
// (displacement 0x13369B0, facing 0x13364B0, velocity and rope direction sent to the animation) is turned back. On release the velocity is real again.
struct SwingRun {
  ws::swing::JumpRetry jumpRetry;
  float turned[16]{};
  bool haveTurned{};
  unsigned reused{};
  std::atomic<bool> on{false}; std::atomic<std::uintptr_t> state{0}, visual{0}; ws::swing::Frame f; std::uint64_t ms{}; float n[3]{}, p0[3]{}, hero[3]{}, m[16]{}, from[3]{}, aIn[3]{}, aOut[3]{}, tOut[3]{}, aWorld[3]{}; bool haveM{}, sent{}; unsigned ticks{}, cuts{}; double logT{}; float keepV[3]{}, keepR[3]{}; float faced[12]{}; bool haveFaced{}; unsigned faceWrites{}, faceLost{}; float faceMaxStep{}, apexPeak{}, faceLostDeg{}; } swingRun;
std::atomic<unsigned> swingLogs{0};
struct SwingWrite { std::uintptr_t a; const void* v; std::size_t n; }; void swingWriteCb(void* c) { const auto& w = *static_cast<SwingWrite*>(c); std::memcpy(reinterpret_cast<void*>(w.a), w.v, w.n); }
bool swingPut(std::uintptr_t a, const void* v, std::size_t n) { SwingWrite w{a, v, n}; return ws_guarded_call(swingWriteCb, &w); }
bool swingHero(float* p) { const auto tr = gfTransform.load(std::memory_order_relaxed); return tr && msm2::readMemory(tr + 0x30, p, 12) && std::isfinite(p[0] + p[1] + p[2]); }
bool swingMine(std::uintptr_t st) { return st && swingRun.on.load(std::memory_order_acquire) && st == swingRun.state.load(std::memory_order_relaxed) && !killed.load(std::memory_order_relaxed); }
void swingEnd(const char* why) { auto& w = swingRun; if (!w.on.exchange(false)) return; w.state.store(0); gSwingEndMs.store(GetTickCount64());
  static std::atomic<unsigned> endLogs{0}; float h[3]{}; swingHero(h); if (endLogs.fetch_add(1) < 300) msm2::writeLog("WS_FACE_SWING event=end reason=%s ticks=%u cuts=%u hero=%.2f,%.2f,%.2f moved=%.2f face_writes=%u face_lost=%u face_lost_max_deg=%.1f face_max_step_deg=%.1f", why, w.ticks, w.cuts, h[0], h[1], h[2], std::hypot(h[0] - w.from[0], h[1] - w.from[1], h[2] - w.from[2]), w.faceWrites, w.faceLost, w.faceLostDeg, w.faceMaxStep);
  w.haveFaced = false; w.faceWrites = w.faceLost = 0; w.faceMaxStep = w.apexPeak = w.faceLostDeg = 0; }
// Turn the last world matrix about the hero. Remember the exact output of a
// successful write so the next refresh can recognize an unchanged matrix.
void swingTurn(std::uintptr_t st, const float* hero) {
  auto& w = swingRun;
  if (!w.haveM) return;
  float iv[9];
  ws::swing::gameMatrix(w.f, hero, w.m, w.turned);
  ws::swing::inverseRows(w.turned, iv);
  w.haveTurned = swingPut(st + 0x490, w.turned, sizeof w.turned);
  if (w.haveTurned) swingPut(st + 0x4D0, iv, sizeof iv);
}
// M21iw (log 20261212-061749, VERIFIED-RUNTIME): the motion side starts 3 ms before the visible side; it gets the attach point in world terms (params+0x2C
// was the M21iu point) and its matrix (+0x490) is not built yet. So the motion start builds the frame when it comes first; the visible start then only puts
// its attach point through that frame.
bool swingFrameFor(const float* h, const float* A, const float* v, const float* n, ws::swing::Frame& f) {
  const auto tr = gfTransform.load(std::memory_order_relaxed); float fw[3]{}; if (!tr || !msm2::readMemory(tr + 0x20, fw, 12)) return false;
  const float d[3] = {A[0] - h[0], A[1] - h[1], A[2] - h[2]}; const float len = std::sqrt(ws::swing::dot(d, d)); if (!(len > 2.f && len < 250.f)) return false;
  const float vn = ws::swing::dot(v, n); const float vp[3] = {v[0] - vn * n[0], v[1] - vn * n[1], v[2] - vn * n[2]}; const bool fast = ws::swing::dot(vp, vp) > 4.f;
  const float* level = std::hypot(d[0], d[2]) > 1.f ? d : std::hypot(v[0], v[2]) > 1.f ? v : fw; return ws::swing::make(n, fast ? vp : fw, level, f); }
// M21ji (log 20261212-091133 00:15:26-29.8, VERIFIED-RUNTIME): chained swings (2-4) took the hold's plane, which had been moved out to the hero at the end
// of the swing before; every tick of them was held 1.2 m off that plane (cuts 22/22, 44/44) while the wall was 3 m further in. A swing or glide now
// takes its plane from the game's ground height along -n when the game has one.
void facePlaneNow(const float* h, float* n, float* p0) { for (int i = 0; i < 3; ++i) { n[i] = gfN0[i].load(); p0[i] = gfP0[i].load(); }
  float gh = -1.f; if (gbAddr > 0x5F4 && msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4) && std::isfinite(gh) && gh >= 0.f && gh < 60.f) for (int i = 0; i < 3; ++i) p0[i] = h[i] - gh * n[i]; }
// M21jo (log 20261213-014639 16:53:17.716-.764 UTC, VERIFIED-RUNTIME): 5.756 m/s
// along the wall, but the next swing requested zero velocity before the native move took over.
// HYPOTHESIS: supply the current flight velocity to both the frame and the motion start.
bool swingPrepLocal(std::uintptr_t params, float* entryVelocity, bool& fromJump, bool& retry) {
  auto& w = swingRun; if (!params || !ws::settings::faceSwing.load(std::memory_order_relaxed) || killed.load() || !gfOn.load() || gfN0[1].load() > 0.7f) return false;
  float a[3], t[3], v[3], h[3], n[3], p0[3]; if (!msm2::readMemory(params + 0x2C, a, 12) || !msm2::readMemory(params + 0x38, t, 12) || !msm2::readMemory(params + 0x6C, v, 12) || !swingHero(h)) return false;
  facePlaneNow(h, n, p0);
  // M21js (log 20261213-025431 18:05:20.206-.351 UTC, VERIFIED-RUNTIME):
  // swing -> 0xB455050 -> Fall -> swing lost 3.75 m/s in the face plane.
  const auto state = gHeroClassStateRva.load();
  bool fromFlight = false;
  if (gfWalkoffActive.load() && gfL.walkoff.active && gfL.walkoff.flight &&
      ws::swing::restartWindow(state == 0xB45D6B0, state == 0xB44E0B0,
                               gfL.walkoff.fromSwing, gfL.walkoff.elapsed)) {
    fromFlight = ws::swing::takeFlightVelocity(gfL.vg, v);
  } else if (state == 0xB44F0A0 && gfFaceAirNow.load() && gfL.faceAir &&
             !gfWalkoffActive.load() && !gfL.stopHop && !gfL.zipUsedAir) {
    // M21kb: ordinary face jumps have a separate planar velocity.
    fromJump = ws::swing::jumpVelocity(gfL.faceAirT, gfL.airVel, gfL.vg, gfL.dash, v);
  }
  // M21kf (20261213-100206 01:04:34.702-.718 UTC, VERIFIED-RUNTIME):
  // three 0-1 tick exits at the same position lost the 10.85 m/s jump.
  const double entryTime = qpcSec(qpcNow());
  // M21kg (20261213-103140 01:35:24.079-.095 UTC, VERIFIED-RUNTIME):
  // SwingJump carried 21.78 m/s into Swing. A retry before the first
  // swing_takeover and two after it all requested zero at the same position.
  if (state == 0xB454950 && !w.on.load()) {
    retry = w.jumpRetry.take(entryTime, w.ticks, h, n, v);
    fromJump = retry && w.jumpRetry.fromJump;
    if (retry && swingLogs.fetch_add(1) < 300)
      msm2::writeLog("WS_FACE_SWING event=jump_retry ticks=%u age_ms=%.2f", w.ticks,
                     (entryTime - w.jumpRetry.start)*1000.);
  } else {
    w.jumpRetry.ready = false;
    if (fromJump || fromFlight) w.jumpRetry.begin(entryTime,h,n,v,fromJump);
  }
  std::memcpy(entryVelocity, v, sizeof v);
  ws::swing::Frame f; if (!swingFrameFor(h, a, v, n, f)) return false;
  swingEnd("new_swing"); w.f = f; std::memcpy(w.n, n, 12); std::memcpy(w.p0, p0, 12); std::memcpy(w.aIn, a, 12); ws::swing::realPoint(f, h, a, w.aOut); ws::swing::realPoint(f, h, t, w.tOut); std::memcpy(w.aWorld, w.aOut, 12);
  std::memcpy(w.from, h, 12); std::memcpy(w.hero, h, 12); w.haveM = w.haveTurned = w.sent = false; w.reused = 0; w.ticks = w.cuts = 0; w.logT = 0; w.ms = GetTickCount64(); w.visual.store(0); w.state.store(0); w.on.store(true, std::memory_order_release);
  if (swingLogs.fetch_add(1) < 300) msm2::writeLog("WS_FACE_SWING event=prep hero=%.2f,%.2f,%.2f n=%.2f,%.2f,%.2f v=%.2f,%.2f,%.2f a=%.2f,%.2f,%.2f attach=%.2f,%.2f,%.2f", h[0], h[1], h[2], n[0], n[1], n[2], v[0], v[1], v[2], a[0], a[1], a[2], w.aOut[0], w.aOut[1], w.aOut[2]);
  return true; }
void swingBegin(std::uintptr_t st, std::uintptr_t params) {
  auto& w = swingRun;
  if (w.on.load(std::memory_order_acquire) && !w.visual.load() && GetTickCount64() - w.ms < 300) {   // the motion side came first (M21iw)
    float m[16], a[3], A[3], al[3], tl[3]; if (msm2::readMemory(st + 0x160, m, sizeof m) && msm2::readMemory(st + 0x1AC, a, 12)) { ws::swing::toWorld(m, a, A);
      const float off = std::hypot(A[0] - w.aIn[0], A[1] - w.aIn[1], A[2] - w.aIn[2]); bool ok = off < 0.5f;
      if (ok) { ws::swing::toLocal(m, w.aOut, al); ws::swing::toLocal(m, w.tOut, tl); ok = swingPut(st + 0x1AC, al, 12) && swingPut(st + 0x1B8, al, 12) && swingPut(st + 0x1C4, tl, 12); }
      if (ok) w.visual.store(st);
      if (swingLogs.fetch_add(1) < 300) msm2::writeLog("WS_FACE_SWING event=begin state=0x%llx way=after_motion ok=%u off=%.2f attach=%.2f,%.2f,%.2f", (unsigned long long)st, unsigned(ok), off, w.aOut[0], w.aOut[1], w.aOut[2]); }
    return; }
  swingEnd("new_swing"); const auto tr = gfTransform.load(std::memory_order_relaxed);
  if (!ws::settings::faceSwing.load(std::memory_order_relaxed) || killed.load() || !gfOn.load() || gfN0[1].load() > 0.7f || !tr || !params) return;
  float m[16], a[3], t[3], v[3], fw[3], h[3], A[3], T[3];
  if (!swingHero(h)) return;
  facePlaneNow(h, w.n, w.p0);
  if (!msm2::readMemory(st + 0x160, m, sizeof m) || !msm2::readMemory(st + 0x1AC, a, 12) || !msm2::readMemory(st + 0x1C4, t, 12) || !msm2::readMemory(params + 0x6C, v, 12) || !msm2::readMemory(tr + 0x20, fw, 12)) return;
  ws::swing::toWorld(m, a, A); ws::swing::toWorld(m, t, T); const float d[3] = {A[0] - h[0], A[1] - h[1], A[2] - h[2]}; const float len = std::sqrt(ws::swing::dot(d, d)); if (!(len > 2.f && len < 250.f)) return;
  const float vn = ws::swing::dot(v, w.n); const float vp[3] = {v[0] - vn * w.n[0], v[1] - vn * w.n[1], v[2] - vn * w.n[2]}; const bool fast = ws::swing::dot(vp, vp) > 4.f;
  const float* level = std::hypot(d[0], d[2]) > 1.f ? d : std::hypot(v[0], v[2]) > 1.f ? v : fw; if (!ws::swing::make(w.n, fast ? vp : fw, level, w.f)) return;
  ws::swing::realPoint(w.f, h, A, A); std::memcpy(w.aWorld, A, 12); ws::swing::realPoint(w.f, h, T, T); float al[3], tl[3]; ws::swing::toLocal(m, A, al); ws::swing::toLocal(m, T, tl);
  std::memcpy(w.aIn, a, 12); std::memcpy(w.aOut, al, 12); std::memcpy(w.tOut, tl, 12); std::memcpy(w.from, h, 12); std::memcpy(w.hero, h, 12); w.haveM = w.haveTurned = w.sent = false; w.reused = 0; w.ticks = w.cuts = 0; w.logT = 0; w.ms = GetTickCount64();
  if (!swingPut(st + 0x1AC, al, 12) || !swingPut(st + 0x1B8, al, 12) || !swingPut(st + 0x1C4, tl, 12)) return;
  w.visual.store(st); w.state.store(0); w.on.store(true, std::memory_order_release);
  if (swingLogs.fetch_add(1) < 300) msm2::writeLog("WS_FACE_SWING event=begin state=0x%llx params=0x%llx hero=%.2f,%.2f,%.2f n=%.2f,%.2f,%.2f v=%.2f,%.2f,%.2f rope=%.2f,%.2f,%.2f attach=%.2f,%.2f,%.2f way=%s", (unsigned long long)st, (unsigned long long)params, h[0], h[1], h[2], w.n[0], w.n[1], w.n[2], v[0], v[1], v[2], d[0], d[1], d[2], A[0], A[1], A[2], fast ? "velocity" : "facing");
}
using SwEnterFn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t); using SwMatFn = std::uintptr_t (*)(std::uintptr_t); using SwTickFn = std::uintptr_t (*)(std::uintptr_t, float);
using SwStepFn = std::uintptr_t (*)(std::uintptr_t, float*, float, std::uintptr_t);
using SwStickFn = float* (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t);
SwEnterFn swVisualOrig{}, swLocalOrig{}, swExitOrig{}; SwMatFn swMatOrig{}; SwTickFn swTickOrig{}, swSendOrig{}; SwStepFn swStepOrig{}, swFaceOrig{}; SwStickFn swStickOrig{};
std::uintptr_t swVisualDetour(std::uintptr_t st, std::uintptr_t params) { const auto r = swVisualOrig(st, params); swingBegin(st, params); return r; }
// M21iv (log 20261212-055920, VERIFIED-RUNTIME): the first swing on a wall began (event=begin) but the motion side never logged event=start and the
// hero fell along the world's y. Log the order: every motion start while the face hold is on, with the attach point it gets and its matrix place.
std::uintptr_t swLocalDetour(std::uintptr_t st, std::uintptr_t params) {
  auto& w = swingRun;
  if (params && gfOn.load(std::memory_order_relaxed) && swingLogs.load() < 300) { float a[3]{}, t[3]{}, v[3]{}, m[16]{}; msm2::readMemory(params + 0x2C, a, 12); msm2::readMemory(params + 0x38, t, 12); msm2::readMemory(params + 0x6C, v, 12); msm2::readMemory(st + 0x490, m, sizeof m);
    swingLogs.fetch_add(1); msm2::writeLog("WS_FACE_SWING event=local_enter on=%u age_ms=%lld a=%.2f,%.2f,%.2f t=%.2f,%.2f,%.2f v=%.2f,%.2f,%.2f m_x=%.2f,%.2f,%.2f m_place=%.2f,%.2f,%.2f a_in=%.2f,%.2f,%.2f", unsigned(w.on.load()),
      w.on.load() ? (long long)(GetTickCount64() - w.ms) : -1LL, a[0], a[1], a[2], t[0], t[1], t[2], v[0], v[1], v[2], m[0], m[1], m[2], m[12], m[13], m[14], w.aIn[0], w.aIn[1], w.aIn[2]); }
  float entryVelocity[3]{}; bool fromJump = false, retry = false;
  const bool prepare = !w.on.load(std::memory_order_acquire) || GetTickCount64() - w.ms > 1000;
  if (prepare && !swingPrepLocal(params, entryVelocity, fromJump, retry)) return swLocalOrig(st, params);
  if (!params) return swLocalOrig(st, params);
  float a[3]{}, v[3]{}, g[3]; const bool ok = msm2::readMemory(params + 0x2C, a, 12) && msm2::readMemory(params + 0x6C, v, 12); const bool same = std::hypot(a[0] - w.aIn[0], a[1] - w.aIn[1], a[2] - w.aIn[2]) < 0.05f;
  if (!ok || !same) { if (swingLogs.fetch_add(1) < 300) msm2::writeLog("WS_FACE_SWING event=other_attach ok=%u a=%.2f,%.2f,%.2f expected=%.2f,%.2f,%.2f", unsigned(ok), a[0], a[1], a[2], w.aIn[0], w.aIn[1], w.aIn[2]); swingEnd("other_attach"); return swLocalOrig(st, params); }
  float t[3]{}; msm2::readMemory(params + 0x38, t, 12); swingHero(w.hero);
  ws::swing::game(w.f, prepare ? entryVelocity : v, g);
  w.state.store(st);
  swingPut(params + 0x2C, w.aOut, 12); swingPut(params + 0x38, w.tOut, 12); swingPut(params + 0x6C, g, 12);
  const auto r = swLocalOrig(st, params); swingPut(params + 0x2C, a, 12); swingPut(params + 0x38, t, 12); swingPut(params + 0x6C, v, 12);
  // M21jp (log 20261213-020403 17:09:06.714 UTC, VERIFIED-RUNTIME): the prepared
  // velocity was (-5.65,5.17,3.76), but the motion initializer returned zero.
  // Seed the already turned velocity once, only for a carried, zero-input restart.
  float now[3]{};
  const bool haveVelocity = msm2::readMemory(st + 0x598, now, sizeof now);
  float seed[3]{};
  // M21jz: keep the request gate exact, allow sub-centimetre/s initializer noise.
  const float initialSpeed = std::sqrt(ws::swing::dot(now,now));
  bool carried = false;
  const bool eligible = gfWalkoffActive.load() || fromJump || retry;
  if (haveVelocity && prepare && swingMine(st) && gfOn.load() && eligible &&
      ws::swing::dot(v, v) == 0.f && ws::swing::canSeedRestart(now, g) &&
      ws::swing::takeFlightVelocity(g, seed)) {
    carried = swingPut(st + 0x598, seed, sizeof seed);
    if (carried) msm2::readMemory(st + 0x598, now, sizeof now);
  }
  if (haveVelocity && prepare && eligible) {
    static std::atomic<unsigned> restartLogs{0};
    if (restartLogs.fetch_add(1) < 80)
      msm2::writeLog("WS_FACE_SWING event=restart_speed initial=%.9g prepared=%.5f actual=%.5f carried=%u from_jump=%u",
                     initialSpeed, std::sqrt(ws::swing::dot(g,g)), std::sqrt(ws::swing::dot(now,now)), unsigned(carried), unsigned(fromJump));
  }
  if (swingLogs.fetch_add(1) < 300) msm2::writeLog("WS_FACE_SWING event=start state=0x%llx have_m=%u v_in=%.2f,%.2f,%.2f v_game=%.2f,%.2f,%.2f carried=%u", (unsigned long long)st, unsigned(w.haveM), v[0], v[1], v[2], now[0], now[1], now[2], unsigned(carried));
  return r;
}
std::uintptr_t swMatDetour(std::uintptr_t st) {
  const auto r = swMatOrig(st);
  if (swingMine(st)) {
    // M21jw (log 20261213-041746 19:23:51.464-.505 UTC, VERIFIED-RUNTIME):
    // stable local attach, but world attach jumped tens of metres during
    // the second swing. Check for a previous rotation left in place.
    auto& w = swingRun;
    float current[16];
    if (!msm2::readMemory(st + 0x490, current, sizeof current)) return r;
    const bool fresh = ws::swing::refreshMatrix(w.m, current, w.haveM && w.haveTurned ? w.turned : nullptr);
    if (!fresh && w.reused++ == 0 && swingLogs.fetch_add(1) < 300)
      msm2::writeLog("WS_FACE_SWING event=matrix_reused t=%u", w.ticks);
    w.haveM = true;
    swingTurn(st, w.hero);
  }
  return r;
}
// M21jl (log 20261212-100251, VERIFIED-RUNTIME): swing 2 (started at rest after a swing jump) reached 2-4 m/s in the game's frame for 0.6 s, then the
// game's speed fell to 0.3 m/s within 3 ticks (tick ~46) and stayed there for 3.3 s. Log only: every 4th tick for the whole swing, the distance to the
// real anchor (does the rope get shorter), the speed, and the two fields the release check reads (+0x4F4, byte +0x719).
float swingDist(); std::atomic<unsigned> swTrackLogs{0};
// M21kk: the hero faces his velocity in the face plane during a face swing (ws::swing::faceRows). The transform rows are
// written after the swing tick; a row set that differs from the last written one at the next tick counts as lost
// (something else wrote the facing in between).
constexpr float kSwFaceTurn = 9.42478f;   // rad/s (540 deg/s)
void swingFace(std::uintptr_t st, float dt) {
  auto& w = swingRun; const auto tr = gfTransform.load(std::memory_order_relaxed); float rows[12], vg[3], v[3], out[12];
  if (!tr || !msm2::readMemory(tr, rows, sizeof rows) || !msm2::readMemory(st + 0x598, vg, 12)) return;
  // M21kl (open item: face_lost was 119-144 of 120-145 ticks in runs 20261214-094957/-100202): how far the forward row found at
  // the next tick is from the one written (a large angle means another writer turns the hero back between the ticks).
  if (w.haveFaced && std::memcmp(rows, w.faced, sizeof rows)) { ++w.faceLost;
    const float c = ws::swing::dot(rows + 8, w.faced + 8) / std::fmax(1e-6f, std::sqrt(ws::swing::dot(rows + 8, rows + 8) * ws::swing::dot(w.faced + 8, w.faced + 8)));
    w.faceLostDeg = std::fmax(w.faceLostDeg, std::acos(std::fmax(-1.f, std::fmin(1.f, c))) * 57.29578f); }
  ws::swing::real(w.f, vg, v); const float step = kSwFaceTurn * std::fmax(0.f, std::fmin(dt, 0.05f));
  if (!ws::swing::faceRows(rows, w.n, v, 1.0f, step, out)) { w.haveFaced = false; return; }
  for (int r = 0; r < 3; ++r) if (!writableByte(tr + 16 * r) || !writableByte(tr + 16 * r + 11)) { w.haveFaced = false; return; }
  bool ok = true; for (int r = 0; r < 3; ++r) ok = ok && swingPut(tr + 16 * r, out + 4 * r, 12);   // never W
  if (!ok) { w.haveFaced = false; return; }
  float a = ws::swing::dot(rows + 8, out + 8) / std::fmax(1e-6f, std::sqrt(ws::swing::dot(rows + 8, rows + 8) * ws::swing::dot(out + 8, out + 8)));
  w.faceMaxStep = std::fmax(w.faceMaxStep, std::acos(std::fmax(-1.f, std::fmin(1.f, a))) * 57.29578f);
  std::memcpy(w.faced, out, sizeof w.faced); for (int r = 0; r < 3; ++r) w.faced[4 * r + 3] = rows[4 * r + 3]; w.haveFaced = true; ++w.faceWrites;
}
std::uintptr_t swTickDetour(std::uintptr_t st, float dt) {
  if (!swingMine(st)) return swTickOrig(st, dt);
  auto& w = swingRun; float h[3]; if (!gfOn.load(std::memory_order_relaxed) || !swingHero(h)) { swingEnd("no_hold"); return swTickOrig(st, dt); }
  float dh[3] = {h[0] - w.hero[0], h[1] - w.hero[1], h[2] - w.hero[2]}, g[3], q[3]; ws::swing::game(w.f, dh, g);   // the frame turns about the hero, so a fixed point moves in it as he does
  if (msm2::readMemory(st + 0x510, q, 12)) { for (int i = 0; i < 3; ++i) q[i] += dh[i] - g[i]; swingPut(st + 0x510, q, 12); }
  std::memcpy(w.hero, h, 12); swingTurn(st, h); w.sent = false; ++w.ticks;
  float v0[3]{}; const bool haveV0 = msm2::readMemory(st + 0x598, v0, 12) && std::isfinite(v0[0] + v0[1] + v0[2]);
  const auto r = swTickOrig(st, dt);
  const bool replaced = w.sent;
  if (w.sent && swingMine(st)) { swingPut(st + 0x598, w.keepV, 12); swingPut(st + 0x5BC, w.keepR, 12); w.sent = false; }
  // M21kp (owner 2026-12-14, choice 1 of the face swing speed answer): a face swing drops only 2-14 m (the face is the ground,
  // M21kk), so it is slower than a roof swing. The speed change of each swing tick is multiplied by FACE_SWING_SPEED^2
  // (like a stronger gravity along the face): the peak speed grows by about FACE_SWING_SPEED and the arc keeps its shape.
  { const float m = ws::settings::faceSwingSpeed.load(std::memory_order_relaxed); float v1[3]{};
    if (m > 1.001f && haveV0 && !replaced && swingMine(st) && msm2::readMemory(st + 0x598, v1, 12) && std::isfinite(v1[0] + v1[1] + v1[2])) {
      const float k = m * m, dv[3] = {v1[0] - v0[0], v1[1] - v0[1], v1[2] - v0[2]}, dl = std::sqrt(dv[0] * dv[0] + dv[1] * dv[1] + dv[2] * dv[2]);
      if (dl < 4.f) { float o[3]; for (int i = 0; i < 3; ++i) { o[i] = v0[i] + k * dv[i]; } const float ol = std::sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
        if (ol > 45.f) { for (int i = 0; i < 3; ++i) { o[i] *= 45.f / ol; } }
        swingPut(st + 0x598, o, 12); static std::atomic<unsigned> gainLogs{0};
        if ((w.ticks % 16) == 0 && gainLogs.fetch_add(1) < 200) msm2::writeLog("WS_FACE_SWING event=speed_gain mult=%.2f game=%.2f used=%.2f dv=%.3f", m, std::sqrt(v1[0] * v1[0] + v1[1] * v1[1] + v1[2] * v1[2]), std::fmin(ol, 45.f), dl); } } }
  if (swingMine(st)) swingFace(st, dt);
  if (swingMine(st) && (w.ticks % 4) == 0 && swTrackLogs.fetch_add(1) < 400) { float v[3]{}, f4 = -1.f; std::uint8_t b7 = 0xFF;
    msm2::readMemory(st + 0x598, v, 12); msm2::readMemory(st + 0x4F4, &f4, 4); msm2::readMemory(st + 0x719, &b7, 1);
    msm2::writeLog("WS_FACE_SWING event=track t=%u dist=%.2f rope=%.2f speed=%.2f v_game=%.2f,%.2f,%.2f f4f4=%.3f b719=%u", w.ticks, swingDist(),
      std::hypot(h[0] - w.aWorld[0], h[1] - w.aWorld[1], h[2] - w.aWorld[2]), std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), v[0], v[1], v[2], f4, unsigned(b7)); }
  return r;
}
// M21ja (log 20261212-073526, VERIFIED-RUNTIME): with the M21iz anchor the hero still reached the wall 0.45 s into the swing (the game's swing falls
// faster than a fixed rope at first) and the swing ended in a landing. During a face swing the hero is kept 1.2 m off the face (was 0.05 m).
constexpr float kSwClear = 1.2f;
// M21jd (log 20261212-075626, VERIFIED-RUNTIME): the steps the swing gave were outward (step.n = +0.025 m) while the hero moved 0.68 m into the face in
// 8 ticks: he is moved by the velocity sent here (game v.y -3.2 m/s = into the face), not by the step. Within kSwClear the part of the swing's velocity
// that goes into the face (game y < 0) is dropped, in what is sent and in what the swing keeps.
// M21jf (log 20261212-081242, VERIFIED-RUNTIME): from t=25 to t=32 the hero went 1.5 m into the face while the step was 0.06 m a tick and pointed out;
// his real velocity then was -8.7 m/s along n. A per-tick trace for ticks 15-45 shows what each tick moved that the step did not (extra_n).
float swLastHero[3]{}, swLastStep[3]{}; bool swHaveLast = false;
float swingDist() { const auto& w = swingRun; return (w.hero[0] - w.p0[0]) * w.n[0] + (w.hero[1] - w.p0[1]) * w.n[1] + (w.hero[2] - w.p0[2]) * w.n[2]; }
std::uintptr_t swSendDetour(std::uintptr_t st, float dt) { const auto r = swSendOrig(st, dt);
  if (swingMine(st)) { auto& w = swingRun; float v[3], q[3]; if (msm2::readMemory(st + 0x598, w.keepV, 12) && msm2::readMemory(st + 0x5BC, w.keepR, 12)) { const float dd = swingDist(); if (std::isfinite(dd) && dd < kSwClear && w.keepV[1] < 0.f) w.keepV[1] = 0.f; ws::swing::real(w.f, w.keepV, v); ws::swing::real(w.f, w.keepR, q); w.sent = true; swingPut(st + 0x598, v, 12); swingPut(st + 0x5BC, q, 12); } }
  return r; }
std::uintptr_t swStepDetour(std::uintptr_t st, float* out, float dt, std::uintptr_t x) { const auto r = swStepOrig(st, out, dt, x); if (!out || !swingMine(st)) return r;
  auto& w = swingRun; float o[3]; ws::swing::real(w.f, out, o); const float dist = (w.hero[0] - w.p0[0]) * w.n[0] + (w.hero[1] - w.p0[1]) * w.n[1] + (w.hero[2] - w.p0[2]) * w.n[2];
  const bool cut = std::isfinite(dist) && dist < 60.f && ws::swing::keepOff(w.n, dist, kSwClear, o); float vy = 0; msm2::readMemory(st + 0x59C, &vy, 4);
  if (cut) { ++w.cuts; if (vy < 0.f) { const float z = 0.f; swingPut(st + 0x59C, &z, 4); } }
  const double now = qpcSec(qpcNow()); if (now - w.logT > 0.1 && swingLogs.fetch_add(1) < 300) { w.logT = now; float v[3]{}, A[3]{}, a[3]{}; msm2::readMemory(st + 0x598, v, 12); if (msm2::readMemory(st + 0x4F8, a, 12)) ws::swing::toWorld(w.m, a, A);
    msm2::writeLog("WS_FACE_SWING event=sample t=%u dt=%.4f hero=%.2f,%.2f,%.2f dist=%.2f game_step=%.3f,%.3f,%.3f step=%.3f,%.3f,%.3f v_game=%.2f,%.2f,%.2f attach=%.2f,%.2f,%.2f cut=%u", w.ticks, dt, w.hero[0], w.hero[1], w.hero[2], dist, out[0], out[1], out[2], o[0], o[1], o[2], v[0], v[1], v[2], A[0], A[1], A[2], unsigned(cut)); }
  if (w.ticks <= 1) swHaveLast = false;
  if (w.ticks >= 15 && w.ticks <= 45 && swingLogs.fetch_add(1) < 300) { float v[3]{}, a[3]{}, ex[3]{}; msm2::readMemory(st + 0x598, v, 12); msm2::readMemory(st + 0x4F8, a, 12);
    for (int i = 0; i < 3; ++i) ex[i] = swHaveLast ? w.hero[i] - swLastHero[i] - swLastStep[i] : 0.f;
    msm2::writeLog("WS_FACE_SWING event=tick t=%u dt=%.4f hero=%.3f,%.3f,%.3f dist=%.3f step_n=%.3f extra=%.3f,%.3f,%.3f extra_n=%.3f v_game=%.2f,%.2f,%.2f attach_raw=%.2f,%.2f,%.2f", w.ticks, dt, w.hero[0], w.hero[1], w.hero[2], dist,
      o[0] * w.n[0] + o[1] * w.n[1] + o[2] * w.n[2], ex[0], ex[1], ex[2], ex[0] * w.n[0] + ex[1] * w.n[1] + ex[2] * w.n[2], v[0], v[1], v[2], a[0], a[1], a[2]); }
  for (int i = 0; i < 3; ++i) { swLastHero[i] = w.hero[i]; swLastStep[i] = o[i]; } swHaveLast = true;
  for (int i = 0; i < 3; ++i) out[i] = o[i];
  return r; }
std::uintptr_t swFaceDetour(std::uintptr_t st, float* out, float dt, std::uintptr_t flag) { const auto r = swFaceOrig(st, out, dt, flag); if (out && swingMine(st)) { float o[3]; ws::swing::real(swingRun.f, out, o); for (int i = 0; i < 3; ++i) out[i] = o[i]; } return r; }
// M21lm diagnostic: last stick world direction of the hero input update (0x1450440 called from 0x113F553), for the trick dump.
std::atomic<float> atStickWorld[3]{};
std::atomic<float> atStickWorld2[3]{};   // M21mi: the second hero input caller 0x113F6A7
float* swStickDetour(std::uintptr_t a, std::uintptr_t b, std::uintptr_t c, std::uintptr_t d, std::uintptr_t e, std::uintptr_t f, std::uintptr_t g, std::uintptr_t h, std::uintptr_t i, std::uintptr_t j, std::uintptr_t k, std::uintptr_t l, std::uintptr_t o) {
  const bool swing = reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)) - blendImage == 0x1335DBE; const std::uintptr_t st = swing ? swingRun.state.load(std::memory_order_relaxed) : 0; float cam[16]{}; bool turned = false;
  if (swing && c == st + 0x460 && swingMine(st)) { auto& w = swingRun; float m[16], q[16]; if (msm2::readMemory(st + 0x3D4, m, sizeof m) && msm2::readMemory(st + 0x414, q, sizeof q)) { ws::swing::gameMatrix(w.f, w.hero, m, m); ws::swing::gameMatrix(w.f, w.hero, q, cam); turned = swingPut(st + 0x3D4, m, sizeof m) && swingPut(st + 0x414, cam, sizeof cam); } }
  float* r = swStickOrig(a, b, c, d, e, f, g, h, i, j, k, l, o); float v[3];
  if (r && reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)) - blendImage == 0x113F553) for (int t = 0; t < 3; ++t) atStickWorld[t].store(r[t], std::memory_order_relaxed);   // M21lm
  if (r && reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)) - blendImage == 0x113F6A7) for (int t = 0; t < 3; ++t) atStickWorld2[t].store(r[t], std::memory_order_relaxed);   // M21mi
  // M21mk (owner item 10 / A "screen up = up"; logs 20261215-213342, 20261216-114723, 20261216-121708, VERIFIED-RUNTIME fit of
  // 13 tricks): the game picks the air trick by the hero input direction of call 1 (ret 0x113F553) in the camera's
  // world-horizontal frame (forward = view without y, right = forward x world up): forward 0xAA91C7F9, back 0x2978633B,
  // -right 0x7F589933, +right 0x1E03919C. In face-gravity air that direction lies in the wall plane (mostly world-vertical),
  // so its horizontal part is tiny and every stick gave 0x7F589933. From the trick press until 600 ms after it (pad X or
  // keyboard X) the direction is rebuilt from the stick in that camera frame, so a key picks the same trick as on the ground.
  if (r && reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)) - blendImage == 0x113F553 && gfOn.load(std::memory_order_relaxed) && (gfFaceAirNow.load(std::memory_order_relaxed) || gfWalkoffActive.load(std::memory_order_relaxed))) {
    const std::uint64_t ms = GetTickCount64(); static std::uint64_t kbPress = 0; static bool kbPrev = false; const bool kb = (GetAsyncKeyState('X') & 0x8000) != 0;
    if (kb && !kbPrev) { kbPress = ms; }
    kbPrev = kb; const std::uint64_t pp = gPadXPressMs.load(std::memory_order_relaxed);
    const bool window = kb || gPadXDown.load(std::memory_order_relaxed) || (kbPress && ms - kbPress < 600) || (pp && ms >= pp && ms - pp < 600);
    float cv[3]{}; const float mag = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    if (window && mag > 1e-3f && camClearImage && msm2::readMemory(camClearImage + 0xC2F0FA0 - 0x18, cv, sizeof cv)) { const float h = std::hypot(cv[0], cv[2]);
      if (std::isfinite(h) && h > 0.05f) { const float fx = cv[0] / h, fz = cv[2] / h, lx = wgiLx.load(std::memory_order_relaxed), ly = wgiLy.load(std::memory_order_relaxed);
        float o[3] = {ly * fx - lx * fz, 0.f, ly * fz + lx * fx}; const float ol = std::hypot(o[0], o[2]);
        if (ol > 1e-3f) { static std::atomic<unsigned> rmLogs{0}; static std::uint64_t rmLast = ~0ull; const std::uint64_t key = kbPress ^ (pp << 1); if (key != rmLast && rmLogs.fetch_add(1) < 200 && ((rmLast = key), true)) msm2::writeLog("WS_FACE_AIR_TRICK event=remap stick=%.2f,%.2f game=%.3f,%.3f,%.3f out=%.3f,%.3f,%.3f view=%.3f,%.3f,%.3f", lx, ly, r[0], r[1], r[2], o[0] * mag / ol, 0.f, o[2] * mag / ol, cv[0], cv[1], cv[2]);
          r[0] = o[0] * mag / ol; r[1] = 0.f; r[2] = o[2] * mag / ol; for (int t = 0; t < 3; ++t) atStickWorld[t].store(r[t], std::memory_order_relaxed); } } } }
  // M21ky diagnostic (owner 2026-12-15: air trick by screen direction): in the face air, which callers turn the stick into a
  // world direction (return address, class state, stick, result). Up to 120 lines, one per caller and state change.
  if (r && (gfFaceAirNow.load(std::memory_order_relaxed) || gHeroClassStateRva.load(std::memory_order_relaxed) == 0xB44C120)) {
    // M21ky-r1 (log 20261215-013934 16:55:10.365): ten callers run every frame in the jump state; each caller/state pair is logged once (<= 64).
    static std::atomic<unsigned> atdLogs{0}; static std::uintptr_t seen[64][2]{}; static unsigned seenN = 0;
    const std::uintptr_t ret = reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)) - blendImage, cs = gHeroClassStateRva.load(); bool known = false;
    for (unsigned q = 0; q < seenN && !known; ++q) known = seen[q][0] == ret && seen[q][1] == cs;
    if (!known && seenN < 64 && atdLogs.fetch_add(1) < 64) { seen[seenN][0] = ret; seen[seenN][1] = cs; ++seenN;
      msm2::writeLog("WS_FACE_AIR_TRICK event=stick_world ret=0x%llx state=0x%llx stick=%.2f,%.2f out=%.3f,%.3f,%.3f face_air=%u", (unsigned long long)ret, (unsigned long long)cs, wgiLx.load(), wgiLy.load(), r[0], r[1], r[2], unsigned(gfFaceAirNow.load())); } }
  if (turned && r && ws::swing::stick(cam + 8, wgiLx.load(std::memory_order_relaxed), wgiLy.load(std::memory_order_relaxed), v)) for (int t = 0; t < 3; ++t) r[t] = v[t];
  return r; }
std::uintptr_t swExitDetour(std::uintptr_t st, std::uintptr_t x) {
  if (swingMine(st)) { auto& w = swingRun; float v[3]{}; if (msm2::readMemory(st + 0x598, v, 12)) { ws::swing::real(w.f, v, v); swingPut(st + 0x598, v, 12); }
    if (w.haveM) { float iv[9]; ws::swing::inverseRows(w.m, iv); swingPut(st + 0x490, w.m, sizeof w.m); swingPut(st + 0x4D0, iv, sizeof iv); }
    static std::atomic<unsigned> relLogs{0}; if (relLogs.fetch_add(1) < 300) msm2::writeLog("WS_FACE_SWING event=release v=%.2f,%.2f,%.2f", v[0], v[1], v[2]);
    swingEnd("exit"); }
  return swExitOrig(st, x); }
struct HookSpec { std::uintptr_t rva; const char* sha; void* to; void** orig; };
// M21ip-r1 (log 20261212-033159, VERIFIED-RUNTIME): two of the nine functions start with a VEX instruction, which MinHook's decoder does not read
struct VexHook { std::uintptr_t at; long long head, patch; } vexHooks[8]; unsigned vexCount{};
bool vexWrite(std::uintptr_t at, long long v) { DWORD old = 0; auto* p = reinterpret_cast<void*>(at); if (!VirtualProtect(p, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
  InterlockedExchange64(reinterpret_cast<volatile LONG64*>(at), v); VirtualProtect(p, 8, old, &old); FlushInstructionCache(GetCurrentProcess(), p, 8); return true; }
bool vexCreate(std::uintptr_t at, void* to, void** orig) {
  unsigned char head[8]{}, out[ws::vex::kBlock], patch[8]; if (vexCount >= 8 || !msm2::readMemory(at, head, 8) || !ws::vex::known(head)) return false;
  void* block = nullptr; const std::uintptr_t base = at & ~std::uintptr_t(0xFFFF);
  for (std::uintptr_t d = 0x10000; !block && d < 0x70000000 && base > d; d += 0x10000) block = VirtualAlloc(reinterpret_cast<void*>(base - d), 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
  if (!block) return false;
  DWORD old = 0; if (!ws::vex::build(head, at, reinterpret_cast<std::uint64_t>(block), reinterpret_cast<std::uint64_t>(to), out, patch)) { VirtualFree(block, 0, MEM_RELEASE); return false; }
  std::memcpy(block, out, sizeof out); if (!VirtualProtect(block, 4096, PAGE_EXECUTE_READ, &old)) { VirtualFree(block, 0, MEM_RELEASE); return false; }
  FlushInstructionCache(GetCurrentProcess(), block, sizeof out); VexHook h{at, 0, 0}; std::memcpy(&h.head, head, 8); std::memcpy(&h.patch, patch, 8); *orig = block; vexHooks[vexCount++] = h; return true; }
bool frameHookSet(std::uintptr_t at, bool on) { for (unsigned i = 0; i < vexCount; ++i) if (vexHooks[i].at == at) return vexWrite(at, on ? vexHooks[i].patch : vexHooks[i].head);
  return (on ? MH_EnableHook(reinterpret_cast<void*>(at)) : MH_DisableHook(reinterpret_cast<void*>(at))) == MH_OK; }
// all or nothing: some of them alone would give a move in two different frames
void frameHooks(std::uintptr_t image, const HookSpec* h, unsigned n, const char* tag) {
  unsigned good = 0, enabled = 0, vex = 0; for (unsigned i = 0; i < n; ++i) { const auto& x = h[i]; const auto at = image + x.rva; unsigned char code[64]{}; char hash[65]{}; DWORD64 fb = 0; auto* fe = RtlLookupFunctionEntry(at, &fb, nullptr);
    bool ok = fe && fb == image && fe->BeginAddress == x.rva && msm2::readMemory(at, code, sizeof code) && sha256(code, sizeof code, hash) && !std::strcmp(hash, x.sha); int mh = -1;
    if (ok && ws::vex::known(code)) { ok = vexCreate(at, x.to, x.orig); vex += ok; } else if (ok) { mh = MH_CreateHook(reinterpret_cast<void*>(at), x.to, x.orig); ok = mh == MH_OK; }
    good += ok; if (!ok) msm2::writeLog("%s event=hook_bad rva=0x%llx mh=%d sha256=%s", tag, (unsigned long long)x.rva, mh, hash[0] ? hash : "none"); }
  if (good == n) for (unsigned i = 0; i < n; ++i) enabled += frameHookSet(image + h[i].rva, true);
  if (good == n && enabled != n) for (unsigned i = 0; i < n; ++i) frameHookSet(image + h[i].rva, false);
  msm2::writeLog("%s event=hook checked=%u enabled=%u of=%u vex=%u", tag, good, enabled, n, vex); }
// M21lf diagnostic (owner A: air trick by screen direction). Keyboard trick input found (log 20261215-071719 22:19:58 UTC): swing
// (LShift), release, X (KEY_BINDING_TRICK_MODE, DIK 0x2D) + direction gives HeroStateAirTrick2 0xB44C120. Its slot 41 0x12ED670
// (state rcx, dt xmm1) reads +0x270..+0x284. Read-only: after the original runs, the 3rd tick of each trick logs +0x200..+0x2FF
// with the stick, to find the field that holds the chosen trick direction (compare W/A/S/D runs).
// M21mj diagnostic (owner item 10 / A: in face-gravity air every stick direction gave the same trick 0x7F589933, on the street
// the trick follows the stick relative to the hero). The hero animation controller (hero state +0x128 -> +0x60) sets anim
// tags through its vtable slots +0x50 (id, value, blend) and +0x58 (id, value); tag 59 is kAirTrickDirection (VERIFIED-STATIC
// tag name list at .data 0xA0A3CE0). The two slots are swapped in the controller's vtable at the first AirTrick2 tick; every
// change of a tag's value on the hero controller in the air is logged (read-only, the originals run unchanged).
using TagSetFn = std::uintptr_t (*)(std::uintptr_t, std::uint32_t, std::int32_t, float);
using TagClrFn = std::uintptr_t (*)(std::uintptr_t, std::uint32_t, std::int32_t);
TagSetFn tagSetOrig{}; TagClrFn tagClrOrig{}; std::atomic<std::uintptr_t> tagHeroCtrl{0};
bool tagAirNow() { const auto s = gHeroClassStateRva.load(std::memory_order_relaxed);
  return s == 0xB44F0A0 || s == 0xB44E0B0 || s == 0xB45D6B0 || s == 0xB44C120 || s == 0xB454950 || s == 0xB44F4C0; }
void tagLog(const char* op, std::uintptr_t c, std::uint32_t id, std::int32_t v, float b) {
  static std::int32_t last[2][256]; static bool init = false; static std::atomic<unsigned> logs{0};
  if (!init) { for (auto& r : last) for (auto& x : r) x = 0x7FFFFFFF; init = true; }
  if (c != tagHeroCtrl.load(std::memory_order_relaxed) || !tagAirNow()) return;
  const int k = op[0] == 's' ? 0 : 1; if (id < 256) { if (last[k][id] == v) return; last[k][id] = v; }
  if (logs.fetch_add(1) < 800) msm2::writeLog("WS_FACE_AIR_TRICK event=tag_%s id=%u v=%d b=%.3f state=0x%llx gf=%u fa=%u stick=%.2f,%.2f sw=%.2f,%.2f,%.2f sw2=%.2f,%.2f,%.2f", op, id, v, b,
    (unsigned long long)gHeroClassStateRva.load(), unsigned(gfOn.load()), unsigned(gfFaceAirNow.load()), wgiLx.load(), wgiLy.load(), atStickWorld[0].load(), atStickWorld[1].load(), atStickWorld[2].load(),
    atStickWorld2[0].load(), atStickWorld2[1].load(), atStickWorld2[2].load()); }
std::uintptr_t tagSetDetour(std::uintptr_t c, std::uint32_t id, std::int32_t v, float b) { tagLog("set", c, id, v, b); return tagSetOrig(c, id, v, b); }
std::uintptr_t tagClrDetour(std::uintptr_t c, std::uint32_t id, std::int32_t v) { tagLog("clr", c, id, v, 0.f); return tagClrOrig(c, id, v); }
void tagHookOnce(std::uintptr_t st) {
  static std::atomic<bool> tried{false}; if (tried.exchange(true)) return;
  std::uintptr_t a = 0, c = 0, vt = 0, f[2]{}; const std::uintptr_t img = blendImage;
  if (!msm2::readMemory(st + 0x128, &a, 8) || !a || !msm2::readMemory(a + 0x60, &c, 8) || !c || !msm2::readMemory(c, &vt, 8) || !vt || !msm2::readMemory(vt + 0x50, f, 16)) {
    msm2::writeLog("WS_FACE_AIR_TRICK event=tag_hook ok=0 reason=read"); return; }
  const bool inImage = img && f[0] > img && f[0] < img + 0x6000000 && f[1] > img && f[1] < img + 0x6000000;
  DWORD old = 0; auto* slot = reinterpret_cast<std::uintptr_t*>(vt + 0x50);
  if (!inImage || !VirtualProtect(slot, 16, PAGE_READWRITE, &old)) { msm2::writeLog("WS_FACE_AIR_TRICK event=tag_hook ok=0 reason=%s", inImage ? "protect" : "not_image"); return; }
  tagSetOrig = reinterpret_cast<TagSetFn>(f[0]); tagClrOrig = reinterpret_cast<TagClrFn>(f[1]); tagHeroCtrl.store(c);
  InterlockedExchange64(reinterpret_cast<volatile LONG64*>(slot), static_cast<LONG64>(reinterpret_cast<std::uintptr_t>(&tagSetDetour)));
  InterlockedExchange64(reinterpret_cast<volatile LONG64*>(slot + 1), static_cast<LONG64>(reinterpret_cast<std::uintptr_t>(&tagClrDetour)));
  VirtualProtect(slot, 16, old, &old);
  msm2::writeLog("WS_FACE_AIR_TRICK event=tag_hook ok=1 vt=0x%llx set=0x%llx clr=0x%llx", (unsigned long long)(vt - img), (unsigned long long)(f[0] - img), (unsigned long long)(f[1] - img)); }
SwTickFn atTickOrig{};
std::uintptr_t atTickDetour(std::uintptr_t st, float dt) {
  const auto r = atTickOrig(st, dt); tagHookOnce(st); static std::uintptr_t last = 0; static std::uint64_t lastMs = 0; static unsigned ticks = 0; static std::atomic<unsigned> logs{0};
  const std::uint64_t ms = GetTickCount64(); if (st != last || ms - lastMs > 200) ticks = 0; last = st; lastMs = ms;
  // M21lf-r1 (log 20261215-073159 22:35:17.995/31.961 UTC): slot 41 also runs outside AirTrick2 (14 dumps, 2 tricks). Only in
  // 0xB44C120 now, +0x100..+0x4FF in four lines; A vs D differed at +0x2CC (0x7F589933 / 0x1E03919C, maybe the trick's anim hash).
  // M21lm: one compact line per trick (trick hash +0x2CC, id +0x354, stick world, view forward, face normal) to compare the
  // same key at two camera angles in the face air and on the ground.
  if (gHeroClassStateRva.load(std::memory_order_relaxed) == 0xB44C120 && ticks == 2) { std::uint32_t h = 0, id = 0; float cv[9]{}; static std::atomic<unsigned> chLogs{0};
    msm2::readMemory(st + 0x2CC, &h, 4); msm2::readMemory(st + 0x354, &id, 4); if (camClearImage) msm2::readMemory(camClearImage + 0xC2F0FA0 - 0x18, cv, sizeof cv);
    if (chLogs.fetch_add(1) < 120) msm2::writeLog("WS_FACE_AIR_TRICK event=choice h2cc=0x%08x id354=%u sw=%.3f,%.3f,%.3f view=%.3f,%.3f,%.3f n=%.3f,%.3f,%.3f face_air=%u gf=%u sw2=%.3f,%.3f,%.3f stick=%.2f,%.2f", h, id, atStickWorld[0].load(), atStickWorld[1].load(), atStickWorld[2].load(), cv[0], cv[1], cv[2], gfN0[0].load(), gfN0[1].load(), gfN0[2].load(), unsigned(gfFaceAirNow.load()), unsigned(gfOn.load()), atStickWorld2[0].load(), atStickWorld2[1].load(), atStickWorld2[2].load(), wgiLx.load(), wgiLy.load()); }
  if (gHeroClassStateRva.load(std::memory_order_relaxed) == 0xB44C120 && ++ticks == 3 && logs.fetch_add(1) < 60) { std::uint32_t w[256]{}; if (msm2::readMemory(st + 0x100, w, sizeof w)) {
      for (int part = 0; part < 4; ++part) { char t[64 * 9 + 8]{}; int o = 0; for (int i = 0; i < 64; ++i) o += std::snprintf(t + o, sizeof t - o, "%08x%s", w[part * 64 + i], i == 63 ? "" : ",");
        msm2::writeLog("WS_FACE_AIR_TRICK event=state_dump part=%d stick=%.2f,%.2f face_air=%u gf=%u st=0x%llx off=0x%x w=%s", part, wgiLx.load(), wgiLy.load(), unsigned(gfFaceAirNow.load()), unsigned(gfOn.load()), (unsigned long long)st, 0x100 + part * 0x100, t); } } }
  return r; }
void airTrickInstall(std::uintptr_t image, std::size_t imageSize) {
  if (!image || imageSize <= 0x12ED670 + 64) return;
  const HookSpec h[1] = {{0x12ED670, "55d8d0219d48dc42c4f4f415fff431f8e0584518c320721dd51f8bf84f0584ba", reinterpret_cast<void*>(&atTickDetour), reinterpret_cast<void**>(&atTickOrig)}};
  frameHooks(image, h, 1, "WS_FACE_AIR_TRICK");
}
void swingInstall(std::uintptr_t image, std::size_t imageSize) {
  if (!image || imageSize <= 0x1450440 + 64) return;
  blendImage = image; const HookSpec h[9] = {
    {0x132A970, "1ed4305dddbdc3641e5a569ab7e261102793828dac0f68ea5fb037835f1b377c", reinterpret_cast<void*>(&swVisualDetour), reinterpret_cast<void**>(&swVisualOrig)}, {0x13315D0, "2f001decd9c0af7b38fce0f56c8ded64726e0ed26c3f107a9e729d39cfae0992", reinterpret_cast<void*>(&swLocalDetour), reinterpret_cast<void**>(&swLocalOrig)},
    {0x133BA90, "8b539e6c8f2b1fe07133abc316373960cce320fa2e185a6d4ed9b7cc3d543349", reinterpret_cast<void*>(&swMatDetour), reinterpret_cast<void**>(&swMatOrig)}, {0x133D620, "8df37b8599a37c00bddb460ff1dd6ed5803526474076e0ec75b145548e18925d", reinterpret_cast<void*>(&swTickDetour), reinterpret_cast<void**>(&swTickOrig)},
    {0x133C870, "06c7c57579caf018b3fda359dd70eb420e2909e6b0207cbe4755dd45a7eebf32", reinterpret_cast<void*>(&swSendDetour), reinterpret_cast<void**>(&swSendOrig)}, {0x13369B0, "ad56f5bad29305d33fad5a32086258de195a5111caec96923dfea63ffa606629", reinterpret_cast<void*>(&swStepDetour), reinterpret_cast<void**>(&swStepOrig)},
    {0x13364B0, "1d9418f010abf20681e013b1e297c36b930f224994daf43e4ce92f6116cb9f4b", reinterpret_cast<void*>(&swFaceDetour), reinterpret_cast<void**>(&swFaceOrig)}, {0x1450440, "cf210dacbc56a1e5cd29b9da9b6bc0fd02079220af8749b9b10975dd3ed7bdde", reinterpret_cast<void*>(&swStickDetour), reinterpret_cast<void**>(&swStickOrig)},
    {0x1332EF0, "b93a237b9b3afbcb0b231b7fd10dc517ccfc5df7f4afcea63797d1121e5453cf", reinterpret_cast<void*>(&swExitDetour), reinterpret_cast<void**>(&swExitOrig)}};
  frameHooks(image, h, 9, "WS_FACE_SWING");
}
// M21iq (owner, part E: stable web wings under a face's gravity). Static (2026-12-12): HeroStateWingsuitGlideLocal (start 0x14394A0, tick 0x1441FC0, inputs 0x14430B0, exit 0x143A2F0)
// steers with the stick's own x/y (no camera), keeps two velocities (+0x518, +0x530) with the world's up, and gives one displacement and one facing to 0x11A1BD0. Between ticks
// the state's velocities stay real, so every way out of the glide hands over a real velocity; for a tick they are turned into the face's frame and back.
struct WingRun { std::atomic<bool> on{false}; std::atomic<std::uintptr_t> state{0}; std::atomic<bool> ticking{false}; ws::swing::Frame f; float n[3]{}, p0[3]{}, hero[3]{}, from[3]{}; unsigned ticks{}, cuts{}, pressed{}; bool cut{}; double logT{}; } wingRun;
std::atomic<unsigned> wingLogs{0}; constexpr std::uintptr_t kWingVec[4] = {0x518, 0x530, 0x53C, 0x548};
SwEnterFn wiStartOrig{}, wiExitOrig{}; SwTickFn wiTickOrig{}, wiInputOrig{}; using WiSendFn = std::uintptr_t (*)(std::uintptr_t, float*, float*, std::uintptr_t); WiSendFn wiSendOrig{};
bool wingMine(std::uintptr_t st) { return st && wingRun.on.load(std::memory_order_acquire) && st == wingRun.state.load(std::memory_order_relaxed); }
void wingEnd(const char* why) { auto& w = wingRun; if (!w.on.exchange(false)) return; w.state.store(0); float h[3]{}; swingHero(h);
  if (wingLogs.fetch_add(1) < 300) msm2::writeLog("WS_FACE_WINGS event=end reason=%s ticks=%u cuts=%u hero=%.2f,%.2f,%.2f moved=%.2f", why, w.ticks, w.cuts, h[0], h[1], h[2], std::hypot(h[0] - w.from[0], h[1] - w.from[1], h[2] - w.from[2])); }
// M21iq-r2 (log 20261212-041716, VERIFIED-RUNTIME): held 0.05 m off the face, the game's velocity into it grew to 9.5 m/s. That part is removed after a tick that was cut.
void wingTurn(std::uintptr_t st, bool toGame) { auto& w = wingRun; for (int k = 0; k < 4; ++k) { const auto o = kWingVec[k]; float v[3]; if (!msm2::readMemory(st + o, v, 12)) continue; if (toGame) ws::swing::game(w.f, v, v); else ws::swing::real(w.f, v, v);
    if (!toGame && w.cut && k < 2) { const float d = ws::swing::dot(v, w.n); if (d < 0.f) for (int i = 0; i < 3; ++i) v[i] -= d * w.n[i]; }
    swingPut(st + o, v, 12); } }
std::uintptr_t wiStartDetour(std::uintptr_t st, std::uintptr_t params) {
  const auto r = wiStartOrig(st, params); auto& w = wingRun; wingEnd("new_glide"); const auto tr = gfTransform.load(std::memory_order_relaxed); float v[3], fw[3], h[3];
  if (!ws::settings::faceWings.load(std::memory_order_relaxed) || killed.load() || !gfOn.load() || gfN0[1].load() > 0.7f || !tr || !swingHero(h) || !msm2::readMemory(st + 0x530, v, 12) || !msm2::readMemory(tr + 0x20, fw, 12)) return r;
  facePlaneNow(h, w.n, w.p0);
  // M21kc (20261213-091617 00:18:48.254 and 00:19:36.615 UTC, VERIFIED-RUNTIME):
  // a 10 m/s jump entered glide at 0.5 m/s along the normal in both directions.
  const float side[3] = {1.f, 0.f, 0.f};
  const auto frame = [&](const float* speed, bool useSpeed) {
    const float* level = std::hypot(speed[0],speed[2]) > 1.f ? speed :
                         std::hypot(fw[0],fw[2]) > 0.3f ? fw : side;
    return ws::swing::make(w.n, useSpeed ? speed : fw, level, w.f);
  };
  float jump[3]{}, first[3]{};
  bool carried = false;
  if (gHeroClassStateRva.load() == 0xB44F0A0 && gfFaceAirNow.load() && gfL.faceAir &&
      !gfWalkoffActive.load() && !gfL.stopHop && !gfL.zipUsedAir &&
      ws::swing::jumpVelocity(gfL.faceAirT, gfL.airVel, gfL.vg, gfL.dash, jump) &&
      msm2::readMemory(st + kWingVec[0], first, sizeof first)) {
    const auto speed = [](const float* a) { return std::sqrt(ws::swing::dot(a,a)); };
    const float initial = speed(v);
    if (ws::swing::canSeedGlide(first, v, jump, w.n) && frame(jump,true)) {
      if (swingPut(st + kWingVec[0], jump, sizeof jump) &&
          swingPut(st + kWingVec[1], jump, sizeof jump)) {
        carried = true;
        std::memcpy(v, jump, sizeof v);
      } else {
        swingPut(st + kWingVec[0], first, sizeof first);
        swingPut(st + kWingVec[1], v, sizeof v);
      }
    }
    if (wingLogs.fetch_add(1) < 300)
      msm2::writeLog("WS_FACE_WINGS event=jump_speed first=%.5f initial=%.5f jump=%.5f carried=%u",
                     speed(first), initial, speed(jump), unsigned(carried));
  }
  const float vn = ws::swing::dot(v, w.n);
  const bool fast = ws::swing::dot(v,v) - vn * vn > 4.f;
  if (!carried && !frame(v, fast)) return r;
  std::memcpy(w.hero, h, 12); std::memcpy(w.from, h, 12); w.ticks = w.cuts = 0; w.logT = 0; w.state.store(st); w.on.store(true, std::memory_order_release);
  if (wingLogs.fetch_add(1) < 300) msm2::writeLog("WS_FACE_WINGS event=start state=0x%llx hero=%.2f,%.2f,%.2f n=%.2f,%.2f,%.2f v=%.2f,%.2f,%.2f way=%s", (unsigned long long)st, h[0], h[1], h[2], w.n[0], w.n[1], w.n[2], v[0], v[1], v[2], fast ? "velocity" : "facing");
  return r; }
std::uintptr_t wiTickDetour(std::uintptr_t st, float dt) {
  if (!wingMine(st)) return wiTickOrig(st, dt);
  auto& w = wingRun; float h[3]; if (killed.load() || !gfOn.load(std::memory_order_relaxed) || !swingHero(h)) { wingEnd("no_hold"); return wiTickOrig(st, dt); }
  std::memcpy(w.hero, h, 12); ++w.ticks; w.cut = false; wingTurn(st, true); w.ticking.store(true); const auto r = wiTickOrig(st, dt); w.ticking.store(false); wingTurn(st, false); return r; }
// M21iq-r1 (log 20261212-034816, VERIFIED-RUNTIME): MinHook refused the input step 0x14430B0 (status 8). The tick calls 0x1444F60 right after it (0x14422F3 -> 0x1442300, only caller), so the inputs are turned there before it runs.
std::uintptr_t wiInputDetour(std::uintptr_t st, float dt) {
  if (wingRun.ticking.load() && wingMine(st)) { auto& w = wingRun; float m[16], d[3]; if (msm2::readMemory(st + 0x784, m, sizeof m)) { ws::swing::gameMatrix(w.f, w.hero, m, m); swingPut(st + 0x784, m, sizeof m); } if (msm2::readMemory(st + 0x7C4, d, 12)) { ws::swing::game(w.f, d, d); swingPut(st + 0x7C4, d, 12); } }
  return wiInputOrig(st, dt); }
std::uintptr_t wiSendDetour(std::uintptr_t st, float* step, float* way, std::uintptr_t x) {
  if (!step || !way || !wingRun.ticking.load() || !wingMine(st) || reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)) - blendImage != 0x1443DBB) return wiSendOrig(st, step, way, x);
  auto& w = wingRun; float o[3], f[3]; ws::swing::real(w.f, step, o); ws::swing::real(w.f, way, f);
  // M21ju (log 20261213-033428 18:43:34.760 UTC, VERIFIED-RUNTIME):
  // X+0x440 was 9999999 but the stale plane pushed the hero back 3.94 m.
  const float cached = (w.hero[0] - w.p0[0]) * w.n[0] + (w.hero[1] - w.p0[1]) * w.n[1] + (w.hero[2] - w.p0[2]) * w.n[2];
  float live = -1.f;
  if (gbAddr > 0x5F4 && !msm2::readMemory(gbAddr - 0x5F4 + 0x440, &live, sizeof live)) live = -1.f;
  const float dist = ws::swing::glideDistance(cached, live);
  // M21jb (logs 20261212-050530 / -073526, VERIFIED-RUNTIME): a glide that hit the wall at 12.6 m/s landed; one that the 0.05 m gap held off slid along
  // the wall for 2 s and never landed. The glide may now reach the face (gap 0), still not go past it.
  const bool cut = std::isfinite(dist) && dist < 60.f && ws::swing::keepOff(w.n, dist, 0.f, o); w.cuts += cut; w.cut = cut; w.pressed = cut ? w.pressed + 1 : 0;
  const double now = qpcSec(qpcNow()); if (now - w.logT > 0.1 && wingLogs.fetch_add(1) < 300) { w.logT = now; float v[3]{}, sx[2]{}; msm2::readMemory(st + 0x530, v, 12); msm2::readMemory(st + 0x7DC, sx, 8);
    // M21jc: the glide's height checks (VERIFIED-STATIC 0x1439F9C) read X+0x6E0 (>= 4) and state+0x534; X = [[state+0x128]+0xF8]
    { std::uintptr_t a = 0, x = 0; float h6e0 = -1.f, h440 = -1.f, v534 = 0.f; if (msm2::readMemory(st + 0x128, &a, 8) && a && msm2::readMemory(a + 0xF8, &x, 8) && x) { msm2::readMemory(x + 0x6E0, &h6e0, 4); msm2::readMemory(x + 0x440, &h440, 4); }
      msm2::readMemory(st + 0x534, &v534, 4); msm2::writeLog("WS_FACE_WINGS event=height t=%u x6e0=%.2f x440=%.2f v534=%.2f", w.ticks, h6e0, h440, v534); }
    msm2::writeLog("WS_FACE_WINGS event=sample t=%u hero=%.2f,%.2f,%.2f dist=%.2f game_step=%.3f,%.3f,%.3f step=%.3f,%.3f,%.3f facing=%.2f,%.2f,%.2f v_game=%.2f,%.2f,%.2f stick=%.2f,%.2f cut=%u", w.ticks, w.hero[0], w.hero[1], w.hero[2], dist, step[0], step[1], step[2], o[0], o[1], o[2], f[0], f[1], f[2], v[0], v[1], v[2], sx[0], sx[1], unsigned(cut)); }
  return wiSendOrig(st, o, f, x); }
std::uintptr_t wiExitDetour(std::uintptr_t st, std::uintptr_t x) { if (wingMine(st)) wingEnd("exit"); return wiExitOrig(st, x); }
void wingInstall(std::uintptr_t image, std::size_t imageSize) {
  if (!image || imageSize <= 0x1444F60 + 64) return;
  blendImage = image; const HookSpec h[5] = {
    {0x14394A0, "5b513562095d78eabf34621cdc1f8ae389cd3e31f031ce2ab56da189dc141cb9", reinterpret_cast<void*>(&wiStartDetour), reinterpret_cast<void**>(&wiStartOrig)}, {0x1441FC0, "6be88e32da42b760f6b276d00360bf95e1236f5372554d21378f7f6412785f0f", reinterpret_cast<void*>(&wiTickDetour), reinterpret_cast<void**>(&wiTickOrig)},
    {0x1444F60, "c518b3f09a797db86c017dd32d64f12d1dc72c54e14e83c624a918f16a193525", reinterpret_cast<void*>(&wiInputDetour), reinterpret_cast<void**>(&wiInputOrig)}, {0x11A1BD0, "501d1a2fe35b6e0ac946ada0cdab845fac296bc0e05de4b0de5a8dea6283bc09", reinterpret_cast<void*>(&wiSendDetour), reinterpret_cast<void**>(&wiSendOrig)},
    {0x143A2F0, "cd5fe585f1324e19128c9f87a81298f1cbf8a19c88812b2cad83065650c8662a", reinterpret_cast<void*>(&wiExitDetour), reinterpret_cast<void**>(&wiExitOrig)}};
  frameHooks(image, h, 5, "WS_FACE_WINGS"); }
// M21ir (log only). Static (2026-12-12): the swing start check 0x111BF60(transition manager, request) needs |ground height| ([[tm+0x658]+0xF8]+0x440) >= 0.5 m (up to 8 m)
// and an attach point from 0xF49540 (the swing point hunter at [tm+0x658]+0x280). Runtime (log 20261212-034816): on a wall no swing starts with Shift held in a face jump, on the street it does.
// This shows which of the two fails while the face hold is on.
using SwCheckFn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t); using SwHuntFn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t);
SwCheckFn swCheckOrig{}; SwHuntFn swHuntOrig{}; thread_local int swHuntSeen = -1; std::atomic<unsigned> swCheckLogs{0}; double swCheckLogT{};
// M21it (log 20261212-050530, VERIFIED-RUNTIME): with the gate open the point search is asked on a wall but finds nothing (hunt=0).
// VERIFIED-STATIC: 0xF49540(hunter, point, alt point, vec, int) only reads the cached best candidate (+0xFBCC..+0xFC2F, valid flag +0xFC2C);
// it has three callers (0x111BFED the start check, 0x1141291, 0x1141711). Log-only: caller, result, outputs and the cached record, so a ground
// swing shows what a real candidate looks like. At most 240 lines; with result 1 at most every 0.25 s per caller.
// M21jn (log 20261212-115607 03:03:20.707-.810 and 03:04:36.024-.143, VERIFIED-RUNTIME):
// SwingJump asked for a swing above the wall with bit 31 set, but did not reach the point search.
// HYPOTHESIS: give SwingJump during a face release the same scoped start check and point search as Fall.
bool swGateAir(std::uintptr_t c) {
  return c == 0xB44F0A0 || c == 0xB44F4C0 || c == 0xB44E0B0
      || (c == 0xB45D6B0 && gfWalkoffActive.load(std::memory_order_relaxed));
}
// M21iu (log 20261212-053440, VERIFIED-RUNTIME, a swing check on a roof): the query gives point = base point +0xFBF4 plus (0, +0xFC24, 0) (7.6 m),
// alt = the base point, vec = the anchor's surface normal (0,0,1), int 0. On a face a point found with the world's up means nothing: the swing frame (M21ip)
// turns the attach point's height into the face's normal and its level part into the travel direction. So during a jump or fall off a wall (or a swing)
// the query answers with a point 20 m up and 12 m to the side in world terms, which the swing turns into 20 m out from the face and 12 m ahead.
// M21iz (log 20261212-070917, VERIFIED-RUNTIME): with 20 m out and 12 m ahead the arc dipped into the wall after 0.4 s and the hero slid on the face
// for 3 s. The lowest point of a swing from height D over the face with the anchor h out and d ahead is h - sqrt(d^2 + (h-D)^2); it stays >= c when
// d^2 <= (D-c)(2h-c-D). So the anchor is 25 m out and d is 90 % of that limit (at most 20 m).
constexpr float kSwFakeUp = 25.f, kSwFakeClear = 0.6f, kSwFakeAheadMax = 20.f, kSwFakeLift = 7.5f;
inline float swFakeAhead(float D) { const float k = (D - kSwFakeClear) * (2.f * kSwFakeUp - kSwFakeClear - D); return k > 0.f ? std::fmin(kSwFakeAheadMax, 0.9f * std::sqrt(k)) : 0.f; }
// M21je (log 20261212-075626, VERIFIED-RUNTIME): with Shift still held after a landing, four swings began right at the face (dist -0.09..0.09) and
// each ended within 0-22 ticks. On a face the query now answers "no point" while the hero is less than 1 m off it.
constexpr float kSwMinHeight = 1.f;
int swFakeState = 0;   // 1 = made up, 2 = refused (too close to the face)
bool swFake(float* pt, float* al, float* ve) { const auto tr = gfTransform.load(std::memory_order_relaxed); float h[3], v[3]{}, fw[3]{};
  if (!swingHero(h)) return false;
  msm2::readMemory(tr + 0x20, fw, 12); float u[3] = {fw[0], 0.f, fw[2]}; if (!ws::swing::unit(u)) { u[0] = 1.f; u[2] = 0.f; } (void)v;
  float D = 0.f; for (int i = 0; i < 3; ++i) D += (h[i] - gfP0[i].load()) * gfN0[i].load();
  // M21jh (log 20261212-085534 23:58:40.6-42.3, VERIFIED-RUNTIME): after a face swing the hold moves its plane out to the hero, so D read ~0 while the
  // game's ground height (along the turned gravity) was 3.47 m, and every new swing was refused. The game's height is used when it has one.
  { float gh = -1.f; if (gbAddr > 0x5F4 && msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4) && std::isfinite(gh) && gh >= 0.f && gh < 60.f) D = gh; }
  if (!(D >= kSwMinHeight)) { swFakeState = 2; return false; } const float ahead = swFakeAhead(D); swFakeState = 1;
  for (int i = 0; i < 3; ++i) { pt[i] = h[i] + u[i] * ahead; ve[i] = -u[i]; } pt[1] = h[1] + kSwFakeUp; std::memcpy(al, pt, 12); al[1] -= kSwFakeLift; return true; }
std::atomic<std::uintptr_t> swImage{0}; std::atomic<unsigned> swHuntLogs{0}; double swHuntLogT[3]{};
std::uintptr_t swHuntDetour(std::uintptr_t a, std::uintptr_t b, std::uintptr_t c, std::uintptr_t d, std::uintptr_t e) {
  auto r = swHuntOrig(a, b, c, d, e); bool fake = false; const auto cls = gHeroClassStateRva.load();
  if (b && c && d && e && ws::settings::faceSwing.load(std::memory_order_relaxed) && gfOn.load(std::memory_order_relaxed) && !killed.load() && gfN0[1].load() <= 0.7f && (swGateAir(cls) || cls == 0xB454950)) {
    float pt[3], al[3], ve[3]; const std::int32_t zero = 0; swFakeState = 0; if (swFake(pt, al, ve) && swingPut(b, pt, 12) && swingPut(c, al, 12) && swingPut(d, ve, 12) && swingPut(e, &zero, 4)) { fake = true; r = (r & ~std::uintptr_t(0xFF)) | 1; }
    else if (swFakeState == 2) r &= ~std::uintptr_t(0xFF); }
  swHuntSeen = int(r & 0xFF);
  const auto ret = reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)); const auto img = swImage.load(); const std::uintptr_t cr = img && ret > img ? ret - img : 0;
  const int k = cr == 0x111BFF2 ? 0 : cr == 0x1141296 ? 1 : 2; const double now = qpcSec(qpcNow());
  if (!killed.load(std::memory_order_relaxed) && swHuntLogs.load() < 240 && (k > 0 || (r & 0xFF)) && now - swHuntLogT[k] > 0.25) { swHuntLogT[k] = now; swHuntLogs.fetch_add(1);
    float pt[3]{}, al[3]{}, ve[3]{}; std::int32_t iv = 0; std::uint32_t rec[25]{}; msm2::readMemory(b, pt, 12); msm2::readMemory(c, al, 12); msm2::readMemory(d, ve, 12); msm2::readMemory(e, &iv, 4); msm2::readMemory(a + 0xFBCC, rec, sizeof rec);
    char hx[25 * 9 + 1]{}; for (int i = 0; i < 25; ++i) std::snprintf(hx + i * 9, 10, "%08x ", rec[i]);
    msm2::writeLog("WS_FACE_SWING event=hunt caller=0x%llx ret=%u fake=%u point=%.2f,%.2f,%.2f alt=%.2f,%.2f,%.2f vec=%.2f,%.2f,%.2f int=%d face=%u state=0x%llx rec=%s",
      (unsigned long long)cr, unsigned(r & 0xFF), unsigned(fake), pt[0], pt[1], pt[2], al[0], al[1], al[2], ve[0], ve[1], ve[2], iv, unsigned(gfOn.load()), (unsigned long long)gHeroClassStateRva.load(), hx); }
  return r; }
// M21is (log 20261212-043947, VERIFIED-RUNTIME): in a jump off a face TM+0x7C0 had bit 31 set (0x90000008, then 0x80000000 in the fall), the check left at once
// and never asked for a swing point; the ground height was fine. Old logs show the same bits now and then without the hold too, so they are not the mod's.
// While the face hold is on and the hero is in a jump or a fall, bit 31 is cleared for this one call and put back after it.
std::uintptr_t swCheckDetour(std::uintptr_t tm, std::uintptr_t req) {
  swHuntSeen = -1; std::uint32_t gate = 0; bool opened = false;
  if (tm && ws::settings::faceSwing.load(std::memory_order_relaxed) && gfOn.load(std::memory_order_relaxed) && !killed.load() && swGateAir(gHeroClassStateRva.load()) && msm2::readMemory(tm + 0x7C0, &gate, 4) && (gate & 0x80000000u)) {
    const std::uint32_t g = gate & 0x7FFFFFFFu; opened = swingPut(tm + 0x7C0, &g, 4); }
  const auto r = swCheckOrig(tm, req);
  if (opened) { std::uint32_t now = 0; if (msm2::readMemory(tm + 0x7C0, &now, 4) && now == (gate & 0x7FFFFFFFu)) swingPut(tm + 0x7C0, &gate, 4); }
  if (gfOn.load(std::memory_order_relaxed) && tm && swCheckLogs.load() < 300) { const double now = qpcSec(qpcNow());
    if (now - swCheckLogT > 0.1 || (r & 0xFF)) { swCheckLogT = now; std::uintptr_t a = 0, x = 0; float g = -1.f; std::uint8_t f32 = 0xFF; if (msm2::readMemory(tm + 0x658, &a, 8) && a && msm2::readMemory(a + 0xF8, &x, 8) && x) msm2::readMemory(x + 0x440, &g, 4);
      if (req) { msm2::readMemory(req + 0x32, &f32, 1); }
      swCheckLogs.fetch_add(1);
      std::int32_t g7c0 = 0, g68 = 0; std::uint8_t g803 = 0; std::uintptr_t b = 0; msm2::readMemory(tm + 0x7C0, &g7c0, 4); msm2::readMemory(tm + 0x803, &g803, 1); if (a && msm2::readMemory(a + 0x128, &b, 8) && b) msm2::readMemory(b + 0x68, &g68, 4);
      msm2::writeLog("WS_FACE_SWING event=check ret=%u hunt=%d ground_h=%.2f opened=%u gate_7c0=%d gate_68=%d gate_803=%u req=%u req32=%u state=0x%llx face_air=%u n=%.2f,%.2f,%.2f", unsigned(r & 0xFF), swHuntSeen, g, unsigned(opened), g7c0, g68, unsigned(g803 & 1), unsigned(req != 0), unsigned(f32), (unsigned long long)gHeroClassStateRva.load(), unsigned(gfFaceAirNow.load()), gfN0[0].load(), gfN0[1].load(), gfN0[2].load()); } }
  return r; }
// M21ix (logs 20261212-055920 / -061749, VERIFIED-RUNTIME): a swing on a wall turns into SwingJump (0xB45D6B0) after 0.19-0.21 s. VERIFIED-STATIC: two functions
// ask for SwingJump: 0x111C6A0 (only in the table at 0x543B2D0) and 0x1140D30 (called from 0xF3BBEA). Log-only: who called, the reason byte (r9) and the state.
using SjFn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t);
SjFn sjOrig[2]{}; std::atomic<unsigned> sjLogs{0}; thread_local bool swRelSeen = false;   // M21jl: SwingJump asked from inside the release check
void sjLog(int k, std::uintptr_t ret, std::uintptr_t r9) { if (!gfOn.load(std::memory_order_relaxed) || sjLogs.fetch_add(1) >= 120) return; const auto img = swImage.load();
  float h[3]{}; swingHero(h); msm2::writeLog("WS_FACE_SWING event=swing_jump fn=%s caller=0x%llx reason=%u state=0x%llx swing_on=%u ticks=%u hero=%.2f,%.2f,%.2f", k ? "0x1140d30" : "0x111c6a0",
    (unsigned long long)(img && ret > img ? ret - img : 0), unsigned(r9 & 0xFF), (unsigned long long)gHeroClassStateRva.load(), unsigned(swingRun.on.load()), swingRun.ticks, h[0], h[1], h[2]); }
std::uintptr_t sjDetour0(std::uintptr_t a, std::uintptr_t b, std::uintptr_t c, std::uintptr_t d, std::uintptr_t e, std::uintptr_t f, std::uintptr_t g, std::uintptr_t i) {
  const auto ra = reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)); const auto img = swImage.load(); if (img && ra - img == 0x1332C3E) swRelSeen = true;
  sjLog(0, ra, d); return sjOrig[0](a, b, c, d, e, f, g, i); }
std::uintptr_t sjDetour1(std::uintptr_t a, std::uintptr_t b, std::uintptr_t c, std::uintptr_t d, std::uintptr_t e, std::uintptr_t f, std::uintptr_t g, std::uintptr_t i) {
  sjLog(1, reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)), d); return sjOrig[1](a, b, c, d, e, f, g, i); }
// M21iy (log 20261212-065155, VERIFIED-RUNTIME): the wall swing ends after 14 ticks through 0x111C6A0 called from 0x1332C3E. VERIFIED-STATIC: that is the
// swing's own release check 0x13323E0 (table slot at 0x5467650); at 0x13325B4 it forces a release when bit 31 of TM+0x7C0 is set, the same bit that kept the
// start check shut (M21is). For a swing the mod runs on a face the bit is cleared for this one call and put back after it.
SjFn srOrig{}; std::atomic<unsigned> srLogs{0}, srRelLogs{0};
// M21kk diagnostic (owner 2026-12-14: on a face the swing never lets go by itself, the hero faces oddly and looks slower than on the ground).
// VERIFIED-STATIC: the path check 0x133BCA0 takes the hero's angle below the anchor, -57.2958 * atan2(dy, horizontal) with H = +0x404 and the
// anchor = rows +0x490 applied to +0x504; it compares that with a threshold lerped from [+0x3B8]+0x10/+0x14 by the rope length between
// [+0x3B8]+0x8/+0xC, needs +0x59C > 0 and mode +0x698 != 0 (mode 0 uses a prediction instead). Log only, for every swing (ground or face).
struct SwDiag { bool ok{}, mine{}; std::uintptr_t st{}; unsigned mode{}; std::uint8_t b674{}, b675{}; float f468{}, ang{}, thr{}, rope{}, speed{}, vy{}, hOff{}, pa{}, upRope{}, fwdVel{}, up[3]{}, fwd[3]{}, vr[3]{}, n1{}, tune[8]{}; };
std::atomic<unsigned> swDiagLogs{0}; std::uintptr_t swDiagSt = 0; double swDiagT = 0;
bool swDiagRead(std::uintptr_t st, SwDiag& d) {
  const double now = qpcSec(qpcNow()); const bool fresh = st != swDiagSt; if ((!fresh && now - swDiagT < 0.1) || swDiagLogs.load() >= 700) return false;
  float m[16], l[3], a[3], H[3], v[3]; std::uintptr_t tp = 0;
  if (!msm2::readMemory(st + 0x490, m, sizeof m) || !msm2::readMemory(st + 0x504, l, 12) || !msm2::readMemory(st + 0x4F8, a, 12) || !msm2::readMemory(st + 0x404, H, 12) || !msm2::readMemory(st + 0x598, v, 12) || !msm2::readMemory(st + 0x3B8, &tp, 8) || !tp || !msm2::readMemory(tp + 0x8, d.tune, sizeof d.tune)) return false;
  msm2::readMemory(st + 0x698, &d.mode, 4); msm2::readMemory(st + 0x674, &d.b674, 1); msm2::readMemory(st + 0x675, &d.b675, 1); msm2::readMemory(st + 0x468, &d.f468, 4);
  swDiagSt = st; swDiagT = now; d.st = st; d.mine = swingMine(st);
  float P[3], A[3]; ws::swing::toWorld(m, l, P); ws::swing::toWorld(m, a, A); const float dd[3] = {H[0] - P[0], H[1] - P[1], H[2] - P[2]};
  d.rope = std::sqrt(ws::swing::dot(dd, dd)); d.ang = -57.2958f * std::atan2(dd[1], std::hypot(dd[0], dd[2])); d.pa = std::hypot(P[0] - A[0], P[1] - A[1], P[2] - A[2]);
  const float span = d.tune[1] - d.tune[0]; const float t = std::fabs(span) > 1e-4f ? std::fmin(1.f, std::fmax(0.f, (d.rope - d.tune[0]) / span)) : (d.rope >= d.tune[1] ? 1.f : 0.f); d.thr = d.tune[2] + (d.tune[3] - d.tune[2]) * t;
  d.speed = std::sqrt(ws::swing::dot(v, v)); d.vy = v[1];
  const auto tr = gfTransform.load(std::memory_order_relaxed); float pos[3]{};
  if (!tr || !msm2::readMemory(tr + 0x10, d.up, 12) || !msm2::readMemory(tr + 0x20, d.fwd, 12) || !msm2::readMemory(tr + 0x30, pos, 12)) return false;
  d.hOff = std::hypot(H[0] - pos[0], H[1] - pos[1], H[2] - pos[2]);
  float Pr[3], r[3]; if (d.mine) { ws::swing::realPoint(swingRun.f, swingRun.hero, P, Pr); ws::swing::real(swingRun.f, v, d.vr); } else { std::memcpy(Pr, P, 12); std::memcpy(d.vr, v, 12); }
  for (int i = 0; i < 3; ++i) { r[i] = Pr[i] - pos[i]; }
  float vu[3] = {d.vr[0], d.vr[1], d.vr[2]};
  d.upRope = ws::swing::unit(r) ? ws::swing::dot(d.up, r) : 9.f; d.fwdVel = ws::swing::unit(vu) ? ws::swing::dot(d.fwd, vu) : 9.f;
  d.n1 = d.mine ? ws::swing::dot(d.up, swingRun.n) : d.up[1];
  if (fresh) { swDiagLogs.fetch_add(1); msm2::writeLog("WS_SWING_DIAG event=tuning st=0x%llx mine=%u rope=%.3f,%.3f ang=%.3f,%.3f speed=%.3f a1c=%.3f ang_alt=%.3f,%.3f", (unsigned long long)st, unsigned(d.mine), d.tune[0], d.tune[1], d.tune[2], d.tune[3], d.tune[4], d.tune[5], d.tune[6], d.tune[7]); }
  d.ok = true; return true; }
// M21kk diagnostic: the path check's mode-0 branch releases when the predictor 0x132C780 (anchor, hero, +0x5BC) gives a swing plane
// tilt <= [+0x3B8]+0x1C and an in-plane angle >= 180 - threshold (VERIFIED-STATIC). Log its inputs and outputs during a logged swing check.
thread_local std::uintptr_t swDiagCur = 0; std::atomic<unsigned> swPredLogs{0}; double swPredT = 0;
SjFn swPredOrig{};
std::uintptr_t swPredDetour(std::uintptr_t a, std::uintptr_t b, std::uintptr_t c, std::uintptr_t d, std::uintptr_t e, std::uintptr_t f, std::uintptr_t g, std::uintptr_t i) {
  const auto r = swPredOrig(a, b, c, d, e, f, g, i);
  const std::uintptr_t st = swDiagCur; const double now = qpcSec(qpcNow());
  if (st && now - swPredT >= 0.05 && swPredLogs.load() < 400) { swPredT = now; swPredLogs.fetch_add(1); float P[3]{}, H[3]{}, w[3]{}, n[3]{}, o18 = -999.f, o20 = -999.f;
    msm2::readMemory(a, P, 12); msm2::readMemory(b, H, 12); msm2::readMemory(c, w, 12); msm2::readMemory(d, n, 12); msm2::readMemory(e, &o18, 4); msm2::readMemory(f, &o20, 4);
    msm2::writeLog("WS_SWING_DIAG event=predict st=0x%llx mine=%u tilt=%.1f arc=%.1f flag=%u rope_in=%.2f,%.2f,%.2f plane_n=%.2f,%.2f,%.2f anchor_rel=%.2f,%.2f,%.2f", (unsigned long long)st, unsigned(swingMine(st)), o18, o20, unsigned(g & 0xFF),
      w[0], w[1], w[2], n[0], n[1], n[2], P[0] - H[0], P[1] - H[1], P[2] - H[2]); }
  return r; }
void swDiagLog(const SwDiag& d, std::uintptr_t ret) {
  if (!d.ok) { return; }
  swDiagLogs.fetch_add(1);
  msm2::writeLog("WS_SWING_DIAG event=tick st=0x%llx mine=%u ret=%llu mode=%u b674=%u b675=%u f468=%.2f ang=%.1f thr=%.1f rope=%.2f speed=%.2f vy=%.2f h_off=%.2f pa=%.2f up_rope=%.2f fwd_vel=%.2f up_n=%.2f up=%.2f,%.2f,%.2f fwd=%.2f,%.2f,%.2f v_real=%.2f,%.2f,%.2f",
    (unsigned long long)d.st, unsigned(d.mine), (unsigned long long)(ret & 0xFF), d.mode, unsigned(d.b674), unsigned(d.b675), d.f468, d.ang, d.thr, d.rope, d.speed, d.vy, d.hOff, d.pa, d.upRope, d.fwdVel, d.n1,
    d.up[0], d.up[1], d.up[2], d.fwd[0], d.fwd[1], d.fwd[2], d.vr[0], d.vr[1], d.vr[2]); }
// M21kk (log 20261214-074429, VERIFIED-RUNTIME; path check VERIFIED-STATIC): a face swing is released by the game's own path check
// only when the hero comes within the angle threshold of the anchor's height (5 deg for ropes >= 20 m); a face swing starts close to
// the face (the drop is at most the distance from it) and often turns back before that, so the hero stays on the web. After the
// bottom (mode 1), when the speed away from the face (game frame y) falls below kSwApexVy while still rising and the hero is less
// than kSwApexAng below the anchor (and the speed away from the face is past its peak), the threshold angles in the swing tuning are raised to 89 for that one release check only,
// so the game releases through its own path, and are restored right after it.
constexpr float kSwApexVy = 3.0f, kSwApexAng = 75.f;
std::atomic<unsigned> swApexLogs{0};
struct SwApex { std::uintptr_t tp{}; float old[4]{}; bool on{}; float ang{}, vy{}; };
void swApexArm(std::uintptr_t st, SwApex& x) {
  std::uint32_t mode = 0; float vy = 0, m[16], l[3], H[3]; std::uintptr_t tp = 0;
  if (!msm2::readMemory(st + 0x698, &mode, 4) || mode != 1 || !msm2::readMemory(st + 0x59C, &vy, 4)) return;
  float& peak = swingRun.apexPeak; peak = std::fmax(peak, vy); if (!(vy > 0.f && vy < kSwApexVy && vy < peak - 0.5f)) return;   // falling from its peak: past the steepest rise
  if (!msm2::readMemory(st + 0x490, m, sizeof m) || !msm2::readMemory(st + 0x504, l, 12) || !msm2::readMemory(st + 0x404, H, 12) || !msm2::readMemory(st + 0x3B8, &tp, 8) || tp < 0x10000) return;
  float P[3]; ws::swing::toWorld(m, l, P); const float dd[3] = {H[0] - P[0], H[1] - P[1], H[2] - P[2]}; const float ang = -57.2958f * std::atan2(dd[1], std::hypot(dd[0], dd[2]));
  if (!(ang < kSwApexAng) || !msm2::readMemory(tp + 0x10, x.old, 8) || !msm2::readMemory(tp + 0x20, x.old + 2, 8) || !writableByte(tp + 0x10) || !writableByte(tp + 0x27)) return;
  const float hi[2] = {89.f, 89.f}; if (!swingPut(tp + 0x10, hi, 8)) return;
  if (!swingPut(tp + 0x20, hi, 8)) { swingPut(tp + 0x10, x.old, 8); return; }
  x.tp = tp; x.on = true; x.ang = ang; x.vy = vy; }
void swApexRestore(SwApex& x, std::uintptr_t ret) {
  if (!x.on) { return; }
  swingPut(x.tp + 0x10, x.old, 8); swingPut(x.tp + 0x20, x.old + 2, 8); x.on = false;
  if (swApexLogs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_SWING event=apex_check ret=%llu ang=%.1f vy=%.2f thr_was=%.1f,%.1f ticks=%u", (unsigned long long)(ret & 0xFF), x.ang, x.vy, x.old[0], x.old[1], swingRun.ticks); }
std::uintptr_t srDetour(std::uintptr_t st, std::uintptr_t b, std::uintptr_t c, std::uintptr_t d, std::uintptr_t e, std::uintptr_t f, std::uintptr_t g, std::uintptr_t i) {
  std::uintptr_t tm = 0; std::uint32_t gate = 0; bool opened = false;
  if (swingMine(st) && msm2::readMemory(st + 0x110, &tm, 8) && tm && msm2::readMemory(tm + 0x7C0, &gate, 4) && (gate & 0x80000000u)) { const std::uint32_t gg = gate & 0x7FFFFFFFu; opened = swingPut(tm + 0x7C0, &gg, 4); }
  // M21jl: which flag released a face swing. VERIFIED-STATIC: [+0x4F4] < 0.1 is one flag; when it is >= 0.1 at the release the path check (0x133BCA0) was it.
  const bool mine = swingMine(st); float f4a = -1.f, mt = -1.f; if (mine) { msm2::readMemory(st + 0x4F4, &f4a, 4); msm2::readMemory(st + 0x544, &mt, 4); } swRelSeen = false;
  SwDiag dg; swDiagRead(st, dg);
  swDiagCur = dg.ok ? st : 0;
  SwApex apex; if (mine) swApexArm(st, apex);
  const auto r = srOrig(st, b, c, d, e, f, g, i);
  swApexRestore(apex, r);
  swDiagCur = 0;
  swDiagLog(dg, r);
  if (mine && swRelSeen && srRelLogs.fetch_add(1) < 60) { float f4b = -1.f; std::uint8_t b7 = 0xFF; msm2::readMemory(st + 0x4F4, &f4b, 4); msm2::readMemory(st + 0x719, &b7, 1);
    msm2::writeLog("WS_FACE_SWING event=release_flags ticks=%u f4f4_before=%.3f f4f4_after=%.3f b719=%u min_time=%.3f dist=%.2f", swingRun.ticks, f4a, f4b, unsigned(b7), mt, swingDist()); }
  swRelSeen = false;
  if (opened) { std::uint32_t now = 0; if (msm2::readMemory(tm + 0x7C0, &now, 4) && now == (gate & 0x7FFFFFFFu)) swingPut(tm + 0x7C0, &gate, 4);
    if (srLogs.fetch_add(1) < 3) msm2::writeLog("WS_FACE_SWING event=release_gate opened=1 gate=0x%08x ticks=%u", gate, swingRun.ticks); }
  return r; }
// M21jk (log 20261212-094600, VERIFIED-RUNTIME + STATIC): face swings end through the release check after 40-85 ticks, with bit 31 already cleared.
// VERIFIED-STATIC: the check releases after the minimum time (+0x544) when one of three flags is set: the result of the swing path check 0x133BCA0
// (1 or 2), or [+0x4F4] < 0.1 after 0x146A850(+0x140). Log only: the path check's result during a face swing, with +0x4F4 and byte +0x719.
SjFn spOrig{}; std::atomic<unsigned> spLogs{0}; double spLogT = 0;
std::uintptr_t spDetour(std::uintptr_t st, std::uintptr_t b, std::uintptr_t c, std::uintptr_t d, std::uintptr_t e, std::uintptr_t f, std::uintptr_t g, std::uintptr_t i) {
  const auto r = spOrig(st, b, c, d, e, f, g, i);
  if (swingMine(st) && spLogs.load() < 200) { const double now = qpcSec(qpcNow()); const unsigned v = unsigned(r & 0xFFFFFFFFu);
    if (v != 0 || now - spLogT > 0.1) { spLogT = now; spLogs.fetch_add(1); float f4 = -1.f; std::uint8_t b719 = 0xFF; msm2::readMemory(st + 0x4F4, &f4, 4); msm2::readMemory(st + 0x719, &b719, 1);
      msm2::writeLog("WS_FACE_SWING event=path ret=%u ticks=%u f4f4=%.3f b719=%u dist=%.2f", v, swingRun.ticks, f4, unsigned(b719), swingDist()); } }
  return r; }
void swCheckInstall(std::uintptr_t image, std::size_t imageSize) {
  if (!image || imageSize <= 0x111BF60 + 64) return;
  const HookSpec h[2] = {{0x111BF60, "d0b1e6f4168ad76649ab10342dbb6e8bd3bb8b1b154436134ec8966c4cf15d97", reinterpret_cast<void*>(&swCheckDetour), reinterpret_cast<void**>(&swCheckOrig)},
    {0xF49540, "29214071656e09694698928456855f8d0cba9caad4a93a36de0b9b1026161ba4", reinterpret_cast<void*>(&swHuntDetour), reinterpret_cast<void**>(&swHuntOrig)}};
  swImage = image; frameHooks(image, h, 2, "WS_FACE_SWING_CHECK");
  const HookSpec j[2] = {{0x111C6A0, "c1f4c3ebb0ec5ffdea09264cbb3ebce498c75f0926856f4d394c794b19dedc2b", reinterpret_cast<void*>(&sjDetour0), reinterpret_cast<void**>(&sjOrig[0])},
    {0x1140D30, "f5d7a918ce3f528d386a279b60a47fca19d3f7afc7b3c0e7a381c662302d6f30", reinterpret_cast<void*>(&sjDetour1), reinterpret_cast<void**>(&sjOrig[1])}};
  frameHooks(image, j, 2, "WS_FACE_SWING_JUMP");
  const HookSpec rl[1] = {{0x13323E0, "12bd3017d12697c38f352ac37dff0254d303eeb14ec7d85c945201a8c3153c71", reinterpret_cast<void*>(&srDetour), reinterpret_cast<void**>(&srOrig)}};
  frameHooks(image, rl, 1, "WS_FACE_SWING_RELEASE");
  const HookSpec sp[1] = {{0x133BCA0, "0c30adaadd61f1305537c2976af24844d7ecc3fdb2ee00370dadf0cf57fa158f", reinterpret_cast<void*>(&spDetour), reinterpret_cast<void**>(&spOrig)}};
  frameHooks(image, sp, 1, "WS_FACE_SWING_PATH");
  const HookSpec pr[1] = {{0x132C780, "9eca25270c2444ae7afa26b9c870dd24b6a73afd82972da7c8f668a369d3e830", reinterpret_cast<void*>(&swPredDetour), reinterpret_cast<void**>(&swPredOrig)}};
  frameHooks(image, pr, 1, "WS_SWING_PREDICT"); }
void blendInstall(std::uintptr_t image, std::size_t imageSize) {
  if (!image || imageSize <= kBlendRva + 64) return;
  blendImage = image; auto* t = reinterpret_cast<void*>(image + kBlendRva); unsigned char code[64]{}; char hash[65]{}; DWORD64 fb = 0; auto* fe = RtlLookupFunctionEntry(image + kBlendRva, &fb, nullptr);
  bool ok = fe && fb == image && fe->BeginAddress == kBlendRva && msm2::readMemory(image + kBlendRva, code, sizeof code) && sha256(code, sizeof code, hash) && !std::strcmp(hash, kBlendSha);
  if (ok) ok = MH_CreateHook(t, reinterpret_cast<void*>(&blendDetour), reinterpret_cast<void**>(&blendOrig)) == MH_OK && MH_EnableHook(t) == MH_OK;
  msm2::writeLog("WS_CAMERA_FOLLOW event=hook installed=%u rva=0x333da80 sha256=%s", unsigned(ok), hash[0] ? hash : "none");
}
constexpr std::uintptr_t kMoverRva = 0x3519E10;
constexpr char kMoverSha[] = "c6b4e9c1adfdb3701a9dcb1a33507ae1e2a06a9fce7312fcf4ca713498ffc34e";   // first 64 bytes
using MoverFn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t);
MoverFn gmOrig{}; std::atomic<std::uintptr_t> gmHero{0}; std::atomic<std::uint64_t> gmCalls{0}, gmEdits{0}, gmHeroCalls{0}, gmIvShort{0}, gmIvFrame{0}, gmIvLong{0};
struct MoverStore { std::uintptr_t a; const float* v; }; void moverStoreCb(void* c) { auto* k = static_cast<MoverStore*>(c); auto* f = reinterpret_cast<volatile float*>(k->a); f[0] = k->v[0]; f[1] = k->v[1]; f[2] = k->v[2]; }
// diagnostic: offsets in the mover object whose vec3 equals the desired step / dt (the velocity), counted per hold
std::atomic<unsigned> gmVelHits[512]{}; std::atomic<unsigned> gmVelSamples{0}; std::int64_t gmLastQpcDiag{};
std::uintptr_t gmDetour(std::uintptr_t obj, std::uintptr_t rdx, std::uintptr_t r8, std::uintptr_t r9) {
  gmCalls.fetch_add(1, std::memory_order_relaxed);
  auto heroObj = gmHero.load(std::memory_order_relaxed);
  if (heroObj && obj != heroObj) return gmOrig(obj, rdx, r8, r9);   // other characters: pass through without reads
  if (obj && !killed.load(std::memory_order_relaxed)) {
    float A[3], B[3], T[3]; auto tr = gfTransform.load(std::memory_order_relaxed);
    if (tr && msm2::readMemory(obj + 0x110, A, 12) && msm2::readMemory(obj + 0x11C, B, 12) && msm2::readMemory(tr + 0x30, T, 12)) {
      float dx = A[0] - T[0], dy = A[1] - T[1], dz = A[2] - T[2];
      if (!gmHero.load() && dx * dx + dz * dz < 0.25f && std::fabs(dy) < 2.f) { gmHero.store(obj); msm2::writeLog("WS_MOVER_HERO obj=0x%llx current_minus_transform=%.3f,%.3f,%.3f", (unsigned long long)obj, dx, dy, dz); }
      if (obj == gmHero.load() && (dx * dx + dz * dz > 4.f || std::fabs(dy) > 4.f)) { gmHero.store(0); msm2::writeLog("WS_MOVER_HERO lost obj=0x%llx", (unsigned long long)obj); }
      if (obj == gmHero.load()) {
        auto now = qpcNow(); double dtd = gmLastQpcDiag ? qpcSec(now - gmLastQpcDiag) : 0; gmLastQpcDiag = now;
        if (gfOn.load()) { gmHeroCalls.fetch_add(1, std::memory_order_relaxed); (dtd < 0.004 ? gmIvShort : dtd <= 0.05 ? gmIvFrame : gmIvLong).fetch_add(1, std::memory_order_relaxed); }
        if (gfOn.load() && dtd > 0.004 && dtd < 0.05 && gmVelSamples.load() < 4000) { float v[3] = {float((B[0] - A[0]) / dtd), float((B[1] - A[1]) / dtd), float((B[2] - A[2]) / dtd)};
          float vl = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
          if (vl > 3.f) { float o[512 + 2]; if (msm2::readMemory(obj, o, sizeof o)) { gmVelSamples.fetch_add(1);
              for (unsigned i = 0; i < 512; ++i) { float ex = std::fabs(o[i] - v[0]) + std::fabs(o[i + 1] - v[1]) + std::fabs(o[i + 2] - v[2]); if (ex < 0.1f * vl + 0.1f) gmVelHits[i].fetch_add(1, std::memory_order_relaxed); } } } }
        if (gfOn.load() && ws::drive::wsGravityMover.load(std::memory_order_relaxed)) { gmQpc.store(now); float Bn[3] = {B[0], B[1], B[2]}; gfStep(A, Bn);
          if (Bn[0] != B[0] || Bn[1] != B[1] || Bn[2] != B[2]) { MoverStore ms{obj + 0x11C, Bn}; if (ws_guarded_call(moverStoreCb, &ms)) gmEdits.fetch_add(1, std::memory_order_relaxed); } }
      } else if (dx * dx + dz * dz < 0.25f && std::fabs(dy) < 2.f && obj != gmHero.load()) {
        static unsigned other = 0; if (other++ < 5) msm2::writeLog("WS_MOVER_OTHER_NEAR obj=0x%llx", (unsigned long long)obj); } } }
  return gmOrig(obj, rdx, r8, r9);
}
void gmReport(const char* why) {
  unsigned best[6]{}, bi[6]{}; for (unsigned i = 0; i < 512; ++i) { unsigned c = gmVelHits[i].load(); for (int k = 0; k < 6; ++k) if (c > best[k]) { for (int m = 5; m > k; --m) { best[m] = best[m - 1]; bi[m] = bi[m - 1]; } best[k] = c; bi[k] = i; break; } }
  msm2::writeLog("WS_MOVER_REPORT why=%s hero_calls_in_hold=%llu interval_lt4ms=%llu interval_4_50ms=%llu interval_gt50ms=%llu calls=%llu edits=%llu hero=0x%llx vel_samples=%u top_vel_offsets=0x%x:%u,0x%x:%u,0x%x:%u,0x%x:%u,0x%x:%u,0x%x:%u", why,
    (unsigned long long)gmHeroCalls.exchange(0), (unsigned long long)gmIvShort.exchange(0), (unsigned long long)gmIvFrame.exchange(0), (unsigned long long)gmIvLong.exchange(0), (unsigned long long)gmCalls.load(), (unsigned long long)gmEdits.load(), (unsigned long long)gmHero.load(), gmVelSamples.load(), bi[0] * 4, best[0], bi[1] * 4, best[1], bi[2] * 4, best[2], bi[3] * 4, best[3], bi[4] * 4, best[4], bi[5] * 4, best[5]);
}
// M20d: read-only detour on the state-machine "process pending state request" routine 0x36825E0 (the only direct caller of
// the transition helper 0x367E5B0 that starts WR Init/Entry; analysis/M20C_WR_TRANSITION_20261126.md). The original always
// runs unchanged with all argument registers; afterwards, if a WR Init hook event was recorded on this thread during the
// call, the machine's fields are logged once per event (<= 60). No game write, no return-value change.
constexpr std::uintptr_t kWrRequestRva = 0x36825E0;
constexpr char kWrRequestSha[] = "5597730185c403a601f72a3aa2a9b8f50132054c0b41f6ac78c43905d4a47ec4";
using WrRequestFn = std::uint64_t (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t);
WrRequestFn wrRequestOrig = nullptr; std::uintptr_t wrRequestImage = 0, wrRequestImageSize = 0; std::atomic<unsigned> wrRequestLogs{0};
std::uint64_t wrRequestRva(std::uintptr_t p) { return p >= wrRequestImage && p - wrRequestImage < wrRequestImageSize ? p - wrRequestImage : 0; }
// M20e: veto of the vanilla WR start while the hero stands on a face in the hold (phase B). Evidence (log 20261126-133537,
// analysis/M20C_WR_TRANSITION_20261126.md): every WR start on the face came from the hero traversal machine (vtable RVA
// 0x85EA4A8) requesting the state descriptor RVA 0xB467FD0, with no callback at [machine+0xE30]. Static: 0x36825E0 calls
// [machine+0xE30](owner, current, requested, context, allow) when non-null and, on the path that reaches the transition at
// 0x36827AC, skips the transition when the result is 0 (0x368279A: test r14b; je 0x3682AA3). The veto callback is placed
// in [machine+0xE30] only for the duration of one original call, only when that slot is empty, and restored right after;
// it returns the game's own `allow` for every other request.
constexpr std::uintptr_t kHeroMachineVtRva = 0x85EA4A8, kWrStateRva = 0xB467FD0;
std::atomic<unsigned> wrVetoes{0}, wrVetoLogs{0}, wrVetoIgnored{0}, wrVetoesHold{0}; thread_local bool wrVetoFired = false;
// M20f: the WR request context (4th callback argument) is captured for the first requests so the wall contact data the
// game used can be identified offline (needed for a no-hop ground -> wall entry). Read-only copy of 0x140 bytes.
thread_local bool wrCtxCaptured = false; thread_local std::uintptr_t wrCtxPtr = 0, wrCtxOwner = 0; thread_local unsigned char wrCtxBytes[0x140];
void wrCaptureContext(std::uintptr_t owner, std::uintptr_t context) {
  wrCtxCaptured = context && msm2::readMemory(context, wrCtxBytes, sizeof wrCtxBytes); wrCtxPtr = context; wrCtxOwner = owner;
}
// M21h (log 20261126-180817): on a face the game leaves its ground state 0xB44E0B0 for 0xB45E2B0 (ledge take-off; then
// 0xB45D6B0 air) at a face edge, before the walk-off detector (OBSERVED-CORRELATION, also seen on vanilla ground).
// With LB held that request is refused and the wrap starts at once from the last pinned position at the edge.
constexpr std::uintptr_t kLedgeStateRva = 0xB45E2B0;
// M21at (log 20261208-093159 00:36:18.38-18.71, also 091949 00:22:06.57): after a pivot wrap onto a side face the game
// kept requesting its fall 0xB44E0B0 from ~0.5 s after the pivot end while the hero walked pinned on the new face
// (HYPOTHESIS: its ground contact still belongs to the old face); once allowed it played a 46 ms fall and a 0.87 s
// landing move 0xB44FD00. After a pivot end the fall request is refused while the face hold is pinned (not in
// the air, not walking off, no stop hop), with or without LB; a real walk-off unpins first and is not affected.
// M21au (log 20261208-094930 00:53:27-30): after a ground wrap the game asked for its fall for the whole 3 s walk and
// fell when the window ran out (then hung in its fall pose on the wall). The refusal now lasts until the game reaches
// its face idle 0xB4595E0 (seen to end the requests in the same log at 00:51:50), the hold ends, or 20 s.
// M21hm (run 20261211-192603 10:32:42.84-43.99, VERIFIED-RUNTIME): LB sprint, inner corner onto a 2 m wide face. 0.18 s after the
// new hold the game asked for its auto jump at the next edge (0.8 m past it); M21hg-r1 refused that request without starting the
// wrap and the re-pin window refused the fall 0.08 s later, so the hero ran 2.2 m out into the air, the wrap found no wall and WS was cancelled.
// Pinned, LB held, no transfer waiting and no ground within 1.5 m (flag 2) is a real edge: both refusals let it through to the wrap.
bool pinnedEdgeNow() {
  if (!wrapWanted() || !gfOn.load() || !gfPinnedNow.load() || gfFaceAirNow.load() || geTransfer.load() || gbAddr <= 0x5F4) return false;
  float gh = -1.f; std::uint8_t gfl = 0xFF; msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &gfl, 1);
  return gfl == 2 && (!std::isfinite(gh) || gh >= 1.5f);
}
bool wrapSettleRefuse(std::uintptr_t requested) {
  if (!requested || requested - wrRequestImage != 0xB44E0B0 || !ws::drive::wsWrapPivot.load(std::memory_order_relaxed) || killed.load()) return false;
  const std::uint64_t ms = GetTickCount64(), until = geSettleUntilMs.load();
  // M21cx (log 20261209-094210 00:44:44.41-44.71, 00:44:30.5): during each re-pin transfer blend the game swapped fall /
  // landing move 3-5 times (face_state=other); the wrap settle window only opens at an edge-wrap pivot end. A re-pin opens
  // a 600 ms window of its own in which the fall request is refused.
  if (const std::uint64_t rbu = gfRepinBlendUntilMs.load(); ms < rbu && !pinnedEdgeNow()) { static std::atomic<std::uint64_t> rbLogged{0}; static std::atomic<unsigned> rbLogs{0};
    if (rbLogged.exchange(rbu) != rbu && rbLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_REPIN event=blend_fall_refused left_ms=%llu", (unsigned long long)(rbu - ms));
    return true; }
  if (ms >= until) return false;
  if (!gfOn.load() || !gfPinnedNow.load() || gfFaceAirNow.load() || gfWalkoffActive.load() || stopHopRun.load()) return false;
  // M21dq (owner video Corner.mp4 19.2-20.4 s, log 20261209-173246 08:35:03.7-04.5, VERIFIED-RUNTIME): sprinting on after
  // a wrap the hero never idled, so this window stayed open; at the next real edge the game's ground was gone
  // (ground_h 9999999, flag 2) but its fall requests were refused here, the hero ran 8.1 m off the edge on the held plane
  // and the wrap came 0.8 s late with no wall there (cancel like B, fall to the street). With the game's ground gone
  // (flag 2, > 0.75 m) the window ends and the request goes on to the edge wrap / walk-off.
  if (gbAddr > 0x5F4) { float gh = -1.f; std::uint8_t gfl = 0xFF; msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &gfl, 1);
    if (gfl == 2 && (!std::isfinite(gh) || gh > 0.75f) && geSettleUntilMs.exchange(0)) {
      msm2::writeLog("WS_FACE_EDGE_WRAP event=settle_end reason=no_ground ground_h=%.3f refusals=%u lb=%u", gh, geSettleRefusals.load(), unsigned(wgiLbDown.load()));
      return false; } }
  unsigned n = geSettleRefusals.fetch_add(1);
  if (n == 0 || n % 30 == 0) msm2::writeLog("WS_FACE_EDGE_WRAP event=settle_hold_refused n=%u left_ms=%llu lb=%u", n + 1, (unsigned long long)(until - ms), unsigned(wgiLbDown.load()));
  return true;
}
// M21hi (run 20261211-185855 10:00:26.720-32.3, VERIFIED-RUNTIME): an LB ground wrap off a thin lip that sticks out of the building (hero
// x -103.2, the wall corner at x -103.6, z 275.0) had nothing under the new face (ground_h 4.6 -> 9.2, flag 2). The fall requests were
// refused for 1.5 s as after a good wrap, the hero ran 5 m down an empty plane, flipped to an underside that is not there and was
// thrown 18 m. A ground wrap with no wall within 1.5 m lets the game fall: the walk-off detector turns it into the face fall
// (lands on a wall further in; M21gx ends it after 3 s without ground).
std::atomic<std::uint64_t> geGroundWrapMs{0};
bool groundWrapNoWall() {
  const std::uint64_t g = geGroundWrapMs.load(); if (!g || g != geLedgeWrapMs.load() || !gfOn.load() || !gfPinnedNow.load() || gbAddr <= 0x5F4) return false;
  float gh = -1.f; std::uint8_t gfl = 0xFF; msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &gfl, 1);
  if (!(gfl == 2 && (!std::isfinite(gh) || gh > 1.5f))) return false;
  static std::atomic<std::uint64_t> seen{0}; static std::atomic<unsigned> logs{0};
  if (seen.exchange(g) != g && logs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=ground_wrap_no_wall ground_h=%.3f since_ms=%llu action=face_fall", gh, (unsigned long long)(GetTickCount64() - g));
  return true;
}
// M21nq (six slope-top wraps in the logs of 2026-12-15/17, VERIFIED-RUNTIME): the normals seen past the top edge of a 20 deg slope were
// taken as the next face without a distance check. After the turn the wall was 0.34-0.79 m away in the four good cases, 1.52 m and
// 5.36 m in the two failed ones (no wall, way back, no wall again, log 20261217-120254 03:05:48.034-.572 UTC). Two game rays now look
// first: a wall ray 0.7 m above the edge (0.3 m out to 1.3 m in) and a top ray 0.6 m behind the edge (1.0 m above to 0.8 m below).
// 1 = wall close, 2 = flat top, 0 = neither, -1 = rays still out.
int slopeTopCheck(const float* e, const float* m, std::uint64_t ms) {
  static ws::rays::Ray r[2]; static float se[3]{}, sn[3]{}, dist[2]{-1.f, -1.f}; static std::uint64_t t0 = 0; static int verdict = -1; static bool hit[2]{};
  if (!rayQ.enabled()) return 1;
  if (!(t0 && ms - t0 < 600 && std::hypot(e[0] - se[0], e[1] - se[1], e[2] - se[2]) < 1.f && m[0] * sn[0] + m[1] * sn[1] + m[2] * sn[2] > 0.985f)) {
    for (int i = 0; i < 3; ++i) { se[i] = e[i]; sn[i] = m[i]; } t0 = ms; verdict = -1; bool sent = true;
    for (int k = 0; k < 2; ++k) { r[k].pending = false; hit[k] = false; dist[k] = -1.f; }
    const float wf[3] = {e[0] + 0.3f * m[0], e[1] + 0.7f, e[2] + 0.3f * m[2]}, wt[3] = {e[0] - 1.3f * m[0], e[1] + 0.7f, e[2] - 1.3f * m[2]};
    const float tf[3] = {e[0] - 0.6f * m[0], e[1] + 1.0f, e[2] - 0.6f * m[2]}, tt[3] = {e[0] - 0.6f * m[0], e[1] - 0.8f, e[2] - 0.6f * m[2]};
    sent = rayQ.submit(r[0], wf, wt, 47); sent = rayQ.submit(r[1], tf, tt, 48) && sent;
    if (!sent) { verdict = 1; return 1; }   // no rays: as before
    return -1; }
  if (verdict >= 0) return verdict;
  for (int k = 0; k < 2; ++k) { if (!r[k].pending) continue; ws::rays::Hit h; const int c = rayQ.collect(r[k], h); if (c != 1) continue;
    dist[k] = h.distance; hit[k] = k ? h.n[1] > 0.7f : h.n[0] * m[0] + h.n[1] * m[1] + h.n[2] * m[2] > 0.94f; }
  if (!hit[0] && (r[0].pending || r[1].pending) && ms - t0 < 120) return -1;
  verdict = hit[0] ? 1 : hit[1] ? 2 : 0;
  static std::atomic<unsigned> stLogs{0};
  if (stLogs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_EDGE_WRAP event=slope_top_check verdict=%s wall_m=%.2f top_m=%.2f wait_ms=%llu e=%.3f,%.3f,%.3f n=%.3f,%.3f,%.3f", verdict == 1 ? "wall" : verdict == 2 ? "top" : "none", dist[0], dist[1], (unsigned long long)(ms - t0), e[0], e[1], e[2], m[0], m[1], m[2]);
  return verdict; }
bool ledgeWrap(std::uintptr_t requested) {
  // M21j (log 20261126-185442): with RT the game asked for its sprint jump 0xB454950 at the edge before the MOD walk-off
  // (09:58:31.851 jump -> 31.937 release); the jump, the air state and the ledge take-off all start the wrap with LB held.
  std::uintptr_t rr = requested - wrRequestImage;
  // M21am (log 20261208-021527 02:17:48.144): walking up to the top edge with the right mouse held, the game's first edge
  // reaction was its fall 0xB44E0B0 (then 1.2 s of fall/landing flicker at the edge); the fall request also starts the wrap.
  bool edgeState = rr == kLedgeStateRva || rr == 0xB454950 || rr == 0xB45D6B0 || rr == 0xB44E0B0;
  if (!edgeState || !(wgiLbDown.load() || (rr == 0xB44E0B0 && wrapAuto())) || !ws::drive::wsEdgeWrap.load(std::memory_order_relaxed) || !ws::drive::wsGroundEntry.load(std::memory_order_relaxed)) return false;
  auto ms = GetTickCount64();
  if (rr == 0xB44E0B0 && groundWrapNoWall()) return false;   // M21hi
  if (ms < geVetoUntilMs.load() && ms - geLedgeWrapMs.load() < 1500) return true;   // wrap already running: keep refusing
  // M21ar (log 20261208-090715 00:09:34.53): 0.5 s after a wrap onto a side face the game requested its fall on that face
  // (hero placed too close / inside the guessed plane) and the fall became a second wrap round to the back. For 1.2 s
  // after a wrap request a fall request is refused (the hero keeps walking) instead of starting another wrap.
  if (rr == 0xB44E0B0 && gfOn.load() && ms - geLedgeWrapMs.load() < 1200) { static std::atomic<unsigned> settleLogs{0};
    if (settleLogs.fetch_add(1) < 40) { msm2::writeLog("WS_FACE_EDGE_WRAP event=settle_refused since_ms=%llu", (unsigned long long)(ms - geLedgeWrapMs.load())); }
    return true; }
  // M21aq (owner 2026-12-08 R2): the LB wrap also starts on the vanilla ground: walking off a roof edge (ledge take-off or
  // fall request) with LB held turns the gravity onto the wall below, pivoting round the edge from the feet (standoff 0 ->
  // 0.4). The wall normal is the last horizontal walk direction (no game raycast: HYPOTHESIS that the wall is square to it).
  if (!gfOn.load() && !gbHoldA.load() && geArmedNow.load() && ws::drive::wsWrapGround.load(std::memory_order_relaxed) && (rr == kLedgeStateRva || rr == 0xB44E0B0)) {
    double age = qpcSec(qpcNow()) - geGroundWalk.t.load();
    if (age > 0.5) { if (geGroundWrapLogs.fetch_add(1) < 20) msm2::writeLog("WS_FACE_EDGE_WRAP event=ground_skipped reason=no_recent_walk age_s=%.2f state=0x%llx", age, (unsigned long long)rr); return false; }
    float g[3] = {geGroundWalk.d[0].load(), 0.f, geGroundWalk.d[1].load()}, q[3] = {geGroundWalk.p[0].load(), geGroundWalk.p[1].load(), geGroundWalk.p[2].load()};
    for (int i = 0; i < 3; ++i) { geP[i].store(q[i]); geN[i].store(g[i]); }
    if (ws::drive::wsWrapPivot.load(std::memory_order_relaxed) && !gePivot.on.load()) {
      float el = std::hypot(g[2], g[0]);   // e = world up x g = (g.z, 0, -g.x)
      if (el > 0.3f) { gePivot.e[0] = g[2] / el; gePivot.e[1] = 0.f; gePivot.e[2] = -g[0] / el;
        for (int i = 0; i < 3; ++i) { gePivot.k[i] = q[i]; gePivot.from[i] = i == 1 ? 1.f : 0.f; gePivot.to[i] = g[i]; geP[i].store(q[i] + 0.4f * g[i]); }
        gePivot.so0 = 0.f; gePivot.so = 0.4f; gePivot.back = 0.f; gePivot.lift = 0.f; gePivot.v = 0.f; gePivot.qpc0.store(0); gePivot.edits.store(0); gePivot.on.store(true, std::memory_order_release); } }
    geWrapHold.store(true); geLedgeWrapMs.store(ms); geGroundWrapMs.store(ms); geVetoUntilMs.store(ms + 1500); geReqSeq.fetch_add(1);
    if (geGroundWrapLogs.fetch_add(1) < 20) msm2::writeLog("WS_FACE_EDGE_WRAP event=ground_request state=0x%llx p=%.3f,%.3f,%.3f n=%.3f,0,%.3f walk_age_s=%.2f pivot=%u",
      (unsigned long long)rr, q[0], q[1], q[2], g[0], g[2], age, unsigned(gePivot.on.load()));
    return true;
  }
  if (!gfEdgeValid.load() || !gfOn.load()) return false;
  // M21di (runtime 20261209-150816 06:10:21.548, VERIFIED-RUNTIME, reproduced in 20261209-150421 06:06:35.8): walking with
  // LB across the post face n 0,0,1, 0.5 s after the transfer onto it, the game asked for its fall while its ground was
  // 0.145 m away with the grounded flag 0 (M21da near-ground case). The wrap took that request as the edge, turned the
  // gravity to the guessed n 1,0,0, found no wall there (h 2.37, M21cn) and WS was cancelled (5 m+ world fall). A fall
  // request with the game ground near (flag != 2 or ground_h < 0.75) no longer starts the face wrap.
  if (rr == 0xB44E0B0 && gbAddr > 0x5F4) { float gh = -1.f; std::uint8_t gfl = 0xFF;
    msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &gfl, 1);
    // M21gw (same run, 06:30:36.181-36.614): the wall the hero stands on was right under him (0.59-0.8 m, in-plane distance
    // of the probe hit < 0.2 m): that is no corner. The fall is refused and the hero glides back onto the wall (once / 1.5 s).
    { static std::uint64_t wuMs = 0; static std::atomic<unsigned> wuLogs{0}; float pn[3], side = 9.f;
      if (gfl == 2 && gh >= 0.3f && gh < 1.5f && std::fabs(gfN0[1].load()) < 0.3f && !gfFaceAirNow.load() && !geTransfer.load() && probeFace(pn, &side) && side < 0.4f &&
          pn[0] * gfN0[0].load() + pn[1] * gfN0[1].load() + pn[2] * gfN0[2].load() > 0.985f) {
        if (ggQpc.load()) return true;
        float hp[3]{}; const float gn[3] = {gfN0[0].load(), gfN0[1].load(), gfN0[2].load()}; const auto htr = gfTransform.load();
        if (ms - wuMs > 1500 && htr && msm2::readMemory(htr + 0x30, hp, 12)) { wuMs = ms; glideStart(hp, gn, gh);
          if (wuLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=ledge_skipped reason=wall_under_feet ground_h=%.3f side=%.3f", gh, side);
          return true; } } }
    if (gfl != 0xFF && (gfl != 2 || (std::isfinite(gh) && gh >= 0.f && gh < 0.75f))) { static std::atomic<unsigned> ngLogs{0}; static std::uint64_t ngLogMs = 0;
      if (ms - ngLogMs > 500 && ngLogs.fetch_add(1) < 40) { ngLogMs = ms; msm2::writeLog("WS_FACE_EDGE_WRAP event=ledge_skipped reason=ground_near ground_h=%.3f flag=%u", gh, unsigned(gfl)); }
      // M21dr (owner video Corner.mp4 1.6-3.6 s / 9.6-12.4 s, log 20261209-173246 08:34:43.900-44.345, VERIFIED-RUNTIME):
      // walking round a building corner with LB the game asked for its fall while its ground was still 0.07 m away (flag 1);
      // the skip let the fall play (fall pose, contact abort, landing move) and the wrap came 0.45 s later at the next
      // request. With LB held the fall request is now refused for up to 400 ms while the ground is near, so the hero stays
      // pinned until the game's ground is gone and the wrap starts at once; after 400 ms the fall is allowed as before.
      static std::uint64_t nearSince = 0, nearLast = 0; static std::atomic<unsigned> nhLogs{0};
      if (ms - nearLast > 200) { nearSince = ms; }
      nearLast = ms;
      // M21nk (24 cases in the logs of 2026-12-17, owner log 03:05:42.786 and 03:05:45.271 UTC, VERIFIED-RUNTIME): running over a
      // small step the game asked for its fall and kept asking; 22 of 24 falls came exactly when the 400 ms ended although the
      // ground was back at 0.00 m with flag 0: a stumble (fall, then 0.4-0.9 s of landing). While the hero is pinned in the
      // run, idle or running landing with the ground under him the fall is refused without a limit (as M21ew on undersides),
      // and a later step gets its own 400 ms.
      { const std::uintptr_t gs = gHeroClassStateRva.load();
        if (gfl == 0 && std::isfinite(gh) && std::fabs(gh) < 0.2f && gfPinnedNow.load() && !gfFaceAirNow.load() && !gfWalkoffActive.load() && (gs == 0xB4519A0 || gs == 0xB4595E0 || gs == 0xB44FD00)) {
          static std::uint64_t grLast = 0, grFrom = 0; static std::atomic<unsigned> grLogs{0}; if (ms - grLast > 300) { grFrom = ms; } grLast = ms; nearSince = ms;
          if ((ms == grFrom || (ms - grFrom) / 500 != (ms - grFrom + 15) / 500) && grLogs.fetch_add(1) < 80) msm2::writeLog("WS_FACE_EDGE_WRAP event=grounded_fall_refused ground_h=%.3f state=0x%llx for_ms=%llu", gh, (unsigned long long)gs, (unsigned long long)(ms - grFrom));
          return true; } }
      if (wrapWanted() && ms - nearSince < 400) {
        if (ms == nearSince && nhLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=near_fall_held ground_h=%.3f flag=%u max_ms=400", gh, unsigned(gfl));
        return true; }
      return false; } }
  float d[3] = {gfEdgeDir[0].load(), gfEdgeDir[1].load(), gfEdgeDir[2].load()}; const char* why = nullptr;
  // M21dw (run 20261209-183656 09:39:11.515, VERIFIED-RUNTIME): LB sprint across the post chamfer moved the hero
  // diagonally down (game steps up -0.13 / side -0.07 per frame, dir.y about -0.88) over a vertical side corner; the
  // `downward` rule skipped the wrap, the fall played 0.45 s and the wrap came at the next request. With LB held and a
  // horizontal share >= 0.4 the side edge is taken (horizontal part of the travel); M21cn still checks the wall after it.
  const float hs = std::hypot(d[0], d[2]);
  // M21gh (run 20261211-090303 00:09:17.798-19.242, VERIFIED-RUNTIME): at the cornice wall top (n -0.707,0,0.707) the travel
  // had dir.y 0.689 (top rule: > 0.7), so the side square guess -0.707,0,-0.707 was taken although the probe held no side
  // face; the hero fell 2 m in the blend, a landing re-pin found no wall (h 3.569) and WS was cancelled (street fall). On a
  // vertical face, travel rising > 0.5 with no side group (>= 3, horizontal, > 15 deg from the old face, along the travel)
  // in the probe is now a top edge.
  if (d[1] > 0.5f && d[1] <= 0.7f && hs > 0.2f && std::fabs(gfEdgeN[1].load()) < 0.3f && gbAddr > 0x5F4) { float pb[30]; bool side = true;
    const float no0[3] = {gfEdgeN[0].load(), gfEdgeN[1].load(), gfEdgeN[2].load()};
    // M21gl (run 20261211-134917 05:00:06.942, new location, VERIFIED-RUNTIME): at a building's vertical corner (n 1,0,0,
    // travel dir.y 0.599) the probe held only zeros (point 0,0,0, no normals): "no side group" was read as a top edge, the
    // world-up try found no top, the way back no wall, and WS was cancelled. Only a probe with >= 3 unit normals counts.
    int unitN = 0; bool pbOk = msm2::readMemory(gbAddr - 0x5F4 + 0x1C0, pb, sizeof pb);
    if (pbOk) for (int k = 0; k < 9; ++k) { const float* m = pb + 3 + 3 * k; const float ml = std::hypot(m[0], m[1], m[2]); if (ml > 0.98f && ml < 1.02f) ++unitN; }
    if (pbOk && unitN < 3) { static std::atomic<unsigned> peLogs{0}; if (peLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=top_from_side_skipped reason=probe_empty unit_normals=%d dir=%.3f,%.3f,%.3f", unitN, d[0], d[1], d[2]); }
    if (pbOk && unitN >= 3) { side = false;
      for (int k = 0; k < 9 && !side; ++k) { const float* m = pb + 3 + 3 * k; const float ml = std::hypot(m[0], m[1], m[2]);
        if (!(ml > 0.98f && ml < 1.02f) || std::fabs(m[1]) >= 0.3f) continue;
        if (m[0] * no0[0] + m[1] * no0[1] + m[2] * no0[2] > 0.966f || (m[0] * d[0] + m[2] * d[2]) / hs <= 0.3f) continue;
        int c = 0; for (int j = 0; j < 9; ++j) { const float* o = pb + 3 + 3 * j; if (m[0] * o[0] + m[1] * o[1] + m[2] * o[2] >= 0.996f) ++c; }
        if (c >= 3) side = true; } }
    if (!side) { static std::atomic<unsigned> tfLogs{0}; if (tfLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=top_from_side dir=%.3f,%.3f,%.3f", d[0], d[1], d[2]);
      d[0] = 0.f; d[1] = 1.f; d[2] = 0.f; } }
  if (d[1] < -0.7f && wgiLbDown.load() && hs >= 0.4f && ms - geDsBackMs.load() > 3000) { static std::atomic<unsigned> ddLogs{0};
    for (int i = 0; i < 3; ++i) { geDsN[i].store(gfEdgeN[i].load()); geDsP[i].store(gfEdgeP[i].load()); } geDsMs.store(ms);
    if (ddLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=downward_side dir=%.3f,%.3f,%.3f horizontal=%.3f", d[0], d[1], d[2], hs);
    d[1] = 0.f; d[0] /= hs; d[2] /= hs; }
  // M21ed (bottom-edge open item, run 20261209-230458 14:07:10.658, VERIFIED-RUNTIME): walking straight down the post
  // face n 0,0,1 the face ends at y ~8 over the 4 m deep underside of the panel (the base face sits at z 115.3), and the
  // walk-off fell along the face gravity. With LB held, straight-down travel now wraps onto the underside (n 0,-1,0,
  // the top-edge rule mirrored); M21cn checks the surface after it and M21dx/M21dy take the way back / face fall.
  else if (d[1] < -0.7f && wgiLbDown.load() && ms - geDsBackMs.load() > 3000) { static std::atomic<unsigned> duLogs{0};
    for (int i = 0; i < 3; ++i) { geDsN[i].store(gfEdgeN[i].load()); geDsP[i].store(gfEdgeP[i].load()); } geDsMs.store(ms);
    if (duLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=downward_under dir=%.3f,%.3f,%.3f", d[0], d[1], d[2]);
    d[0] = 0; d[1] = -1; d[2] = 0; }
  // M21fw (run 20261211-045135 20:00:20.157, VERIFIED-RUNTIME): an LB walk up the cornice bevel (n -0.629,-0.456,0.629, an
  // overhang) reached its top edge; the up-travel rule turned the gravity to world up in the air at y 11.6 and the hero fell
  // 7 m. The real next face was the cornice wall -0.707,0,0.707 (an earlier run re-pinned onto it there). The world-up guess
  // is kept for (near-)vertical faces only; from a non-vertical face the probe X+0x1C0 must show >= 3 matching normals that
  // differ from the old face (> 15 deg) and point along the travel (dot > 0.3), otherwise no wrap is started.
  else if (d[1] > 0.7f && std::fabs(gfEdgeN[1].load()) >= 0.3f) { float pb[30]; int best = -1, bestC = 0;
    const float no0[3] = {gfEdgeN[0].load(), gfEdgeN[1].load(), gfEdgeN[2].load()};
    if (gbAddr > 0x5F4 && msm2::readMemory(gbAddr - 0x5F4 + 0x1C0, pb, sizeof pb))
      for (int k = 0; k < 9; ++k) { const float* m = pb + 3 + 3 * k; const float ml = std::hypot(m[0], m[1], m[2]);
        if (!(ml > 0.98f && ml < 1.02f)) continue;
        if (m[0] * no0[0] + m[1] * no0[1] + m[2] * no0[2] > 0.966f || m[0] * d[0] + m[1] * d[1] + m[2] * d[2] <= 0.3f) continue;
        int c = 0; for (int j = 0; j < 9; ++j) { const float* o = pb + 3 + 3 * j; if (m[0] * o[0] + m[1] * o[1] + m[2] * o[2] >= 0.996f) ++c; }
        if (c > bestC) { bestC = c; best = k; } }
    static std::atomic<unsigned> tnLogs{0}; int stv = 1;   // M21nq
    if (best >= 0 && bestC >= 3) { const float* m = pb + 3 + 3 * best; const float e[3] = {gfEdgeP[0].load(), gfEdgeP[1].load(), gfEdgeP[2].load()};
      if (std::fabs(m[1]) < 0.3f) { stv = slopeTopCheck(e, m, ms); if (stv < 0) return true; } }
    if (stv == 2) { d[0] = 0.f; d[1] = 1.f; d[2] = 0.f; }
    else if (stv == 0) why = "slope_top_no_wall";
    else if (best >= 0 && bestC >= 3) { const float* m = pb + 3 + 3 * best; const float ml = std::hypot(m[0], m[1], m[2]);
      if (tnLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=top_nonvertical_probe n=%.3f,%.3f,%.3f count=%d old=%.3f,%.3f,%.3f", m[0] / ml, m[1] / ml, m[2] / ml, bestC, no0[0], no0[1], no0[2]);
      for (int i = 0; i < 3; ++i) d[i] = m[i] / ml; }
    else why = "top_nonvertical_no_probe"; }
  else if (d[1] > 0.7f && GetTickCount64() - geNoTopMs.load() < 3000 && std::hypot(gfEdgeP[0].load() - geNoTopP[0].load(), gfEdgeP[1].load() - geNoTopP[1].load(), gfEdgeP[2].load() - geNoTopP[2].load()) < 4.f) {
    static std::atomic<unsigned> ntLogs{0}; static std::uint64_t ntMs = 0;
    if (ms - ntMs > 500 && ntLogs.fetch_add(1) < 40) { ntMs = ms; msm2::writeLog("WS_FACE_EDGE_WRAP event=top_hold reason=no_top_recent p=%.3f,%.3f,%.3f", gfEdgeP[0].load(), gfEdgeP[1].load(), gfEdgeP[2].load()); }
    return true; }
  else if (d[1] > 0.7f) { d[0] = 0; d[1] = 1; d[2] = 0;
    // M21fx (diagnostic, run 20261211-051225 20:21:08.232, VERIFIED-RUNTIME): a top wrap from the cornice wall -0.707,0,0.707
    // at y 14.2 had no top (game ground 13.4 m below after the turn) and the hero fell to the street. Log the probe groups
    // at every top wrap to tell a real top (billboard roof, run 20261211-025612) from no top.
    { float pb[30]; static std::atomic<unsigned> tgLogs{0};
      if (gbAddr > 0x5F4 && msm2::readMemory(gbAddr - 0x5F4 + 0x1C0, pb, sizeof pb)) { const bool tgLog = tgLogs.fetch_add(1) < 40; char buf[400]; int at = 0;
        for (int k = 0; k < 9 && at < 340; ++k) { const float* m = pb + 3 + 3 * k; int c = 0; bool dup = false;
          for (int j = 0; j < 9; ++j) { const float* o = pb + 3 + 3 * j; if (m[0] * o[0] + m[1] * o[1] + m[2] * o[2] >= 0.996f) { ++c; if (j < k) dup = true; } }
          if (!dup) at += std::snprintf(buf + at, sizeof buf - at, "%s%.3f,%.3f,%.3f:%d", at ? ";" : "", m[0], m[1], m[2], c); }
        if (tgLog) msm2::writeLog("WS_FACE_EDGE_WRAP event=top_probe point=%.3f,%.3f,%.3f edge_p=%.3f,%.3f,%.3f groups=%s", pb[0], pb[1], pb[2], gfEdgeP[0].load(), gfEdgeP[1].load(), gfEdgeP[2].load(), buf);
        // M21ga: keep a face parallel to the old one 0.3-4 m behind the edge (>= 5 of 9 probe normals) for the no-top case.
        { const float on[3] = {gfEdgeN[0].load(), gfEdgeN[1].load(), gfEdgeN[2].load()}; int par = 0;
          for (int k = 0; k < 9; ++k) { const float* m = pb + 3 + 3 * k; if (m[0] * on[0] + m[1] * on[1] + m[2] * on[2] >= 0.996f) ++par; }
          const float back = (gfEdgeP[0].load() - pb[0]) * on[0] + (gfEdgeP[1].load() - pb[1]) * on[1] + (gfEdgeP[2].load() - pb[2]) * on[2];
          if (par >= 5 && std::isfinite(back) && back > 0.3f && back < 4.f) { for (int i = 0; i < 3; ++i) { geSetBackP[i].store(pb[i]); geSetBackN[i].store(on[i]); } geSetBackMs.store(GetTickCount64()); }
          else geSetBackMs.store(0);
          // M21gb (run 20261211-070356 22:09:42.115, VERIFIED-RUNTIME): moving up-left (dir 0.712 up) past the left corner of a
          // face, the edge was taken as a top although the probe held 9x the side face -0.985,0,0.174; world up found no top
          // and the way back dropped the hero 4.5 m. A side group as in M21fn (>= 3, not within 15 deg of the old face,
          // horizontal, along the horizontal travel > 0.3) now makes it a side wrap onto that face.
          const float tdx = gfEdgeDir[0].load(), tdz = gfEdgeDir[2].load(), tdl = std::hypot(tdx, tdz); int sb = -1, sc = 0;
          if (tdl > 0.2f) for (int k = 0; k < 9; ++k) { const float* m = pb + 3 + 3 * k; const float ml = std::hypot(m[0], m[1], m[2]);
            if (!(ml > 0.98f && ml < 1.02f) || std::fabs(m[1]) >= 0.3f) continue;
            if (m[0] * on[0] + m[1] * on[1] + m[2] * on[2] > 0.966f || (m[0] * tdx + m[2] * tdz) / tdl <= 0.3f) continue;
            int c = 0; for (int j = 0; j < 9; ++j) { const float* o = pb + 3 + 3 * j; if (m[0] * o[0] + m[1] * o[1] + m[2] * o[2] >= 0.996f) ++c; }
            if (c > sc) { sc = c; sb = k; } }
          // M21gb-r1 (run 20261211-072112 22:26:40.321-.762, VERIFIED-RUNTIME): the side face -0.985,0,0.174 the probe saw lay
          // 3.2 m from the corner (the ray hit it far past the edge); after the side wrap there was no wall (h 3.716) and the
          // hold was cancelled like B. The side face must lie within 1 m of the edge point.
          float sdist = 1e9f; if (sb >= 0) { const float* m = pb + 3 + 3 * sb; sdist = std::fabs((gfEdgeP[0].load() - pb[0]) * m[0] + (gfEdgeP[1].load() - pb[1]) * m[1] + (gfEdgeP[2].load() - pb[2]) * m[2]); }
          // M21gd (run 20261211-075526 23:01:31.455-33.9, VERIFIED-RUNTIME): at the left corner of the set-back chamfer face
          // (side face 2.5 m away, a gap) the world-up try found no top, the way back put the hero on the old plane past the
          // face's end, the held A walked him further into the air, a second no-top way back found no wall and WS was
          // cancelled (street fall). An outside corner with only a far side face in the probe is now held at the edge
          // (no world-up try), like the no-LB edges.
          // M21ht (run 20261211-212624 12:43:51.239-.846, VERIFIED-RUNTIME): an LB walk up-left on the chamfer -0.707,0,0.707 reached an
          // inner corner (probe 5x the chamfer, 4x 0.174,0,0.985, which faces the walker); the edge was taken as a top, the hero turned
          // 90 deg, found no top and turned back 0.33 s later. A side group (>= 3) against the horizontal travel (< -0.3) next to >= 3 of
          // the old face is now held at the edge like M21gd. Straight up (horizontal travel <= 0.2) still tries the top.
          if (sb < 0 && par >= 3 && tdl > 0.2f) { int oc = 0; const float* om = nullptr;
            for (int k = 0; k < 9; ++k) { const float* m = pb + 3 + 3 * k; const float ml = std::hypot(m[0], m[1], m[2]);
              if (!(ml > 0.98f && ml < 1.02f) || std::fabs(m[1]) >= 0.3f || m[0] * on[0] + m[1] * on[1] + m[2] * on[2] > 0.966f || (m[0] * tdx + m[2] * tdz) / tdl >= -0.3f) continue;
              int c = 0; for (int j = 0; j < 9; ++j) { const float* o = pb + 3 + 3 * j; if (m[0] * o[0] + m[1] * o[1] + m[2] * o[2] >= 0.996f) ++c; }
              if (c > oc) { oc = c; om = m; } }
            if (oc >= 3) { static std::atomic<unsigned> opLogs{0}; static std::uint64_t opMs = 0;
              if (ms - opMs > 500 && opLogs.fetch_add(1) < 40) { opMs = ms; msm2::writeLog("WS_FACE_EDGE_WRAP event=top_opposed_side n=%.3f,%.3f,%.3f count=%d action=hold_edge", om[0], om[1], om[2], oc); }
              for (int i = 0; i < 3; ++i) { geSideFarP[i].store(gfEdgeP[i].load()); } geSideFarMs.store(GetTickCount64()); geSetBackMs.store(0); return true; } }
          if (sb >= 0 && sc >= 3 && !(sdist < 1.f)) { static std::atomic<unsigned> sfLogs{0}; static std::uint64_t sfMs = 0;
            if (ms - sfMs > 500 && sfLogs.fetch_add(1) < 40) { sfMs = ms; msm2::writeLog("WS_FACE_EDGE_WRAP event=top_side_far dist=%.3f count=%d action=hold_edge", sdist, sc); }
            for (int i = 0; i < 3; ++i) { geSideFarP[i].store(gfEdgeP[i].load()); } geSideFarMs.store(GetTickCount64());   // M21gr
            geSetBackMs.store(0); return true; }
          if (sb >= 0 && sc >= 3 && sdist < 1.f) { const float* m = pb + 3 + 3 * sb; const float hl = std::hypot(m[0], m[2]);
            d[0] = m[0] / hl; d[1] = 0.f; d[2] = m[2] / hl; geSetBackMs.store(0);
            static std::atomic<unsigned> tsLogs{0}; if (tsLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=top_side_probe n=%.3f,0,%.3f count=%d", d[0], d[2], sc); } } } } }
  else if (d[1] < -0.7f) why = "downward"; else { d[1] = 0; float h = std::hypot(d[0], d[2]); if (h > 0.3f) { d[0] /= h; d[2] /= h; } else why = "no_direction"; }
  if (why) { if (geLedgeLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=ledge_skipped reason=%s", why); return false; }
  // M21fn (run 20261210-223810 13:42:51.997-53.534, VERIFIED-RUNTIME): an LB walk off the post chamfer -0.707,0,0.707 took
  // the square guess -0.707,0,-0.707 (the travel direction); the real face was -0.985,0,0.174 (35 deg). transfer_no_wall,
  // back_to_face and face_fall followed and the hero dropped 3.6 m before a walk re-pin found the face. For a side edge
  // the probe X+0x1C0 is read first: a group of >= 3 matching side normals that differ from the old face (> 15 deg) and
  // point along the travel (dot > 0.3) is used as the target.
  if (d[1] == 0.f && gbAddr > 0x5F4) { float pb[30]; const float no0[3] = {gfEdgeN[0].load(), gfEdgeN[1].load(), gfEdgeN[2].load()};
    if (msm2::readMemory(gbAddr - 0x5F4 + 0x1C0, pb, sizeof pb)) { int best = -1, bestC = 0;
      for (int k = 0; k < 9; ++k) { const float* m = pb + 3 + 3 * k; const float ml = std::hypot(m[0], m[1], m[2]);
        if (!(ml > 0.98f && ml < 1.02f) || std::fabs(m[1]) >= 0.3f) continue;
        if (m[0] * no0[0] + m[1] * no0[1] + m[2] * no0[2] > 0.966f || m[0] * d[0] + m[2] * d[2] <= 0.3f) continue;
        int c = 0; for (int j = 0; j < 9; ++j) { const float* o = pb + 3 + 3 * j; if (m[0] * o[0] + m[1] * o[1] + m[2] * o[2] >= 0.996f) ++c; }
        if (c > bestC) { bestC = c; best = k; } }
      if (best >= 0 && bestC >= 3) { const float* m = pb + 3 + 3 * best; const float hl = std::hypot(m[0], m[2]);
        static std::atomic<unsigned> ptLogs{0}; if (ptLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=probe_target n=%.3f,%.3f,%.3f count=%d square=%.3f,%.3f,%.3f", m[0] / hl, 0.f, m[2] / hl, bestC, d[0], d[1], d[2]);
        d[0] = m[0] / hl; d[2] = m[2] / hl; } } }
  // M21ig (run 20261212-001443 15:20:50.256, VERIFIED-RUNTIME): an LB walk off the cornice underside at an angle took the travel direction as the new wall (-0.469,0,-0.883);
  // the real one was -0.985,0,0.174, so the hero turned twice (89 + 72 deg) within 0.6 s. The wall is now known before the edge (ray) and used with its place.
  bool known = false; float knownD = 0.f;
  if (d[1] == 0.f) { const std::uint64_t age = GetTickCount64() - rayEdge.ms.load(std::memory_order_acquire); const float no0[3] = {gfEdgeN[0].load(), gfEdgeN[1].load(), gfEdgeN[2].load()}; const float* m = rayEdge.n;
    const float hl = std::hypot(m[0], m[2]), c = hl > 0.f ? (m[0] * d[0] + m[2] * d[2]) / hl : 0.f; float far2 = 0.f; for (int i = 0; i < 3; ++i) { const float x = rayEdge.p[i] - gfEdgeP[i].load(); far2 += x * x; }
    known = rayEdge.ms.load() && age < 350 && std::fabs(m[1]) < 0.3f && c > 0.2f && std::fabs(m[0] * no0[0] + m[1] * no0[1] + m[2] * no0[2]) < 0.35f && far2 < 6.25f;
    if (known) { const float old[3] = {d[0], d[1], d[2]}; d[0] = m[0] / hl; d[2] = m[2] / hl; for (int i = 0; i < 3; ++i) knownD += (gfEdgeP[i].load() - rayEdge.p[i]) * d[i];
      static std::atomic<unsigned> keLogs{0}; if (keLogs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_EDGE_WRAP event=edge_known n=%.3f,0,%.3f guess=%.3f,0,%.3f past_edge=%.3f age_ms=%llu", d[0], d[2], old[0], old[2], knownD, (unsigned long long)age); } }
  // M21la (log 20261215-024234 17:48:02.354-03.560 UTC, VERIFIED-RUNTIME): at street level (y 1.4) a walk along the street
  // front (n 0,0,1) wrapped round a doorway jamb (n -1,0,0, 4.2 m deep) and 1.2 s later round the jamb's end onto n 0,0,-1:
  // the back of the street front block, inside the building. The hero then walked onto the underside of the street (up
  // 0,-1,0, y 1.0) for 100 m. A second wrap round vertical edges that turns onto the reverse of the face held before the
  // first one (dot < -0.9) within 4 s, more than 2 m from the first edge and less than 3 m above the WS entry, is refused
  // and WS ends like B (world gravity; the hero drops onto the street). Owner 2026-12-14: the hero must not get behind or
  // inside buildings. Thin ends (< 2 m) and wraps higher up are unchanged.
  { static float wFrom[3]{}, wP[3]{}; static std::uint64_t wMs = 0, refuseMs = 0;
    if (refuseMs && ms - refuseMs < 1000) return true;
    const float no0[3] = {gfEdgeN[0].load(), gfEdgeN[1].load(), gfEdgeN[2].load()}, q[3] = {gfEdgeP[0].load(), gfEdgeP[1].load(), gfEdgeP[2].load()};
    const float rev = d[0] * wFrom[0] + d[1] * wFrom[1] + d[2] * wFrom[2], sep = std::hypot(q[0] - wP[0], q[1] - wP[1], q[2] - wP[2]), ey = geEntryY.load();
    if (gfOn.load() && !killed.load() && wMs && ms - wMs < 4000 && std::fabs(d[1]) < 0.3f && std::fabs(no0[1]) < 0.3f && std::fabs(wFrom[1]) < 0.3f && rev < -0.9f && sep > 2.f && q[1] - ey < 3.f) {
      msm2::writeLog("WS_FACE_EDGE_WRAP event=behind_refused n=%.3f,%.3f,%.3f first_from=%.3f,%.3f,%.3f sep=%.2f above_entry=%.2f since_ms=%llu action=cancel_like_b", d[0], d[1], d[2], wFrom[0], wFrom[1], wFrom[2], sep, q[1] - ey, (unsigned long long)(ms - wMs));
      refuseMs = ms; wMs = 0; wgiBTaps.fetch_add(1);
      return true; }
    for (int i = 0; i < 3; ++i) { wFrom[i] = no0[i]; wP[i] = q[i]; } wMs = ms; }
  for (int i = 0; i < 3; ++i) { geP[i].store(gfEdgeP[i].load()); geN[i].store(d[i]); }
  if (ws::drive::wsWrapPivot.load(std::memory_order_relaxed) && !gePivot.on.load() && std::fabs(d[1]) < 0.3f) {
    float q[3] = {gfEdgeP[0].load(), gfEdgeP[1].load(), gfEdgeP[2].load()}, no[3] = {gfEdgeN[0].load(), gfEdgeN[1].load(), gfEdgeN[2].load()};
    float p0[3] = {gfP0[0].load(), gfP0[1].load(), gfP0[2].load()};
    float so = (q[0] - p0[0]) * no[0] + (q[1] - p0[1]) * no[1] + (q[2] - p0[2]) * no[2]; so = std::fmin(0.6f, std::fmax(0.25f, std::isfinite(so) ? so : 0.37f));
    float e[3] = {no[1] * d[2] - no[2] * d[1], no[2] * d[0] - no[0] * d[2], no[0] * d[1] - no[1] * d[0]}; float el = std::hypot(e[0], e[1], e[2]);
    // M21mn (logs 20261216-105252 01:59:46.076-.331, 20261216-135534 05:05:32.040-.579 UTC, VERIFIED-RUNTIME): a ledge wrap off a
    // sloped face (cornice top n 0,0.41,-0.91 / underside 0,-0.39,0.92) onto the side wall had no pivot (side pivot: old face
    // vertical; level pivot: |n.y| > 0.95); nothing held the hero during the 250 ms blend, he fell 0.82-0.88 m away from the
    // side wall, the game found no ground and WS ended like B (transfer_no_wall, 94 such ends in the c48 logs since 12-14,
    // other causes too). The side pivot now also runs from a slope (|n.y| < 0.95) onto a vertical face (|d.y| < 0.3).
    if (el > 0.3f && (std::fabs(no[1]) < 0.3f || (std::fabs(no[1]) < 0.95f && std::fabs(d[1]) < 0.3f))) {
      // M21as (log 20261208-091949 00:22:06.18): with the hold plane at the face (hero 0.4 off it) the face force's
      // re-approach rule (> 0.3 m off the followed plane for 0.2 s) unpinned the walking hero 0.4 s after the wrap; the game
      // then played a fall + 0.86 s landing. The hold plane is now the hero's end point of the pivot (rest distance ~0).
      // M21ar (logs 20261208-025027 / -090715): the real side face lay 0.28 / 0.31 m outside the hero position of the game's
      // edge fall request, along the new normal; the plane is moved out by 0.3 m and the hero ends at the usual 0.4 standoff.
      // M21be (log 20261208-133641 04:56:53): the fall request came 1.5 m past the real corner (after the pivot the plane
      // followed 1.68 m inward until the game reported grounded): the pivot swung round a point in the air and the hero then
      // dropped 1.5 m (jerky wrap). The pivot is pulled back along the travel to the last position where the game reported
      // the hero grounded on the old face (gravity block flag 0, within 1 s, 0.3-3 m behind); otherwise unchanged (M21ar).
      double gAge = qpcSec(qpcNow()) - geGroundedT.load(); float ov = 0.f, back = 0.f;
      if (gAge >= 0.0 && gAge < 1.0 && groundedOnEdgeFace()) ov = (q[0] - geGroundedP[0].load()) * d[0] + (q[1] - geGroundedP[1].load()) * d[1] + (q[2] - geGroundedP[2].load()) * d[2];
      if (ov > 0.05f && ov < 3.0f && std::isfinite(ov)) back = ov;   // M21be-r2: 0.3 -> 0.05 (05:34:25 corner, ov 0.25)
      // M21be-r1 (log 20261208-141441 05:19:08): the last grounded point lay ~0.1 m outside the real new face, but the M21ar
      // +0.3 m and the 0.4 m end standoff still put the hero 0.8 m out (0.83 m settle drop). With a grounded point the pivot
      // uses it as the corner and ends 0.1 m off the new face; without one the M21ar offsets stay.
      // M21hf (run 20261211-173810 08:44:45.596, VERIFIED-RUNTIME): the request came 3 ms after the last grounded frame, overshoot
      // 0.000: that counted as "no grounded point", the pivot ended 0.6 m further out and the hero had to glide 0.83 m to the
      // wall (other corners: 0.17-0.28 m). Grounded within 0.1 s and within 5 cm is a grounded point too.
      if (known) back = knownD;   // M21ig: the corner is the real wall's plane (it may also lie a little ahead)
      const bool corner = known || back > 0.f || (gAge >= 0.0 && gAge < 0.1 && std::fabs(ov) <= 0.05f);
      const float out = corner ? 0.f : 0.3f, endSo = corner ? 0.1f : 0.4f;
      for (int i = 0; i < 3; ++i) { gePivot.k[i] = q[i] - so * no[i] + (out - back) * d[i]; gePivot.e[i] = e[i] / el; gePivot.from[i] = no[i]; gePivot.to[i] = d[i]; geP[i].store(gePivot.k[i] + endSo * d[i]); }
      // The pull-back is blended in over the swing (no snap).
      // M21dc (owner video/log 20261209-124740 03:52:40-53:07): since M21be-r1 (165f6cb) the three statements below sat inside
      // this comment, so the pivot never ran (no pivot_end in any wrap since); after every corner wrap the hero stood
      // 1.0-1.27 m off the new face (game ground 1.29-1.54 m) and the M21cn no-wall check (>= 1.5 m) cancelled about half.
      gePivot.so = endSo; gePivot.so0 = so; gePivot.back = back; gePivot.lift = 0.f;
      // M21gt (run 20261211-150317 06:07:32.72, WS_WRAP_TRACE, VERIFIED-RUNTIME): at the wrap the run speed stopped dead (0.081 ->
      // 0.004 m per frame) and needed about 0.4 s to come back, as if the hero stuck at the corner. The pivot now starts with
      // the run speed out over the corner, turns it into the new face's direction and leaves with half of it; the carry
      // below keeps it for 0.3 s more until the game's own walk has caught up. Speed: last walk sample, capped at 7 m/s.
      { float f[3]; const float ft = no[0] * d[0] + no[1] * d[1] + no[2] * d[2]; for (int i = 0; i < 3; ++i) f[i] = -(no[i] - ft * d[i]);
        const float fl = std::hypot(f[0], f[1], f[2]); const float dd = gfEdgeDir[0].load() * d[0] + gfEdgeDir[1].load() * d[1] + gfEdgeDir[2].load() * d[2];
        const float sp = qpcSec(qpcNow()) - gfLastWalk.t < 0.5 && std::isfinite(gfLastWalk.speed) ? std::fmin(gfLastWalk.speed, 7.f) * std::fmax(0.f, dd) : 0.f;
        gePivot.v = fl > 0.3f && sp > 1.f ? sp : 0.f; for (int i = 0; i < 3; ++i) gePivot.f[i] = fl > 0.3f ? f[i] / fl : 0.f; }
      gePivot.qpc0.store(0); gePivot.edits.store(0); gePivot.on.store(true, std::memory_order_release);
      wrapTraceArm(no);
      camWrapTurnUntilMs.store(GetTickCount64() + 2000); camWrapTurnCalls.store(0); camFwdArm.store(true);
      msm2::writeLog("WS_FACE_EDGE_WRAP event=pivot_start k=%.3f,%.3f,%.3f edge=%.3f,%.3f,%.3f standoff=%.3f camera_turn_ms=2000 grounded_age_s=%.3f overshoot=%.3f back=%.3f", gePivot.k[0], gePivot.k[1], gePivot.k[2], gePivot.e[0], gePivot.e[1], gePivot.e[2], so, gAge, ov, back); } }
  // M21hu: the same pivot as M21fs (walk-off path) for a wrap off a level face, round the last grounded point (0.4 m off and 0.5 m up the new face).
  if (ws::drive::wsWrapPivot.load(std::memory_order_relaxed) && !gePivot.on.load() && std::fabs(d[1]) < 0.3f && std::fabs(gfEdgeN[1].load()) > 0.95f) {
    const float q[3] = {gfEdgeP[0].load(), gfEdgeP[1].load(), gfEdgeP[2].load()}, no[3] = {gfEdgeN[0].load(), gfEdgeN[1].load(), gfEdgeN[2].load()};
    const float e[3] = {no[1] * d[2] - no[2] * d[1], no[2] * d[0] - no[0] * d[2], no[0] * d[1] - no[1] * d[0]}; const float el = std::hypot(e[0], e[1], e[2]);
    float so = 0.f, back = 0.f; for (int i = 0; i < 3; ++i) so += (q[i] - gfP0[i].load()) * no[i]; so = std::fmin(0.6f, std::fmax(0.f, std::isfinite(so) ? so : 0.f));
    const double gAge = qpcSec(qpcNow()) - geGroundedT.load();
    if (gAge >= 0.0 && gAge < 1.0 && groundedOnEdgeFace()) for (int i = 0; i < 3; ++i) back += (q[i] - geGroundedP[i].load()) * d[i];
    if (!(back > 0.05f && back < 3.f)) back = 0.f;
    if (known) back = knownD;   // M21ig
    const float endSo = known ? 0.1f : 0.4f;
    if (el > 0.3f && std::isfinite(el)) {
      for (int i = 0; i < 3; ++i) { gePivot.k[i] = q[i] - so * no[i] - back * d[i]; gePivot.e[i] = e[i] / el; gePivot.from[i] = no[i]; gePivot.to[i] = d[i]; geP[i].store(gePivot.k[i] + endSo * d[i] - 0.5f * no[i]); }
      gePivot.so = endSo; gePivot.so0 = so; gePivot.back = back; gePivot.lift = 0.5f; gePivot.v = 0.f; gePivot.qpc0.store(0); gePivot.edits.store(0); gePivot.on.store(true, std::memory_order_release);
      wrapTraceArm(no); camWrapTurnUntilMs.store(GetTickCount64() + 2000); camWrapTurnCalls.store(0); camFwdArm.store(true);
      msm2::writeLog("WS_FACE_EDGE_WRAP event=pivot_start source=level_face k=%.3f,%.3f,%.3f edge=%.3f,%.3f,%.3f standoff=%.3f back=%.3f", gePivot.k[0], gePivot.k[1], gePivot.k[2], gePivot.e[0], gePivot.e[1], gePivot.e[2], so, back); } }
  // M21kw (owner 2026-12-15: with LB a run into a convex edge wraps instead of the edge leap; log 20261215-003426 15:43:55.754
  // UTC, VERIFIED-RUNTIME): the LB sprint up the lamp wall wrapped onto the roof with no pivot (the pivot was side-only): the
  // run's 9.2 m/s up carried the hero 2.8 m above the roof during the up blend, he fell and the held Shift started a swing.
  // A top wrap from a vertical face now swings round the top edge like the walk-off path (M21fs): corner on the old plane,
  // end 0.4 m above the edge line and 0.5 m in over the roof, the run speed turned onto the roof (away from the old face).
  if (ws::drive::wsWrapPivot.load(std::memory_order_relaxed) && !gePivot.on.load() && d[1] > 0.99f && std::fabs(gfEdgeN[1].load()) < 0.3f) {
    const float q[3] = {gfEdgeP[0].load(), gfEdgeP[1].load(), gfEdgeP[2].load()}, no[3] = {gfEdgeN[0].load(), gfEdgeN[1].load(), gfEdgeN[2].load()};
    const float e[3] = {no[1] * d[2] - no[2] * d[1], no[2] * d[0] - no[0] * d[2], no[0] * d[1] - no[1] * d[0]}; const float el = std::hypot(e[0], e[1], e[2]);
    float so = 0.f; for (int i = 0; i < 3; ++i) so += (q[i] - gfP0[i].load()) * no[i]; so = std::fmin(0.6f, std::fmax(0.f, std::isfinite(so) ? so : 0.f));
    if (el > 0.3f && std::isfinite(el)) {
      for (int i = 0; i < 3; ++i) { gePivot.k[i] = q[i] - so * no[i]; gePivot.e[i] = e[i] / el; gePivot.from[i] = no[i]; gePivot.to[i] = d[i]; geP[i].store(gePivot.k[i] + 0.4f * d[i] - 0.5f * no[i]); }
      const float dd = gfEdgeDir[0].load() * d[0] + gfEdgeDir[1].load() * d[1] + gfEdgeDir[2].load() * d[2];
      const float sp = qpcSec(qpcNow()) - gfLastWalk.t < 0.5 && std::isfinite(gfLastWalk.speed) ? std::fmin(gfLastWalk.speed, 7.f) * std::fmax(0.f, dd) : 0.f;
      gePivot.so = 0.4f; gePivot.so0 = so; gePivot.back = 0.f; gePivot.lift = 0.5f; gePivot.v = sp > 1.f ? sp : 0.f; for (int i = 0; i < 3; ++i) gePivot.f[i] = -no[i];
      gePivot.qpc0.store(0); gePivot.edits.store(0); gePivot.on.store(true, std::memory_order_release);
      wrapTraceArm(no); camWrapTurnUntilMs.store(GetTickCount64() + 2000); camWrapTurnCalls.store(0); camFwdArm.store(true);
      msm2::writeLog("WS_FACE_EDGE_WRAP event=pivot_start source=top k=%.3f,%.3f,%.3f edge=%.3f,%.3f,%.3f standoff=%.3f speed=%.2f", gePivot.k[0], gePivot.k[1], gePivot.k[2], gePivot.e[0], gePivot.e[1], gePivot.e[2], so, gePivot.v); } }
  geWrapHold.store(true); geLedgeWrapMs.store(ms);
  if (!geTransfer.exchange(true)) { geVetoUntilMs.store(ms + 1500); geReqSeq.fetch_add(1); }
  if (geLedgeLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_WRAP event=ledge_request state=0x%llx p=%.3f,%.3f,%.3f dir=%.3f,%.3f,%.3f n=%.3f,%.3f,%.3f",
    (unsigned long long)rr, gfEdgeP[0].load(), gfEdgeP[1].load(), gfEdgeP[2].load(), gfEdgeDir[0].load(), gfEdgeDir[1].load(), gfEdgeDir[2].load(), d[0], d[1], d[2]);
  return true;
}
// M21i (log 20261126-183231): (a) during a wrap the game started its jump 0xB454950 / air 0xB45D6B0 at the edge and threw
// the hero into the air; these and the ledge take-off are refused for 1.5 s after a wrap request. (b) From the old
// WR -> WS path the game went WR -> 0xB465AB0 -> crawl idle 0xB463C10 -> crawl 0xB463E40, so the hold showed the crawl
// pose; the crawl states are refused while WS is armed or a hold runs. Requests are logged (also proves whether the
// callback sees these states).
std::atomic<unsigned> holdRefuseLogs{0};
bool holdRefuse(std::uintptr_t requested) {
  if (!ws::drive::wsGroundEntry.load(std::memory_order_relaxed) || !requested) return false;
  std::uintptr_t r = requested - wrRequestImage; auto ms = GetTickCount64();
  bool wrapping = ms - geLedgeWrapMs.load() < 1500;
  bool jump = r == 0xB454950 || r == 0xB45D6B0 || r == kLedgeStateRva;
  bool crawl = r == 0xB463C10 || r == 0xB463E40 || r == 0xB4635E0 || r == 0xB4633E0;
  // M21j: an open-ended crawl refusal froze the hero in the WR exit 0xB465AB0 for 6 s (log 185442 09:56:40-47). The WR
  // exit starts the hold (and its hop) at once; crawl is refused only for 0.5 s after that exit.
  bool wrapOn = ws::drive::wsEdgeWrap.load(std::memory_order_relaxed), exitOn = ws::drive::wsWrExitAssist.load(std::memory_order_relaxed);
  if (exitOn && r == 0xB465AB0 && gbHoldA.load() && !gfOn.load()) { if (ms - geWsExitMs.load() > 1500) { geWsExitMs.store(ms); geForceHold.store(true); } return false; }
  bool lbJump = wrapOn && r == 0xB454950 && wgiLbDown.load() && gfOn.load();   // owner: no parkour sprint jump / swing with LB
  bool refuse = (wrapOn && wrapping && jump) || lbJump || (exitOn && crawl && gbHoldA.load() && ms - geWsExitMs.load() < 500);
  if (refuse && holdRefuseLogs.fetch_add(1) < 80) msm2::writeLog("WS_FACE_STATE_REFUSED rva=0x%llx reason=%s", (unsigned long long)r, crawl ? "crawl_after_wr_exit" : lbJump ? "jump_with_lb" : "jump_during_wrap");
  return refuse;
}
// M21l (log 20261126-195525 10:58:19.474): 0.33 s after a ground entry request the game switched its ground run into the
// sprint jump 0xB454950 while the gravity was already the wall normal; the jump threw the hero 6.5 m off the wall
// ("floating", the body turned). During an entry and the first 0.6 s of its hold the sprint jump and the ledge take-off
// are refused (the callback path refuses non-WR states: VERIFIED-RUNTIME, 0xB463C10 in log 185442).
bool entryJumpRefuse(std::uintptr_t requested) {
  if (!ws::drive::wsEntryNoJump.load(std::memory_order_relaxed) || !requested || GetTickCount64() >= geEntryJumpUntilMs.load()) return false;
  std::uintptr_t r = requested - wrRequestImage;
  // M21gs (run 20261211-150317 06:05:30.779-31.04, VERIFIED-RUNTIME): an LB sprint wrap started at the game's auto jump (M21gq);
  // 18 ms later, with the face hold off for the up turn, the game entered that jump 0xB44F0A0 and rose 1.7 m along the
  // edge in the 0.25 s pivot (about 8 m/s world up). For 1.5 s after a wrap request the auto jump (no press within 300 ms)
  // is refused here too; a pressed jump still passes.
  if ((r == 0xB44F0A0 || r == 0xB44F4C0) && GetTickCount64() - geLedgeWrapMs.load() < 1500) { const std::uint64_t ms = GetTickCount64(), kb = kbJumpMs.load(), pad = xgPress.load(), press = kb > pad ? kb : pad;
    if (press && ms - press <= 300) return false;
    static std::atomic<unsigned> wjLogs{0}; static std::uint64_t wjMs = 0;
    if (ms - wjMs > 500 && wjLogs.fetch_add(1) < 40) { wjMs = ms; msm2::writeLog("WS_FACE_EDGE_WRAP event=auto_jump_refused rva=0x%llx since_wrap_ms=%llu", (unsigned long long)r, (unsigned long long)(ms - geLedgeWrapMs.load())); }
    return true; }
  if (r != 0xB454950 && r != kLedgeStateRva) return false;
  if (geEntryJumpLogs.fetch_add(1) < 40) msm2::writeLog("WS_GROUND_ENTRY event=jump_refused rva=0x%llx", (unsigned long long)r);
  return true;
}
bool faceAirActionRefuse(std::uintptr_t requested);
// M21lj (run 20261215-161707 07:23:57.380-59.717 UTC, VERIFIED-RUNTIME): a face vault request was granted (ret=1), nothing
// started (no_start after 406 ms), and 1.6 s later, 16 m on, the game started that queued SprintMountToVault: not marked as
// ours any more, it ran without the face frame toward the old target and carried the hero 18.7 m off the wall in 0.11 s.
// On a face SprintMount / SprintMountToVault start only within 400 ms of the MOD's own request.
bool staleMountRefuse(std::uintptr_t requested) {
  if (!requested) return false;
  const std::uintptr_t r = requested - wrRequestImage;
  // M21lt (log 20261216-040654 19:12:39.937-.950 UTC, VERIFIED-RUNTIME): a dropped request (no_start 19:12:38.754) started 1.6 s
  // later, 12 ms into a walk re-pin from the band slope back to the wall, when no hold was on; its 0xB44F4C0 followed 1 ms
  // later. The refusal now also covers a face transfer in progress and the 1 s after one.
  const std::uint64_t tr = geTransferEntryMs.load(std::memory_order_relaxed), now = GetTickCount64();
  const bool moving = geTransfer.load() || (tr && now >= tr && now - tr < 1000);
  if ((r != 0xB453400 && r != 0xB4536F0) || killed.load() || !(gfOn.load() || moving) || gfN0[1].load() >= 0.7f || !ws::settings::faceParkour.load(std::memory_order_relaxed)) return false;
  const std::uint64_t armed = vaultArmMs.load(std::memory_order_acquire), ms = GetTickCount64(); if (armed && ms >= armed && ms - armed < 400) return false;
  static std::atomic<unsigned> logs{0}; if (logs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_VAULT event=stale_refused rva=0x%llx armed_age_ms=%lld state=0x%llx", (unsigned long long)r, armed ? (long long)(ms - armed) : -1LL, (unsigned long long)gHeroClassStateRva.load());
  return true; }
void faceReqLog(std::uintptr_t requested, bool allow, const char* path) {
  // M21bv diagnostic (owner item: ground-equivalent sprint; log 13:03:53.852, VERIFIED-RUNTIME): a Shift sprint on the face
  // (9.4 m/s) turned into the jump state 0xB44F0A0 after ~1 s without a jump press. Every state request seen here while the
  // hero is held on a face is logged (changes only, <= 200 lines) to find whether that jump can be refused on this path.
  if (requested && gfOn.load(std::memory_order_relaxed)) { static std::uintptr_t lastReq = 0; static unsigned rl = 0; const std::uintptr_t rr = requested - wrRequestImage;
    if (rr != lastReq && rl < 200) { lastReq = rr; ++rl; msm2::writeLog("WS_FACE_STATE_REQUEST rva=0x%llx allow=%u pinned=%u face_air=%u stick=%.2f,%.2f kb_jump_age_ms=%lld path=%s", (unsigned long long)rr, unsigned(allow), unsigned(gfPinnedNow.load()), unsigned(gfFaceAirNow.load()), wgiLx.load(), wgiLy.load(), kbJumpMs.load() ? (long long)(GetTickCount64() - kbJumpMs.load()) : -1LL, path); } }
}
// M21bw (owner item: ground-equivalent sprint; log 13:45:29.833, VERIFIED-RUNTIME): sprinting up the face (D+Shift) the
// game requested its jump state 0xB44F0A0 after 0.74 s with no jump press (last Space 30 s before) and again right after
// each landing (repeated auto jumps); on flat ground a sprint does not jump by itself. While held on a face (not in the
// face air), a jump-state request without a jump press in the last 300 ms is refused. F8 stops it.
std::atomic<unsigned> faAutoJumpRefused{0};
// M21hg (run 20261211-181634 09:22:50.709-.713 and 08:19:42.336, VERIFIED-RUNTIME): on an LB sprint over a corner the first auto jump
// request started the wrap and was refused; the hold ended for the transfer 2 ms later and the same request then came by the
// entry callback, which has no jump refusal: the game went into its jump 0xB44F4C0. Its world-vertical hop moved the hero
// 0.75 m up and 1.4 m down along the new wall, and the landing 0xB44FD00 then held him for 1.1 s. For 0.6 s after an LB edge
// wrap starts, a jump request without a press is refused in every callback; a walked wrap has no jump either.
// M21hg-r1 (run 20261211-183526 09:37:14.026-.837, VERIFIED-RUNTIME): through the same gap came the automatic traversal 0xB453400, 0.1 s after
// the pivot start (M21ha refuses it only while pinned): it carried the hero 6 m off the face and WS was cancelled. It is refused
// too, and the 0.6 s also run from every face transfer (the inner corner has the same gap).
bool wrapJumpRefuse(std::uintptr_t requested) {
  const std::uintptr_t rva = requested ? requested - wrRequestImage : 0; const std::uint64_t ms = GetTickCount64(), w = std::max<std::uint64_t>(geLedgeWrapMs.load(), geTransferMs.load());
  if ((rva != 0xB44F0A0 && rva != 0xB44F4C0 && rva != 0xB453400) || killed.load() || !wrapWanted() || !w || ms - w >= 600) return false;
  const std::uint64_t kb = kbJumpMs.load(), pad = xgPress.load(), press = kb > pad ? kb : pad;
  if (press && ms - press <= 300) return false;
  if (rva != 0xB453400 && pinnedEdgeNow()) return false;   // M21hm: faceAutoJumpRefuse starts the wrap
  static std::atomic<unsigned> logs{0}; static std::atomic<std::uint64_t> seen{0};
  if (seen.exchange(w) != w && logs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_STATE_REFUSED rva=0x%llx reason=wrap_auto_jump since_wrap_ms=%llu", (unsigned long long)rva, (unsigned long long)(ms - w));
  return true;
}
bool faceAutoJumpRefuse(std::uintptr_t requested) {
  // M21bx: after 0xB44F0A0 was refused, the game requested 0xB44F4C0 (another jump) without a press.
  const std::uintptr_t rva = requested ? requested - wrRequestImage : 0;
  // M21ha (run 20261211-160802 07:11:31.700-33.0, VERIFIED-RUNTIME): an LB sprint reached a corner (edge at x -105.95) and the
  // game started its automatic traversal 0xB453400 there: the hero leapt 2.3 m to the edge of a thin slab, two wraps found no
  // wall and the camera was pressed to 1 m. With LB held the corner is a wrap: without a jump press the traversal is refused
  // for up to 0.4 s, so the run goes over the edge and the wrap starts; at a step in mid-face it only comes 0.4 s later.
  if (requested && rva == 0xB453400 && wgiLbDown.load() && gfOn.load() && gfPinnedNow.load() && !gfFaceAirNow.load() && !killed.load()) {
    static std::atomic<std::uint64_t> since{0}, last{0}; static std::atomic<unsigned> haLogs{0};
    const std::uint64_t ms = GetTickCount64(), kb = kbJumpMs.load(), pad = xgPress.load(), press = kb > pad ? kb : pad;
    if (press && ms - press <= 300) return false;
    if (ms - last.exchange(ms) > 1000) { since.store(ms);
      if (haLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_STATE_REFUSED rva=0xb453400 reason=lb_auto_traversal max_ms=400"); }
    return ms - since.load() < 400; }
  // M21lq (log 20261215-185459 10:00:17.446-18.153 UTC, VERIFIED-RUNTIME): 0.24 s into a ground entry onto the south wall low
  // over its sloped plinth (standoff 0.54, not pinned yet) the game's edge leap 0xB44F4C0 started with no press, the hero
  // fell through the plinth top and the under-floor guard ended WS like B. In the first 0.7 s of a ground/air entry an
  // automatic jump or edge leap with no jump press is refused (pinned or not).
  if (requested && (rva == 0xB44F0A0 || rva == 0xB44F4C0) && gfOn.load() && !killed.load() && !gfFaceAirNow.load()) {
    const std::uint64_t ms = GetTickCount64(), ge = geGroundEntryMs.load(), kb = kbJumpMs.load(), pad = xgPress.load(), press = kb > pad ? kb : pad;
    if (ge && ms >= ge && ms - ge < 700 && !(press && ms - press <= 300)) { static std::atomic<unsigned> enLogs{0};
      if (enLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_STATE_REFUSED rva=0x%llx reason=entry_auto_jump since_entry_ms=%llu pinned=%u", (unsigned long long)rva, (unsigned long long)(ms - ge), unsigned(gfPinnedNow.load()));
      return true; }
    // M21ls (logs 20261216-025524 18:14:16.121 and 20261216-032544 18:31:06.9 UTC): after a step vault the hero walked onto the
    // band top (a 0.4 m ledge, face transfer, not pinned yet) and at its end the game's edge leap threw him off it, under the
    // ledge above / 0.66 m off the wall. In the first 0.7 s after a face transfer an automatic leap is refused unless the
    // game sees a real drop (ground_h >= 1.5 m) and LB is up, as for a pinned hold: a low ledge end is stepped off.
    const std::uint64_t tr = geTransferEntryMs.load(); float gh = -1.f; if (gbAddr > 0x5F4) msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4);
    // M21lu (log 20261216-042439 19:30:47.741 UTC): the M21ls rule let the leap at the band end pass: the game's ground_h is
    // taken along the band slope's own normal. The drop is now the hero's height over the face the transfer left (the
    // wall under the 0.4 m band): 0..1.5 m is a low ledge end and is stepped off whatever ground_h says.
    if (tr && ms >= tr && ms - tr < 700 && !(press && ms - press <= 300)) { static std::atomic<unsigned> trLogs{0}; float hp[3]{}, d = 1e9f; const auto htr = gfTransform.load(std::memory_order_relaxed);
      if (htr && msm2::readMemory(htr + 0x30, hp, 12) && std::isfinite(hp[0] + hp[1] + hp[2])) { d = 0.f; for (int i = 0; i < 3; ++i) d += (hp[i] - geTransferFromP[i].load()) * geTransferFromN[i].load(); }
      const bool low = d > -0.3f && d < 1.5f, real = !wgiLbDown.load() && std::isfinite(gh) && gh >= 1.5f && !low;
      if (trLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_STATE_%s rva=0x%llx reason=transfer_auto_jump since_transfer_ms=%llu ground_h=%.3f above_left_face=%.3f pinned=%u", real ? "ALLOWED" : "REFUSED", (unsigned long long)rva, (unsigned long long)(ms - tr), gh, d, unsigned(gfPinnedNow.load()));
      if (!real) return true; } }
  // M21mr (logs 20261216-211459 12:18:10.606-12.097, 20261210-123258 03:35:50.391-03:36:39.001, 20261209-044744 20:02:28-48 UTC,
  // VERIFIED-RUNTIME): on the street 0xB450DC0 is the game's take-off (~0.22 s, then its leap 0xB44F4C0 or jump 0xB44F0A0).
  // Held on a face it was entered (a) from the run at a low obstacle: its leap was refused here (no press) and the hero stood
  // 1.5 s until the stuck-state cancel like B; (b) from the landing 0xB44FD00 with no press (the repeated auto jump of M21bx):
  // its jump was refused for 0.2-48 s with the hero frozen. Now (a) the take-off's own leap passes like on the ground (parkour
  // first), and (b) the take-off is not entered from the landing without a jump press.
  if (requested && rva == 0xB450DC0 && gfOn.load() && gfPinnedNow.load() && !gfFaceAirNow.load() && !killed.load() && gHeroClassStateRva.load() == 0xB44FD00) {
    const std::uint64_t ms = GetTickCount64(), kb = kbJumpMs.load(), pad = xgPress.load(), press = kb > pad ? kb : pad;
    if (!(press && ms - press <= 300)) { static std::atomic<unsigned> toLogs{0}; static std::atomic<std::uint64_t> toMs{0};
      if (ms - toMs.exchange(ms) > 500 && toLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_STATE_REFUSED rva=0xb450dc0 reason=landing_auto_takeoff press_age_ms=%lld", press ? (long long)(ms - press) : -1LL);
      return true; } }
  if (!requested || (rva != 0xB44F0A0 && rva != 0xB44F4C0) || !gfOn.load() || !gfPinnedNow.load() || gfFaceAirNow.load() || killed.load()) return false;
  const std::uint64_t ms = GetTickCount64(), kb = kbJumpMs.load(), pad = xgPress.load(), press = kb > pad ? kb : pad;
  if (press && ms - press <= 300) return false;
  if (rva == 0xB44F4C0 && gHeroClassStateRva.load() == 0xB450DC0) { static std::atomic<unsigned> tlLogs{0};   // M21mr (a)
    if (tlLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_PARKOUR event=takeoff_leap_allowed press_age_ms=%lld stick=%.2f,%.2f", press ? (long long)(ms - press) : -1LL, wgiLx.load(), wgiLy.load());
    return false; }
  // M21co (owner item R5 charge jump; log 20261209-060932 21:11:44.5-46.2, VERIFIED-RUNTIME): Shift+Space held 1.2 s on the
  // face put the game in 0xB4596D0 (on the street the same input is the 40 m charge jump); at the release its jump requests
  // came 1.4-1.7 s after the press and were refused here as auto jumps (101 refusals, no jump). A jump requested from that
  // charge state is the release of a held jump, not an auto jump.
  if (gHeroClassStateRva.load() == 0xB4596D0) { static std::atomic<unsigned> chargeLogs{0};
    if (chargeLogs.fetch_add(1) < 20) msm2::writeLog("WS_FACE_CHARGE_JUMP event=allowed rva=0x%llx press_age_ms=%lld", (unsigned long long)rva, press ? (long long)(ms - press) : -1LL);
    gfChargeHoldMs.store(press ? ms - press : 0); gfChargeReleaseMs.store(ms);
    return false; }
  // M21cj (owner item: ground-equivalent controls; log 20261209-033227, VERIFIED-RUNTIME): the game's height above its ground
  // (X+0x440, along the face gravity) at the first refusal was 0.52 m at a mid-face step, ~0.77 m at a step on the upper face
  // and 3.04 m at the top edge. On the roof a sprint off a ledge is the game's own leap: with a drop >= 1.5 m and LB up (LB
  // keeps the edge wrap) the request passes.
  { float gh = -1.f; if (gbAddr > 0x5F4) msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4);
    if (!wgiLbDown.load() && std::isfinite(gh) && gh >= 1.5f) { static std::atomic<unsigned> leapLogs{0};
      if (leapLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_EDGE_LEAP event=allowed rva=0x%llx ground_h=%.3f plane_d=%.3f stick=%.2f,%.2f", (unsigned long long)rva, gh, gfPlaneDNow.load(), wgiLx.load(), wgiLy.load());
      return false; } }
  // M21gq (run 20261211-141102 05:13:53.999-54.732, VERIFIED-RUNTIME): sprinting with LB over a building corner the game asked
  // for its auto jump, not its fall (ground_h 9999999, flag 2). Every request was refused here and none started the wrap:
  // the hero ran on in the air for 0.73 s and the wrap came 5.96 m past the corner (no wall, WS cancelled). With LB held
  // and no ground (flag 2, >= 1.5 m) the auto jump is the edge and starts the same wrap as the fall request.
  if (wgiLbDown.load() && gbAddr > 0x5F4) { float gh = -1.f; std::uint8_t gfl = 0xFF;
    msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &gfl, 1);
    if (gfl == 2 && std::isfinite(gh) && gh >= 1.5f) { const std::uint64_t before = geLedgeWrapMs.load(); const bool held = ledgeWrap(wrRequestImage + 0xB44E0B0);
      static std::atomic<unsigned> ajLogs{0}; static std::uint64_t ajMs = 0;
      if (ms - ajMs > 500 && ajLogs.fetch_add(1) < 40) { ajMs = ms; msm2::writeLog("WS_FACE_EDGE_WRAP event=auto_jump_edge rva=0x%llx ground_h=%.3f held=%u started=%u", (unsigned long long)rva, gh, unsigned(held), unsigned(geLedgeWrapMs.load() != before)); }
      if (held) { wrVetoFired = true; return true; } } }
  const unsigned n = faAutoJumpRefused.fetch_add(1);
  // M21ci diagnostic (log 20261209-031953 18:22:22.7-24.1, VERIFIED-RUNTIME): an S+Shift sprint on the upper face got 300+
  // refusals in 1.3 s ending at a real 4.5 m drop. Game ground (X+0x440, face-gravity height, M21ch runtime) at each refusal
  // episode start and every 25th refusal separates mid-face false requests from real edge leaps.
  static std::atomic<std::uint64_t> lastMs{0}; const bool episode = ms - lastMs.exchange(ms) > 500;
  if (n < 40 || n % 25 == 0 || episode) { float gh = -1.f; std::uint8_t gfl = 0xFF;
    if (gbAddr > 0x5F4) { msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &gfl, 1); }
    msm2::writeLog("WS_FACE_STATE_REFUSED rva=0x%llx reason=auto_jump_no_press n=%u press_age_ms=%lld stick=%.2f,%.2f episode=%u state=0x%llx plane_d=%.3f ground_h=%.3f air_flag=%u", (unsigned long long)rva, n + 1, press ? (long long)(ms - press) : -1LL, wgiLx.load(), wgiLy.load(), unsigned(episode), (unsigned long long)gHeroClassStateRva.load(), gfPlaneDNow.load(), gh, unsigned(gfl)); }
  return true;
}
// M21by (owner item: ground-equivalent controls; logs 20261208-225643 13:59:08.5 and 20261208-231031 14:13:00.0,
// VERIFIED-RUNTIME): after a landing on the face the game left its landing 0xB459DD0 for the fall 0xB44E0B0 on the next
// frame and the M21bq land predicate returned it to the landing: a per-frame fall/landing flicker (camera mode 3/1) that
// went on while the hero stood still. After a wrap the settle refusal (M21au) keeps the fall out and the game reaches its
// face idle. Here the fall is refused while the hero is held on the face and the game is in its landing state; walk-offs,
// face air and stop hops are excluded.
std::atomic<unsigned> faLandFallRefused{0};
bool faceLandFallRefuse(std::uintptr_t requested) {
  if (!requested || requested - wrRequestImage != 0xB44E0B0 || gHeroClassStateRva.load() != 0xB459DD0 || killed.load()) return false;
  // M21nw (log 20261226-163513 07:44:19.732-20.072 UTC and 20261217-063209 21:38:10.450, VERIFIED-RUNTIME): during the hop onto the wall (0.34 s, the
  // MOD moves the hero on a smooth arc) the game changed between fall and landing every frame, 27 times. The hop ends in this landing anyway: no fall.
  if (gfOn.load() && stopHopRun.load() && !gfWalkoffActive.load()) { static std::atomic<std::uint64_t> hopLast{0}; static std::atomic<unsigned> hopLogs{0}; const std::uint64_t t = GetTickCount64();
    if (t - hopLast.exchange(t) > 500 && hopLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_STATE_REFUSED rva=0xb44e0b0 reason=fall_in_stop_hop plane_d=%.3f", gfPlaneDNow.load(std::memory_order_relaxed));
    return true; }
  if (!gfOn.load() || !gfPinnedNow.load() || gfFaceAirNow.load() || gfWalkoffActive.load() || stopHopRun.load()) return false;
  // M21bz (log 20261208-235703 15:00:17-33, VERIFIED-RUNTIME): at the top edge (plane_d -0.84) the refusal kept the game in
  // its landing for 16 s (3601 refusals) and movement keys had no effect. Only refuse while the hero is on the face plane.
  const float pd = gfPlaneDNow.load(std::memory_order_relaxed);
  if (!std::isfinite(pd) || std::fabs(pd) > 0.3f) return false;
  // M21lw (log 20261216-050735 20:14:44.066-47.364 UTC): a face jump off the side of a narrow board landed on the board's
  // plane past its end; the game saw a 23 m drop (air flag 2) and the refusal held him in a fall/landing loop in mid-air for
  // 3.3 s until the contact-abort cancel. Nothing under the feet (ground_h >= 1.5 m, air flag 2): the fall goes through.
  if (gbAddr > 0x5F4) { float gh = -1.f; std::uint8_t gfl = 0xFF; msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &gfl, 1);
    if (gfl == 2 && std::isfinite(gh) && gh >= 1.5f) { static std::atomic<std::uint64_t> lastNg{0}; static std::atomic<unsigned> ngLogs{0}; const std::uint64_t t = GetTickCount64();
      if (t - lastNg.exchange(t) > 500 && ngLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_STATE_ALLOWED rva=0xb44e0b0 reason=landing_no_ground ground_h=%.3f plane_d=%.3f", gh, pd);
      return false; } }
  // M21df (runtime 20261209-141448 05:17:16-47, VERIFIED-RUNTIME): at the lower end of the post face (street level) the
  // refusal ran for 30 s (> 1000 refusals, plane_d -0.04..-0.30, ground_h 0.47-0.74, air flag 2): the game stayed in its
  // landing, x did not change at all and movement keys had no effect. When the refusals run without a > 0.5 s gap for
  // >= 1.5 s and the hero moved < 0.3 m, the fall is let through for the rest of that episode (the M21dd hang cancel and
  // the fall handling take over).
  { static std::uint64_t epStart = 0, epLast = 0; static float epP[3]{}; static bool epFree = false; static std::atomic<unsigned> freeLogs{0};
    const std::uint64_t tms = GetTickCount64(); float hp[3]{}; const std::uintptr_t htr = gfTransform.load();
    const bool hok = htr && msm2::readMemory(htr + 0x30, hp, 12) && std::isfinite(hp[0] + hp[1] + hp[2]);
    if (!epStart || tms - epLast > 500) { epStart = tms; epFree = false; if (hok) std::memcpy(epP, hp, sizeof epP); }
    epLast = tms;
    if (epFree) return false;
    const float moved = hok ? std::hypot(hp[0] - epP[0], hp[1] - epP[1], hp[2] - epP[2]) : 0.f;
    if (moved >= 0.3f) { epStart = tms; if (hok) std::memcpy(epP, hp, sizeof epP); }
    else if (tms - epStart >= 1500) { epFree = true;
      if (freeLogs.fetch_add(1) < 20) msm2::writeLog("WS_FACE_STATE_REFUSED event=stuck_release reason=fall_from_face_landing ms=%llu moved_m=%.2f plane_d=%.3f", (unsigned long long)(tms - epStart), moved, pd);
      return false; } }
  const unsigned n = faLandFallRefused.fetch_add(1);
  // M21cb diagnostic (log 20261209 16:08:03-35, VERIFIED-RUNTIME): after the M21ca carry the hero landed on the parapet past
  // the top edge and the game kept its 1.8 s landing/fall loop there while the position shook 0.5 m along the normal.
  // The game's height above its ground (X+0x440) and airborne flag (X+0x45C) decide between lowering the hero onto a near
  // ground (M21ba settle) and a missing ground under the plane.
  float gh = -1.f; std::uint8_t gfl = 0xFF;
  if (gbAddr > 0x5F4) { msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &gfl, 1); }
  if (n < 20 || n % 200 == 0) msm2::writeLog("WS_FACE_STATE_REFUSED rva=0xb44e0b0 reason=fall_from_face_landing n=%u stick=%.2f,%.2f plane_d=%.3f ground_h=%.3f air_flag=%u", n + 1, wgiLx.load(), wgiLy.load(), pd, gh, unsigned(gfl));
  return true;
}
// M21eq-r3 (run 20261210-100611 01:08:00.933-01.126, VERIFIED-RUNTIME): from the ledge the game's WR request became the
// entry (00.933, start 01.040), but the crawl start was asked again after the 30 armed refusals and allowed at 01.126, before
// the gravity test started (01.368): the hold ran in the crawl family (crouched). While an entry is in progress (veto window)
// and for the first 1 s of a hold the crawl start is refused; at most 150 refusals per 2.5 s (no freeze, M21j).
bool crawlEntryRefuse(std::uintptr_t requested) {
  if (requested != wrRequestImage + 0xB4635E0 || !ws::drive::wsGroundEntry.load(std::memory_order_relaxed)) return false;
  const auto now = GetTickCount64(); const auto hs = geHoldStartMs.load();
  // M21eq-r5 (run 20261210-103201 01:34:35.979-36.733, VERIFIED-RUNTIME): after the gravity turned the game still asked for
  // the crawl start every frame (150 refusals in 0.75 s) while the hero walked up the face standing (y 1.7 -> 3.5, ~4.5 m/s);
  // at the cap the crawl was allowed and the hero fell off the face (release 37.031). On the face in the game's own
  // run/idle (0xB4519A0 / 0xB4595E0) the crawl start is refused without a cap (stuckStateStep still cancels a stall).
  const std::uintptr_t st = gHeroClassStateRva.load();
  // M21eq-r6 (run 20261210-110036 02:01:57.684-58.438, VERIFIED-RUNTIME): an entry from the ledge landing went on in the
  // game's landing move 0xB44FD00; the crawl start was asked every frame, hit the 150 cap and the hold went into the crawl.
  // The landing states (0xB459DD0, 0xB44FD00) count as the face run/idle.
  const bool onFaceLoco = gfOn.load() && (st == 0xB4519A0 || st == 0xB4595E0 || st == 0xB459DD0 || st == 0xB44FD00);
  if (!(onFaceLoco || now < geVetoUntilMs.load() || (hs && now - hs < 1000))) return false;
  static std::uint64_t winMs = 0; static unsigned refused = 0; static std::atomic<unsigned> logs{0};
  if (!winMs || now - winMs > 2500) { winMs = now; refused = 0; }
  if (refused >= 150 && !onFaceLoco) return false;
  ++refused;
  if (refused == 1 || refused % 150 == 0) { if (logs.fetch_add(1) < 60) msm2::writeLog("WS_GROUND_ENTRY event=crawl_refused_entry n=%u state=0x%llx on_face=%u hold_ms=%lld", refused, (unsigned long long)st, unsigned(onFaceLoco), hs ? (long long)(now - hs) : -1ll); }
  return true;
}
// M21ew (run 20261210-131039 04:14:19.672-23.321, VERIFIED-RUNTIME): pinned on the cornice underside n -0.665,-0.342,0.664
// (reached by a 20 deg walk re-pin) the game went idle 0xB4595E0 and 95 ms later asked for its fall 0xB44E0B0 with its
// ground right there (ground_h -0.002, flag 1); allowed, it swapped fall/landing until the hang cancel ended WS (hero to the
// street). In the last 120 logs no entry onto a face with n.y <= -0.34 settled (16 entries). On a downward-facing face
// (n.y < -0.2) the fall request is refused while the hold is pinned and the game's ground is near (flag 0/1, or flag 2 with
// -0.6..0.75 m); a real edge (ground gone) still reaches ledgeWrap and the walk-off.
bool overhangFallRefuse(std::uintptr_t requested) {
  if (requested != wrRequestImage + 0xB44E0B0 || killed.load() || gbAddr <= 0x5F4) return false;
  if (!gfOn.load() || !gfPinnedNow.load() || gfFaceAirNow.load() || gfWalkoffActive.load() || stopHopRun.load() || !(gfN0[1].load() < -0.2f)) return false;
  float gh = -1.f; std::uint8_t fl = 0xFF; msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &fl, 1);
  if (!(fl <= 1 || (fl == 2 && std::isfinite(gh) && gh > -0.6f && gh < 0.75f))) return false;
  // M21fg (probe check: refuse only when >= 5 of the 9 X+0x1C0 normals matched the hold) was reverted in M21fg-r2: in run
  // 20261210-200426 11:09:31.6-32.4 the probe held 0 slope normals 0.8 s after the walk re-pin onto the cornice slope
  // (n 0,-0.391,0.920) while the hero stood on it; the fall went through and the hold was lost.
  static std::uint64_t winMs = 0; static unsigned refused = 0; static std::atomic<unsigned> logs{0}; const std::uint64_t ms = GetTickCount64();
  if (!winMs || ms - winMs > 2000) { winMs = ms; refused = 0; }
  if (++refused == 1 || refused % 100 == 0) { if (logs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_OVERHANG event=fall_refused n=%u ny=%.3f ground_h=%.3f flag=%u state=0x%llx", refused, gfN0[1].load(), gh, unsigned(fl), (unsigned long long)gHeroClassStateRva.load()); }
  return true;
}
// M21mf (logs 20261216-093419 00:42:09.904-12.268 and 20261216-101430 01:23:56.837-01:24:04.159 UTC, VERIFIED-RUNTIME): running
// up the east wall into the band at y 22-23 (1.4 m out) the game entered 0xB440FA0, a ledge hang/shimmy: once stuck 1.9 s
// (stuck cancel), once 7.3 s moving sideways along the band (z 93 -> 57) until its perch 0xB440A50 (cancel like B). On the
// ground no such hang exists in front of a step; on a face pinned in the game's loco/landing it is refused, so the hero stays
// blocked at the band (vault at speed, jump, or LB wrap go on as on the ground). World-up faces keep the game's own rule.
bool ledgeHangRefuse(std::uintptr_t requested) {
  if (requested != wrRequestImage + 0xB440FA0 || killed.load() || !gfOn.load() || !gfPinnedNow.load() || gfFaceAirNow.load() || !(gfN0[1].load() < 0.7f)) return false;
  const std::uintptr_t st = gHeroClassStateRva.load();
  if (!(st == 0xB4519A0 || st == 0xB4595E0 || st == 0xB459DD0 || st == 0xB44FD00)) return false;
  static std::uint64_t logMs = 0; static std::atomic<unsigned> logs{0}; const std::uint64_t ms = GetTickCount64();
  if (ms - logMs > 1000 && logs.fetch_add(1) < 60) { logMs = ms; msm2::writeLog("WS_FACE_STATE_REFUSED rva=0xb440fa0 reason=ledge_hang_on_face state=0x%llx n=%.3f,%.3f,%.3f", (unsigned long long)st, gfN0[0].load(), gfN0[1].load(), gfN0[2].load()); }
  return true;
}
bool wrHoldCallback(std::uintptr_t, std::uintptr_t, std::uintptr_t requested, std::uintptr_t, bool allow) {
  faceReqLog(requested, allow, "hold");
  if (crawlEntryRefuse(requested)) return false;
  if (staleMountRefuse(requested)) return false;   // M21lj
  if (ledgeHangRefuse(requested)) return false;   // M21mf
  if (overhangFallRefuse(requested)) return false;
  if (wrapJumpRefuse(requested) || entryJumpRefuse(requested) || faceAutoJumpRefuse(requested) || faceLandFallRefuse(requested) || wrapSettleRefuse(requested) || ledgeWrap(requested) || faceAirActionRefuse(requested) || holdRefuse(requested)) return false;
  return allow;
}
bool wrVetoCallback(std::uintptr_t owner, std::uintptr_t, std::uintptr_t requested, std::uintptr_t context, bool allow) {
  faceReqLog(requested, allow, "veto");
  if (crawlEntryRefuse(requested)) return false;
  if (staleMountRefuse(requested)) return false;   // M21lj
  if (ledgeHangRefuse(requested)) return false;   // M21mf
  if (overhangFallRefuse(requested)) return false;
  if (wrapJumpRefuse(requested) || entryJumpRefuse(requested) || faceAutoJumpRefuse(requested) || faceLandFallRefuse(requested)) return false;
  if (wrapSettleRefuse(requested) || ledgeWrap(requested) || holdRefuse(requested)) { wrVetoFired = true; return false; }
  if (requested == wrRequestImage + kWrStateRva) { wrVetoFired = true; if (!wrCtxCaptured) wrCaptureContext(owner, context); return false; }
  return allow;
}
// M21 entry callback (hero machine, no hold): converts a WR request into a no-hop wall entry request and vetoes it; keeps
// vetoing WR while the entry is in progress. Every other request returns the game's own decision.
bool wrEntryCallback(std::uintptr_t owner, std::uintptr_t, std::uintptr_t requested, std::uintptr_t context, bool allow) {
  faceReqLog(requested, allow, "entry");
  if (staleMountRefuse(requested)) return false;   // M21lj
  if (ledgeHangRefuse(requested)) return false;   // M21mf
  // M21lz (log 20261216-054630 20:57:53.717-.726 UTC): 9 ms after a slope-to-wall transfer started the game's jump 0xB44F0A0
  // came on this path (no hold yet) and ran 1 s of air; the M21lq/M21ls entry and transfer rules were only on the hold and
  // same-face paths.
  if (!gfPinnedNow.load() && faceAutoJumpRefuse(requested)) return false;
  if (wrapJumpRefuse(requested) || entryJumpRefuse(requested) || wrapSettleRefuse(requested) || ledgeWrap(requested) || holdRefuse(requested)) return false;
  if (crawlEntryRefuse(requested)) return false;
  // M21eq (run 20261210-033658 18:40:26.616, VERIFIED-RUNTIME): a sprint from a ledge into a wall 0.5 m away went loco ->
  // crawl start 0xB4635E0 within 28 ms, then the game's WR from the crawl -> the old WR path -> the hold stayed in the crawl
  // (crouched, ~2 m/s). The automatic A that stood the hero up was turned off by the owner (M21n: unnatural jump). With the
  // entry armed the crawl start is refused so the run goes on to the game's WR request (the standing ground entry);
  // after 30 refusals within 1.5 s it is allowed again (no freeze, M21j).
  if (allow && requested == wrRequestImage + 0xB4635E0 && geArmedNow.load()) {
    static std::uint64_t winMs = 0; static unsigned refused = 0; static std::atomic<unsigned> crLogs{0}; const auto now = GetTickCount64();
    if (!winMs || now - winMs > 1500) { winMs = now; refused = 0; }
    if (refused < 30) { ++refused; if (crLogs.fetch_add(1) < 40) msm2::writeLog("WS_GROUND_ENTRY event=crawl_refused n=%u state=0x%llx", refused, (unsigned long long)gHeroClassStateRva.load());
      // M21eq-r1 (run 20261210-035317 18:55:55.219-.350, VERIFIED-RUNTIME): the game asked for the crawl start every frame
      // (30 refusals in 131 ms) and no WR request came from the run; the WR (and the entry) only came from the crawl start.
      // The entry is started here from the mover contact (X+0x160 point, X+0x16C normal: present only while pushing into
      // the wall, M21dh), so the game stays in its run while the gravity turns (standing entry).
      // M21eq-r2 (run 20261210-040713 19:09:54.433-.566, VERIFIED-RUNTIME): the crawl start was asked from the idle 0xB4595E0
      // before any run, so there was no mover contact and no entry. The crawl request's context is tried like the WR
      // request's (+0x2C point and normal), then the contact; the first refusals log what the context holds.
      if (now >= geVetoUntilMs.load() && gbAddr > 0x5F4) { float cp[6]; bool got = false;
        // M21eq-r4: the crawl request context holds the point at +0x24 and the normal at +0x30 (run 101923: +0x2C read
        // 199.586,0.002,0.000 / 1,0,0 for the point -152.9,10.0,199.586 and the normal 0.002,0,1).
        if (context > 0x10000 && msm2::readMemory(context + 0x24, cp, 12) && msm2::readMemory(context + 0x30, cp + 3, 12) && std::isfinite(cp[0] + cp[1] + cp[2] + cp[3] + cp[4] + cp[5])) {
          if (refused <= 3 && crLogs.load() < 40) msm2::writeLog("WS_GROUND_ENTRY event=crawl_context p=%.3f,%.3f,%.3f n=%.3f,%.3f,%.3f", cp[0], cp[1], cp[2], cp[3], cp[4], cp[5]);
          const float l = std::sqrt(cp[3] * cp[3] + cp[4] * cp[4] + cp[5] * cp[5]); got = l > 0.98f && l < 1.02f && std::fabs(cp[4] / l) < 0.3f; }
        if (got || (msm2::readMemory(gbAddr - 0x5F4 + 0x160, cp, sizeof cp) && std::isfinite(cp[0] + cp[1] + cp[2] + cp[3] + cp[4] + cp[5]))) {
          const float cl = std::sqrt(cp[3] * cp[3] + cp[4] * cp[4] + cp[5] * cp[5]);
          if (cl > 0.98f && cl < 1.02f && std::fabs(cp[4] / cl) < 0.3f) {
            for (int i = 0; i < 3; ++i) { geP[i].store(cp[i]); geN[i].store(cp[3 + i] / cl); }
            geVetoUntilMs.store(now + 1500); geReqSeq.fetch_add(1);
            if (geLogs.fetch_add(1) < 40) msm2::writeLog("WS_GROUND_ENTRY event=request source=crawl_contact point=%.3f,%.3f,%.3f n=%.3f,%.3f,%.3f", cp[0], cp[1], cp[2], cp[3] / cl, cp[4] / cl, cp[5] / cl); } } }
      return false; }
  }
  if (requested != wrRequestImage + kWrStateRva) return allow;
  if (!wrCtxCaptured) wrCaptureContext(owner, context);
  auto ms = GetTickCount64();
  if (ms < geVetoUntilMs.load()) { wrVetoFired = true; return false; }
  if (!geArmedNow.load() || !context) return allow;
  // M21ej (run 20261210-005038 15:53:02-25, VERIFIED-RUNTIME): a sprint into a wall went loco -> 0xB453400 -> 0xB4662B0
  // and the WR request from 0xB4662B0 became a ground entry; the game then stayed in 0xB4662B0 (vanilla wall hang pose,
  // every WR request refused as same face) and the stick moved nothing for 20 s+. From that state the game's WR is kept.
  if (gHeroClassStateRva.load() == 0xB4662B0 || gHeroClassStateRva.load() == 0xB4666B0) { static std::atomic<unsigned> hangLogs{0};   // M21mt: 0xB4666B0 too
    if (hangLogs.fetch_add(1) < 20) msm2::writeLog("WS_GROUND_ENTRY event=refused reason=hang_state state=0x%llx", (unsigned long long)gHeroClassStateRva.load());
    return allow; }
  // M21mh (logs 20261216-103511 01:42:26.6-41.3, 20261216-070930 22:18:04.25-08.5 UTC, VERIFIED-RUNTIME): a WR request from
  // HeroStateWallRunRangedEntry 0xB455650 (the hero jumping at a wall from range) became a ground entry; the game never left
  // that state (its way out is the WR, refused from then on as the same face), W moved nothing, stuck cancel after 2-9 s,
  // re-entry, the same again (9 times at the board). From that state the game's WR is kept: the game finishes its entry
  // onto the wall, and the next WR request from the wall states becomes the entry.
  if (gHeroClassStateRva.load() == 0xB455650) { static std::atomic<unsigned> reLogs{0};
    if (reLogs.fetch_add(1) < 20) msm2::writeLog("WS_GROUND_ENTRY event=refused reason=ranged_entry state=0xb455650");
    return allow; }
  // M21n: the M21m deferral is removed: 0xB454950 is the web swing (RT held), not a sprint jump; the swing entry now ends
  // the swing by giving the game RT = 0 for a moment (below).
  float pn[6]; if (!msm2::readMemory(context + 0x2C, pn, sizeof pn)) return allow;
  float nl = std::sqrt(pn[3] * pn[3] + pn[4] * pn[4] + pn[5] * pn[5]);
  bool ok = std::isfinite(nl) && nl > 0.95f && nl < 1.05f && std::fabs(pn[4]) < 0.3f && std::isfinite(pn[0] + pn[1] + pn[2]);
  if (!ok) { if (geLogs.fetch_add(1) < 40) msm2::writeLog("WS_GROUND_ENTRY event=refused reason=context_normal n=%.3f,%.3f,%.3f", pn[3], pn[4], pn[5]); return allow; }
  // M21bk (owner crash, log 20261208-170051 08:28:39.804): a WR request converted into an entry while falling at 24.7 m/s
  // let the hero slide on along the face (0.33 s blend + slide after the hold, 14-18 m in all six fast entries on record)
  // until the street stopped it at the wall base under the face gravity; the game froze and closed 0.5-1.3 s later.
  // Fast entries ended in the air on the face before did not crash. While the gravity is still the world one, the game's
  // height above the ground (X+0x440, airborne flag X+0x45C = 2; M21aa) tells whether the street is inside that slide:
  // then the vanilla WR is kept. An unreadable height or a non-airborne flag keeps the entry (fail-open = old behavior).
  { static std::atomic<unsigned> fastLogs{0}; const float fvy = sgLastVy.load(std::memory_order_relaxed);
    const std::uintptr_t gx = gbAddr;
    if (fvy < -8.f && fvy > -98.f && gx > 0x5F4) { float h = -1.f; std::uint8_t fl = 0xFF;
      const bool hr = msm2::readMemory(gx - 0x5F4 + 0x440, &h, 4) && msm2::readMemory(gx - 0x5F4 + 0x45C, &fl, 1);
      const float need = 0.75f * -fvy + 6.f;
      const bool streetNear = hr && fl == 2 && std::isfinite(h) && h > 0.05f && h < need;
      if (fastLogs.fetch_add(1) < 40) msm2::writeLog("WS_GROUND_ENTRY event=fast_fall decision=%s vy=%.2f ground_h=%.2f flag=%u need_m=%.1f", streetNear ? "vanilla_wr" : "entry", fvy, h, unsigned(fl), need);
      if (streetNear) return allow; } }
  for (int i = 0; i < 3; ++i) { geP[i].store(pn[i]); geN[i].store(pn[3 + i] / nl); }
  geVetoUntilMs.store(ms + 1500); geReqSeq.fetch_add(1); wrVetoFired = true;
  if (geLogs.fetch_add(1) < 40) msm2::writeLog("WS_GROUND_ENTRY event=request point=%.3f,%.3f,%.3f n=%.3f,%.3f,%.3f", pn[0], pn[1], pn[2], pn[3] / nl, pn[4] / nl, pn[5] / nl);
  return false;
}
// M21b: during a hold that is not pinned (fall release, face air, stop hop), a WR request on the face of the hold
// (context normal within 20 deg of the hold normal and contact point within 0.6 m of its plane) is refused: the hold
// lands the hero again with the face gravity. A request on another face keeps the game's own decision.
// M21ai (runtime 2026-12-08 01:15/01:17, keyboard Space and pad A): a jump press in the air of a face jump (or a face
// fall) made the game request 0xB45E2B0 (its air action); that state moved the hero in the world frame (~5-12 m within
// 1 s after our landing) and walked it off the face. The keyboard press never reached the MOD zip (pad A only). While the
// face hold is in the air and a jump press is <= 600 ms old, the request is refused and the press becomes the MOD zip
// (along the face); without a recent press (e.g. the ledge take-off at an edge) the game's decision is unchanged.
std::atomic<std::uint64_t> faZipPressMs{0}; std::atomic<unsigned> faRefuseLogs{0}; std::atomic<unsigned> faPoseAllowed{0};
bool faceAirActionRefuse(std::uintptr_t requested) {
  if (!requested || requested - wrRequestImage != kLedgeStateRva || !gfOn.load() || killed.load()) return false;
  const bool air = gfFaceAirNow.load(), fall = gfWalkoffActive.load(); if (!air && !fall) return false;
  const std::uint64_t ms = GetTickCount64(), kb = kbJumpMs.load(), pad = xgPress.load(), press = kb > pad ? kb : pad;
  // M21bb (owner log 20261208-112636 02:27:56.77 -> 57.55, VERIFIED-RUNTIME): after the refusal the game kept the press
  // and asked for its air action again 860 ms later (> 600 ms, allowed): its zip pose started 0.13 s before our landing.
  // Once a press became the MOD zip in this face air, every later air-action request of that air is refused.
  if (air && faAirZipMs.load() && (!press || ms - press > 600)) { static unsigned late=0; if(late++<40) msm2::writeLog("WS_FACE_AIR_ACTION event=refused_late since_zip_ms=%llu", (unsigned long long)(ms - faAirZipMs.load())); return true; }
  if (!press || ms - press > 600) return false;
  if (air && !faAirZipMs.load()) faAirZipMs.store(press);
  if (faZipPressMs.exchange(press) != press) { const bool fromKb = kb >= pad;
    if (fromKb || !air) gfZipReq.fetch_add(1);   // a pad A in the face-jump air already counted at its edge
    if (faRefuseLogs.fetch_add(1) < 80) msm2::writeLog("WS_FACE_AIR_ACTION event=%s input=%s phase=%s press_age_ms=%llu", air ? "allowed_zip_pose" : "refused_zip", fromKb ? "keyboard" : "pad", air ? "face_air" : "face_fall", (unsigned long long)(ms - press)); }
  // M21br (owner item: no zip pose at the press): in the face-jump air the first request of the press is let through so the
  // game plays its zip pose; the MOD zip still moves the hero along the face (the MOD writes the position every face-air
  // frame). The face fall and every later request of the air stay refused. HYPOTHESIS: the M21ai off-face motion came after
  // the MOD landing, which the M21bq hand-off now ends.
  if (air) { faPoseAllowed.fetch_add(1); return false; }
  return true;
}
bool wrSameFaceCallback(std::uintptr_t owner, std::uintptr_t, std::uintptr_t requested, std::uintptr_t context, bool allow) {
  faceReqLog(requested, allow, "same_face");
  // M21jr (log 20261213-023456 17:43:30.562-32.068 UTC, VERIFIED-RUNTIME):
  // Land entered ParkourPivot while the face fall still carried 17 m/s. The
  // pivot froze until the watchdog cancelled WS. Wait for the same 0.35 s
  // carry window as contact_carried, or for face contact to end the flight.
  if (allow && requested == wrRequestImage + 0xB450DC0 && gHeroClassStateRva.load() == 0xB44FD00 &&
      !killed.load() && gfOn.load() && ws::settings::faceParkour.load() && !wgiLbDown.load() &&
      gfWalkoffActive.load() && gfL.walkoff.flight && gfFallTime.load() < 0.35f && gfFallPlanar.load() > 2.f) {
    static std::atomic<unsigned> pivotLogs{0};
    if (pivotLogs.fetch_add(1) < 40)
      msm2::writeLog("WS_FACE_STATE_REFUSED rva=0xb450dc0 reason=flight_carry t=%.3f v_plane=%.3f", gfFallTime.load(), gfFallPlanar.load());
    return false;
  }
  if (crawlEntryRefuse(requested)) return false;
  if (staleMountRefuse(requested)) return false;   // M21lj
  if (ledgeHangRefuse(requested)) return false;   // M21mf
  if (entryJumpRefuse(requested)) return false;
  // M21lv (log 20261216-044106 19:47:16.373 UTC): the band-end edge leap after a step vault came on this path (path=same_face,
  // pinned=0, 392 ms after the transfer onto the band slope), so the M21lq/M21ls/M21lu entry and transfer rules never saw it.
  // Only those rules act here: the rest of faceAutoJumpRefuse needs a pinned hold.
  if (!gfPinnedNow.load() && faceAutoJumpRefuse(requested)) { wrVetoFired = true; return false; }
  if (wrapSettleRefuse(requested) || ledgeWrap(requested) || faceAirActionRefuse(requested) || holdRefuse(requested)) { wrVetoFired = true; return false; }
  if (requested != wrRequestImage + kWrStateRva || !context) return allow;
  if (!wrCtxCaptured) wrCaptureContext(owner, context);
  float pn[6]; if (!msm2::readMemory(context + 0x2C, pn, sizeof pn)) return allow;
  float nl = std::sqrt(pn[3] * pn[3] + pn[4] * pn[4] + pn[5] * pn[5]); if (!std::isfinite(nl) || nl < 0.95f || nl > 1.05f) return allow;
  float n0[3] = {gfN0[0].load(), gfN0[1].load(), gfN0[2].load()};
  float c = (pn[3] * n0[0] + pn[4] * n0[1] + pn[5] * n0[2]) / nl;
  float d = (pn[0] - gfP0[0].load()) * n0[0] + (pn[1] - gfP0[1].load()) * n0[1] + (pn[2] - gfP0[2].load()) * n0[2];
  bool same = std::isfinite(c + d) && c >= kSameFaceCos && std::fabs(d) <= kSameFacePlane;
  // M21c (log 20261126-151613 test 21): 0.11 s after an entry next to a corner the game started WR on the adjacent face and
  // the old WR path flipped the hold between both faces (crawl pose, camera turning back). Another face is refused while the
  // hold settles (1 s); later it becomes a no-hop face-to-face transfer instead of the game's WR.
  bool early = GetTickCount64() - geHoldStartMs.load() < kTransferSettleMs;
  // M21e: after a transfer, a WR back onto the face just left is refused for 1 s (no ping-pong at the edge).
  float cb = (pn[3] * geFromN[0].load() + pn[4] * geFromN[1].load() + pn[5] * geFromN[2].load()) / nl;
  if (std::isfinite(cb) && cb >= kSameFaceCos && GetTickCount64() - geTransferMs.load() < kTransferSettleMs) early = true;
  // M21hd: within 1 s of a wrap pivot the hero runs into a wall that stands across his way (normal against the run) and is not
  // the face just left (>= 0.5 m off its plane): with LB that is an inner corner and is taken at once, not after the 1 s.
  if (early && !same && !gePivot.on.load() && GetTickCount64() - geTransferMs.load() < kTransferSettleMs && GetTickCount64() - geSettleStartMs.load() < kTransferSettleMs) {
    const float wf = (pn[3] * gcyDir[0].load() + pn[4] * gcyDir[1].load() + pn[5] * gcyDir[2].load()) / nl;
    if (std::isfinite(wf) && wf < -0.7f) { gcyWallAhead.store(true);
      const float od = (pn[0] - geFromP[0].load()) * geFromN[0].load() + (pn[1] - geFromP[1].load()) * geFromN[1].load() + (pn[2] - geFromP[2].load()) * geFromN[2].load();
      if (wrapWantedBig() && std::isfinite(od) && std::fabs(od) >= 0.5f && std::isfinite(c) && std::fabs(c) < 0.5f) { early = false;
        static std::atomic<unsigned> hdLogs{0}; if (hdLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_WR_SAME_FACE decision=inner_corner n=%.3f,%.3f,%.3f old_plane_d=%.3f run_dot=%.2f", pn[3] / nl, pn[4] / nl, pn[5] / nl, od, wf); } } }
  bool horizontal = std::fabs(pn[4] / nl) < 0.3f && std::isfinite(pn[0] + pn[1] + pn[2]);
  const char* decision = same ? "refused" : early ? "refused_settling" : horizontal ? "transfer" : "game";
  if (geSameFaceLogs.fetch_add(1) < 12) msm2::writeLog("WS_FACE_WR_SAME_FACE decision=%s cos=%.3f plane_d=%.3f n=%.3f,%.3f,%.3f", decision, c, d, pn[3] / nl, pn[4] / nl, pn[5] / nl);
  // M21i (owner 2026-11-26): the face is re-levelled from the game's own wall normal: a same-face context that differs by
  // 1.5-20 deg is published and the worker turns the hold normal toward it (at most every 0.5 s).
  if (ws::drive::wsFaceRelevel.load(std::memory_order_relaxed) && same && c < 0.99966f && std::fabs(d) <= kSameFacePlane) { for (int i = 0; i < 3; ++i) { geRefN[i].store(pn[3 + i] / nl); geRefP[i].store(pn[i]); } geRefSeq.fetch_add(1); }
  if (same || early) { wrVetoFired = true; return false; }
  // M21nm (owner log 20261217-120254 03:04:41.145-.425 UTC, VERIFIED-RUNTIME): 11 ms after a face jump the game's wall-run
  // request named the face the hero stood on with its normal turned round (cos -1.000, plane_d -0.007). The transfer to that
  // back side swallowed the jump, found no wall and left the hero in a gap. In the last 60 logs both such transfers with the
  // point on the old plane found no wall and both with it 0.87 m / 2.84 m away were real parallel walls.
  if (std::isfinite(c + d) && c < -0.9f && std::fabs(d) < 0.5f) { wrVetoFired = true; static std::atomic<unsigned> bsLogs{0}; static std::uint64_t bsMs = 0; const std::uint64_t bm = GetTickCount64();
    if (bm - bsMs > 300 && bsLogs.fetch_add(1) < 40) { msm2::writeLog("WS_FACE_WR_SAME_FACE decision=refused_back_side cos=%.3f plane_d=%.3f n=%.3f,%.3f,%.3f", c, d, pn[3] / nl, pn[4] / nl, pn[5] / nl); } bsMs = bm; return false; }
  if (!horizontal) return allow;
  // M21cu (owner spec 2026-12-09): a concave corner steeper than 50 deg is a wrap only while LB is held; without LB the
  // game's WR onto the other face is refused and gravity and camera stay (the hero stands against it like a wall).
  if (std::isfinite(c) && c < 0.6428f && !wrapWantedBig()) { static std::atomic<unsigned> cuLogs{0};
    if (cuLogs.fetch_add(1) < 20) msm2::writeLog("WS_FACE_REPIN event=concave_lb_not_held angle_deg=%.1f n=%.3f,%.3f,%.3f", std::acos(std::fmax(-1.f, std::fmin(1.f, c))) * 57.2958f, pn[3] / nl, pn[4] / nl, pn[5] / nl);
    wrVetoFired = true; return false; }
  if (!geTransfer.exchange(true)) { for (int i = 0; i < 3; ++i) { geP[i].store(pn[i]); geN[i].store(pn[3 + i] / nl); } geVetoUntilMs.store(GetTickCount64() + 1500); geReqSeq.fetch_add(1); }
  wrVetoFired = true; return false;
}
// Observe-only variant (street WR starts): returns the game's own decision unchanged.
bool wrObserveCallback(std::uintptr_t owner, std::uintptr_t, std::uintptr_t requested, std::uintptr_t context, bool allow) {
  if (requested == wrRequestImage + kWrStateRva && !wrCtxCaptured) wrCaptureContext(owner, context);
  return allow;
}
std::atomic<unsigned> wrCtxLogs{0};
void wrLogContext(const char* why, std::uintptr_t machine) {
  if (!wrCtxCaptured || wrCtxLogs.fetch_add(1) >= 12) return;
  unsigned id = wrCtxLogs.load();
  msm2::writeLog("WS_WR_CONTEXT id=%u why=%s machine=0x%llx owner=0x%llx context=0x%llx hold=%u bytes=0x140 read_only=1", id, why, (unsigned long long)machine, (unsigned long long)wrCtxOwner, (unsigned long long)wrCtxPtr, unsigned(gfOn.load()));
  for (unsigned off = 0; off < sizeof wrCtxBytes; off += 32) { char hex[65]{}; for (unsigned j = 0; j < 32; ++j) std::snprintf(hex + 2 * j, 3, "%02x", wrCtxBytes[off + j]);
    float f[8]; std::memcpy(f, wrCtxBytes + off, 32);
    msm2::writeLog("WS_WR_CONTEXT_BYTES id=%u off=0x%03x hex=%s f=%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f", id, off, hex, f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7]); }
}
bool faceWrVetoEligible(std::uintptr_t machine) {
  if (!ws::drive::wsFaceNoWr.load(std::memory_order_relaxed) || !gfOn.load() || !gfPinnedNow.load() || gfFaceAirNow.load() || stopHopRun.load() || gfWalkoffActive.load() || wsActiveNow(GetTickCount64())) return false;
  std::uintptr_t vt = *reinterpret_cast<const std::uintptr_t*>(machine);
  // M20f: cap per hold (the game re-requests WR ~3 times per frame while RT and the stick stay toward the roof; a
  // global 2000 cap ran out after ~8 s of up-sprint in total).
  return wrRequestRva(vt) == kHeroMachineVtRva && wrVetoesHold.load(std::memory_order_relaxed) < 200000;
}
std::uint64_t wrRequestDetour(std::uintptr_t machine, std::uintptr_t rdx, std::uintptr_t r8, std::uintptr_t r9) {
  if (!ws::drive::wsWrRequestDiag.load(std::memory_order_relaxed) || killed.load(std::memory_order_relaxed) || !machine) return wrRequestOrig(machine, rdx, r8, r9);
  // The original itself reads [machine+0xE1D], [machine+0x10] and [machine+0xE30] on entry/path 1, so these reads stay
  // inside the object the game already uses.
  std::uintptr_t before = *reinterpret_cast<const std::uintptr_t*>(machine + 0x70);
  std::uint64_t h0 = ws_hook_head.load(std::memory_order_acquire);
  auto* slotE30 = reinterpret_cast<std::uintptr_t*>(machine + 0xE30);
  bool heroMachine = wrRequestRva(*reinterpret_cast<const std::uintptr_t*>(machine)) == kHeroMachineVtRva;
  // M21l (log 20261126-195525 10:56:38.413, 53.940): in a hold the game was in its crawl/wall state 0xB465FB0 (from crawl
  // with RT) and asked for WR; the face veto refused it 40+ times and the hero froze until B. In the crawl family the
  // game's WR is allowed (the old WR -> WS path takes over) instead of being vetoed.
  std::uintptr_t stRva = wrRequestRva(before);
  // M21m: only the hero's own machine (owner = hero): another machine of the same class reset the crawl timer (log 173843).
  std::uintptr_t ownerP = *reinterpret_cast<const std::uintptr_t*>(machine + 0x10);
  bool isHero = heroMachine && ownerP && ownerP == gbHero.load();
  if (isHero) { gDetourStateRva.store(stRva); gHeroMachine.store(machine); }
  bool crawlFamily = stRva == 0xB465FB0 || stRva == 0xB463E40 || stRva == 0xB463C10 || stRva == 0xB4635E0 || stRva == 0xB465AB0 || stRva == 0xB4633E0;
  // M21m (log 20261128-173843 08:41:00.7-01.16, owner "S from the crawl floats"): letting the game's WR start from the
  // crawl gave the old WR-based WS (upright, off the wall). In the crawl family a WR request in a hold is refused and the
  // game alone gets one A press (crawl idle + A -> 0xB44F0A0 -> ground stand, 3/3: 192703 46.155, 08.473; 173843
  // 07.886); after 3 presses in one hold without leaving the crawl, WR is allowed (no freeze, M21l).
  bool crawlWr = false;
  if (isHero && crawlFamily && ws::drive::wsCrawlWr.load(std::memory_order_relaxed) && gfOn.load()) {
    static std::uint64_t key = ~0ull; static int presses = 0; static std::uint64_t last = 0; auto tick = GetTickCount64();
    if (key != geHoldStartMs.load()) { key = geHoldStartMs.load(); presses = 0; last = 0; }
    if (presses >= 3) crawlWr = true;
    else if (!last || tick - last >= 1000) { ++presses; last = tick; gcInjectUntilMs.store(tick + 60);
      if (gcCrawlWrLogs.fetch_add(1) < 40) msm2::writeLog("WS_CRAWL_STAND event=inject_a reason=wr_in_crawl state=0x%llx press=%d", (unsigned long long)stRva, presses); }
  }
  bool veto = faceWrVetoEligible(machine) && *slotE30 == 0 && !crawlWr;
  if (crawlWr && faceWrVetoEligible(machine) && gcCrawlWrLogs.fetch_add(1) < 20) msm2::writeLog("WS_FACE_WR_ALLOWED reason=crawl_state state=0x%llx", (unsigned long long)stRva);
  bool bBlock = !veto && *slotE30 == 0 && heroMachine && ws::drive::wsGroundEntry.load(std::memory_order_relaxed) && GetTickCount64() < geBUntilMs.load();
  if (bBlock) veto = true;
  bool sameFace = !veto && !crawlWr && *slotE30 == 0 && heroMachine && ws::drive::wsGroundEntry.load(std::memory_order_relaxed) && ws::drive::wsFaceNoWr.load(std::memory_order_relaxed) && gfOn.load() && !wsActiveNow(GetTickCount64());
  // M21h (log 20261126-180817 09:10:03-25, video failed): during a running vanilla wall state (0xB465FB0 / 0xB4519A0 /
  // WR 0xB467FD0) the game re-requested WR; the entry vetoed it and rotated the gravity while the game stayed in its wall
  // state, and the hero got stuck. A new entry is not started from these states (the WR -> WS path handles them).
  std::uintptr_t curRva = wrRequestRva(before);
  // M21n (log 20261128-175726): 0xB4519A0 is also the game's ordinary standing idle on the street; with it in this list a
  // run started from standing near a wall went to the vanilla WR (old WR-based WS, floating) instead of the entry.
  bool inWallState = curRva == 0xB465FB0 || curRva == kWrStateRva;
  bool entryCb = !veto && !sameFace && *slotE30 == 0 && heroMachine && ws::drive::wsGroundEntry.load(std::memory_order_relaxed) && ((geArmedNow.load() && !inWallState) || GetTickCount64() < geVetoUntilMs.load());
  bool holdCb = !veto && !entryCb && !sameFace && !crawlWr && *slotE30 == 0 && heroMachine && ws::drive::wsGroundEntry.load(std::memory_order_relaxed) && (ws::drive::wsEdgeWrap.load(std::memory_order_relaxed) || ws::drive::wsWrExitAssist.load(std::memory_order_relaxed)) && (gbHoldA.load() || GetTickCount64() - geLedgeWrapMs.load() < 1500);
  bool observe = !veto && !entryCb && !sameFace && !holdCb && *slotE30 == 0 && wrCtxLogs.load(std::memory_order_relaxed) < 12 && heroMachine;
  wrCtxCaptured = false;
  if (veto) { wrVetoFired = false; *slotE30 = reinterpret_cast<std::uintptr_t>(&wrVetoCallback); }
  else if (sameFace) { wrVetoFired = false; *slotE30 = reinterpret_cast<std::uintptr_t>(&wrSameFaceCallback); }
  else if (holdCb) *slotE30 = reinterpret_cast<std::uintptr_t>(&wrHoldCallback);
  else if (entryCb) { wrVetoFired = false; *slotE30 = reinterpret_cast<std::uintptr_t>(&wrEntryCallback); }
  else if (observe) *slotE30 = reinterpret_cast<std::uintptr_t>(&wrObserveCallback);
  std::uint64_t result = wrRequestOrig(machine, rdx, r8, r9);
  if (isHero) { std::uintptr_t cur = wrRequestRva(*reinterpret_cast<const std::uintptr_t*>(machine + 0x70));
    if (cur != gHeroStateRva.load(std::memory_order_relaxed)) { gHeroStateRva.store(cur); gHeroStateMs.store(GetTickCount64()); } }
  if (entryCb && *slotE30 == reinterpret_cast<std::uintptr_t>(&wrEntryCallback)) *slotE30 = 0;
  if (holdCb && *slotE30 == reinterpret_cast<std::uintptr_t>(&wrHoldCallback)) *slotE30 = 0;
  if (sameFace) { if (*slotE30 == reinterpret_cast<std::uintptr_t>(&wrSameFaceCallback)) *slotE30 = 0; if (wrVetoFired) { geSameFaceVetoes.fetch_add(1); wrVetoesHold.fetch_add(1); } }
  if (entryCb && wrCtxCaptured) wrLogContext("ground_entry", machine);
  if (observe && *slotE30 == reinterpret_cast<std::uintptr_t>(&wrObserveCallback)) *slotE30 = 0;
  if (observe) wrLogContext("street_or_other", machine);
  if (veto) { if (*slotE30 == reinterpret_cast<std::uintptr_t>(&wrVetoCallback)) *slotE30 = 0;
    if (wrVetoFired && bBlock) geBVetoes.fetch_add(1);
    else if (wrVetoFired) { wrVetoes.fetch_add(1); wrVetoesHold.fetch_add(1); wrLogContext("face_veto", machine);
      if (wrVetoLogs.fetch_add(1) < 40) msm2::writeLog("WS_FACE_WR_REFUSED machine=0x%llx state_before=0x%llx state_after=0x%llx result=0x%llx stick=%.2f,%.2f rt=%.2f count=%u",
        (unsigned long long)machine, (unsigned long long)before, (unsigned long long)*reinterpret_cast<const std::uintptr_t*>(machine + 0x70), (unsigned long long)result, wgiLx.load(), wgiLy.load(), wgiReadTarget ? float(wgiRt.load()) : -1.f, wrVetoes.load()); } }
  // M21g diagnostic (read-only): game state changes of the hero machine while a face hold is active, to identify the
  // ledge vault that the game starts at a face edge (log 20261126-173439: outer/roof edges ended in the game's own jump).
  // Also outside holds (vanilla wall crawl around corners is the reference the owner proposed), capped per session.
  if (heroMachine) { static std::atomic<unsigned> scLogs{0};
    std::uintptr_t now70 = *reinterpret_cast<const std::uintptr_t*>(machine + 0x70);
    // M21u: state of the hero-class machine (the source of WS_FACE_STATE_CHANGE); the owner-filtered gHeroStateRva did not
    // show the air state at the face-jump landing in log 20261128-225853 (no WS_FACE_JUMP_HOLD event in 23 jumps).
    if (now70 != before) { std::uintptr_t nr = wrRequestRva(now70), br = wrRequestRva(before); gHeroClassStateRva.store(nr); if (nr == 0xB44F4C0 && gfPinnedNow.load()) { edgeLeapMs.store(GetTickCount64()); lc::airMs.store(GetTickCount64()); }   // M21km; M21mq air start for the landing hand-off
      // M21mt (log 20261217-023647 17:45:21.918-17:48:39 UTC, VERIFIED-RUNTIME): an old-path WR from the hang 0xB4662B0 went
      // to 0xB4666B0 after 0.12 s (vtable 0x1414DC0, code beside HeroStateWallRunAnimToVaultable / ...ScaledAnimToPoint:
      // VERIFIED-STATIC neighbourhood, exact class UNKNOWN), the old-path hold started in it and the hero stood still at
      // y 13.95; the stuck-state cancel ended WS, a ground entry restarted it at once in the same state: 19 cancels in 3 min.
      // That change is a WR ending in the game's own move to a point, handled like the climb over the top (M21er).
      if (br == 0xB467FD0 && (nr == 0xB4507C0 || nr == 0xB4666B0)) gWrTopVaultMs.store(GetTickCount64());
      if (nr == 0xB44F0A0) { gJumpEntryTick.store(gfTickNo.load()); lcAirStart(machine); } else if (br == 0xB44F0A0) lcAirEnd(nr); 
      // M21ao (owner 2026-12-08 R1, log 20261208-072039): with the keyboard the dodge never reached the MOD (pad B only), so the
      // face could not be cancelled. The hero class machine enters 0xB451430 at each dodge (HYPOTHESIS: HeroStateRoll, its
      // descriptor function 0x12FD330 sits among the HeroStateRoll methods); during a face hold that entry counts as a B tap.
      // M21gk (run 20261211-103015 01:35:00.496, VERIFIED-RUNTIME): during the no-LB upward face fall (M21gj) the keyboard dodge
      // (ALT) took the machine 0xB44E0B0 -> 0xB44BC00 -> 0xB44E0B0 (HYPOTHESIS: the air dodge; seen once in the last 40 logs,
      // only there) and was not taken as B, so the fall went on to y 470. Entry into 0xB44BC00 also counts as a B tap.
      // M21kl (run 20261214-101702 01:27:02.034, VERIFIED-RUNTIME): in a long face fall at 30 m/s (past a building corner) ALT took
      // the machine 0xB44E0B0 -> 0xB45D9B0 -> 0xB44E0B0 and the flight went on (over 1 km). Names from the static initializers
      // (VERIFIED-STATIC): 0xB451430 HeroStateRoll, 0xB44BC00 HeroStateAirDodge, 0xB45D9B0 HeroStateTraversalDodge; all three count.
      if ((nr == 0xB451430 || nr == 0xB44BC00 || nr == 0xB45D9B0) && br != nr && ws::drive::wsDodgeCancel.load(std::memory_order_relaxed) && !killed.load() && (gbHoldA.load() || gfOn.load())) {
        wgiBTaps.fetch_add(1); static std::atomic<unsigned> dcLogs{0};
        if (dcLogs.fetch_add(1) < 40) msm2::writeLog("WS_DODGE_CANCEL event=b_tap from=0x%llx hold=%u", (unsigned long long)br, unsigned(gbHoldA.load())); }
      // M21cq / M21cq-r1 diagnostics (unit-vector and raw dumps of the mover at landings) removed in M21eu: the
      // contact layout they were for is known (X+0x160 point, X+0x16C normal; M21cr, VERIFIED-RUNTIME).
      // M21au: the post-wrap fall refusal ends when the game reaches its face idle (its ground is valid again).
      if (nr == 0xB4595E0 && geSettleUntilMs.exchange(0)) msm2::writeLog("WS_FACE_EDGE_WRAP event=settle_end reason=idle refusals=%u", geSettleRefusals.load());
      // M21el (run 20261210-012110 16:25:38.4-16:26:03, VERIFIED-RUNTIME, screenshot): walking on the face the game went
      // landing move -> 0xB44F4C0 -> 0xB453400 (its short auto traversal, back to loco in ~0.55 s in 5 earlier holds) and
      // this time on to a perch 0xB440A50 on a street lamp; the face gravity and tilted camera stayed and the stick moved
      // nothing (like the 0xB4662B0 hang of M21ej). The hold cannot run those vanilla states: entering the perch
      // 0xB440A50 or the wall hang 0xB4662B0 during a hold ends WS like B (world gravity, vanilla perch/hang).
      if ((nr == 0xB440A50 || nr == 0xB4662B0) && gfOn.load() && !killed.load()) { static std::atomic<unsigned> perchLogs{0}; wgiBTaps.fetch_add(1);
        if (perchLogs.fetch_add(1) < 20) msm2::writeLog("WS_FACE_VANILLA_STATE event=cancel_like_b state=0x%llx from=0x%llx", (unsigned long long)nr, (unsigned long long)br); }
      // M21cg diagnostic (log 20261209-022615 17:29:13.895, VERIFIED-RUNTIME): on the parapet past the top edge S+Shift went
      // 0xB4519A0 -> 0xB44E0B0 after 90 ms and a 1.9 s landing/fall loop followed without passing the M21by refusal. Every
      // entry into the fall while pinned logs the source state, plane_d and the game's ground height/flag: near ground
      // (h < 0.6) -> lower the hero onto it while walking; no ground -> a real edge.
      // M21kn (owner video 2026-12-14 19-55-32, logs 20261214-190304/-194457/-195600, VERIFIED-RUNTIME): 23 of 29 such
      // entries with no ground (ground_h 9999999, flag 2) released the face fall only 0.71-0.81 s later: the face
      // locomotion-down limit and the land carry kept the hero pinned in the air past the edge, then the 0.1 s
      // world-down window had to fill. The owner saw the lag. Such an entry now starts the face fall at once (tick).
      if (nr == 0xB44E0B0 && gfPinnedNow.load() && !gfFaceAirNow.load()) { static std::atomic<unsigned> fpLogs{0};
        { float gh = -1.f; std::uint8_t gfl = 0xFF;
          if (gbAddr > 0x5F4) { msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4); msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &gfl, 1); }
          // M21mp (logs 20261216-061823 21:24:34.687, 20261216-105252 01:59:43.555 UTC, VERIFIED-RUNTIME): falls with the ground 21 m /
          // 36 m away (not 9999999) were not taken (face fall 0.87 / 0.98 s late). Any ground >= 1.5 m away (as M21lw) counts; a fall
          // entry with ground near clears an older mark.
          // M21ms (log 20261217-021903 17:23:21.969-24.516 UTC, VERIFIED-RUNTIME): walking up the post chamfer (n 0,-0.37,-0.93) the
          // game fell with its ground 0.86-1.19 m away (flag 2); under 1.5 m no release came, the hero stood still 2.5 s and the
          // stuck-fall cancel ended WS like B. A drop past the ground-near limit (0.75 m, as the ledge rule and stuck fall) counts.
          if (std::isfinite(gh) && gh >= 0.75f && gfl == 2) gfNoGroundFallMs.store(GetTickCount64()); else gfNoGroundFallMs.store(0);
          if (fpLogs.fetch_add(1) < 80) msm2::writeLog("WS_FACE_PINNED_FALL from=0x%llx plane_d=%.3f ground_h=%.3f air_flag=%u stick=%.2f,%.2f walkoff=%u", (unsigned long long)br, gfPlaneDNow.load(), gh, unsigned(gfl), wgiLx.load(), wgiLy.load(), unsigned(gfWalkoffActive.load())); } }
      // M21cc (log 20261209 16:20:47-50, VERIFIED-RUNTIME): a side-edge walk-off without LB fell 72 m along the face gravity
      // (owner spec) and landed on a curved billboard of another building; there, not pinned, the game swapped its fall
      // 0xB44E0B0 and landing 0xB459DD0 every frame and the hero was stuck. When that swap runs >= 20 times within 1 s while
      // the hero is not pinned and not in the face air, WS is cancelled like B (world gravity back).
      { static std::uint64_t swapStart = 0; static unsigned swaps = 0; static std::atomic<unsigned> stuckLogs{0};
        const bool swap = (nr == 0xB44E0B0 && br == 0xB459DD0) || (nr == 0xB459DD0 && br == 0xB44E0B0);
        const bool loose = gfOn.load() && !gfPinnedNow.load() && !gfFaceAirNow.load() && !gfWalkoffActive.load() && !killed.load();
        const std::uint64_t tms = GetTickCount64();
        if (!swap || !loose) swaps = 0;
        else { if (!swaps || tms - swapStart > 1000) { swapStart = tms; swaps = 0; }
          if (++swaps == 20) { wgiBTaps.fetch_add(1);
            if (stuckLogs.fetch_add(1) < 20) msm2::writeLog("WS_FACE_LAND_STUCK event=cancel_like_b swaps=%u ms=%llu", swaps, (unsigned long long)(tms - swapStart)); } } }
      // M21dd (owner video 13-24-38, log 20261209-132147 04:22:58.1-23:04.1): after a face-gravity fall the hero met a
      // surface 90 deg off (n 0,0,-1, `steep_lb_not_held`), stayed pinned, and the game swapped fall 0xB44E0B0 <-> landing
      // move 0xB44FD00 every ~0.14 s for 6 s while the hero hung in a fall pose (0.4-1.1 m moved per 2 s). M21cc needs an
      // unpinned hero and 20 swaps/s. Any fall <-> landing (0xB459DD0 / 0xB44FD00) swap, pinned or not: >= 8 in 2 s with
      // < 1.5 m of travel -> cancel like B.
      // M21dd-r1 (runtime 20261209-134805 04:52:05.245): 8 swaps came in 125 ms (one per frame) right after a slope re-pin and
      // M21dd cancelled at once. The owner's hang lasted 6 s: the swapping must now last >= 1.5 s (a gap > 0.5 s restarts it).
      { static std::uint64_t winStart = 0, lastSwap = 0; static unsigned winSwaps = 0; static float winP[3]{}; static std::atomic<unsigned> hangLogs{0};
        const bool fallSwap = (nr == 0xB44E0B0 && (br == 0xB459DD0 || br == 0xB44FD00)) || (br == 0xB44E0B0 && (nr == 0xB459DD0 || nr == 0xB44FD00));
        const std::uint64_t tms = GetTickCount64(); float hp[3]{}; const std::uintptr_t htr = gfTransform.load();
        const bool active = gfOn.load() && !gfFaceAirNow.load() && !gfWalkoffActive.load() && !killed.load() && tms >= gfRepinBlendUntilMs.load();
        if (fallSwap && active && htr && msm2::readMemory(htr + 0x30, hp, 12) && std::isfinite(hp[0] + hp[1] + hp[2])) {
          const float moved0 = std::hypot(hp[0] - winP[0], hp[1] - winP[1], hp[2] - winP[2]);
          if (!winSwaps || tms - lastSwap > 500 || moved0 >= 1.5f) { winStart = tms; winSwaps = 0; std::memcpy(winP, hp, sizeof winP); }
          lastSwap = tms; const float moved = std::hypot(hp[0] - winP[0], hp[1] - winP[1], hp[2] - winP[2]);
          // M21fa (run 20261210-160309 07:04:46.9-56.9, VERIFIED-RUNTIME): after a zip landing past the lamp wall's side edge
          // the swaps came in bursts (77 in 10 s) with gaps > 0.5 s, so the window above kept restarting while the hero crept
          // 1.5 m in 10 s; the hang cancel came only after 14 s. A slow window also counts: >= 16 swaps over >= 3 s with gaps
          // up to 2 s and < 2 m of travel.
          static std::uint64_t slowStart = 0, slowLast = 0; static unsigned slowSwaps = 0; static float slowP[3]{};
          if (!slowSwaps || tms - slowLast > 2000 || std::hypot(hp[0] - slowP[0], hp[1] - slowP[1], hp[2] - slowP[2]) >= 2.f) { slowStart = tms; slowSwaps = 0; std::memcpy(slowP, hp, sizeof slowP); }
          slowLast = tms; const bool slowHang = ++slowSwaps >= 16 && tms - slowStart >= 3000;
          if (slowHang) { static std::atomic<unsigned> slowLogs{0};
            if (slowLogs.fetch_add(1) < 20) { msm2::writeLog("WS_FACE_LAND_STUCK event=slow_hang swaps=%u ms=%llu", slowSwaps, (unsigned long long)(tms - slowStart)); }
            slowSwaps = 0; }
          if ((slowHang || (++winSwaps >= 8 && tms - winStart >= 1500)) && (slowHang || moved < 1.5f)) { winSwaps = 0;
            // M21en (run 20261210-021527 17:21:21-25 and 17:23:55-58, VERIFIED-RUNTIME, external read of the mover): a walk
            // re-pin onto a 0.45 m chamfer (n 0,-0.391,0.920, 23 deg) under a slab: at rest the contact normal X+0x16C was
            // 0,-1,0 (the slab underside 0.15 m above), the air flag 1/2, and the hang cancel ended WS (world gravity, the
            // hero fell to the street). A hang within 8 s of a shallow (<= 50 deg) face transfer goes back to the face it
            // came from instead, once; a second hang within 10 s still cancels like B.
            const std::uint64_t trMs = geTransferMs.load(); float fn[3]; for (int i = 0; i < 3; ++i) fn[i] = geFromN[i].load();
            if (faceWayBack(hp, tms, 8000)) {
              if (hangLogs.fetch_add(1) < 20) msm2::writeLog("WS_FACE_LAND_STUCK event=hang_way_back n=%.3f,%.3f,%.3f since_transfer_ms=%llu ms=%llu moved_m=%.2f", fn[0], fn[1], fn[2], (unsigned long long)(tms - trMs), (unsigned long long)(tms - winStart), moved); }
            // M21nb (log 20261217-053430 20:46:41.741-47.300 UTC, VERIFIED-RUNTIME): a face fall along +z slid along a side face
            // (n 0.937,0,-0.349, 69 deg) into the inside corner with it; at the landing the probe saw that face 8 of 9, but the
            // landing settle moved the hero and the probe turned mixed (3 of 9) before the 150 ms stability, so no transfer:
            // 95 JumpLandIdle/Fall swaps in 5.5 s (ground 0, flag 1), then the hang cancel like B. A hang within 3 s and
            // 1.5 m of such a steep majority now transfers to that face once (the air steep transfer's target), instead.
            else if (static std::uint64_t smUsed = 0; gSteepMajMs.load() && tms - gSteepMajMs.load() < 3000 && smUsed != gSteepMajMs.load() &&
                     std::hypot(hp[0] - gSteepMajP[0], hp[1] - gSteepMajP[1], hp[2] - gSteepMajP[2]) < 1.5f && !geTransfer.load() && !gePivot.on.load()) {
              smUsed = gSteepMajMs.load();
              if (!geTransfer.exchange(true)) { for (int i = 0; i < 3; ++i) { geP[i].store(gSteepMajP[i]); geN[i].store(gSteepMajN[i]); }
                geVetoUntilMs.store(tms + 1500); geReqSeq.fetch_add(1); gfRepinBlendUntilMs.store(tms + 600); }
              if (hangLogs.fetch_add(1) < 20) msm2::writeLog("WS_FACE_LAND_STUCK event=hang_steep_transfer n=%.3f,%.3f,%.3f point=%.3f,%.3f,%.3f since_probe_ms=%llu moved_m=%.2f", gSteepMajN[0], gSteepMajN[1], gSteepMajN[2], gSteepMajP[0], gSteepMajP[1], gSteepMajP[2], (unsigned long long)(tms - gSteepMajMs.load()), moved); }
            else { wgiBTaps.fetch_add(1);
            if (hangLogs.fetch_add(1) < 20) msm2::writeLog("WS_FACE_LAND_STUCK event=hang_cancel_like_b swaps=8 ms=%llu moved_m=%.2f pinned=%u", (unsigned long long)(tms - winStart), moved, unsigned(gfPinnedNow.load())); } } }
        else if (!active) winSwaps = 0; } }
    if (now70 != before && scLogs.fetch_add(1) < 400) { std::uintptr_t bv = 0, av = 0; if (before) msm2::readMemory(before, &bv, 8); if (now70) msm2::readMemory(now70, &av, 8);
      unsigned st = gfWalkoffActive.load() ? 1u : stopHopRun.load() ? 3u : gfFaceAirNow.load() ? 2u : gfPinnedNow.load() ? 0u : 4u;
      msm2::writeLog("WS_FACE_STATE_CHANGE from=0x%llx from_vt=0x%llx to=0x%llx to_vt=0x%llx hold=%u face_state=%s lb=%u stick=%.2f,%.2f rt=%.2f read_only=1",
        (unsigned long long)wrRequestRva(before), (unsigned long long)wrRequestRva(bv), (unsigned long long)wrRequestRva(now70), (unsigned long long)wrRequestRva(av),
        unsigned(gfOn.load() || gbHoldA.load()), FaceWrEvidence::stateName(st), unsigned(wgiLbDown.load()), wgiLx.load(), wgiLy.load(), wgiReadTarget ? float(wgiRt.load()) : -1.f); } }
  std::uint64_t h1 = ws_hook_head.load(std::memory_order_acquire);
  if (h1 == h0 || h1 - h0 > 64) return result;
  std::uint32_t thread = GetCurrentThreadId(); bool init = false, entry = false; std::uintptr_t initSelf = 0;
  for (std::uint64_t i = h0; i < h1; ++i) { const auto& slot = ws_hook_slots[i & (ws::capture::capacity - 1)];
    if (slot.thread != thread) continue;
    if (slot.kind == 0) { init = true; initSelf = slot.self; } else if (slot.kind == 1) entry = true; }
  if (init && veto && wrVetoFired && wrVetoIgnored.fetch_add(1) < 20) msm2::writeLog("WS_FACE_WR_VETO_IGNORED machine=0x%llx reason=wr_init_despite_callback_false", (unsigned long long)machine);
  if (!init || wrRequestLogs.fetch_add(1) >= 60) return result;
  std::uintptr_t owner = *reinterpret_cast<const std::uintptr_t*>(machine + 0x10), after = *reinterpret_cast<const std::uintptr_t*>(machine + 0x70);
  std::uintptr_t callback = *reinterpret_cast<const std::uintptr_t*>(machine + 0xE30), vt = *reinterpret_cast<const std::uintptr_t*>(machine);
  std::uintptr_t beforeVt = 0, afterVt = 0; if (before) msm2::readMemory(before, &beforeVt, 8); if (after) msm2::readMemory(after, &afterVt, 8);
  unsigned state = gfWalkoffActive.load() ? 1u : stopHopRun.load() ? 3u : gfFaceAirNow.load() ? 2u : gfPinnedNow.load() ? 0u : 4u;
  msm2::writeLog("WS_WR_REQUEST machine=0x%llx machine_vt_rva=0x%llx owner=0x%llx state_before=0x%llx state_before_vt_rva=0x%llx state_after=0x%llx state_after_vt_rva=0x%llx init_self=0x%llx entry=%u callback_e30=0x%llx callback_rva=0x%llx result=0x%llx hold=%u face_state=%s stick=%.2f,%.2f rt=%.2f read_only=1",
    (unsigned long long)machine, (unsigned long long)wrRequestRva(vt), (unsigned long long)owner, (unsigned long long)before, (unsigned long long)wrRequestRva(beforeVt), (unsigned long long)after, (unsigned long long)wrRequestRva(afterVt),
    (unsigned long long)initSelf, unsigned(entry), (unsigned long long)callback, (unsigned long long)wrRequestRva(callback), (unsigned long long)result, unsigned(gfOn.load()), FaceWrEvidence::stateName(state),
    wgiLx.load(), wgiLy.load(), wgiReadTarget ? float(wgiRt.load()) : -1.f);
  return result;
}
void wrRequestInstall(std::uintptr_t image, std::size_t imageSize) {
  if (!image || imageSize <= kWrRequestRva + 64) return;
  wrRequestImage = image; wrRequestImageSize = imageSize;
  if (ws::settings::surfaceRays.load()) { rayQ.configure(image); camClearImage = image; raysOn.store(rayQ.enabled()); }   // M21hy
  auto t = image + kWrRequestRva; unsigned char code[64]{}; char hash[65]{};
  DWORD64 fb = 0; auto* fe = RtlLookupFunctionEntry(t, &fb, nullptr);
  bool ok = fe && fb == image && fe->BeginAddress == kWrRequestRva && msm2::readMemory(t, code, sizeof code) && sha256(code, sizeof code, hash) && !std::strcmp(hash, kWrRequestSha);
  if (ok) ok = MH_CreateHook(reinterpret_cast<void*>(t), reinterpret_cast<void*>(&wrRequestDetour), reinterpret_cast<void**>(&wrRequestOrig)) == MH_OK && MH_EnableHook(reinterpret_cast<void*>(t)) == MH_OK;
  msm2::writeLog("WS_WR_REQUEST_HOOK installed=%u rva=0x36825e0 sha256=%s enabled=%u read_only=1", unsigned(ok), hash[0] ? hash : "none", unsigned(ws::drive::wsWrRequestDiag.load()));
}
void gmInstall(std::uintptr_t image, std::size_t imageSize) {
  if (!image || imageSize <= kMoverRva + 64) return;
  auto t = image + kMoverRva; unsigned char code[64]{}; char hash[65]{};
  DWORD64 fb = 0; auto* fe = RtlLookupFunctionEntry(t, &fb, nullptr);
  bool ok = fe && fb == image && fe->BeginAddress == kMoverRva && msm2::readMemory(t, code, sizeof code) && sha256(code, sizeof code, hash) && !std::strcmp(hash, kMoverSha);
  if (ok) ok = MH_CreateHook(reinterpret_cast<void*>(t), reinterpret_cast<void*>(&gmDetour), reinterpret_cast<void**>(&gmOrig)) == MH_OK && MH_EnableHook(reinterpret_cast<void*>(t)) == MH_OK;
  msm2::writeLog("WS_MOVER_HOOK installed=%u rva=0x3519e10 sha256=%s enabled=%u", unsigned(ok), hash[0] ? hash : "none", unsigned(ws::drive::wsGravityMover.load()));
}
void gfStartThread() { if (!gfThreadRunning.exchange(true)) { if (HANDLE h = CreateThread(nullptr, 0, gfThread, nullptr, 0, nullptr)) CloseHandle(h); else gfThreadRunning.store(false);
    kbStartOnce(); } }
// M20c: read-only scan for direct calls/jumps to the state-transition helper RVA 0x367E5B0 (the function whose calls
// start WR Init/Entry, analysis/M20B_OWNER_RESULT_20261126.md). Logs every E8/E9 rel32 site in executable sections with
// its pdata function, and dumps up to 0x200 bytes before each of the first 12 sites. Background thread, once. Log only.
DWORD WINAPI wrCallerScan(void* imgp) {
  auto image = reinterpret_cast<std::uintptr_t>(imgp); const std::uintptr_t target = image + 0x367E5B0;
  auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image); auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
  auto* sec = IMAGE_FIRST_SECTION(nt); unsigned sites = 0;
  for (unsigned i = 0; i < nt->FileHeader.NumberOfSections && sites < 64; ++i) { if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
    auto* b = reinterpret_cast<const unsigned char*>(image + sec[i].VirtualAddress); std::size_t n = sec[i].Misc.VirtualSize; if (n < 5) continue;
    for (std::size_t k = 0; k + 5 <= n && sites < 64; ++k) { unsigned char op = b[k]; if (op != 0xE8 && op != 0xE9) continue;
      std::int32_t rel; std::memcpy(&rel, b + k + 1, 4); std::uintptr_t at = reinterpret_cast<std::uintptr_t>(b + k);
      if (at + 5 + std::intptr_t(rel) != target) continue;
      ++sites; DWORD64 fb = 0; auto* fe = RtlLookupFunctionEntry(at, &fb, nullptr); bool pd = fe && fb == image;
      std::uintptr_t rva = at - image, fbeg = pd ? fe->BeginAddress : 0, fend = pd ? fe->EndAddress : 0;
      msm2::writeLog("WS_WR_TRANSITION_CALLER site_rva=0x%llx op=%s func_begin=0x%llx func_end=0x%llx pdata=%u", (unsigned long long)rva, op == 0xE8 ? "call" : "jmp", (unsigned long long)fbeg, (unsigned long long)fend, unsigned(pd));
      if (sites <= 12) { std::uintptr_t from = rva > 0x200 ? rva - 0x200 : 0; if (pd && from < fbeg) from = fbeg;
        for (std::uintptr_t a = from; a < rva + 0x10; a += 32) { unsigned char buf[32]{}; std::size_t m = std::min<std::uintptr_t>(32, rva + 0x10 - a); if (!msm2::readMemory(image + a, buf, m)) break;
          char hex[65]{}; for (std::size_t j = 0; j < m; ++j) std::snprintf(hex + 2 * j, 3, "%02x", buf[j]);
          msm2::writeLog("WS_WR_TRANSITION_BYTES site_rva=0x%llx rva=0x%llx hex=%s", (unsigned long long)rva, (unsigned long long)a, hex); } } } }
  msm2::writeLog("WS_WR_TRANSITION_SCAN target_rva=0x367e5b0 direct_sites=%u capped=%u read_only=1", sites, unsigned(sites >= 64));
  return 0;
}
// Transform::SetPosition: template AOB "0F 10 51 ?? 4C 8B C1", exactly one match in executable sections, and the match
// must be a pdata function begin. Background thread, once.
DWORD WINAPI spResolve(void* imgp) {
  auto image = reinterpret_cast<std::uintptr_t>(imgp); std::size_t count = 0; std::uintptr_t only = 0;
  auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image); auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
  auto* sec = IMAGE_FIRST_SECTION(nt);
  static const int pat[7] = {0x0F, 0x10, 0x51, -1, 0x4C, 0x8B, 0xC1};
  for (unsigned i = 0; i < nt->FileHeader.NumberOfSections && count < 4; ++i) { if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
    auto* b = reinterpret_cast<const unsigned char*>(image + sec[i].VirtualAddress); std::size_t n = sec[i].Misc.VirtualSize; if (n < 8) continue;
    for (std::size_t k = 0; k + 7 <= n;) { auto* hit = static_cast<const unsigned char*>(std::memchr(b + k, 0x0F, n - 7 - k + 1)); if (!hit) break; k = std::size_t(hit - b);
      bool m = true; for (int j = 1; j < 7 && m; ++j) m = pat[j] < 0 || hit[j] == pat[j];
      if (m) { ++count; only = reinterpret_cast<std::uintptr_t>(hit); } ++k; } }
  DWORD64 fb = 0; auto* f = count == 1 ? RtlLookupFunctionEntry(only, &fb, nullptr) : nullptr;
  bool begin = f && fb == image && image + f->BeginAddress == only;
  unsigned char pre = count == 1 ? *reinterpret_cast<const unsigned char*>(only - 1) : 0;
  bool leaf = count == 1 && !f && (pre == 0xCC || pre == 0xC3 || pre == 0x90);
  bool ok = count == 1 && (begin || leaf);
  if (ok) spFn.store(reinterpret_cast<SetPosFn>(only));
  char hex[3 * 48 + 1]{}; if (count == 1) for (int i = 0; i < 48; ++i) std::snprintf(hex + 3 * i, 4, "%02x ", reinterpret_cast<const unsigned char*>(only - 16)[i]);
  msm2::writeLog("WS_SET_POSITION_RESOLVE matches=%zu rva=0x%llx pdata_entry=%u pdata_begin=%u leaf_prev_byte=0x%02x admitted=%u bytes_from_minus16=%s", count, (unsigned long long)(count == 1 ? only - image : 0), unsigned(f != nullptr), unsigned(begin), pre, unsigned(ok), hex);
  return 0;
}
std::uintptr_t sgDetour(std::uintptr_t rcx, std::uintptr_t rdx, std::uintptr_t r8, std::uintptr_t r9) {
  std::uint32_t sub[4] = {0, 0, 0, 0};
  bool doSub = sgSubActive.load(std::memory_order_relaxed) && rcx == sgSubBlock.load(std::memory_order_relaxed) && rcx;
  // M10p: ground contact by the game itself. In the air phase the game passing an up that turns toward vertical while the
  // hero's vertical speed is ~0 means it landed: stop substituting in this frame and let the game blend to its gravity.
  // (also when locked: a landing ends the lock)
  if (doSub && sgAirPhase.load(std::memory_order_relaxed)) { std::uint32_t inb[3];
    if (msm2::readMemory(rdx, inb, sizeof inb)) { float in[3]; std::memcpy(in, inb, 12); float sb[3]; for (int i = 0; i < 3; ++i) { std::uint32_t b = sgSubBits[i].load(); std::memcpy(&sb[i], &b, 4); }
      // M10q: with the position force the game's own up turning vertical is its timed reset, not a landing (the model
      // keeps the vertical speed small), so only a surface the game itself attaches to (another non-vertical up) ends it.
      bool force = gfOn.load(std::memory_order_relaxed);
      bool otherWall = std::isfinite(in[1]) && std::fabs(in[1]) < 0.9f && in[0] * sb[0] + in[1] * sb[1] + in[2] * sb[2] < 0.95f;
      // M21 (log 20261126-141647): during the 1 s B return (sbBlendQpc) this rule ended the blend after 0.1 s as
      // "landed_game" and the body stayed tilted on the wall normal for 12 s; the B return always runs to the end.
      bool vertical = !force && !sbBlendQpc.load(std::memory_order_relaxed) && !sgLocked.load(std::memory_order_relaxed) && std::isfinite(in[1]) && in[1] > sb[1] + 0.05f && std::fabs(sgLastVy.load(std::memory_order_relaxed)) < 2.f;
      // M10z-r10 (log Wall_Jump): the air A action (web zip) set another up and ended the hold; with the force the
      // face stays the ground until a new WS or B, so another surface no longer ends it.
      if ((otherWall && !force) || vertical) { doSub = false; sgSubActive.store(false); sgGameLanded.store(true); } } }
  if (doSub) geTurnStep();   // M21gm
  if (doSub) { sub[0] = sgSubBits[0].load(); sub[1] = sgSubBits[1].load(); sub[2] = sgSubBits[2].load(); sgSubCalls.fetch_add(1, std::memory_order_relaxed); }
  auto r = sgOrig(rcx, doSub ? reinterpret_cast<std::uintptr_t>(sub) : rdx, r8, r9);
  if (doSub && sgAirPhase.load(std::memory_order_relaxed)) sbBlendStep();   // M10q (after the original)
  // M10l: M10k's chain block was not a setter block. Hero identification: the first block that receives a non-vertical up
  // (|y| < 0.9; only a character on a wall/ceiling, i.e. the crawling hero) becomes the hero block for the session.
  if (rcx && !doSub) { float in[3]{}; if (msm2::readMemory(rdx, in, sizeof in) && std::isfinite(in[1]) && std::fabs(in[1]) < 0.9f) {
      if (!sgHeroByUp.load()) { sgHeroByUp.store(rcx); sgHeroBlock.store(rcx); gbFound.store(rcx);
        msm2::writeLog("WS_SET_GRAVITY_HERO_ID block=0x%llx game_up=%.3f,%.3f,%.3f (first non-vertical up)", (unsigned long long)rcx, in[0], in[1], in[2]);
        static std::uintptr_t chainHero = 0; if (chainHero != gbHero.load()) { chainHero = gbHero.load();
          if (HANDLE h = CreateThread(nullptr, 0, gbChainFind, reinterpret_cast<void*>(rcx), 0, nullptr)) { SetThreadPriority(h, THREAD_PRIORITY_LOWEST); CloseHandle(h); } } }
      else if (rcx != sgHeroByUp.load() && sgOtherLogs.fetch_add(1) < 20) msm2::writeLog("WS_SET_GRAVITY_OTHER_NONVERTICAL block=0x%llx up=%.3f,%.3f,%.3f", (unsigned long long)rcx, in[0], in[1], in[2]); } }
  if (rcx && rcx == sgHeroBlock.load(std::memory_order_relaxed) && sgHeroLogs.load() < 80) { float in[3]{}; if (msm2::readMemory(rdx, in, sizeof in)) {
      static float last[3] = {9, 9, 9}; if (std::fabs(in[0] - last[0]) + std::fabs(in[1] - last[1]) + std::fabs(in[2] - last[2]) > 0.02f || doSub) { last[0] = in[0]; last[1] = in[1]; last[2] = in[2];
        sgHeroLogs.fetch_add(1); msm2::writeLog("WS_SET_GRAVITY_HERO game_up=%.3f,%.3f,%.3f substituted=%u ws=%u since_ws_ms=%lld", in[0], in[1], in[2], unsigned(doSub),
          unsigned(engagedManager.load() != 0 && GetTickCount64() - lastWsMs.load() < 150), lastWsMs.load() ? (long long)(GetTickCount64() - lastWsMs.load()) : -1ll); } } }
  sgCalls.fetch_add(1, std::memory_order_relaxed); sgLast.store(rcx);
  { unsigned nn = sgDistinct.load(); for (unsigned i = 0; i < nn && i < 24; ++i) if (sgSeen[i] == rcx) { sgCount[i].fetch_add(1, std::memory_order_relaxed); break; } }
  bool known = false; unsigned n = sgDistinct.load(); for (unsigned i = 0; i < n && i < 24; ++i) known |= sgSeen[i] == rcx;
  if (!known && n < 24) { sgSeen[n] = rcx; sgDistinct.store(n + 1); float f[9]{}; float in[3]{}; bool rf = msm2::readMemory(rcx, f, sizeof f); bool ri = msm2::readMemory(rdx, in, sizeof in);
    msm2::writeLog("WS_SET_GRAVITY call=%llu block=0x%llx input_read=%u input=%.3f,%.3f,%.3f block_read=%u f=%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f thread=%lu",
      (unsigned long long)sgCalls.load(), (unsigned long long)rcx, unsigned(ri), in[0], in[1], in[2], unsigned(rf), f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8], (unsigned long)GetCurrentThreadId()); }
  return r;
}
// M10i: MinHook refused this entry (MH_ERROR_UNSUPPORTED_FUNCTION: VEX prefix c5 fb 10 02 = vmovsd xmm0,[rdx];
// c5 fa 10 15 <disp32> = vmovss xmm2,[rip+disp32]). Exact-prefix manual hook: the first 12 bytes (these two
// instructions, verified byte-exact apart from disp32) move to a trampoline allocated within +-2 GiB, the RIP-relative
// displacement is recomputed, and the trampoline jumps back to entry+12. The entry gets `jmp rel32` to a near relay
// that jumps to sgDetour; 7 NOPs pad the 12 bytes. Restored byte-exact on stop.
unsigned char sgSaved[12]{}; std::uintptr_t sgEntry{}; unsigned char* sgNear{};
unsigned char* sgAllocNear(std::uintptr_t target) {
  SYSTEM_INFO si{}; GetSystemInfo(&si); const std::uintptr_t gran = si.dwAllocationGranularity;
  for (std::uintptr_t d = gran; d < 0x60000000ull; d += gran) for (int sgn = -1; sgn <= 1; sgn += 2) {
    std::uintptr_t a = sgn < 0 ? (target > d ? (target - d) & ~(gran - 1) : 0) : ((target + d) & ~(gran - 1)); if (!a) continue;
    if (void* p = VirtualAlloc(reinterpret_cast<void*>(a), 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return static_cast<unsigned char*>(p); }
  return nullptr;
}
bool sgManualHook(std::uintptr_t t, void* detour, void** original, const char*& why) {
  const unsigned char* c = reinterpret_cast<const unsigned char*>(t);
  static const unsigned char kI1[4] = {0xc5, 0xfb, 0x10, 0x02}; static const unsigned char kI2[4] = {0xc5, 0xfa, 0x10, 0x15};
  if (std::memcmp(c, kI1, 4) || std::memcmp(c + 4, kI2, 4)) { why = "prefix_mismatch"; return false; }
  std::int32_t disp; std::memcpy(&disp, c + 8, 4); std::uintptr_t abs = t + 12 + std::intptr_t(disp);
  auto* n = sgAllocNear(t); if (!n) { why = "no_near_memory"; return false; }
  // trampoline at n+0: i1 (4) + i2 (8, new disp) + jmp [rip+0] abs64 (14) ; relay at n+64: jmp [rip+0] detour
  std::memcpy(n, c, 4); std::memcpy(n + 4, kI2, 4);
  std::intptr_t nd = std::intptr_t(abs) - std::intptr_t(n + 12); if (nd > INT32_MAX || nd < INT32_MIN) { VirtualFree(n, 0, MEM_RELEASE); why = "disp_range"; return false; }
  std::int32_t nd32 = std::int32_t(nd); std::memcpy(n + 8, &nd32, 4);
  n[12] = 0xff; n[13] = 0x25; std::memset(n + 14, 0, 4); std::uintptr_t back = t + 12; std::memcpy(n + 18, &back, 8);
  n[64] = 0xff; n[65] = 0x25; std::memset(n + 66, 0, 4); auto det = reinterpret_cast<std::uintptr_t>(detour); std::memcpy(n + 70, &det, 8);
  std::intptr_t rel = std::intptr_t(n + 64) - std::intptr_t(t + 5); if (rel > INT32_MAX || rel < INT32_MIN) { VirtualFree(n, 0, MEM_RELEASE); why = "relay_range"; return false; }
  unsigned char patch[12]; patch[0] = 0xe9; std::int32_t r32 = std::int32_t(rel); std::memcpy(patch + 1, &r32, 4); std::memset(patch + 5, 0x90, 7);
  DWORD old = 0; if (!VirtualProtect(reinterpret_cast<void*>(t), 12, PAGE_EXECUTE_READWRITE, &old)) { VirtualFree(n, 0, MEM_RELEASE); why = "protect"; return false; }
  std::memcpy(sgSaved, c, 12); *original = n;
  // write the tail first, then the 4 bytes that start the jump, so no thread sees a half-written jump target
  std::memcpy(reinterpret_cast<void*>(t + 4), patch + 4, 8); std::memcpy(reinterpret_cast<void*>(t), patch, 4);
  DWORD tmp = 0; VirtualProtect(reinterpret_cast<void*>(t), 12, old, &tmp); FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(t), 12);
  sgEntry = t; sgNear = n; why = "ok"; return true;
}
void sgManualUnhook() {
  if (!sgEntry) { return; }
  DWORD old = 0;
  if (VirtualProtect(reinterpret_cast<void*>(sgEntry), 12, PAGE_EXECUTE_READWRITE, &old)) { std::memcpy(reinterpret_cast<void*>(sgEntry), sgSaved, 12); DWORD tmp = 0;
    VirtualProtect(reinterpret_cast<void*>(sgEntry), 12, old, &tmp); FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(sgEntry), 12); }
  sgEntry = 0;   // trampoline memory stays allocated (a thread may still be inside it)
}
void sgInstall(std::uintptr_t image, std::size_t imageSize) {
  if (!image || imageSize <= kSetGravityRva + 79) return;
  auto t = image + kSetGravityRva; unsigned char code[79]{}; char hash[65]{};
  bool ok = msm2::readMemory(t, code, sizeof code) && sha256(code, sizeof code, hash) && !std::strcmp(hash, kSetGravitySha);
  const char* why = ok ? "" : "sha_mismatch";
  if (ok) ok = sgManualHook(t, reinterpret_cast<void*>(&sgDetour), reinterpret_cast<void**>(&sgOrig), why);
  if (ok) sgTarget = reinterpret_cast<void*>(t);
  if (ok) { if (HANDLE h = CreateThread(nullptr, 0, spResolve, reinterpret_cast<void*>(image), 0, nullptr)) CloseHandle(h); }
  msm2::writeLog("WS_SET_GRAVITY_HOOK installed=%u method=manual_vex_prefix result=%s rva=0x35132a0 sha256=%s pass_through=1", unsigned(ok), why, hash[0] ? hash : "none");
}
// M10c-r2: M10c ran this search on the 100 ms worker; ~10k bases every 3 s stalled that worker for tens of seconds and
// broke the WS camera/orientation. The search now runs on its own low-priority thread, yields every 64 bases, and
// only runs again when the stored block stops matching (or the hero/Transform changes).
DWORD WINAPI gbSearch(void*) {
  static std::uintptr_t q[0x400], q2[0x80];
  while (!killed.load()) {
    auto hero = gbHero.load(), tr = gbTransform.load();
    if (!hero || gbFound.load() || sgHeroByUp.load()) { Sleep(1000); continue; }
    unsigned bases = 0; std::uintptr_t found = 0; std::uintptr_t roots[2] = {tr, hero};
    for (int r = 0; r < 2 && !found && !killed.load(); ++r) { auto root = roots[r]; if (!root) continue; std::uintptr_t g = 0;
      if (gbChain(root, g)) { found = g; break; }
      if (!msm2::readMemory(root, q, sizeof q)) continue;
      for (unsigned i = 0; i < 0x400 && !found; ++i) { auto t = q[i]; if (!velReadable(t)) continue; if ((++bases & 63) == 0) Sleep(1);
        if (gbChain(t, g)) { found = g; if (gbLogs++ < 20) msm2::writeLog("WS_GRAVITY_BLOCK found root=%s slot=0x%x level=1 g=0x%llx", r ? "hero" : "transform", i * 8, (unsigned long long)g); break; }
        if (!msm2::readMemory(t, q2, sizeof q2)) continue;
        for (unsigned j = 0; j < 0x80; ++j) { auto u = q2[j]; if (!velReadable(u)) continue; if ((++bases & 63) == 0) Sleep(1);
          if (gbChain(u, g)) { found = g; if (gbLogs++ < 20) msm2::writeLog("WS_GRAVITY_BLOCK found root=%s slot=0x%x slot2=0x%x level=2 g=0x%llx", r ? "hero" : "transform", i * 8, j * 8, (unsigned long long)g); break; } } } }
    if (found && !sgHeroByUp.load()) { gbFound.store(found); sgHeroBlock.store(found); }
    else { static unsigned miss = 0; if (miss++ < 10) msm2::writeLog("WS_GRAVITY_BLOCK not_found bases=%u", bases); Sleep(10000); }
  }
  return 0;
}
// M21p (log 20261128-194655, test 4): after a reload the full scan below took > 10 s (it finished only after the setter
// identified the block at the first WR exit), so the first wall contact took the vanilla WR (float). In every log where
// the scan found the hero block it was via hero+0x80 -> +0x378 -> gbChain, and it matched WS_SET_GRAVITY_HERO_ID each
// time it was checked (OBSERVED-CORRELATION, analysis/M21P_FIRST_ENTRY_20261128.md). Try that path first, on every
// worker tick while no block is known; the vanilla-matrix check in gbChain stays the acceptance gate.
bool gbFastPath(std::uintptr_t hero, std::uintptr_t& g) { std::uintptr_t t = 0, u = 0;
  return hero && msm2::readMemory(hero + 0x80, &t, 8) && velReadable(t) && msm2::readMemory(t + 0x378, &u, 8) && velReadable(u) && gbChain(u, g); }
// M21q (log 20261128-200809, test 4): after a reload the path above failed again, while the M21o chain scan found, in both
// reload logs (20261128-194655 and -200809), [[hero+0x80]+0x328] == [[hero+0x68]+0x298] == block-0x5F4 (VERIFIED-RUNTIME,
// 2 of 2 samples). Accepted only when both independent paths agree and the block holds a finite unit up row.
std::uintptr_t gbRead2(std::uintptr_t b, unsigned o1, unsigned o2) { std::uintptr_t t = 0, u = 0;
  if (!b || !msm2::readMemory(b + o1, &t, 8) || !velReadable(t) || !msm2::readMemory(t + o2, &u, 8) || !velReadable(u)) return 0;
  return u; }
bool gbFastPath2(std::uintptr_t hero, std::uintptr_t& g) { auto a = gbRead2(hero, 0x80, 0x328), b = gbRead2(hero, 0x68, 0x298);
  if (!a || a != b) return false;
  float f[9];
  if (!msm2::readMemory(a + 0x5F4, f, sizeof f)) return false;
  for (float x : f) if (!std::isfinite(x)) return false;
  float l = f[3] * f[3] + f[4] * f[4] + f[5] * f[5];
  if (l < 0.9f || l > 1.1f) return false;
  g = a + 0x5F4;
  return true; }
void gbDiscover(const msm2::Snapshot& hero, std::uint64_t now) {
  rayQ.setHero(hero.hero);   // M21nv
  if (gbHero.load() != hero.hero || gbTransform.load() != hero.transform) { gbHero.store(hero.hero); gbTransform.store(hero.transform); if (!gbActive) { gbFound.store(0); sgHeroByUp.store(0); sgHeroBlock.store(0); } }
  if (!gbActive && !gbFound.load() && !sgHeroByUp.load()) { std::uintptr_t g = 0; static std::uintptr_t missHero = 0; static std::uint64_t missSince = 0;
    if (gbFastPath(hero.hero, g)) { gbFound.store(g); sgHeroBlock.store(g); gbLastScan = 0;
      static unsigned fastLogs = 0; if (fastLogs++ < 20) msm2::writeLog("WS_GRAVITY_BLOCK found root=hero slot=0x80 slot2=0x378 level=2 fast=1 g=0x%llx", (unsigned long long)g); }
    else if (gbFastPath2(hero.hero, g)) { gbFound.store(g); sgHeroBlock.store(g); gbLastScan = 0;
      static unsigned fastLogs2 = 0; if (fastLogs2++ < 20) msm2::writeLog("WS_GRAVITY_BLOCK found root=hero paths=0x80/0x328,0x68/0x298 fast=2 g=0x%llx", (unsigned long long)g); }
    else if (hero.hero) { if (missHero != hero.hero) { missHero = hero.hero; missSince = now; }
      else if (missSince && now - missSince > 2000) { missSince = 0; std::uintptr_t t = 0; msm2::readMemory(hero.hero + 0x80, &t, 8);
        msm2::writeLog("WS_GRAVITY_BLOCK fast_miss hero=0x%llx h80=0x%llx u378=0x%llx p328=0x%llx p298=0x%llx read_only=1", (unsigned long long)hero.hero, (unsigned long long)t,
          (unsigned long long)gbRead2(hero.hero, 0x80, 0x378), (unsigned long long)gbRead2(hero.hero, 0x80, 0x328), (unsigned long long)gbRead2(hero.hero, 0x68, 0x298)); } } }
  if (!gbThread.exchange(true)) { if (HANDLE h = CreateThread(nullptr, 0, gbSearch, nullptr, 0, nullptr)) { SetThreadPriority(h, THREAD_PRIORITY_LOWEST); CloseHandle(h); }
    if (HANDLE h2 = CreateThread(nullptr, 0, lcThread, nullptr, 0, nullptr)) { SetThreadPriority(h2, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(h2); } }
  if (now - gbLastScan < 1000) { gbAddr = gbFound.load(); return; }
  gbLastScan = now;
  // M10k: the game itself sets other up vectors for the hero block (M10j: bursts of calls), so a found block stays until
  // the hero/Transform changes or the memory becomes unreadable; it no longer has to hold the vanilla pattern.
  auto g = gbFound.load(); if (g && !gbActive) { float f[9]; if (!msm2::readMemory(g, f, sizeof f)) { gbFound.store(0); g = 0; } }
  if (!g && sgDistinct.load() == 1) { float f[9]; auto c = sgSeen[0]; if (msm2::readMemory(c, f, sizeof f) && gbIsVanilla(f)) { g = c; gbFound.store(c);
    static bool once = false; if (!once) { once = true; msm2::writeLog("WS_GRAVITY_BLOCK from_setter g=0x%llx", (unsigned long long)c); } } }
  gbAddr = g;
}
void gbWrite(const float* v) { MEMORY_BASIC_INFORMATION mb{};
  if (!gbAddr || !VirtualQuery(reinterpret_cast<void*>(gbAddr), &mb, sizeof mb) || (mb.Protect & 0xff) != PAGE_READWRITE) return;
  auto* f = reinterpret_cast<volatile float*>(gbAddr); for (int i = 0; i < 9; ++i) f[i] = v[i]; }
// M10o (owner, log 20261107-231255): (1) upright frames at the jump: the hold started 180-250 ms after WallRun Deinit;
// (2) slow / wrong releases from the speed rule (also mid-air at the apex, C-3); (3) short WS sessions had no sampled
// normal (C-4); (4) the camera returned to vanilla at the jump (also flipped the stick mapping, C-2).
// Now: hold armed already during WS (setter input substitution with the WallRun normal; the game itself sets that up at WS
// start), so there is no gap at the jump; after the WS the block is also written each tick. Ends: new WS (continues with
// the new wall), landing (world vertical speed jumps from < -3 m/s to > -0.7 m/s between samples), or 3 s.
// gbHoldA keeps the WS camera for the whole hold.
std::atomic<bool> gbHoldA{false}; int gbState{0};   // 0 off, 1 armed during WS, 2 air hold, 3 blend back to vanilla
// M10p (owner): full hold 8 s, then a 2 s blend back (up turns from the wall normal to world up; body follows); web swing
// (RT held in the air) keeps the hold; L3 click during WS locks the gravity (no timeout / sprint-release end) until a new
// WS or a landing; ground landing = the game's own up change with vertical speed ~0 (setter detour, same frame) or the
// vertical-speed stop, both end at once.
std::uint64_t gbBlendStart{}; float gbN[3]{}, gbFrom[3]{0, 1, 0}, gbPlane[3]{}, gbPlaneStandoff{-1.f}; bool gbPlaneFromWall{}; unsigned gbL3Seen{}; std::uint64_t gbAPresses{};
void gbSetUp(const float* up) { float want[9] = {-up[0], -up[1], -up[2], up[0], up[1], up[2], up[0], up[1], up[2]}; gbWrite(want);
  for (int i = 0; i < 3; ++i) { std::uint32_t bits; std::memcpy(&bits, &up[i], 4); sgSubBits[i].store(bits); } }
std::atomic<unsigned> gvSearches{0};
struct StateDiagnosticRuntime {
  std::uintptr_t hero{},transform{};StateCadence cadence{};StateAirRun airRun{};bool loggedSize{},havePosition{},lostReported{};double previousTime{};float previousY{};std::uint64_t reportAt{};
} stateRuntime;
void stateDiagnosticTick(const msm2::Snapshot& hero,std::uint64_t nowMs){
  bool admitted=installed.load()&&!killed.load()&&ws::drive::wsGravityTest.load()&&hero.hero&&hero.transform;
  stateDiagOn.store(admitted);stateHeroTransform.store(admitted ? hero.transform : 0);
  if(!admitted){
    if(!hero.hero&&stateRuntime.hero&&!stateRuntime.lostReported){stateReport("hero_loss");stateRuntime.lostReported=true;stateRuntime.hero=stateRuntime.transform=0;}
    stateVertical.store(false);stateRuntime.havePosition=false;stateRuntime.airRun={};return;
  }
  stateRuntime.lostReported=false;
  if(stateRuntime.hero!=hero.hero||stateRuntime.transform!=hero.transform){
    std::lock_guard<std::mutex> lock(stateSnapshotsMu);stateSnapshots.reset();stateRuntime={};stateRuntime.hero=hero.hero;stateRuntime.transform=hero.transform;stateRuntime.reportAt=nowMs+60000;stateEpoch.fetch_add(1);
    msm2::writeLog("WS_STATE_RESET reason=hero_or_transform_changed diagnostic_only=1");
  }
  float gravityUp[3]{};
  bool vertical=gbAddr&&gbAddr<=UINTPTR_MAX-24&&msm2::readMemory(gbAddr+12,gravityUp,12);
  float len=std::hypot(gravityUp[0],gravityUp[1],gravityUp[2]);vertical=vertical&&len>0.95f&&len<1.05f&&gravityUp[1]>0.95f;
  stateVertical.store(vertical);
  if(nowMs>=stateRuntime.reportAt){stateReport("periodic_60s");stateRuntime.reportAt=nowMs+60000;}
  if(!stateRuntime.cadence.due(nowMs))return;
  double now=qpcSec(qpcNow());float ySpeed=NAN;
  if(stateRuntime.havePosition&&now>stateRuntime.previousTime&&now-stateRuntime.previousTime<=0.15)ySpeed=float((hero.position[1]-stateRuntime.previousY)/(now-stateRuntime.previousTime));
  stateRuntime.havePosition=std::isfinite(hero.position[1]);stateRuntime.previousY=hero.position[1];stateRuntime.previousTime=now;
  StateFrameMetrics metrics{};
  {std::unique_lock<std::mutex> lock(stateFramesMu,std::try_to_lock);
    if(lock.owns_lock()&&stateFrameTransform==hero.transform&&stateFrameEpoch==stateEpoch.load()&&stateFrameDrops==stateDrops.load())metrics=stateFrames.metrics;}
  if(now<metrics.time||now-metrics.time>0.15)metrics.valid=false;
  bool hold=gfOn.load()&&gfTransform.load()==hero.transform&&!wsActiveNow(nowMs);
  auto label=chooseStateLabel(hold,gfPinnedNow.load(),gfFaceAirNow.load(),std::hypot(wgiLx.load(),wgiLy.load()),stateAirAge(now,gfFaceTakeoffTime.load()),vertical,ySpeed,metrics,stateRuntime.airRun.sample(!hold&&vertical,ySpeed),gfWalkoffActive.load());
  std::lock_guard<std::mutex> lock(stateSnapshotsMu);
  stateSnapshots.resolveJ(now,gfFaceTakeoffTime.load(),gfFaceLandingTime.load());
  if(label==StateLabel::Other)return;
  auto& snapshot=stateSnapshots.reserve(label);snapshot.time=now;snapshot.takeoff=gfFaceTakeoffTime.load();snapshot.pending=label==StateLabel::J;
  for(int i=0;i<3;++i)snapshot.walking[i]=metrics.direction[i];
  auto read=[](std::uintptr_t a,unsigned char* p,unsigned n){return msm2::readMemory(a,p,n);};
  snapshot.heroBytes=readStatePrefix(hero.hero,snapshot.hero,0x1000,read);
  snapshot.transformBytes=readStatePrefix(hero.transform,snapshot.transform,0x100,read);
  capturePositionObjects(snapshot,hero.hero,read);
  if(snapshot.heroBytes>=4)snapshot.label=label;
  if(!stateRuntime.loggedSize){stateRuntime.loggedSize=true;msm2::writeLog("WS_STATE_READABLE hero_bytes=%u transform_bytes=%u block_bytes=256 cadence_ms=50 capacity_per_label=60 labels=7 ground_vertical_source=hero_gravity_block diagnostic_only=1",snapshot.heroBytes,snapshot.transformBytes);}
}
void gfSummary(const char* why) {
  ws_face_wr_diagnostic_tag.store(0);
  stopTracePoll(GetTickCount64()+1500);stopEndReady.store(false);stopHopRun.store(false);
  airFacingEnd(why);
  walkoffEnd(why);
  gfLocoDownNow.store(false);
  if (unsigned v = wrVetoesHold.exchange(0)) msm2::writeLog("WS_FACE_WR_REFUSED event=hold_end reason=%s vetoes=%u same_face=%u", why, v, geSameFaceVetoes.exchange(0));
  if(unsigned frames=gfLocoDownFrames.exchange(0))msm2::writeLog("WS_FACE_LOCOMOTION_DOWN event=hold_end reason=%s exempt_frames=%u",why,frames);
  gfAir.store(false);gfFaceAirNow.store(false);gfPinnedNow.store(false);gfFaceMaskLatched.store(false);gfFaceMaskUntil.store(0);gfFaceTakeoffTime.store(0);
  gmReport(why); for (auto& h : gmVelHits) h.store(0); gmVelSamples.store(0);
  if (auto ta = gvTestAddr.exchange(0)) msm2::writeLog("WS_VELOCITY_TEST end addr=0x%llx writes=%llu frames=%llu dy_game_sum=%.3f (baseline: holds without a test)", (unsigned long long)ta, (unsigned long long)gvTestWrites.load(), (unsigned long long)gfFrames.load(), gfDyGameSum.load());
  if (!gfOn.exchange(false) && !gfFrames.load()) return;
  msm2::writeLog("WS_GRAVITY_FORCE_END reason=%s setpos_hero_calls=%llu setpos_edits=%llu skipped_stores=%llu pin_drops_undone=%llu face_jumps=%llu stop_hops=%llu frames=%llu set_position_calls=%llu read_fails=%llu plane_clamps=%llu dy_game_sum=%.3f launch_model=%u set_position_fn=%u route=%d game_airborne_frames_only=1 max_intra_frame_gap_ms=%.3f min_frame_dt_ms=%.3f",
    why, (unsigned long long)sp2HeroCalls.exchange(0), (unsigned long long)sp2Edits.exchange(0), (unsigned long long)gfSkippedStores.exchange(0), (unsigned long long)gfPinDrops.exchange(0), (unsigned long long)gfFaceJumps.exchange(0), (unsigned long long)wsStopHops.load(), (unsigned long long)gfFrames.load(), (unsigned long long)gfWrites.load(), (unsigned long long)gfReadFails.load(), (unsigned long long)gfClamps.load(), gfDyGameSum.load(), unsigned(gfModelUsed.exchange(false)), unsigned(spFn.load() != nullptr), gfMode.load(),gfMaxIntraMs.load(),gfMinFrameMs.load());
  gfFrames.store(0); gfWrites.store(0); gfReadFails.store(0); gfClamps.store(0); gfDyGameSum.store(0);
}
void gbEnd(const char* why, std::uint64_t now, bool writeVanilla = true) {
  fhLock.qpc0.store(0);   // M21km-r5: B and every other end free the hero
  gePivot.soAdd.store(0.f); if (gePivot.on.exchange(false)) msm2::writeLog("WS_FACE_EDGE_WRAP event=pivot_end reason=%s edits=%u", why, gePivot.edits.load());
  geSettleUntilMs.store(0);
  gfSummary(why); geTurnQpc.store(0); sbBlendQpc.store(0); gfContact.store(false);
  sgSubActive.store(false); sgAirPhase.store(false); gbAirCam.store(false); bool wasLocked = sgLocked.exchange(false);
  if (gbState >= 2 && writeVanilla) { gbWrite(kGravVanilla); }
  gbActive = false; gbHoldA.store(false);
  msm2::writeLog("WS_GRAVITY_TEST restore test=%u reason=%s held_ms=%llu locked=%u", gbTests, why, (unsigned long long)(gbState >= 2 ? now - gbStart : 0), unsigned(wasLocked)); gbState = 0;
}
void m10GravityTest(const msm2::Snapshot& hero, const ws::diag::Motion& motion, std::uint64_t now) {
  stopTracePoll(now);
  // M21f (log 20261126-172006 08:22:23-28): after a hero change the block was unknown, the stale armed flag kept turning
  // WR requests into entry requests that the worker could not start (4 lost wall entries in 5 s). Disarm on every exit.
  if (killed.load() || !hero.hero) { geArmedNow.store(false); if (gbState) gbEnd("killed_or_no_hero", now); return; }
  // M21g (owner 2026-11-26): fast travel or a hero change resets the face gravity/body/camera at once. A new hero or
  // Transform ends the state without writing into the old gravity block (it may belong to a freed hero); a jump of more
  // than 40 m between worker ticks (teleport) ends it with the vanilla gravity written back.
  { static std::uintptr_t lastHero = 0, lastTr = 0; static float lastP[3]{}; static bool havePos = false;
    bool changed = havePos && (hero.hero != lastHero || hero.transform != lastTr);
    float dx = hero.position[0] - lastP[0], dy = hero.position[1] - lastP[1], dz = hero.position[2] - lastP[2];
    bool teleport = havePos && !changed && std::isfinite(dx + dy + dz) && dx * dx + dy * dy + dz * dz > 40.f * 40.f;
    if ((changed || teleport) && (gbState || sgSubActive.load())) {
      msm2::writeLog("WS_FACE_RESET reason=%s state=%d jump_m=%.1f", changed ? "hero_changed" : "teleport", gbState, std::sqrt(dx * dx + dy * dy + dz * dz));
      geVetoUntilMs.store(0); geTransfer.store(false); gbEnd(changed ? "hero_changed" : "teleport", now, !changed); sgSubActive.store(false); }
    lastHero = hero.hero; lastTr = hero.transform; for (int i = 0; i < 3; ++i) lastP[i] = hero.position[i]; havePos = true; }
  gbDiscover(hero, now);
  if (!ws::drive::wsGravityTest.load() || !gbAddr) { geArmedNow.store(false); if (gbState) gbEnd("disabled_or_no_block", now); return; }
  bool wsNow = engagedManager.load() != 0 && now - lastWsMs.load() < 150;
  bool forceHold = gbState == 1 && geForceHold.exchange(false);   // M21j: WR exit -> hold now
  if (forceHold) { wsNow = false; msm2::writeLog("WS_GRAVITY_TEST force_hold reason=wr_exit"); }
  { static bool blocking = false; bool b = GetTickCount64() < geBUntilMs.load();
    if (b && wsNow) wsNow = false;   // M21b: no new WS right after B
    if (blocking && !b) msm2::writeLog("WS_B_CANCEL event=block_end wr_vetoed=%u", geBVetoes.exchange(0));
    blocking = b; }
  float n[3]; auto wnMs = ws::drive::wallNMs.load(); bool fromWr = wnMs && wnMs >= wsSessionStartMs.load();
  for (int i = 0; i < 3; ++i) n[i] = fromWr ? ws::drive::wallN[i].load() : m9N[i].load();
  float nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
  bool nOk = nl > 0.95f && nl < 1.05f && std::fabs(n[1]) < 0.3f && (fromWr || (m9NMs.load() && m9NMs.load() >= wsSessionStartMs.load()));
  static float prevVy = 0; static bool prevOk = false; float vy = motion.velocity.y; bool vOk = motion.valid; sgLastVy.store(vOk ? vy : 99.f);
  unsigned l3 = wgiL3Edges.load(); bool l3Press = l3 != gbL3Seen; gbL3Seen = l3;
  gfTransform.store(hero.transform);
  // M21aq: last horizontal walk on the vanilla ground (no hold), for the LB wrap from a roof edge onto the wall below.
  if (gbState == 0 && vOk && !wsNow) { float hs = std::hypot(motion.velocity.x, motion.velocity.z);
    if (hs > 1.f && std::fabs(motion.velocity.y) < 3.f) { geGroundWalk.d[0].store(motion.velocity.x / hs); geGroundWalk.d[1].store(motion.velocity.z / hs);
      for (int i = 0; i < 3; ++i) { geGroundWalk.p[i].store(hero.position[i]); }
      geGroundWalk.t.store(qpcSec(qpcNow())); } }
  { static std::uint64_t maskStart = 0; bool m = ws::drive::stickMask.load();
    if (m && !maskStart) { maskStart = now; }
    if (!m && maskStart) { msm2::writeLog("WS_L3_STAND off reason=stick_repressed held_ms=%llu", (unsigned long long)(now - maskStart)); maskStart = 0; }
    if (m && now - maskStart > 20000) { ws::drive::stickMask.store(false); msm2::writeLog("WS_L3_STAND off reason=timeout"); maskStart = 0; } }
  auto jumpEndMs=gfJumpMs.load();bool jumpEnd=jumpEndMs&&now>=jumpEndMs&&now-jumpEndMs<600;
  unsigned debounceEvent=0;
  if(gbState==1||wsNow){double seconds=double(now)/1000.0;double priorOff=stopDebounce.off;
    debounceEvent=stopDebounce.sample(wsNow,lastWsMs.load(),seconds);
    if((debounceEvent&1)&&stopDebounceLogs.fetch_add(1)<60)msm2::writeLog("WS_STOP_TRACE event=debounce cancelled ws_off_s=%.4f",seconds-priorOff);
    if(debounceEvent&4){stopEndSnapshot={};stopEndSnapshot.transform=hero.transform;stopEndSnapshot.time=qpcSec(qpcNow());
      stopEndSnapshot.carryValid=readStopMotion(hero.transform,stopEndSnapshot.time,gbN,stopEndSnapshot.velocity);
      stopEndSnapshot.forwardValid=msm2::readMemory(hero.transform+0x20,stopEndSnapshot.forward,12);}
    if((debounceEvent&2)&&stopDebounceLogs.fetch_add(1)<60)msm2::writeLog("WS_STOP_TRACE event=debounce kept ws_off_s=%.4f",seconds-stopDebounce.off);
  }
  geArmedNow.store(ws::drive::wsGroundEntry.load() && gbState == 0 && !wsNow && !killed.load() && gbAddr != 0);
  { static unsigned geSeen = 0; unsigned seq = geReqSeq.load();
    if (seq != geSeen) { geSeen = seq;
      bool transfer = geTransfer.exchange(false) && gbState == 2;
      // M21eq-r4 (run 20261210-101923 01:21:00.884-.919, VERIFIED-RUNTIME): a wrong request plane (crawl context read at the
      // WR layout: n 1,0,0 through x 199.6) started an entry with standoff -352 m and the hero was moved to (906, 3, 157).
      // A ground entry whose plane is more than 3 m from the hero is dropped.
      bool farPlane = false;
      if (!transfer && gbState == 0 && !wsNow) { float sd = 0.f; for (int i = 0; i < 3; ++i) sd += (hero.position[i] - geP[i].load()) * geN[i].load();
        if (!std::isfinite(sd) || std::fabs(sd) > 3.f) { farPlane = true; static std::atomic<unsigned> farLogs{0};
          if (farLogs.fetch_add(1) < 20) msm2::writeLog("WS_GROUND_ENTRY event=refused reason=far_plane standoff=%.3f n=%.3f,%.3f,%.3f", sd, geN[0].load(), geN[1].load(), geN[2].load()); } }
      if (!farPlane && (transfer || (gbState == 0 && !wsNow))) {
        float from[3] = {0, 1, 0}; if (transfer) { std::memcpy(from, gbN, sizeof from); gfSummary("face_transfer"); const bool keep = geHalfKeepFrom.exchange(false); for (int i = 0; i < 3; ++i) { geFromN[i].store(keep ? geRealFromN[i].load() : from[i]); geFromP[i].store(keep ? geRealFromP[i].load() : gbPlane[i]); geToP[i].store(geP[i].load()); } geTransferMs.store(GetTickCount64());
          if (keep) msm2::writeLog("WS_FACE_EDGE_WRAP event=half_retry_keeps_from n=%.3f,%.3f,%.3f", geFromN[0].load(), geFromN[1].load(), geFromN[2].load()); }
        for (int i = 0; i < 3; ++i) gbFrom[i] = from[i];
        for (int i = 0; i < 3; ++i) { gbN[i] = geN[i].load(); gbPlane[i] = geP[i].load(); }
        gbPlaneFromWall = true; gbPlaneStandoff = (hero.position[0] - gbPlane[0]) * gbN[0] + (hero.position[1] - gbPlane[1]) * gbN[1] + (hero.position[2] - gbPlane[2]) * gbN[2];
        if (!transfer) ++gbTests;
        // M21km-r10 (log 20261214-173802 08:45:49.47-49.73 UTC, VERIFIED-RUNTIME): a walk re-pin from the cornice slope back to
        // the post face while the game was still in its jump state (pressed 1.2 s before) let the jump's world-down speed
        // slide the hero 5.2 m down the post face during the blend (y 6.58 -> 1.40; the r4 and r7 post-foot endings too).
        // Every face transfer that starts in the game's jump state now uses the jump-hit blend lock.
        if (transfer && gHeroClassStateRva.load() == 0xB44F0A0 && !fhLock.qpc0.load()) {
          for (int i = 0; i < 3; ++i) { fhLock.p0[i] = hero.position[i]; fhLock.n[i] = gbN[i]; fhLock.hp[i] = gbPlane[i]; }
          fhLock.d0 = std::fmin(2.f, std::fmax(kFhLockStandoff, gbPlaneStandoff)); fhLock.edits.store(0); fhLock.holdStarted.store(false); fhLock.landAsked.store(false);
          fhLock.qpc0.store(qpcNow(), std::memory_order_release);
          msm2::writeLog("WS_FACE_AIR_HIT event=lock_start source=transfer_in_jump standoff=%.3f n=%.3f,%.3f,%.3f", gbPlaneStandoff, gbN[0], gbN[1], gbN[2]); }
        gbSetUp(from);
        sgSubBlock.store(gbAddr); sgSubActive.store(true); sgAirPhase.store(false); gbAirCam.store(false); gbHoldA.store(true); gbActive = true;
        if (gePivot.on.load()) { gbPlaneStandoff = 0.f; gePivot.qpc0.store(qpcNow()); }
        for (int i = 0; i < 3; ++i) { geTurnFrom[i].store(gbFrom[i]); geTurnTo[i].store(gbN[i]); }
        geTurnQpc.store(gePivot.on.load() ? gePivot.qpc0.load() : qpcNow(), std::memory_order_release);
        gbState = 4; gbBlendStart = now; gbAPresses = wgiBTaps.load();
        geEntryJumpUntilMs.store(GetTickCount64() + 1000);   // M21l: rotation (0.33 s) + first 0.6 s of the hold
        // M21cf (log 20261209 17:39:29-54, VERIFIED-RUNTIME): after the roof -> face ground entry the camera looked down the face
        // but W walked the hero sideways and A down the face (90 deg off). The edge wrap arms the M21bf forward re-expression
        // and the 2 s camera turn (M21bc); the ground entry, with the same 90 deg up turn, armed neither.
        if (!transfer) { camWrapTurnUntilMs.store(GetTickCount64() + 2000); camWrapTurnCalls.store(0); camFwdArm.store(true); }
        // M21fd (run 20261210-171919 08:25:39.935-40.919, VERIFIED-RUNTIME): an LB side walk (A) on the post face n 0,0,1 walk
        // re-pinned onto the 45 deg chamfer -0.707,0,0.707; the held A then walked the hero 2 m down the chamfer (y 6.07 ->
        // 3.36) and only 0.8 m sideways (camera map 180/0/90 -> 171/9/142). A face transfer turned the up but not the M21bf
        // forward input. Transfers that are not an edge wrap (the wrap armed it at its pivot) now arm it too.
        // M21fp (owner 2026-12-10): after a turn the camera must be level on the new surface. Transfers (walk re-pin, blocked
        // wrap, way back) did not arm the M21bc camera turn, so the view kept its world orientation (preserve flags) while
        // the up turned; only ground entries and the edge-wrap pivot armed it. Transfers now arm it as well.
        else if (!gePivot.on.load()) { camFwdArm.store(true); camWrapTurnUntilMs.store(GetTickCount64() + 2000); camWrapTurnCalls.store(0); }
        if (ws::drive::wsEntryNoJump.load() && gHeroStateRva.load() == 0xB454950) { geRtMaskUntilMs.store(GetTickCount64() + 1200);
          msm2::writeLog("WS_GROUND_ENTRY event=swing_end rt_mask_ms=1200"); }
        if (!transfer) { float hp[3]; const auto htr = gfTransform.load(std::memory_order_relaxed); if (htr && msm2::readMemory(htr + 0x30, hp, 12) && std::isfinite(hp[1])) geEntryY.store(hp[1]); geGroundEntryMs.store(GetTickCount64()); } else { float hp[3]; const auto htr = gfTransform.load(std::memory_order_relaxed); if (htr && msm2::readMemory(htr + 0x30, hp, 12) && std::isfinite(hp[0] + hp[1] + hp[2])) { for (int i = 0; i < 3; ++i) { geTransferFromN[i].store(from[i]); geTransferFromP[i].store(hp[i]); } } geTransferEntryMs.store(GetTickCount64()); }   // M21la, M21lq, M21ls, M21lu
        msm2::writeLog("WS_GROUND_ENTRY event=start test=%u n=%.3f,%.3f,%.3f from=%.3f,%.3f,%.3f source=%s standoff=%.3f vy=%.2f", gbTests, gbN[0], gbN[1], gbN[2], from[0], from[1], from[2], transfer ? "face_transfer" : "ground_or_air", gbPlaneStandoff, vOk ? vy : 0.f);
      } } }
  if (gbState == 4) {
    if (wgiBTaps.load() != gbAPresses) { geVetoUntilMs.store(0); geEntryJumpUntilMs.store(0); geBUntilMs.store(GetTickCount64() + kBCancelBlockMs); gbEnd("entry_cancel_by_B", now, true); msm2::writeLog("WS_B_CANCEL event=block_start ms=%llu", (unsigned long long)kBCancelBlockMs); }
    else { const float t = geTurnT(geTurnQpc.load()), s = t * t * (3.f - 2.f * t);
      float up[3]; geTurnDir(gbFrom, gbN, s, up); float l = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
      if (l > 1e-3f && qpcSec(qpcNow() - geTurnGameQpc.load()) > 0.05) { for (float& c : up) c /= l; gbSetUp(up); }   // M21go: fallback
      geVetoUntilMs.store(GetTickCount64() + 500);
      // M21an (log 20261208-023139 02:33:55-34:03): an LB wrap onto a world-up face (roof) kept a WS hold there; the game
      // then flickered fall 0xB44E0B0 <-> JumpLandIdle 0xB459DD0 every ~0.2 s while standing. A world-up target is plain
      // ground: after the up blend the hold ends and the game's own ground movement takes over.
      // M21fy (run 20261211-051225 20:21:08.6 and 20261211-053246 20:45:31.8, VERIFIED-RUNTIME): top wraps from the cornice
      // wall -0.707,0,0.707 at y 14 had no top: the game ground was 13.4 m below after the turn and the hero fell to the
      // street. At the end of the up blend the game ground is read; with no ground (flag 2, > 1.5 m) the hold is kept and
      // the hero is sent back to the face he left (transfer to the old normal at the edge point), and top wraps within
      // 1.5 m of that edge are held at the edge for 3 s.
      std::uint8_t wuFl = 0xFF; float wuGh = -1.f;
      const bool wuEnd = t >= 1.f && geWrapHold.load() && gbN[1] > 0.99f;
      if (wuEnd && gbAddr > 0x5F4) { msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &wuFl, 1); msm2::readMemory(gbAddr - 0x5F4 + 0x440, &wuGh, 4); }
      // M21fy-r1 (run 20261211-060418 21:10:10.941, VERIFIED-RUNTIME): at the real billboard top the hero was still rising (vy 5.9)
      // and the ground read 1.66 m: 1.5 m sent him back onto the face plane above the billboard (phantom face to y 37). The
      // limit is now 5 m (real top 1.66 m, no top 13.4 m) and the hold radius 4 m.
      // M21fy-r2 (run 20261211-062831 21:34:35.0-36.4, VERIFIED-RUNTIME): side guess -0.707,0,-0.707 -> no wall -> top_retry ->
      // no top (9.2 m) -> the way back used gbFrom, the failed side guess, not the face walked on (-0.707,0,0.707): no wall
      // again (16.9 m), cancel like B, street fall. The way back now uses the edge's own face (gfEdgeN).
      const float wuBackN[3] = {gfEdgeN[0].load(), gfEdgeN[1].load(), gfEdgeN[2].load()};
      // M21ge (run 20261211-081334 23:19:15.9-16.4, VERIFIED-RUNTIME): after a side guess -> no wall -> top_retry the hero was
      // already falling (vy -11) and the ground read 4.707 m at the end of the up blend: kept as a top, street fall. A falling
      // hero (vy < -2) with ground > 1.5 m is no top either (the billboard top read 1.66 m while rising).
      // M21ge-r1 (run 20261211-090303 00:02:41.792, VERIFIED-RUNTIME): the real billboard top read 1.547 m with the hero
      // falling onto it at the blend end and was taken as no top (set-back onto the building wall, climb to y 39). The
      // falling limit is now 3 m (cornice case 4.707 m).
      const bool wuFar = std::isfinite(wuGh) && (wuGh > 5.f || (wuGh > 3.f && vOk && vy < -2.f));
      const bool wuNoTop = wuEnd && wuFl == 2 && wuFar && std::fabs(wuBackN[1]) < 0.99f && std::hypot(wuBackN[0], wuBackN[1], wuBackN[2]) > 0.9f;
      // M21ga (run 20261211-064552 21:52:16-21, VERIFIED-RUNTIME): above the cornice wall top (y 14.3) there is no top but the
      // billboard chamfer face, parallel and 1.47 m behind (top_probe 9x -0.707,0,0.707), which LB+W climbs to y 25. With
      // no top and such a set-back face from the top probe (< 2 s old), the transfer goes onto it instead of back.
      const bool wuSetBack = wuNoTop && GetTickCount64() - geSetBackMs.load() < 2000 &&
        geSetBackN[0].load() * wuBackN[0] + geSetBackN[1].load() * wuBackN[1] + geSetBackN[2].load() * wuBackN[2] > 0.996f;
      if (wuSetBack) {
        for (int i = 0; i < 3; ++i) { geP[i].store(geSetBackP[i].load()); geN[i].store(wuBackN[i]); }
        geSetBackMs.store(0); gfNoTakeoff.store(true);
        for (int i = 0; i < 3; ++i) { geSbOldP[i].store(gfEdgeP[i].load()); geSbOldN[i].store(wuBackN[i]); } geSbDoneMs.store(GetTickCount64());
        geWrapHold.store(true); geLedgeWrapMs.store(GetTickCount64()); geTransfer.store(true); geVetoUntilMs.store(GetTickCount64() + 1500); geReqSeq.fetch_add(1);
        msm2::writeLog("WS_FACE_EDGE_WRAP event=world_up_no_top ground_h=%.3f flag=%u action=set_back_face n=%.3f,%.3f,%.3f p=%.3f,%.3f,%.3f vy=%.2f", wuGh, unsigned(wuFl), wuBackN[0], wuBackN[1], wuBackN[2], geSetBackP[0].load(), geSetBackP[1].load(), geSetBackP[2].load(), vOk ? vy : 99.f);
        gbState = 2;
      } else if (wuNoTop) {
        for (int i = 0; i < 3; ++i) { geNoTopP[i].store(gfEdgeP[i].load()); geP[i].store(gfEdgeP[i].load()); geN[i].store(wuBackN[i]); }
        geNoTopMs.store(GetTickCount64());
        // M21mo (logs 20261215-195400 10:57:30.799-31.379, 20261215-184726 09:53:38.570, 20261216-062810 21:40:51.201 UTC,
        // VERIFIED-RUNTIME): the top pivot of the failed top wrap went on after back_to_face and ended 0.4 m over the edge and
        // 0.5 m behind the old face (no roof there); the hold on the old face started 0.63-1.11 m behind its plane, the game
        // found no ground and WS ended like B. The pivot now stops here and the hero glides (0.25 s) to 0.1 m off the old face,
        // 0.3 m below the edge.
        if (gePivot.on.load()) { float up[3]; for (int i = 0; i < 3; ++i) up[i] = gePivot.to[i];
          const float ul = std::hypot(up[0], up[1], up[2]); float hp[3]; const auto htr = gfTransform.load(std::memory_order_relaxed);
          if (gePivot.on.exchange(false)) msm2::writeLog("WS_FACE_EDGE_WRAP event=pivot_end reason=no_top_back edits=%u", gePivot.edits.load());
          if (ul > 0.5f && htr && msm2::readMemory(htr + 0x30, hp, 12) && std::isfinite(hp[0] + hp[1] + hp[2])) {
            for (int i = 0; i < 3; ++i) { rgA[i] = hp[i]; rgB[i] = gfEdgeP[i].load() + 0.1f * wuBackN[i] - 0.3f * up[i] / ul; }
            rgWalkGlide.store(false); rgHoldEnd.store(false); rgQpc.store(qpcNow(), std::memory_order_release);
            msm2::writeLog("WS_FACE_EDGE_WRAP event=no_top_glide from=%.3f,%.3f,%.3f to=%.3f,%.3f,%.3f", hp[0], hp[1], hp[2], rgB[0], rgB[1], rgB[2]); } }
        // M21gc (run 20261211-073756 22:44:16.211-18.6, VERIFIED-RUNTIME): the way back started with the world fall of the
        // no-top blend (vy -10.2) and the hero slid 4.5 m down the face before a landing re-pin. The face fall after a
        // no-top transfer starts with no carried speed (as after a lifted pivot, M21ft-r3).
        gfNoTakeoff.store(true);
        geWrapHold.store(true); geLedgeWrapMs.store(GetTickCount64()); geTransfer.store(true); geVetoUntilMs.store(GetTickCount64() + 1500); geReqSeq.fetch_add(1);
        msm2::writeLog("WS_FACE_EDGE_WRAP event=world_up_no_top ground_h=%.3f flag=%u action=back_to_face n=%.3f,%.3f,%.3f p=%.3f,%.3f,%.3f vy=%.2f", wuGh, unsigned(wuFl), wuBackN[0], wuBackN[1], wuBackN[2], gfEdgeP[0].load(), gfEdgeP[1].load(), gfEdgeP[2].load(), vOk ? vy : 99.f);
        gbState = 2;
      } else if (wuEnd) {
        geWrapHold.store(false); geVetoUntilMs.store(0); geLedgeWrapMs.store(0);
        msm2::writeLog("WS_FACE_EDGE_WRAP event=world_up_end blend_ms=%llu ground_h=%.3f flag=%u vy=%.2f", (unsigned long long)(now - gbBlendStart), wuGh, unsigned(wuFl), vOk ? vy : 99.f);
        gbEnd("wrap_world_up", now, true);
      } else if (t >= 1.f && !geWrapHold.load() && gbN[1] > 0.99f) {
        // M21le (log 20261215-065055 21:58:45.846-50.703 UTC, VERIFIED-RUNTIME): a zip in the face air went onto the street (face-air hit
        // transfer, not a wrap, so no wuEnd): the WS hold stayed on the world-up floor, the hero hovered 0.6 m above it and the game
        // flickered fall 0xB44E0B0 <-> 0xB459DD0 100 times in 4.6 s (the M21an symptom). Any hold on a world-up face ends after its blend.
        msm2::writeLog("WS_FACE_EDGE_WRAP event=floor_world_up_end blend_ms=%llu vy=%.2f", (unsigned long long)(now - gbBlendStart), vOk ? vy : 99.f);
        gbEnd("floor_world_up", now, true);
      } else if (t >= 1.f) {
        bool gePivotEndedNow = false;
        if (gePivot.on.exchange(false)) { gePivotEndedNow = gePivot.lift > 0.f; const float ra = gePivot.soAdd.exchange(0.f);   // M21ib: the hold plane moves with the corrected end point
          for (int i = 0; i < 3; ++i) gbPlane[i] += ra * gbN[i];
          msm2::writeLog("WS_FACE_EDGE_WRAP event=pivot_end edits=%u blend_ms=%llu camera_turn_calls=%llu", gePivot.edits.load(), (unsigned long long)(now - gbBlendStart), (unsigned long long)camWrapTurnCalls.load());
          geSettleRefusals.store(0); geSettleShift.store(0.f); geSettleStartMs.store(GetTickCount64()); geSettleUntilMs.store(GetTickCount64() + 20000); }
        // M21ft-r2 (run 20261211-020118 17:07:02.308-03.1, VERIFIED-RUNTIME): after the walk-off pivot off the cornice underside
        // the game's ground along the new gravity was 1.00 m away (flag 2): the real front face lies further in than the pivot
        // end. The hold plane sat on the hero, so the hold counted him as landed, passed the game's world fall (28 m/s, in the
        // new face plane) through as walking and he slid 4.6 m down. When a pivot ends in the air with the game's ground
        // 0.15-1.5 m away, the hold plane is put on that ground, so the hold starts as a face fall onto it.
        if (gePivotEndedNow && gbAddr > 0x5F4) { std::uint8_t fl = 0xFF; float gh = -1.f; msm2::readMemory(gbAddr - 0x5F4 + 0x45C, &fl, 1); msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4);
          if (fl == 2 && std::isfinite(gh) && gh > 0.15f && gh < 1.5f) { for (int i = 0; i < 3; ++i) gbPlane[i] -= gh * gbN[i]; gbPlaneStandoff = 0.f;
            gfNoTakeoff.store(true);
            // M21ft-r4 (run 20261211-023714 17:43:35.85-36.6, VERIFIED-RUNTIME): with M21ft-r3 the face fall still went down
            // 2.8 m in 0.12 s along the front face (written y 8.87 -> 6.10, vy 0 in the model): the game's in-plane fall still
            // reached the output. For 0.8 s the output keeps only the motion along the new normal; in the face plane the hero
            // stays at the pivot end point.
            for (int i = 0; i < 3; ++i) { gpAnchor[i].store(gbPlane[i] + gh * gbN[i]); gpN[i].store(gbN[i]); }
            gpClamps.store(0); gpSeq.store(geReqSeq.load()); gpUntil.store(qpcSec(qpcNow()) + 0.8);
            msm2::writeLog("WS_FACE_EDGE_WRAP event=pivot_ground_plane ground_h=%.3f flag=2 plane=%.3f,%.3f,%.3f", gh, gbPlane[0], gbPlane[1], gbPlane[2]); } }
        gbState = 2; gbStart = now; geTurnQpc.store(0); gbSetUp(gbN); prevOk = false; sgAirPhase.store(true); gbAirCam.store(true); sgGameLanded.store(false); stopEndReady.store(false);
        for (int i = 0; i < 3; ++i) { gfP0[i].store(gbPlane[i]); gfN0[i].store(gbN[i]); }
        gfPlaneFromWall.store(true); gfStandoff.store(gbPlaneStandoff); gfLogPlane("hold_start_ground_entry");
        gfVy0.store(0.f);   // M21km-r5: the blend lock already brought a jump hit onto the face
        if (fhLock.qpc0.load()) { fhLock.holdStarted.store(true); msm2::writeLog("WS_FACE_AIR_HIT event=lock_hold_start edits=%u", fhLock.edits.load()); }
        gfContact.store(false); sbBlendQpc.store(0); airFacingHoldTransform.store(hero.transform);
        if (rgHoldEnd.exchange(false)) { rgQpc.store(0); } gHoldAnyStartMs.store(GetTickCount64()); gfEntryNoHop.store(true); geHoldStartMs.store(geWrapHold.exchange(false) ? 0 : GetTickCount64()); geSameFaceLogs.store(0);
        gfContactGen.store(gfGen.fetch_add(1) + 1 + 0x80000000u); gfOn.store(ws::drive::wsGravityForce.load() && !sgLocked.load()); if (gfOn.load()) gfStartThread();
        gvHero.store(hero.hero); gfVyGame.store(0); gfVyGameQpc.store(0);
        msm2::writeLog("WS_GRAVITY_TEST start test=%u n=%.3f,%.3f,%.3f locked=0 source=ground_entry", gbTests, gbN[0], gbN[1], gbN[2]);
        msm2::writeLog("WS_GROUND_ENTRY event=hold blend_ms=%llu", (unsigned long long)(now - gbBlendStart));
      } }
    prevVy = vy; prevOk = vOk; return;
  }
  if (wsNow && nOk) {
    airFacingEnd("new_ws");walkoffEnd("new_ws");
    std::memcpy(gbN, n, sizeof gbN);
    // M10x (owner 2026-11-08): the fall stopped just before the wall: the WS position is ~0.5 m off the wall (WR standoff).
    // Landing plane = the WallRun wall contact point (owner+0x338) when it is fresh and near the hero, else the WS position.
    { bool usedWall = false;
      if (fromWr && ws::drive::wallPOk.load()) { float wp[3] = {ws::drive::wallP[0].load(), ws::drive::wallP[1].load(), ws::drive::wallP[2].load()};
        float off = (hero.position[0] - wp[0]) * n[0] + (hero.position[1] - wp[1]) * n[1] + (hero.position[2] - wp[2]) * n[2];
        if (off > -0.2f && off < 2.0f) { for (int i = 0; i < 3; ++i) gbPlane[i] = wp[i]; usedWall = true; gbPlaneStandoff = off; } }
      // M10z-r11 (log 20261109-042156 test 2): without the wall point the WS position (~0.5 m off the wall) was used and
      // the hero was held 0.45 m before the wall, never grounded; the wall is estimated 0.5 m behind the WS position.
      if (!usedWall) { for (int i = 0; i < 3; ++i) gbPlane[i] = hero.position[i] - 0.5f * n[i]; gbPlaneStandoff = -1.f; }
      gbPlaneFromWall = usedWall; } // candidate only: never mutate the published plane of an airborne hold
    if (gbState >= 2 && sgLocked.exchange(false)) msm2::writeLog("WS_GRAVITY_LOCK off reason=new_ws");
    for (int i = 0; i < 3; ++i) { std::uint32_t bits; std::memcpy(&bits, &n[i], 4); sgSubBits[i].store(bits); }
    sgSubBlock.store(gbAddr); sgSubActive.store(true); sgAirPhase.store(false); gbAirCam.store(false); gbHoldA.store(true); gbActive = true;
    if (gbState != 1) { if (gbState == 0) { ++gbTests; msm2::writeLog("WS_GRAVITY_TEST armed test=%u n=%.3f,%.3f,%.3f g=0x%llx", gbTests, n[0], n[1], n[2], (unsigned long long)gbAddr); }
      else { msm2::writeLog("WS_GRAVITY_TEST ws_again test=%u n=%.3f,%.3f,%.3f", gbTests, n[0], n[1], n[2]); }
      gbState = 1; }
    (void)l3Press;   // M10z (owner 2026-11-08): the L3 gravity lock is cancelled; every WS gravity is now kept (see below)
  } else if (gbState == 1 && !wsNow && ((debounceEvent&2)||jumpEnd||forceHold) && gWrTopVaultMs.load() && GetTickCount64() - gWrTopVaultMs.load() < 2000) {
    // M21er-r1 (run 20261210-121755 03:19:07.890-08.320, VERIFIED-RUNTIME, ground entry off): WR -> 0xB4507C0 at 07.890, then
    // 0xB454950 at 08.212 before the hold started (08.320), so the state check missed it. The WR -> climb change is latched
    // (2 s). 0xB4507C0 also follows a street obstacle vault 0xB441FF0 (run 121514 03:16:38.919-39.328), so only the change from WR counts.
    // M21er (run 20261210-095356 00:56:18-29, VERIFIED-RUNTIME): an old-path WS (vanilla WR up the lamp wall, test 1) ended
    // with the game's climb over the top edge 0xB4507C0 (y 61 -> 65.5); the hold then started with the wall normal as
    // gravity and the hero stood on the roof under sideways gravity until a perch ended it (M21el). A WR that ends by
    // climbing over the top ends WS with the world gravity (HYPOTHESIS: 0xB4507C0 is that climb; seen once).
    gbEnd("wr_top_vault", now, true);
  } else if (gbState == 1 && !wsNow && ((debounceEvent&2)||jumpEnd||forceHold)) {
    stopEndReady.store(!jumpEnd&&(debounceEvent&2));
    if(!jumpEnd){stopTraceStartMs.store(now);stopTraceStarted.store(false);stopTraceSamples.store(0);stopTraceFailure.store(false);}
    gbState = 2; gbStart = now; gbSetUp(gbN); prevOk = false; sgAirPhase.store(true); gbAirCam.store(true); sgGameLanded.store(false);
    // M12: publish the last on-WS plane once per hold, before starting its force. Freeze it through landing.
    for (int i = 0; i < 3; ++i) { gfP0[i].store(gbPlane[i]); gfN0[i].store(gbN[i]); }
    gfPlaneFromWall.store(gbPlaneFromWall); gfStandoff.store(gbPlaneStandoff); gfLogPlane("hold_start");
    gfVy0.store(vOk ? vy : 0.f); gfContact.store(false); sbBlendQpc.store(0);
    airFacingHoldTransform.store(hero.transform);
    gfContactGen.store(gfGen.fetch_add(1) + 1 + 0x80000000u); gfOn.store(ws::drive::wsGravityForce.load() && !sgLocked.load()); if (gfOn.load()) gfStartThread();
    gvHero.store(hero.hero); gfVyGame.store(0); gfVyGameQpc.store(0);
    if (gfOn.load() && gvState.load() == 2) { unsigned i = gvNext.fetch_add(1); if (i < gvCandN.load()) { gvTestAddr.store(gvCand[i]); gvTestWrites.store(0); msm2::writeLog("WS_VELOCITY_TEST start idx=%u addr=0x%llx", i, (unsigned long long)gvCand[i]); } else gvState.store(3); }   // M10s: no force while locked (stand on the wall)
    if (rgHoldEnd.exchange(false)) { rgQpc.store(0); } gHoldAnyStartMs.store(GetTickCount64()); gbAPresses = wgiBTaps.load(); geHoldStartMs.store(GetTickCount64()); geSameFaceLogs.store(0);
    msm2::writeLog("WS_GRAVITY_TEST start test=%u n=%.3f,%.3f,%.3f locked=%u", gbTests, gbN[0], gbN[1], gbN[2], unsigned(sgLocked.load()));
  } else if (gbState >= 2) {
    bool velStop = !(gfOn.load() && gfFrames.load() > 0) && vOk && prevOk && now - gbStart >= 150 && prevVy < -3.f && vy > -0.7f;   // M10u: stores make the sampled speed jump
    if (gfOn.load() && gvState.load() == 4 && now - gbStart >= 250 && !gvTestAddr.load()) { gvState.store(5);
      if (HANDLE h = CreateThread(nullptr, 0, gvVerify, nullptr, 0, nullptr)) CloseHandle(h); else gvState.store(4); }
    if (gfOn.load() && gvState.load() == 0 && ws::drive::velocityProbe.load() && gvSearches.load() < 40 && now - gbStart >= 250 && !gvTestAddr.load()) { gvState.store(1); gvSearches.fetch_add(1);
      if (HANDLE h = CreateThread(nullptr, 0, gvSearch, nullptr, 0, nullptr)) { SetThreadPriority(h, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(h); } else gvState.store(0); }
    static std::uint64_t slowSince = 0; float sp = std::sqrt(motion.velocity.x * motion.velocity.x + motion.velocity.y * motion.velocity.y + motion.velocity.z * motion.velocity.z);
    if (!vOk || sp > 0.3f || sgLocked.load()) slowSince = 0; else if (!slowSince) slowSince = now;
    if (sgGameLanded.exchange(false)) gbEnd("landed_game", now, false);        // the game blends to its own gravity
    else if (gfContact.exchange(false) && gfContactGen.load() == gfGen.load()) gbEnd("wall_contact", now, true);   // M10y: only this hold's contact       // M10q: back on the wall it left
    else if (sgLocked.load() && std::fabs((hero.position[0] - gfP0[0].load()) * gfN0[0].load() + (hero.position[1] - gfP0[1].load()) * gfN0[1].load() + (hero.position[2] - gfP0[2].load()) * gfN0[2].load()) > 1.5f)
      gbEnd("lock_left_wall", now, true);                                        // M10s: the lock ends once the hero is off that wall
    // M10z (owner 2026-11-08): the WS face stays the ground until a new face (new WS) or B: no time limit, no end when
    // stopped or walking (the `stalled` rule dropped the hero when there was no input). B starts a 1 s smooth return.
    else if (velStop) gbEnd("landed_velocity", now, true);
    else if (gbState == 2) {
      // M21l crawl stand (logs 185442/192703/195525): after the old WR -> WS stop the game sits in crawl idle 0xB463C10 under
      // the face gravity and only leaves it on a player input: A -> 0xB44F0A0 -> ground stand (2/2, the owner's A), B -> drop,
      // stick -> crawl, RT -> 0xB465FB0. While a hold runs and the game has been in crawl idle for 0.1 s, the game alone
      // gets one 60 ms A press (at most 3 per hold, 1.5 s apart); the MOD's own face jump does not see it.
      if (ws::drive::wsCrawlStand.load(std::memory_order_relaxed)) {
        static unsigned csTest = ~0u; static int csCount = 0; static std::uint64_t csLast = 0; static std::atomic<unsigned> csLogs{0};
        if (csTest != gbTests) { csTest = gbTests; csCount = 0; csLast = 0; }
        auto tick = GetTickCount64();
        if (gHeroStateRva.load() == 0xB463C10 && tick - gHeroStateMs.load() >= 100 && csCount < 3 && (!csLast || tick - csLast >= 1500) && gfOn.load()) {
          ++csCount; csLast = tick; gcInjectUntilMs.store(tick + 60);
          if (csLogs.fetch_add(1) < 40) msm2::writeLog("WS_CRAWL_STAND event=inject_a test=%u attempt=%d crawl_idle_ms=%llu", gbTests, csCount, (unsigned long long)(tick - gHeroStateMs.load()));
        }
      }
      // M10z-r11: on B the position stores stop at once (the model knows no ground and pushed the hero through it while
      // blending); the game falls with its own collision, only the orientation returns over 1 s.
      if (wgiBTaps.load() != gbAPresses) { geEntryJumpUntilMs.store(0); geBUntilMs.store(GetTickCount64() + kBCancelBlockMs); msm2::writeLog("WS_B_CANCEL event=block_start ms=%llu", (unsigned long long)kBCancelBlockMs); gbState = 3; gbBlendStart = now; for (int i = 0; i < 3; ++i) sbN[i].store(gbN[i]); sbBlendQpc.store(qpcNow()); gfSummary("cancel_by_B"); stateReport("B"); msm2::writeLog("WS_GRAVITY_TEST cancel_by_B test=%u held_ms=%llu", gbTests, (unsigned long long)(now - gbStart)); }
      else {
        static unsigned refSeen = 0; static std::uint64_t refLast = 0; unsigned rs = geRefSeq.load();
        if (rs != refSeen && now - refLast >= 500 && std::fabs(gbN[1]) < 0.5f) { refSeen = rs; refLast = now;
          float t[3] = {geRefN[0].load(), geRefN[1].load(), geRefN[2].load()}, c = t[0] * gbN[0] + t[1] * gbN[1] + t[2] * gbN[2];
          if (std::isfinite(c) && c > 0.94f && c < (geRefProbe.load() ? 0.99996f : 0.99966f)) { float m[3], ml = 0; for (int i = 0; i < 3; ++i) { m[i] = gbN[i] + (t[i] - gbN[i]) * 0.5f; ml += m[i] * m[i]; } ml = std::sqrt(ml);
            if (ml > 0.5f) { for (int i = 0; i < 3; ++i) { gbN[i] = m[i] / ml; gfN0[i].store(gbN[i]); gfP0[i].store(geRefP[i].load()); }
              if (geRefLogs.fetch_add(1) < 60) msm2::writeLog("WS_FACE_RELEVEL angle_deg=%.2f n=%.3f,%.3f,%.3f source=%s", std::acos(std::fmin(1.f, c)) * 57.29578f, gbN[0], gbN[1], gbN[2], geRefProbe.load() ? "probe" : "motion"); } } }
        gbSetUp(gbN);
      }
    }
    if (gbState == 3) {
      { float t = std::fmin(1.f, float(now - gbBlendStart) / 1000.f), up[3] = {gbN[0] * (1 - t), gbN[1] * (1 - t) + t, gbN[2] * (1 - t)};
        float l = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]); for (float& c : up) c /= l;
        // M10q: the setter detour computes the up per call (smooth); the worker only writes when no call arrived.
        static std::uint64_t lastCalls = 0; auto calls = sgSubCalls.load(); bool stale = calls == lastCalls; lastCalls = calls;
        if (t >= 1.f) gbEnd("cancel_done", now, true); else if (stale) gbSetUp(up); }
    }
  }
  prevVy = vy; prevOk = vOk;
}
void gbRestoreNow() { geTurnQpc.store(0); gfSummary("restore_now"); sbBlendQpc.store(0); ws::drive::stickMask.store(false); sgSubActive.store(false); sgAirPhase.store(false); gbAirCam.store(false); sgLocked.store(false); gbHoldA.store(false); if (gbActive) { gbWrite(kGravVanilla); gbActive = false; } gbState = 0; }
void sgStatus(std::uint64_t now) { static std::uint64_t last = 0; static unsigned logs = 0; if (!sgTarget || now - last < 20000 || logs >= 20) return; last = now; ++logs;
  char line[900]; int len = std::snprintf(line, sizeof line, "WS_SET_GRAVITY_STATUS calls=%llu distinct_blocks=%u hero_block=0x%llx substituted_calls=%llu per_block=",
    (unsigned long long)sgCalls.load(), sgDistinct.load(), (unsigned long long)gbFound.load(), (unsigned long long)sgSubCalls.load());
  unsigned nn = sgDistinct.load(); for (unsigned i = 0; i < nn && i < 24 && len > 0 && len < int(sizeof line) - 40; ++i)
    len += std::snprintf(line + len, sizeof line - std::size_t(len), "%s%llx:%llu", i ? "," : "", (unsigned long long)(sgSeen[i] & 0xFFFFFF), (unsigned long long)sgCount[i].load());
  msm2::writeLog("%s", line); }
struct ChargeMeasure { std::uint64_t release{}, hold{}; float y0{}, apex{}; bool active{}; } cm; unsigned cmLogs{};
void m8ChargeMeasure(const msm2::Snapshot& hero, std::uint64_t now) {
  auto rel = jiRelease.load(), pr = jiPress.load();
  if (rel && rel != cm.release && rel > pr && hero.hero && now - lastWsMs.load() > 1500 && now - rel < 300) {
    if (cm.active && cmLogs < 40) { ++cmLogs; msm2::writeLog("WS_CHARGE_MEASURE hold_ms=%llu rise_m=%.2f cut_by_next_release=1 read_only=1", (unsigned long long)cm.hold, cm.apex - cm.y0); }
    cm = {}; cm.release = rel; cm.hold = rel - pr; cm.y0 = cm.apex = hero.position[1]; cm.active = true; return; }
  if (!cm.active) return;
  if (hero.hero) cm.apex = std::fmax(cm.apex, hero.position[1]);
  if (now - cm.release > 3000) { cm.active = false; if (cmLogs < 40) { ++cmLogs;
    msm2::writeLog("WS_CHARGE_MEASURE hold_ms=%llu rise_m=%.2f read_only=1", (unsigned long long)cm.hold, cm.apex - cm.y0); } }
}
void m8JumpConfig(const msm2::Snapshot& hero, std::uint64_t now) {
  if (!killed.load() && hero.hero && !jiStarted.exchange(true)) { if (HANDLE h = CreateThread(nullptr, 0, jiPoll, nullptr, 0, nullptr)) CloseHandle(h); }
  if (!ws::drive::jumpConfigWrite.load() || killed.load()) return;
  int st = jcState.load();
  if (st == 0) { if (!hero.hero) return; jcState.store(1);
    if (HANDLE h = CreateThread(nullptr, 0, jcScan, nullptr, 0, nullptr)) { CloseHandle(h); } else jcState.store(3);
    return; }
  if (st != 2) return;
  bool ws = engagedManager.load() != 0 && now - lastWsMs.load() < 150;
  if (ws && !jcApplied && jcWrites < 2000) { jcWriteAll(true); jcApplied = true; }
  else if (!ws && jcApplied && now - lastWsMs.load() > 1500) { jcWriteAll(false); jcApplied = false; }
}
void jcRestoreNow() { if (jcState.load() == 2 && jcApplied) { jcWriteAll(false); jcApplied = false; } }
}
namespace msm2::camera_ref {
void configure(bool verified, std::uintptr_t image, std::size_t imageSize) {
  if (!verified || !image || imageSize <= kEntryRva + 64) { writeLog("WS_CAMERA_REF admitted=0 reason=build_or_image_unverified"); return; }
  sgInstall(image, imageSize);
  // M10z-r8: one-time code capture of the hero position writer and its callers (pdata bounds, <= 4 KiB each) for offline
  // tracing of where the new position (and the fall velocity) comes from. Log only; derived findings go to analysis/.
  { const std::uintptr_t rvas[] = {0x2CFC900, 0x351EEA7, 0x3519E10};
    for (auto rva : rvas) { if (rva >= imageSize) continue; DWORD64 fb = 0; auto* fe = RtlLookupFunctionEntry(image + rva, &fb, nullptr);
      if (!fe || fb != image) { writeLog("WS_CODE_DUMP rva=0x%llx pdata=0", (unsigned long long)rva); continue; }
      std::uintptr_t b = image + fe->BeginAddress, e = image + fe->EndAddress; if (e <= b || e - b > 4096) e = b + 4096;
      writeLog("WS_CODE_DUMP rva=0x%llx begin=0x%lx end=0x%lx size=%llu", (unsigned long long)rva, (unsigned long)fe->BeginAddress, (unsigned long)fe->EndAddress, (unsigned long long)(e - b));
      for (std::uintptr_t a = b; a < e; a += 32) { unsigned char buf[32]{}; std::size_t n = std::min<std::uintptr_t>(32, e - a); if (!readMemory(a, buf, n)) break;
        char hex[65]{}; for (std::size_t i = 0; i < n; ++i) std::snprintf(hex + 2 * i, 3, "%02x", buf[i]);
        writeLog("WS_CODE_DUMP_BYTES begin=0x%lx off=0x%llx hex=%s", (unsigned long)fe->BeginAddress, (unsigned long long)(a - b), hex); } } }
  if (0x367E5B0 < imageSize) { if (HANDLE h = CreateThread(nullptr, 0, wrCallerScan, reinterpret_cast<void*>(image), 0, nullptr)) CloseHandle(h); }
  // M21z-r4 (logs 20261129-002638/-003829/-004320): the game's air state 0xB44F0A0 (vtable RVA 0x12E0CD0) ends ~0.73 s
  // after its start on the street but only after ~1.1-1.3 s on a flat face, independent of our landing; no settable
  // flag was found in the hero actor / traversal machine. One-time read-only capture of the air state's vtable slots and
  // their function bodies (pdata bounds, <= 4 KiB each) to locate its landing check offline (Scripted Flight's strings
  // name a native "goodGround -> TransitionLand" path; that MOD's code/offsets are not used). Log only.
  // M21z-r5 (log 20261129-004843): 0x12E0CD0 is not a vtable (its "slots" were code bytes, all outside the image): the
  // state descriptor's first qword points to code. Capture the descriptors (0xB44F0A0 air, 0xB459DD0 landing,
  // 0xB44E0B0 ground) as qwords, and the bodies of every in-image pointer of the air descriptor (<= 16 functions).
  { const std::uintptr_t descs[] = {0xB44F0A0, 0xB459DD0, 0xB44E0B0};
    for (auto d : descs) { if (d + 0x100 > imageSize) continue; std::uintptr_t q[32]{}; if (!readMemory(image + d, q, sizeof q)) continue;
      char list[32 * 12 + 1]{}; int len = 0;
      for (int i = 0; i < 32; ++i) { std::uint64_t r = q[i] >= image && q[i] - image < imageSize ? q[i] - image : 0; len += std::snprintf(list + len, sizeof list - len, "%s%llx", i ? "," : "", (unsigned long long)r); }
      writeLog("WS_AIR_VT desc=0x%llx qwords_rva=%s read_only=1", (unsigned long long)d, list);
      if (d != 0xB44F0A0) continue;
      // M21z-r6 (log 20261129-005553): descriptor qwords 0/3 are short constructor-like stubs; qword 12 (RVA 0x5461F08 for the
      // air state) points into read-only data: read it as the state class vtable and capture each slot (fixed 0x600 bytes
      // from the entry, the pdata entries were split fragments).
      // M21z-r7 (log 20261129-010104): q[12]+31*8 holds the RTTI locator (0x8FEA6B8) and q[12]+32*8 (RVA 0x5462000) starts
      // the class vtable (slot 0 init, slots 1-2 -> 0x29BD400, slot 6 = deleting destructor of a 0x498-byte object).
      // Capture vtable slots 7..86 (0x400 bytes each); slots 0-6 were captured in r6.
      if (q[12] < image || q[12] - image + 120 * 8 > imageSize) continue;
      std::uintptr_t vt[80]{}; if (!readMemory(q[12] + (32 + 7) * 8, vt, sizeof vt)) continue;
      { char vl[80 * 12 + 1]{}; int vlen = 0;
        for (int i = 0; i < 80; ++i) { std::uint64_t r = vt[i] >= image && vt[i] - image < imageSize ? vt[i] - image : 0; vlen += std::snprintf(vl + vlen, sizeof vl - vlen, "%s%llx", i ? "," : "", (unsigned long long)r); }
        writeLog("WS_AIR_VT class_vt=0x%llx slots_rva=%s read_only=1", (unsigned long long)(q[12] - image), vl); }
      // M21z-r8: bodies captured in log 20261129-010601; the slot list stays, the 80 KB of bytes are no longer logged.
      for (int i = 0; i < 0; ++i) { if (vt[i] < image || vt[i] - image + 0x400 > imageSize) continue;
        std::uintptr_t b = vt[i], e = b + 0x400;
        writeLog("WS_AIR_CODE vslot=%d rva=0x%llx size=1024", i + 7, (unsigned long long)(b - image));
        for (std::uintptr_t a2 = b; a2 < e; a2 += 64) { unsigned char buf[64]{}; if (!readMemory(a2, buf, 64)) break;
          char hex[129]{}; for (std::size_t k = 0; k < 64; ++k) std::snprintf(hex + 2 * k, 3, "%02x", buf[k]);
          writeLog("WS_AIR_CODE_BYTES begin=0x%llx off=0x%llx hex=%s", (unsigned long long)(b - image), (unsigned long long)(a2 - b), hex); } } } }
  // M20b: one-time read-only capture around the WR Init/Entry call sites seen while standing on a face
  // (WS_FACE_WR_START caller_rva 0x367e6af / 0x367e6ce, log 20261126-122944): the caller's bounds and the code before the
  // calls, for offline analysis of the WR start decision. Log only; derived findings go to analysis/.
  { const std::uintptr_t rva = 0x367E6AF;
    DWORD64 fb = 0; auto* fe = rva < imageSize ? RtlLookupFunctionEntry(image + rva, &fb, nullptr) : nullptr;
    if (!fe || fb != image) writeLog("WS_WR_CALLER_DUMP rva=0x%llx pdata=0", (unsigned long long)rva);
    else { std::uintptr_t fbeg = fe->BeginAddress, fend = fe->EndAddress;
      std::uintptr_t b = rva > fbeg + 0xC00 ? rva - 0xC00 : fbeg, e = std::min<std::uintptr_t>(fend, rva + 0x100);
      writeLog("WS_WR_CALLER_DUMP rva=0x%llx begin=0x%llx end=0x%llx dump_from=0x%llx dump_to=0x%llx", (unsigned long long)rva, (unsigned long long)fbeg, (unsigned long long)fend, (unsigned long long)b, (unsigned long long)e);
      for (std::uintptr_t a = b; a < e; a += 32) { unsigned char buf[32]{}; std::size_t n = std::min<std::uintptr_t>(32, e - a); if (!readMemory(image + a, buf, n)) break;
        char hex[65]{}; for (std::size_t i = 0; i < n; ++i) std::snprintf(hex + 2 * i, 3, "%02x", buf[i]);
        writeLog("WS_WR_CALLER_BYTES rva=0x%llx hex=%s", (unsigned long long)a, hex); } } }
  target = image + kEntryRva;
  DWORD64 base = 0; auto* f = RtlLookupFunctionEntry(target, &base, nullptr);
  unsigned char entry[64]{}; char hash[65]{};
  bool ok = f && base == image && f->BeginAddress == kEntryRva && readMemory(target, entry, sizeof(entry)) &&
            sha256(entry, sizeof(entry), hash) && !std::strcmp(hash, kEntrySha);
  if (!ok) { writeLog("WS_CAMERA_REF admitted=0 reason=entry_pdata_or_hash_mismatch sha=%s", hash[0] ? hash : "none"); return; }
  HMODULE pin = nullptr;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&configure), &pin)) return;
  auto init = MH_Initialize(); if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) return;
  gmInstall(image, imageSize);   // M10z-r9 hero mover
  if (ws::drive::wsWrRequestDiag.load()) wrRequestInstall(image, imageSize);   // M20d read-only WR request diagnostic
  sp2Install(image, imageSize);  // M10z-r15 hero SetPosition
  jlInstall(image, imageSize);   // M21af-r6 jump state slot 28 (log only)
  mountProbeInstall(image, imageSize);   // M21if (log only)
  blendInstall(image, imageSize); followInstall(image, imageSize); swingInstall(image, imageSize); airTrickInstall(image, imageSize); wingInstall(image, imageSize); swCheckInstall(image, imageSize);   // M21ij
  if (MH_CreateHook(reinterpret_cast<void*>(target), reinterpret_cast<void*>(&ws_camref_thunk), &ws_camref_original) != MH_OK) return;
  installed = MH_EnableHook(reinterpret_cast<void*>(target)) == MH_OK;
  if (installed.load()) {ws_wallsprint_update_listener.store(&onWallSprintUpdate, std::memory_order_release);
    faceWrImage=image;faceWrImageSize=imageSize;ws::capture::faceEventListener.store(&faceWrEvent,std::memory_order_release);}
  if (installed.load() && imageSize > kSetterRva + 64) {
    setTarget = image + kSetterRva; DWORD64 sb = 0; auto* sf = RtlLookupFunctionEntry(setTarget, &sb, nullptr);
    unsigned char se[64]{}; char sh[65]{};
    bool sok = sf && sb == image && sf->BeginAddress == kSetterRva && readMemory(setTarget, se, sizeof se) && sha256(se, sizeof se, sh);
    setYawLock = sok && !std::strcmp(sh, "8960cb933fa8809c7afd629212b2a7952230658ec7471a7279504d7a866ff55f");
    if (sok && MH_CreateHook(reinterpret_cast<void*>(setTarget), reinterpret_cast<void*>(&ws_camset_thunk), &ws_camset_original) == MH_OK)
      setInstalled = MH_EnableHook(reinterpret_cast<void*>(setTarget)) == MH_OK;
    writeLog("WS_CAMERA_SETTER admitted=%u rva=0x3350220 pdata_begin=%u entry_sha256=%s mode=capture_plus_ws_preserve_flags pinned_sha_admitted=%u", unsigned(setInstalled.load()), unsigned(sf && sf->BeginAddress == kSetterRva), sh[0] ? sh : "none", unsigned(setYawLock.load()));
  }
  writeLog("WS_CAMERA_REF admitted=%u entry_rva=0x1065680 entry_sha256=%s flag_offset=0x304 mode=actor_relative_only_during_WS thunk=record_rcx_tailjump",
           unsigned(installed.load()), kEntrySha);
}

void onWallSprintUpdate() noexcept {
  if (!installed.load() || killed.load()) return;
  auto manager = ws_camref_this;
  if (!manager || manager > UINTPTR_MAX - 0x400) return;
  auto nowMs = GetTickCount64();
  // M5e-2: a new WS session starts after a >300 ms gap. Engage the actor-relative camera only once the
  // orientation override has rotated the hero onto the wall (entry 0.70 s + 0.25 s rotation), so the camera
  // blend starts from the final frame instead of following the rotating actor axes (camera dived to the feet).
  if (nowMs - lastWsMs.load() > 300) wsSessionStartMs.store(nowMs);
  lastWsMs.store(nowMs);ws_face_wr_diagnostic_tag.store(0);
  if(stopHopRun.exchange(false)||stopFacingRun.load()||stopEndReady.load()){
    stopEndReady.store(false);airFacingEnd("new_ws_stop_cancelled");gfFaceAirNow.store(false);gfAir.store(false);gfPinnedNow.store(false);gfOn.store(false);
    msm2::writeLog("WS_STOP_TRACE event=cancel reason=new_ws rows_released=1 blend=0");
  }
  if (engagedManager.load() == manager) return;
  if (nowMs - wsSessionStartMs.load() < kEngageDelayMs) { delayedUpdates.fetch_add(1); return; }
  if (engagedManager.load()) restore("manager_changed");
  unsigned char current = 0;
  if (!writableByte(manager + kActorRelativeFlag) || !readMemory(manager + kActorRelativeFlag, &current, 1)) { refusedWritable.fetch_add(1); return; }
  savedFlag.store(current);
  *reinterpret_cast<volatile unsigned char*>(manager + kActorRelativeFlag) = 1;
  engagedManager.store(manager); engages.fetch_add(1); ws_camera_engage_ms.store(GetTickCount64());
}

// M21gm: the worker samples every 100 ms, so a wrap started up to 0.1 s after its request (the hero went on past the edge)
// and the turned hero waited up to 0.1 s more for the new hold. A requested transfer and a running turn are now handled on
// the 10 ms poll. A turn to world up keeps the 100 ms tick: its end test needs a fresh vertical speed (M21ge).
bool wrapTickDue() noexcept {
  if (!installed.load() || killed.load()) return false;
  return (gbState == 2 && geTransfer.load()) || (gbState == 4 && gbN[1] <= 0.99f);
}
void wrapTick(const msm2::Snapshot& snapshot, const ws::diag::Motion& motion) noexcept { m10GravityTest(snapshot, motion, GetTickCount64()); }
void diagnosticPoll() noexcept {
  if(!installed.load()||killed.load()||!ws::drive::wsGravityTest.load())return;
  static StateCadence cadence;auto now=GetTickCount64();if(!cadence.due(now))return;
  msm2::Snapshot snapshot{};msm2::sample(snapshot);stateDiagnosticTick(snapshot,now);
}
// M21bj (R6, read-only diagnostic): the camera does not follow positions the MOD writes during face air (M11/M16/M17,
// VERIFIED-RUNTIME) and its follow position is not in the hero object (M17 WS_POSITION_MIRROR). Every 50 ms the camera
// manager (0x2000 bytes) and up to 64 objects it points to (0x400 bytes each, depth 1) are scanned for float vectors
// within 2.5 m of the hero while the game moves him (no face air, no released fall); for candidates matching >= 90 % of
// >= 40 such samples, the distance to the hero during the face air / released fall is reported. A candidate that stays
// behind there is the camera follow source. No write.
namespace m21ct {
constexpr unsigned kMgrBytes = 0x2000, kObjs = 64, kObjBytes = 0x400, kSlots = kMgrBytes / 4 + kObjs * (kObjBytes / 4);
unsigned nG[kSlots]{}, nearG[kSlots]{}, nA[kSlots]{}; float sumA[kSlots]{}, maxA[kSlots]{}, sumG[kSlots]{}; std::uintptr_t objPtr[kObjs]{};
std::uintptr_t mgr{}; std::uint64_t last{}; unsigned reports{}, airSamples{}; bool wasAir{};
}
void m21CamTarget(const msm2::Snapshot& hero, std::uint64_t now) {
  using namespace m21ct;
  const std::uintptr_t m = ws_camref_this;
  if (!m || m > UINTPTR_MAX - kMgrBytes || now - last < 50 || reports >= 12 || killed.load()) return;
  last = now;
  const float* hp = hero.position; if (!std::isfinite(hp[0] + hp[1] + hp[2]) || (hp[0] == 0.f && hp[1] == 0.f && hp[2] == 0.f)) return;
  if (m != mgr) { mgr = m; std::memset(nG, 0, sizeof nG); std::memset(nearG, 0, sizeof nearG); std::memset(nA, 0, sizeof nA); std::memset(sumA, 0, sizeof sumA); std::memset(maxA, 0, sizeof maxA); std::memset(sumG, 0, sizeof sumG); std::memset(objPtr, 0, sizeof objPtr); airSamples = 0; }
  const bool air = gfFaceAirNow.load() || gfAir.load(), ground = !air && (!gfOn.load() || gfPinnedNow.load());
  static float buf[kMgrBytes / 4]; if (!msm2::readMemory(m, buf, sizeof buf)) return;
  auto visit = [&](unsigned base, const float* f, unsigned count) {
    for (unsigned k = 0; k + 2 < count; ++k) {
      const float x = f[k], y = f[k + 1], z = f[k + 2]; if (!std::isfinite(x + y + z)) continue;
      const float d = std::sqrt((x - hp[0]) * (x - hp[0]) + (y - hp[1]) * (y - hp[1]) + (z - hp[2]) * (z - hp[2]));
      const unsigned s = base + k;
      if (ground) { ++nG[s]; if (d < 2.5f) { ++nearG[s]; sumG[s] += d; } }
      else if (air && nG[s] >= 40 && nearG[s] * 10 >= nG[s] * 9) { ++nA[s]; sumA[s] += d; if (d > maxA[s]) maxA[s] = d; } } };
  visit(0, buf, kMgrBytes / 4);
  unsigned o = 0;
  for (unsigned k = 0; k < 0x400 / 8 && o < kObjs; ++k) {
    std::uintptr_t ptr; std::memcpy(&ptr, reinterpret_cast<const char*>(buf) + k * 8, 8);
    if (ptr < 0x10000 || ptr > 0x7FFFFFFFFFFFull || (ptr & 7)) continue;
    const unsigned base = kMgrBytes / 4 + o * (kObjBytes / 4);
    if (objPtr[o] != ptr) { objPtr[o] = ptr; for (unsigned j = 0; j < kObjBytes / 4; ++j) { nG[base + j] = nearG[base + j] = nA[base + j] = 0; sumA[base + j] = maxA[base + j] = sumG[base + j] = 0.f; } }
    float ob[kObjBytes / 4]; if (msm2::readMemory(ptr, ob, sizeof ob)) visit(base, ob, kObjBytes / 4);
    ++o; }
  if (air) ++airSamples;
  if (wasAir && !air && airSamples >= 10) {   // report after each face air / released fall with enough samples
    ++reports; unsigned shown = 0;
    msm2::writeLog("WS_CAM_TARGET_SCAN report=%u air_samples=%u manager=0x%llx objects=%u diagnostic_only=1", reports, airSamples, (unsigned long long)m, o);
    for (unsigned s = 0; s < kSlots && shown < 24; ++s) {
      if (nA[s] < 5) continue;
      ++shown; const bool inMgr = s < kMgrBytes / 4; const unsigned obj = inMgr ? 0 : (s - kMgrBytes / 4) / (kObjBytes / 4), off = inMgr ? s * 4 : ((s - kMgrBytes / 4) % (kObjBytes / 4)) * 4;
      msm2::writeLog("WS_CAM_TARGET cand=%s%u off=0x%x ptr=0x%llx G_near=%u/%u G_mean=%.3f A_n=%u A_mean=%.3f A_max=%.3f", inMgr ? "mgr" : "obj", obj, off, (unsigned long long)(inMgr ? m : objPtr[obj]), nearG[s], nG[s], nearG[s] ? sumG[s] / nearG[s] : -1.f, nA[s], sumA[s] / nA[s], maxA[s]); }
    std::memset(nA, 0, sizeof nA); std::memset(sumA, 0, sizeof sumA); std::memset(maxA, 0, sizeof maxA); airSamples = 0; }
  wasAir = air;
}
// M21ck: the M21bm one-shot hardware write watch on the camera follow point was removed; it found the writer RVA
// 0x106620E (M21bn) and set debug registers in every game thread.
// M21hx: OFF: no new WS at once; a face hold first ends like B (gravity and camera turn back as usual), then the parts that start
// WS are closed. ON: they get their configured values back.
void wsSwitchTick(std::uint64_t now) {
  static bool applied = true, leaving = false, keepGravity = false, keepEntry = false, keepCharge = false; static std::uint64_t since = 0;
  const bool want = switchWant.load(); if (want == applied && !leaving) return;
  if (!want && !leaving) { leaving = true; since = now; ws::drive::wsOn.store(false); const bool hold = gbHoldA.load() || gfOn.load() || gbState >= 2;
    if (hold) wgiBTaps.fetch_add(1);
    msm2::writeLog("WS_SWITCH event=off source=%s hold=%d state=%d", switchSrc.load() == 2 ? "pad" : "key", int(hold), gbState);
    if (ws::settings::switchSound.load()) { if (HANDLE t = CreateThread(nullptr, 0, switchBeep, nullptr, 0, nullptr)) CloseHandle(t); } return; }
  if (leaving) {
    if (want) { leaving = false; ws::drive::wsOn.store(true); msm2::writeLog("WS_SWITCH event=on reason=before_off_done"); return; }
    if ((gbHoldA.load() || gfOn.load() || gbState >= 2) && now - since < 2000) return;
    leaving = false; applied = false; keepGravity = ws::drive::wsGravityTest.exchange(false); keepEntry = ws::drive::wsGroundEntry.exchange(false); keepCharge = ws::drive::wsChargeJump.exchange(false);
    msm2::writeLog("WS_SWITCH event=off_done after_ms=%llu state=%d", (unsigned long long)(now - since), gbState); return; }
  applied = true; ws::drive::wsGravityTest.store(keepGravity); ws::drive::wsGroundEntry.store(keepEntry); ws::drive::wsChargeJump.store(keepCharge); ws::drive::wsOn.store(true);
  msm2::writeLog("WS_SWITCH event=on source=%s", switchSrc.load() == 2 ? "pad" : "key");
  if (ws::settings::switchSound.load()) { if (HANDLE t = CreateThread(nullptr, 0, switchBeep, reinterpret_cast<void*>(1), 0, nullptr)) CloseHandle(t); }
}
void tick(const msm2::Snapshot& snapshot, const ws::diag::Motion& motion, bool available, float sx, float sy, bool stick) noexcept {
  auto now = GetTickCount64();
  wsSwitchTick(now);
  if (engagedManager.load()) {
    auto since = now - lastWsMs.load(); auto start = exitBlendStart.load();
    if (gbHoldA.load()) since = 0;   // M10o: keep the WS camera while the wall gravity is held
    if (since < 150) { if (start) exitBlendStart.store(0); }
    else if (!start) exitBlendStart.store(now);
    else if (camUpSettled.load() || now - start > kExitBlendMs) { exitBlendStart.store(0); camUpValid = false; restore(camUpSettled.load() ? "wallsprint_ended_up_settled" : "wallsprint_ended_blend_timeout"); }
  }
  // (Disabled by default: actor_writer.cpp now starts with the accepted offset 0xD34, so the guard below returns at once.)
  // Read-only scan on the ground (no WS in the last second), moving: the camera forward is the unit vector whose
  // horizontal part is parallel to travel for a forward stick and perpendicular for a sideways stick
  // (travel = sign(sx) * h * cross(forward, up)). Accepted once per process; then used for camera-relative WS input.
  selectCamera(snapshot, now);
  // M10z-r7 (log 20261109-023914): during a face-as-ground hold the game switched the camera manager; the WS camera was
  // restored (`camera_manager_changed`) and never engaged again (engaging only ran on WS updates). While the wall
  // gravity is held, the WS camera is engaged on the current manager.
  // M21km-r9b (log 20261214-165710 08:01:53.4-54.0 UTC, VERIFIED-RUNTIME): after B on a ceiling the exit roll had turned the
  // camera up only ~6 deg when the game's fall camera became the live manager (`camera_manager_changed`); the WS camera was
  // restored, the setter stopped calling the exit blend and the new manager kept the upside-down up for good. An unfinished
  // exit blend whose camera up is still more than 60 deg off world up now engages the new manager and goes on.
  const std::uint64_t xbStart = exitBlendStart.load();
  const bool exitRollPending = xbStart && camUpValid && !camUpSettled.load() && camUp[1] < 0.5f && now - xbStart < kExitBlendMs + 2000;
  { static std::uint64_t xrLog = 0; if (xbStart && !engagedManager.load() && camUp[1] < 0.5f && now - xrLog > 500) { xrLog = now;
      static unsigned xrLogs = 0; if (xrLogs++ < 30) writeLog("WS_CAMERA_REF exit_roll_check pending=%d valid=%d settled=%d cam_up_y=%.3f age_ms=%llu installed=%d manager=0x%llx", int(exitRollPending), int(camUpValid), int(camUpSettled.load()), camUp[1], (unsigned long long)(now - xbStart), int(installed.load()), (unsigned long long)ws_camref_this); } }
  if ((gbHoldA.load() || exitRollPending) && !killed.load() && installed.load() && !engagedManager.load()) { auto m = ws_camref_this;
    unsigned char cur = 0;
    if (m && m <= UINTPTR_MAX - 0x400 && writableByte(m + kActorRelativeFlag) && readMemory(m + kActorRelativeFlag, &cur, 1)) {
      savedFlag.store(cur); *reinterpret_cast<volatile unsigned char*>(m + kActorRelativeFlag) = 1;
      engagedManager.store(m); engages.fetch_add(1); ws_camera_engage_ms.store(now);
      static unsigned reLogs = 0; if (reLogs++ < 20) writeLog("WS_CAMERA_REF reengage reason=%s manager=0x%llx cam_up_y=%.3f", gbHoldA.load() ? "gravity_hold" : "exit_roll", (unsigned long long)m, camUp[1]); } }
  m6GroundTurn(snapshot, motion, stick, now);
  m6Framing(snapshot, motion, now);
  m6SetterLog(snapshot, now);
  m6Exit(snapshot, now);
  m8JumpTrace(snapshot, motion, now);
  m8JumpConfig(snapshot, now);
  m8InputHooks(now);
  m8WgiHooks(now);
  m8ApiHooks(now);
  m8ChargeMeasure(snapshot, now);
  m9VelocitySearch(snapshot, motion, now);
  m10GravityTest(snapshot, motion, now);
  wrapTraceDump();
  sgStatus(now);
  m5eDistance(snapshot, now);
  m5ePitch(snapshot, now);
  m21CamTarget(snapshot, now);
  camFollowLog();
  camModeLog();
  if (now - statusLastMs >= 5000 && statusLogs < 40) { statusLastMs = now; ++statusLogs;
    float f[3]{}; bool fOk = ws_camref_this && ws_camref_this <= UINTPTR_MAX - 0x1000 && msm2::readMemory(ws_camref_this + 0xD34, f, sizeof f);
    msm2::writeLog("WS_CAMERA_DIAG_STATUS installed=%u killed=%u manager=0x%llx raw=0x%llx callers_seq=%llu hero=0x%llx pos=%.1f,%.1f,%.1f cam_f_read=%u cam_f=%.3f,%.3f,%.3f dist_slots=%u pitch_samples=%u pitch_range=%.2f..%.2f pitch_logs=%u engaged=%u",
      unsigned(installed.load()), unsigned(killed.load()), (unsigned long long)ws_camref_this, (unsigned long long)ws_camref_raw, (unsigned long long)ws_camref_seq, (unsigned long long)snapshot.hero, snapshot.position[0], snapshot.position[1], snapshot.position[2],
      unsigned(fOk), f[0], f[1], f[2], distCount, pitchSamples, pitchMin, pitchMax, pitchLogs, unsigned(engagedManager.load() != 0)); }
  auto manager = ws_camref_this;
  (void)available;
  if (ws_camera_forward_offset.load() || !manager || !motion.valid || now - lastWsMs.load() < 1000 || !stick) return;
  float vx = motion.velocity.x, vz = motion.velocity.z, sp = std::sqrt(vx * vx + vz * vz);
  if (!std::isfinite(sp) || sp < 3.f) return;
  vx /= sp; vz /= sp;
  const bool forward = sy > 0.8f && std::fabs(sx) < 0.3f, side = std::fabs(sx) > 0.7f && std::fabs(sy) < 0.35f;
  if (!forward && !side) return;
  unsigned char span[kScanSpan];
  unsigned validBytes = 0;
  for (unsigned o = 0; o < kScanSpan; o += 0x400) { if (!readMemory(manager + o, span + o, 0x400)) break; validBytes = o + 0x400; }
  if (!validBytes) return;
  ++scanSamples;
  const float sgn = sx > 0 ? 1.f : -1.f;
  const unsigned validSlots = (validBytes - 12) / 4 + 1;
  for (unsigned i = 0; i < validSlots; ++i) {
    float v[3]; std::memcpy(v, span + 4 * i, sizeof v);
    if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2])) continue;
    float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (n < 0.95f || n > 1.05f) continue;
    float h = std::sqrt(v[0] * v[0] + v[2] * v[2]); if (h < 0.3f) continue;
    float fx = v[0] / h, fz = v[2] / h;
    auto& s = slots[i];
    if (forward) { s.fn++; s.fsum += fx * vx + fz * vz; }
    else { s.sn++; s.sdot += fx * vx + fz * vz; s.scross += sgn * (-fz * vx + fx * vz); }
  }
  int best = -1; double bestScore = 0;
  for (unsigned i = 0; i < kScanSlots; ++i) {
    const auto& s = slots[i];
    if (s.fn < 10 || s.sn < 10) continue;
    double f = s.fsum / s.fn, d = s.sdot / s.sn, x = s.scross / s.sn;
    double score = std::fmin(std::fabs(f), std::fabs(x)) - std::fabs(d);
    if (score > bestScore) { bestScore = score; best = int(i); }
  }
  if (best >= 0 && now - lastScanLog > 3000) {
    lastScanLog = now;
    const auto& s = slots[unsigned(best)];
    double f = s.fsum / s.fn, d = s.sdot / s.sn, x = s.scross / s.sn;
    bool ok = std::fabs(f) > 0.9 && std::fabs(d) < 0.3 && std::fabs(x) > 0.85;
    int forwardSign = f > 0 ? 1 : -1, hand = (x > 0 ? 1 : -1) * forwardSign;
    if (ok) { ws_camera_forward_sign.store(forwardSign); ws_camera_handedness.store(hand); ws_camera_forward_offset.store(unsigned(best) * 4); }
    writeLog("WS_CAMERA_FORWARD_SCAN samples=%u best_offset=0x%x forward_n=%u forward_dot=%.4f side_n=%u side_dot=%.4f side_cross=%.4f accepted=%u forward_sign=%d handedness=%d game_write=0",
             scanSamples, unsigned(best) * 4, s.fn, f, s.sn, d, x, unsigned(ok), forwardSign, hand);
  }
}

void kill() noexcept { ws_face_wr_diagnostic_tag.store(0);ws::capture::faceEventListener.store(nullptr); stateDiagOn.store(false);gbRestoreNow(); jcRestoreNow(); killed = true; ws_wallsprint_update_listener.store(nullptr); restore("kill"); }
void stop() noexcept {
  ws_face_wr_diagnostic_tag.store(0);ws::capture::faceEventListener.store(nullptr);
  stateDiagOn.store(false);gbRestoreNow(); jcRestoreNow(); killed = true; ws_wallsprint_update_listener.store(nullptr); restore("stop");
  stateReport("exit");
  for (int m = 0; m < 4; ++m) { if (xgTarget[m]) MH_DisableHook(xgTarget[m]); if (xsTarget[m]) MH_DisableHook(xsTarget[m]); }
  if (sgTarget) sgManualUnhook();
  if (wgiReadTarget) MH_DisableHook(wgiReadTarget);
  if (wgiVibTarget) MH_DisableHook(wgiVibTarget);
  for (int k = 0; k < kApiN; ++k) if (apiTarget[k]) MH_DisableHook(apiTarget[k]);
  if (setInstalled.exchange(false)) MH_DisableHook(reinterpret_cast<void*>(setTarget));
  if (installed.exchange(false)) MH_DisableHook(reinterpret_cast<void*>(target));
}
}
