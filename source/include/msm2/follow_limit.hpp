// The camera's follow point on a face (M21io): its offset from the hero may only change smoothly. Pure math, unit tested.
#pragma once
#include <cmath>
namespace ws::follow {
constexpr float kNormal = 0.35f, kPlane = 1.0f, kTau = 0.10f, kSpeed = 4.0f, kFar = 5.0f;
// the offset the game asked for, cut to 0.35 m along the face normal and 1 m along the face
inline void cut(const float* o, const float* n, float* out) {
  for (int i = 0; i < 3; ++i) out[i] = o[i];
  const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
  if (std::fabs(l - 1.f) < 0.05f) { const float d = o[0] * n[0] + o[1] * n[1] + o[2] * n[2]; if (std::fabs(d) > kNormal) for (int i = 0; i < 3; ++i) out[i] -= (d - std::copysign(kNormal, d)) * n[i]; }
  const float m = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]); if (m > kPlane) for (int i = 0; i < 3; ++i) out[i] *= kPlane / m;
}
struct Limit { float o[3]{}; double t{-1.0};
  void track(const float* off, double now) { for (int i = 0; i < 3; ++i) o[i] = off[i]; t = now; }
  // moves the kept offset toward `to`; returns the distance still left
  float step(const float* to, double now) {
    float d[3], l = 0; for (int i = 0; i < 3; ++i) { d[i] = to[i] - o[i]; l += d[i] * d[i]; } l = std::sqrt(l);
    if (t < 0 || now - t > 0.3 || !(l < kFar)) { track(to, now); return 0.f; }
    const float dt = float(now - t); t = now; if (dt <= 0.f || l < 1e-5f) return l;
    float s = l * (1.f - std::exp(-dt / kTau)); if (s > kSpeed * dt) s = kSpeed * dt;
    for (int i = 0; i < 3; ++i) o[i] += d[i] * s / l;
    return l - s; } };
}
