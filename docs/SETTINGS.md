# WallSprint player settings

The player settings are in `WallSprint.ini` (game folder, `scripts/`). Section `[WallSprintSettings]`. The mod re-reads the file within one second after it is saved,
so the values can be changed while the game runs (VERIFIED-RUNTIME 2026-12-11, log `WS_SETTINGS event=file_changed`). "Start only" values need a game start.

## Presets
`PRESET=Default` in `[WallSprintSettings]` picks a preset; every key in `[Preset.<name>]` overrides the same key of `[WallSprintSettings]`. Shipped: `Default`, `Comfort`
(slower camera turns, a longer wait on steps) and `Dynamic`. A player adds a preset by adding a section `[Preset.MyName]`.

## Keys
| key | default | meaning |
|---|---|---|
| TURN_RATE_DEG_PER_SEC | 400 | travel/facing turn rate on a face |
| MOUSE_MANUAL_MS | 150 | after a mouse move the camera is the player's for this long |
| STICK_MANUAL_THRESHOLD | 0.2 | right stick magnitude counted as camera input |
| CAMERA_TURN_DEG_PER_SEC | 240 | speed of the camera turn onto a new face |
| CAMERA_STEP_SMOOTH | 1 | 1 = on a short face (a step) the camera only leans and does not turn twice; 0 = it follows every face at once |
| CAMERA_STEP_HOLD_MS | 600 | time on a new face until the camera follows completely |
| CAMERA_CLEAR_VIEW | 1 | 1 = the view turns a little when a wall stands between the hero and the camera; 0 = off (new, runtime check pending) |
| CAMERA_AUTOCENTER | 0 | 1 = vanilla auto-centering of the wall run camera |
| FACE_ZIP_SPEED | 18 | speed of the web zip along a face (m/s) |
| FACE_PARKOUR | 1 | the game's own climb over an obstacle on a face, with the face's ledge data and facing (VERIFIED-RUNTIME on a wall) |
| AUTO_WRAP | 1 | during WS, wrap onto a face where no parkour starts without LB: walk-off at a convex edge, a blocked or steep face ahead (no climbable step seen in the last 1.5 s). The game's edge leap / sprint jump stays parkour. 0 = the old LB-only wrap |
| FACE_SWING_SPEED | 1.4 | face web swing speed multiplier (1.0-2.0): each swing tick's speed change is multiplied by its square, capped at 45 m/s |
| FACE_SWING | 1 | the game's web swing in the face's frame (hooks on; a swing does not start on a wall yet) |
| FACE_WINGS | 1 | the game's web wings in the face's frame (glides on a wall; no landing on the face yet) |
| CAMERA_KEEP_FOLLOW | 1 | the camera's follow point may not run away from the hero at a surface change (0.35 m along the normal, 1 m along the face, 4 m/s) |
| SURFACE_RAYS | 1 | look-ahead with the game's own collision queries; start only |
| WS_SWITCH_PAD_BUTTON | DPAD_UP | pad button of the on/off switch: DPAD_UP DPAD_DOWN DPAD_LEFT DPAD_RIGHT L3 R3 VIEW MENU NONE (real pad check pending; what D-pad Up does in the game is not confirmed) |
| WS_SWITCH_KEY | F7 | key of the switch: F1-F24, A-Z, 0-9 or NONE (VERIFIED-RUNTIME with F7) |
| WS_SWITCH_PRESSES / WS_SWITCH_WINDOW_MS | 3 / 1000 | presses needed within this time |
| WS_SWITCH_SOUND | 1 | short tones: rising = on, falling = off |

## On/off switch
Default ON at every start. OFF ends an active face hold like the cancel button (gravity back in about 1 s) and nothing of WallSprint starts until it is switched on again.
Limit: the values baked into the config stage (wall run steering and camera offsets, next table) stay active while the mod is OFF, because the game loads them once.

## Config-baked values (need Update-WS; a live setting needs a native route, see FEATURE_ROADMAP)
| value | where | default | source of the default |
|---|---|---|---|
| WS camera distance behind | camera_wallrun_aimcontext Offset*.Z | 3.5 m | M6n (ground ~4 m measured) |
| WS camera height | Offset*.Y | 1 m (u8 slot, integers only) | M6h |
| WS camera pivot height | PivotHeight | 0 | M6n (world-up pivot made distance direction-dependent) |
| WS camera FOV | FieldOfView | 72 (vanilla) | unchanged; ground default UNKNOWN |
| TurnMaxDown / TurnGain* / MoveSpeedFast | WallRun steering | 90 / 0,0 / 9 | M1b, M1c, M6h (MoveSpeedFast is not the speed) |

