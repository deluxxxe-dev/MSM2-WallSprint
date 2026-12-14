// Web swing under a face's gravity (M21ip). The game's swing works with the world's up. It keeps doing that in a frame turned so that the world's up is the face's normal:
// real vector = R * game vector. Pure math, unit tested.
#pragma once
#include <cmath>
#include <cstring>
namespace ws::swing {
inline float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
// Both the first move and the current game state must identify the same flight.
inline bool sameFlight(int owner, int current, bool blending) {
  return !blending && (owner == 2 || owner == 3) && owner == current;
}
// M21kd: the first SwingJump displacement belongs to the next move.
// Keep the last measured swing velocity. A one-tick swing has no such sample.
inline bool sampleMotion(double dt, bool swingJumpExit, bool sampled,
                         const float* now, const float* previous, float* velocity) {
  if (!(dt > 0.004 && dt < 0.1) || (swingJumpExit && sampled)) return false;
  for (int i=0; i<3; ++i)
    velocity[i] += 0.4f * ((now[i] - previous[i]) / float(dt) - velocity[i]);
  return true;
}
// M21js: Fall can briefly replace SwingJump on a chained swing. Only accept
// this extra route within the early carry window of a released swing.
inline bool restartWindow(bool swingJump, bool fall, bool fromSwing, float elapsed) {
  return elapsed >= 0.f && ((swingJump && elapsed < 1.f) ||
                           (fall && fromSwing && elapsed < 0.35f));
}
// M21jo: a zero swing request can still have a moving face flight behind it.
inline bool takeFlightVelocity(const float* flight, float* request) {
  const float speed2 = dot(flight, flight);
  if (!(dot(request, request) == 0.f && speed2 > 0.f && speed2 <= 30.f * 30.f)) return false;
  for (int i = 0; i < 3; ++i) request[i] = flight[i];
  return true;
}
// M21kb (log 20261213-091617 00:21:01.911-02.160 UTC, VERIFIED-RUNTIME):
// 10.205 m/s at jump, zero at swing start. Reconstruct the current jump
// velocity using the same planar and gravity components as faceAirStep.
inline bool jumpVelocity(float elapsed, const float* planar, const float* gravity,
                         const float* dash, float* out) {
  if (!(elapsed > 0.f && elapsed < 1.f && dot(dash,dash) == 0.f &&
        dot(planar,planar) > 0.01f)) return false;
  float flight[3];
  for (int i=0; i<3; ++i) flight[i]=planar[i]+gravity[i];
  return takeFlightVelocity(flight,out);
}
// M21kf: a swing can reinitialize before the first actual displacement.
// Keep one short deadline from the initial jump, never extend it on retry.
struct JumpRetry {
  double start{};
  float origin[3]{}, normal[3]{}, velocity[3]{};
  bool ready{}, fromJump{};
  void begin(double now, const float* h, const float* n, const float* v, bool ordinary) {
    start = now;
    fromJump = ordinary;
    std::memcpy(origin,h,sizeof origin);
    std::memcpy(normal,n,sizeof normal);
    std::memcpy(velocity,v,sizeof velocity);
    ready = true;
  }
  bool take(double now, unsigned ticks, const float* h, const float* n, float* v) {
    const float moved = std::hypot(h[0]-origin[0],h[1]-origin[1],h[2]-origin[2]);
    ready = ready && ticks <= 1 && now >= start && now - start < 0.05 &&
            moved < 0.01f && dot(normal,n) > 0.999f && takeFlightVelocity(velocity,v);
    return ready;
  }
};
// M21kc: only replace a slow glide initializer with a moving face jump.
inline bool canSeedGlide(const float* first, const float* second, const float* jump,
                         const float* normal) {
  const float speed2 = dot(jump,jump), rise = dot(jump,normal);
  return dot(first,first) < 1.f && dot(second,second) < 1.f &&
         speed2 <= 900.f && speed2 - rise*rise > 4.f;
}
// M21jz (20261213-082518 23:30:49.839 UTC, VERIFIED-RUNTIME): the
// prepared velocity was 6.56 m/s, yet start showed -0.00,-0.00,0.00
// and carried=0. HYPOTHESIS: the initializer left a rounding residual.
// Only tolerate it in the result, never in the original request.
inline bool canSeedRestart(const float* initialized, const float* flight) {
  const float residual2 = dot(initialized, initialized);
  const float speed2 = dot(flight, flight);
  return speed2 > 0.f && speed2 <= 900.f &&
         (residual2 == 0.f || (residual2 < 0.01f * 0.01f && speed2 >= 0.1f * 0.1f));
}
inline void cross(const float* a, const float* b, float* o) { const float r[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; for (int i = 0; i < 3; ++i) o[i] = r[i]; }
inline bool unit(float* v) { const float l = std::sqrt(dot(v, v)); if (!(l > 1e-4f) || !std::isfinite(l)) return false; for (int i = 0; i < 3; ++i) v[i] /= l; return true; }
struct Frame { float r[3][3]{}; bool on{false}; };
// n = the face's normal, way = the travel direction on the face, level = the direction the game swings to in the world (its height is ignored)
inline bool make(const float* n, const float* way, const float* level, Frame& f) {
  f.on = false; float up[3] = {n[0], n[1], n[2]}; if (!unit(up)) return false;
  const float c = dot(way, up); float ff[3]; for (int i = 0; i < 3; ++i) ff[i] = way[i] - c * up[i];
  if (!unit(ff)) return false;
  float fr[3]; cross(up, ff, fr);
  float wf[3] = {level[0], 0.f, level[2]}; if (!unit(wf)) return false;
  const float y[3] = {0.f, 1.f, 0.f}; float wr[3]; cross(y, wf, wr);
  for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) f.r[i][j] = fr[i] * wr[j] + up[i] * y[j] + ff[i] * wf[j];
  f.on = true; return true;
}
inline void real(const Frame& f, const float* v, float* o) { float r[3]; for (int i = 0; i < 3; ++i) r[i] = f.r[i][0] * v[0] + f.r[i][1] * v[1] + f.r[i][2] * v[2]; for (int i = 0; i < 3; ++i) o[i] = r[i]; }
inline void game(const Frame& f, const float* v, float* o) { float r[3]; for (int i = 0; i < 3; ++i) r[i] = f.r[0][i] * v[0] + f.r[1][i] * v[1] + f.r[2][i] * v[2]; for (int i = 0; i < 3; ++i) o[i] = r[i]; }
inline void realPoint(const Frame& f, const float* h, const float* p, float* o) { float d[3] = {p[0] - h[0], p[1] - h[1], p[2] - h[2]}; real(f, d, d); for (int i = 0; i < 3; ++i) o[i] = h[i] + d[i]; }
inline void gamePoint(const Frame& f, const float* h, const float* p, float* o) { float d[3] = {p[0] - h[0], p[1] - h[1], p[2] - h[2]}; game(f, d, d); for (int i = 0; i < 3; ++i) o[i] = h[i] + d[i]; }
// rows 0-2 = axes, row 3 = place (row vectors: world = local * m); turned about h into the game's frame
inline void gameMatrix(const Frame& f, const float* h, const float* m, float* o) { for (int i = 0; i < 16; ++i) o[i] = m[i]; for (int k = 0; k < 3; ++k) game(f, m + 4 * k, o + 4 * k); gamePoint(f, h, m + 12, o + 12); }
// M21jw: do not use our own turned matrix as a new world-space source.
inline bool refreshMatrix(float* world, const float* current, const float* lastTurned) {
  if (lastTurned && std::memcmp(current, lastTurned, 16 * sizeof(float)) == 0) return false;
  std::memcpy(world, current, 16 * sizeof(float));
  return true;
}
inline void inverseRows(const float* m, float* o) { for (int c = 0; c < 3; ++c) for (int r = 0; r < 3; ++r) o[3 * c + r] = m[4 * r + c]; }   // the 3x3 part, for an orthonormal m
inline void toWorld(const float* m, const float* l, float* o) { for (int i = 0; i < 3; ++i) o[i] = l[0] * m[i] + l[1] * m[4 + i] + l[2] * m[8 + i] + m[12 + i]; }
inline void toLocal(const float* m, const float* w, float* o) { const float d[3] = {w[0] - m[12], w[1] - m[13], w[2] - m[14]}; for (int r = 0; r < 3; ++r) o[r] = dot(d, m + 4 * r); }
// M21ju: the starting face can end during a glide. A valid live height
// replaces the old plane distance, including the game's no-ground sentinel.
inline float glideDistance(float cached, float live) {
  return std::isfinite(live) && live >= 0.f ? live : cached;
}
// the hero stays at least `clear` above the face: cuts the part of the step that goes deeper. dist = his height over the face before the step. true = the step was cut
inline bool keepOff(const float* n, float dist, float clear, float* step) { const float s = dot(step, n); const float want = std::fmax(s, std::fmin(0.05f, clear - dist)); if (!(want > s + 1e-6f)) return false; for (int i = 0; i < 3; ++i) step[i] += (want - s) * n[i]; return true; }
// the stick's direction on the world's level plane, from a camera whose up is the world's up (right = up x forward)
inline bool stick(const float* camF, float sx, float sy, float* o) { float f[3] = {camF[0], 0.f, camF[2]}; if (!unit(f)) return false; const float r[3] = {f[2], 0.f, -f[0]}; for (int i = 0; i < 3; ++i) o[i] = f[i] * sy + r[i] * sx; return unit(o); }
// M21kk (log 20261214-074429, VERIFIED-RUNTIME): during a face swing the hero transform forward never moved (0.21,0.81,0.55
// for 3 s while the velocity turned by more than 90 deg); on the ground the swing's forward follows the horizontal
// velocity with up = world up. Face analogue: up = n, forward = velocity in the face plane, turned at most maxTurn rad.
// rows: the transform's 3 axis rows (stride 4). Returns false when nothing needs to change or the rows are unusable.
inline bool faceRows(const float* rows, const float* n, const float* vel, float minSpeed, float maxTurn, float* out) {
  float ax[3][3], len[3];
  for (int r = 0; r < 3; ++r) { for (int i = 0; i < 3; ++i) ax[r][i] = rows[4 * r + i]; len[r] = std::sqrt(dot(ax[r], ax[r])); if (!(len[r] > 0.8f && len[r] < 1.2f)) return false; for (float& x : ax[r]) x /= len[r]; }
  float up[3] = {n[0], n[1], n[2]}; if (!unit(up)) return false;
  float c[3]; cross(ax[1], ax[2], c); const float hand = dot(c, ax[0]); if (std::fabs(hand) < 0.9f) return false; const float sign = hand > 0.f ? 1.f : -1.f;
  float f0[3], t[3]; const float a0 = dot(ax[2], up), at = dot(vel, up);
  for (int i = 0; i < 3; ++i) { f0[i] = ax[2][i] - a0 * up[i]; t[i] = vel[i] - at * up[i]; }
  const bool haveF = unit(f0); const float speed = std::sqrt(dot(t, t)); const bool haveT = speed >= minSpeed && unit(t);
  if (!haveF && !haveT) return false;
  float f[3];
  if (!haveF) for (int i = 0; i < 3; ++i) f[i] = t[i];
  else if (!haveT) for (int i = 0; i < 3; ++i) f[i] = f0[i];
  else { float k[3]; cross(f0, t, k); float ang = std::atan2(dot(k, up), dot(f0, t)); ang = std::fmax(-maxTurn, std::fmin(maxTurn, ang));
    float s[3]; cross(up, f0, s); for (int i = 0; i < 3; ++i) f[i] = f0[i] * std::cos(ang) + s[i] * std::sin(ang); if (!unit(f)) return false; }
  if (dot(f, ax[2]) > 0.99999f && dot(up, ax[1]) > 0.99999f) return false;
  float right[3]; cross(up, f, right); if (!unit(right)) return false;
  for (int i = 0; i < 12; ++i) out[i] = rows[i];
  for (int i = 0; i < 3; ++i) { out[i] = sign * right[i] * len[0]; out[4 + i] = up[i] * len[1]; out[8 + i] = f[i] * len[2]; }
  return true;
}
// M21kl (owner 2026-12-14, log 20261214-082823 23:29:54.641-55.6, VERIFIED-RUNTIME): after a face swing the game's
// SwingJump moved the hero up the world 0.46 m in its first frame, fading to 0 at ~0.7 s, but the face fall ran its own
// gravity and kept 1.9 m/s along the face up. The game's world-up speed of that step is the vanilla push; the velocity
// along the face up is raised to it (never lowered, at most 30 m/s). Returns the added speed, 0 if none.
inline float swingJumpLift(float* v, const float* up, const float* gameStep, float gameDt) {
  if (!(gameDt >= 0.005f && gameDt <= 0.1f)) return 0.f;
  const float vy = gameStep[1] / gameDt; if (!std::isfinite(vy) || !(vy > 0.f)) return 0.f; // M21kl-r1: only while the game pushes up
  const float want = std::fmin(vy, 30.f), now = dot(v, up); if (!(want > now)) return 0.f;
  for (int i = 0; i < 3; ++i) v[i] += (want - now) * up[i];
  return want - now; }
}
