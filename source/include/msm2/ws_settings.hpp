#pragma once
#include <atomic>
#include <cstdint>
// M7 prep (owner 2026-11-06): one place for every player-tunable WallSprint value, so the later ModSettings screen and
// presets map onto these fields. They are read from WallSprint.ini at the start and again within 1 s of a change of that file
// (PRESET=name in [WallSprintSettings] puts the keys of [Preset.name] over [WallSprintSettings])
// (missing key = default). Config-baked values (camera distance/height/pivot, steering) are listed in
// docs/SETTINGS.md and still need Update-WS; a live setting for them needs a native route (FEATURE_ROADMAP).
namespace ws::settings {
inline std::atomic<float> turnRateDegPerSec{400.f};   // WS travel/facing turn rate (ground sprint measured max ~470)
inline std::atomic<unsigned> mouseManualMs{150};      // camera counts as player-controlled this long after a mouse move
inline std::atomic<float> stickManualThreshold{0.2f}; // right stick magnitude that counts as player camera input
inline std::atomic<float> cameraTurnDegPerSec{240.f}; // M21gn: top speed of the camera turn at a surface change
inline std::atomic<float> cameraStepSmooth{1.f};      // M21hv: 0 = the camera turns with every surface at once .. 1 = it only leans on short ones
inline std::atomic<float> cameraStepHoldSec{0.6f};    // M21hv: time on a surface before the camera follows it fully
inline std::atomic<float> faceZipSpeed{18.f};         // M21ai: web zip speed on a face, m/s at the start
// M21hx: the WS switch: this many presses of the pad button or the key within the window turn WS off or on again.
inline std::atomic<unsigned> switchPadMask{0x40};     // Windows.Gaming.Input GamepadButtons bit; 0 = none
inline std::atomic<int> switchKey{0x76};              // virtual key (F7); 0 = none
inline std::atomic<unsigned> switchPresses{3}, switchWindowMs{1000};
inline std::atomic<bool> switchSound{true};
inline std::atomic<bool> cameraClear{true};           // M21ie: turn the view away from a wall that would cover the hero (CAMERA_CLEAR_VIEW)
inline std::atomic<bool> cameraKeepFollow{true};      // M21ij: no jump of the camera's follow point at a change of surface (CAMERA_KEEP_FOLLOW)
inline std::atomic<bool> surfaceRays{true};           // M21hy: ray queries (WallSprint.ini SURFACE_RAYS, read at the start)
inline std::atomic<bool> faceParkour{true}, faceSwing{true}, faceWings{true};
inline std::atomic<float> faceSwingSpeed{1.4f};   // M21kp: face swing speed multiplier (FACE_SWING_SPEED)
inline std::atomic<bool> autoWrap{true};   // M21ko: during WS a face where no parkour starts is wrapped onto without LB (AUTO_WRAP)   // M21ia: the game's own parkour / web swing on a face (FACE_PARKOUR, FACE_SWING)
// Reserved for upcoming features (not used yet): leave-wall gravity reset time, wall-jump strength, etc.
inline std::atomic<float> gravityResetSeconds{0.f};
}
