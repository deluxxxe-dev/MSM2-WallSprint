#pragma once
#include <cmath>
#include <cstring>
// M21ii: joins the hero's real motion to the start of an edge pivot. The pivot's own path starts at a stored point with no
// speed; the hero was drawn one frame further on and ran at 5-6 m/s, so he went back 0.08 m and stopped for a frame.
namespace ws::wrapjoin {
// place at the end of each frame and the speed between the last two frames (two or more position writes per frame, 1-3 ms apart)
struct Track {
  float last[3]{}, end[3]{}, v[3]{}; double tFrame{-1}, tPrev{-1}; bool two{};
  void note(const float* p, double t) {
    if (!std::isfinite(p[0] + p[1] + p[2]) || !std::isfinite(t)) return;
    if (tFrame < 0 || t - tFrame > 0.25 || t < tFrame) { std::memcpy(last, p, 12); std::memcpy(end, p, 12); v[0] = v[1] = v[2] = 0.f; tFrame = tPrev = t; two = false; return; }
    if (t - tFrame > 0.006) {   // the first write of a new frame: `last` was the end of the frame before
      const float dt = float(tFrame - tPrev); if (two && dt > 0.004f) for (int i = 0; i < 3; ++i) v[i] = (last[i] - end[i]) / dt;
      std::memcpy(end, last, 12); tPrev = tFrame; tFrame = t; two = true; }
    std::memcpy(last, p, 12);
  }
};
struct Join {
  long long key{}; float d[3]{}, s[3]{};
  // p0: the pivot's place at its first write, e: the pivot axis (free motion stays the game's), own: the pivot's own start speed
  void start(long long k, const Track& tr, const float* p0, const float* e, const float* own, float turnSec, double t) {
    key = k; float dd = 0, ss = 0; const float ahead = float(std::fmin(0.02, std::fmax(0.0, t - tr.tFrame)));
    for (int i = 0; i < 3; ++i) { d[i] = tr.last[i] + tr.v[i] * ahead - p0[i]; s[i] = tr.v[i] - own[i]; }
    for (int i = 0; i < 3; ++i) { dd += d[i] * e[i]; ss += s[i] * e[i]; }
    for (int i = 0; i < 3; ++i) { d[i] -= dd * e[i]; s[i] = (s[i] - ss * e[i]) * turnSec; }
    const float dl = std::hypot(d[0], d[1], d[2]), sl = std::hypot(s[0], s[1], s[2]), sm = 8.f * turnSec;
    if (!(dl < 0.4f) || !std::isfinite(sl) || t - tr.tFrame > 0.1) { d[0] = d[1] = d[2] = s[0] = s[1] = s[2] = 0.f; return; }   // not the same motion any more
    if (sl > sm) for (float& x : s) x *= sm / sl;
  }
  // x = 0..1 over the turn: starts at d with the speed s, ends at 0 with no speed
  float at(int i, float x) const { const float r = 1.f - x; return (d[i] + (s[i] + 2.f * d[i]) * x) * r * r; }
};
}
