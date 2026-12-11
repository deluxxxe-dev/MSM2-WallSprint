#pragma once
#include <cmath>
// M21hv (owner 2026-12-11): two surface changes in a short time (a step: ground -> low wall -> its top) turned the camera
// twice by up to 90 deg. The hero still turns with every surface. The camera first leans only part of the way; it goes on
// to the new surface when the hero stays there, and only leans back when the hero returns to about the old up.
namespace ws {
struct CamStep {
  enum Event { None, Lean, Return, Commit };
  static constexpr float kStart = 25.f, kOpposite = 120.f;   // deg
  float base[3]{0, 1, 0}, last[3]{0, 1, 0}; double start{}, changed{}; bool lean{};
  static float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
  static float deg(const float* a, const float* b) { return std::acos(std::fmax(-1.f, std::fmin(1.f, dot(a, b)))) * 57.29578f; }
  static void copy(float* a, const float* b) { for (int i = 0; i < 3; ++i) a[i] = b[i]; }
  // a turned toward b by deg degrees (both unit, not opposite)
  static void toward(const float* a, const float* b, float by, float* out) {
    const float c = std::fmax(-1.f, std::fmin(1.f, dot(a, b))), th = std::acos(c), s = std::sin(th), t = by / 57.29578f;
    if (!(s > 1e-3f) || t >= th) { float r[3]; copy(r, b); copy(out, r); return; }
    float r[3]; for (int i = 0; i < 3; ++i) r[i] = (std::sin(th - t) * a[i] + std::sin(t) * b[i]) / s;
    copy(out, r);
  }
  void reset(const float* up) { copy(base, up); copy(last, up); lean = false; }
  // Within kStart of the base the camera stays at most the start of a lean away from it; the base follows at 60 deg/s.
  void settle(float* up, float away, float dt, float strength) {
    float b[3]; toward(base, up, 60.f * std::fmax(0.f, std::fmin(dt, 0.1f)), b); copy(base, b);
    toward(base, up, std::fmin(deg(base, up), std::fmin(away, kStart * (1.f - 0.65f * std::fmin(1.f, strength)))), up);
  }
  // up: the hero's surface up in, the camera's target out. strength 0 = off .. 1. hold: seconds on a surface before the camera follows fully.
  Event update(float* up, double now, float dt, bool turning, float strength, float hold) {
    if (!(strength > 0.f) || !turning || !std::isfinite(now) || !(hold > 0.f)) { const bool was = lean; reset(up); return was ? Commit : None; }
    if (deg(last, up) > 0.5f) { copy(last, up); changed = now; }
    const float away = deg(base, up);
    if (!lean) {
      if (away < kStart) { settle(up, away, dt, strength); return None; }
      if (away > kOpposite) { reset(up); return None; }
      lean = true; start = now; changed = now;
    } else {
      if (away < kStart) { lean = false; settle(up, away, dt, strength); return Return; }   // base stays: the next step of a flight of stairs leans again
      if (away > kOpposite || (now - start >= hold && now - changed >= hold * 0.75) || now - start >= hold * 2.2) { reset(up); return Commit; }
    }
    const float share = 1.f - std::fmin(1.f, strength) * (0.65f - 0.2f * float(std::fmin(1.0, (now - start) / hold)));
    toward(base, up, away * share, up);
    return now == start ? Lean : None;
  }
};
}
