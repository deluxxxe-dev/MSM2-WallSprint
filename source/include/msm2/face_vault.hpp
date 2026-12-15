#pragma once
#include <cmath>
// M21ik: an obstacle on a face, measured with rays, for the game's own parkour (SprintMount). All vectors are world vectors; n = the face's normal (up for the hero).
namespace ws::vault {
constexpr float kTopLift = 2.6f, kMinHeight = 0.35f, kMaxHeight = 2.2f;
inline float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
struct Step { float edge[3]{}, n[3]{}, dir[3]{}, height{}, drop{}; };
// hit = the point of the low forward ray on the front of the obstacle, hn its normal, way = the travel direction. dir = straight into the front, in the face's plane.
// M21lg (run 20261215-151310 06:18:54.341 UTC, sprint 10 m/s along the south wall): the obstacle's chamfered front
// (n=0.41,0.41,-0.82 on face n=+z, |hn.n|=0.82) was refused, so the obstacle was seen only 0.03 m before the feet.
// A front may now lean up to about 55 deg out of the face (|hn.n| <= 0.82, in-face part >= 0.55).
constexpr float kFrontMaxLean = 0.82f;
inline bool front(const float* hn, const float* n, const float* way, float* dir) {
  if (std::fabs(dot(hn, n)) > kFrontMaxLean) return false;
  const float c = dot(hn, n); float l = 0; for (int i = 0; i < 3; ++i) { dir[i] = -(hn[i] - c * n[i]); l += dir[i] * dir[i]; } l = std::sqrt(l); if (!(l > 0.55f)) return false;
  for (int i = 0; i < 3; ++i) dir[i] /= l;
  return dot(dir, way) > 0.7f;
}
// top = the hit of the ray down onto the obstacle, 0.3 m behind its front. foot = the hero's feet.
inline bool top(const float* hit, const float* dir, const float* n, const float* foot, const float* topP, const float* topN, Step& s) {
  if (dot(topN, n) < 0.7f) return false;
  float h = 0, f = 0; for (int i = 0; i < 3; ++i) { h += (topP[i] - foot[i]) * n[i]; f += (hit[i] - foot[i]) * n[i]; }
  if (!(h >= kMinHeight && h <= kMaxHeight)) return false;
  for (int i = 0; i < 3; ++i) { s.n[i] = n[i]; s.dir[i] = dir[i]; s.edge[i] = hit[i] + (h - f) * n[i]; }
  s.height = h; return true;
}
inline float ahead(const Step& s, const float* foot) { const float d[3] = {s.edge[0] - foot[0], s.edge[1] - foot[1], s.edge[2] - foot[2]}; return dot(d, s.dir); }
inline float rise(const Step& s, const float* foot) { const float d[3] = {s.edge[0] - foot[0], s.edge[1] - foot[1], s.edge[2] - foot[2]}; return dot(d, s.n); }
// the game asked at 2.14 m with a run of about 9.5 m/s (ground, 1.08 m high, run 20261212-012054)
inline bool due(float ahead, float speed) { const float m = std::fmin(2.4f, std::fmax(1.2f, 0.225f * speed)); return ahead > 0.5f && ahead <= m; }
inline void level(const float* dir, float* out) { const float l = std::hypot(dir[0], dir[2]); if (l > 0.3f) { out[0] = dir[0] / l; out[2] = dir[2] / l; } else { out[0] = 1.f; out[2] = 0.f; } out[1] = 0.f; }
}
