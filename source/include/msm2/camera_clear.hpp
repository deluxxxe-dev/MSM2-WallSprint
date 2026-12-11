// M21ie: keeps the view of the hero free on a face. The camera sits about 4.7 m behind the point 1.33 m above the hero's feet (VERIFIED-RUNTIME 2026-12-11,
// angles at mover +0x2CC yaw / +0x2D0 pitch, pitch = angle below the face, radians). When a wall stands in that line the game pulls the camera to the hero
// within a few frames (4.2 m -> 0.7 m, run 20261211-233734). The mod looks at the line before the hero is there and turns the view to a free one.
#pragma once
#include <cmath>
namespace ws::camclear {
// The ray starts kSkip from the look point: nearer it hit the hero's own body (free 0.03-0.13 m, run 20261212-001443, VERIFIED-RUNTIME).
constexpr float kSkip = 0.9f, kTargetUp = 1.33f, kDistance = 4.5f, kFree = 3.4f, kMaxPitch = 1.1f;
struct View { float pitch, yaw; };   // added to the player's own view, in order of preference
constexpr int kViews = 7;
constexpr View kView[kViews] = {{0.f, 0.f}, {0.3f, 0.f}, {0.6f, 0.f}, {0.f, 0.6f}, {0.f, -0.6f}, {0.f, 1.2f}, {0.f, -1.2f}};
// from = the point the camera looks at, to = the camera place. n = face normal, az = horizontal view direction on the face (unit), pitch = angle below the face.
inline void line(const float* feet, const float* n, const float* az, float pitch, float yaw, float* from, float* to) {
  const float s[3] = {n[1] * az[2] - n[2] * az[1], n[2] * az[0] - n[0] * az[2], n[0] * az[1] - n[1] * az[0]};   // left of az
  const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
  for (int i = 0; i < 3; ++i) { const float f = cp * (cy * az[i] + sy * s[i]) - sp * n[i]; const float c = feet[i] + kTargetUp * n[i]; from[i] = c - kSkip * f; to[i] = c - kDistance * f; }
}
// dist = free length per view (kDistance when nothing was hit, < 0 = not asked). cur = view in use. freeRuns counts how often the player's own view was free.
inline int pick(const float* dist, int cur, int& freeRuns) {
  if (dist[0] >= kFree) { ++freeRuns; if (cur == 0 || freeRuns >= 5) return 0; return dist[cur] >= kFree || dist[cur] < 0 ? cur : 0; }
  freeRuns = 0; if (cur > 0 && dist[cur] >= kFree) return cur;
  for (int k = 1; k < kViews; ++k) if (dist[k] >= kFree) return k;
  int best = cur; float d = dist[cur] < 0 ? 0.f : dist[cur]; for (int k = 0; k < kViews; ++k) if (dist[k] > d + 1.f) { best = k; d = dist[k]; }
  return best;
}
// one camera update: the part of the wanted change that is applied now (eased, at most 80 degrees per second)
inline float step(float want, float got, float dt) {
  const float d = want - got; if (!(dt > 0.f) || std::fabs(d) < 1e-4f) return 0.f;
  float v = 5.f * d; v = v > 1.4f ? 1.4f : v < -1.4f ? -1.4f : v; const float m = v * (dt > 0.05f ? 0.05f : dt); return std::fabs(m) > std::fabs(d) ? d : m;
}
}
