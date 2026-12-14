# WallSprint feature roadmap

This file records deferred user-facing features that should be implemented only after the underlying movement/ownership foundation is safe enough. It does not authorize bypassing the current analysis gates.

## Current roadmap (owner decisions 2026-11-26; supersedes older orderings where they conflict)

Core idea (verified 2026-11-13/26): once the hero stands on a face with the hero gravity up = face normal
("face-as-ground"), the game's own ground locomotion runs and stops there (walk and RT sprint ~10 m/s in all directions,
natural stop). WallSprint should therefore become "the game's ground movement on a rotated ground", with the rotation of
gravity and body done smoothly, never by hops.

Owner requirements:
- Entry into face-as-ground from the AIR (jump/swing/zip to a wall) and from the GROUND (running into a wall), both
  without a hop: gravity and body rotate naturally onto the new face.
- WS reaching the edge of a face, without a jump/fall, wraps naturally around onto the adjacent face (convex corner);
  ground -> wall is the concave version of the same transfer. Wall -> face at another angle is the same problem, so the
  ground entry may be implemented together with corner transfer.
- Owner 2026-11-28 (reference behaviour for the corner wrap): the successful M21n ground -> wall entry (video
  2-Success, log 20261128-192854 entry 2: run at the wall, gravity and body turn onto the face and the run continues
  standing, no WR pose, no float, no hop) is the target look for every face switch, including wrapping round a corner.
- Stop from WS = the game's own sprint stop (no crawl, no hop). The changed gravity is kept in the air until a new WS or B
  (falls go along it).

Phases:
| Phase | Scope | State 2026-12-08 |
|---|---|---|
| A | Face-as-ground locomotion on one face: walk/sprint/stop in all directions, no false fall handling | Done (M20/M20b, owner OK up/down/side; keyboard M21ah) |
| B | Keep the game from starting a vanilla WR while the hero stands on the face (intermittent at an up-sprint start) | Done (M20e/f veto, M21b same-face refusal) |
| C | Entry from the air: reaching a wall while airborne lands on the face standing (gravity set before contact or WR start replaced), no hop | Mostly done (M21/M21b/M21n; owner OK for ground/swing entry). Open: shallow-angle entry, camera distance jump, landing animation slide |
| D | Smooth gravity/body rotation while grounded: convex corner wrap to the adjacent face and concave entry ground -> wall (and wall -> other faces) without a hop | Partly done. Concave/other-face transfer M21c (accepted). LB (keyboard: right mouse) edge wrap M21al-an: top edge -> roof and side edge -> side face confirmed by Claude's keyboard runs. Owner 2026-12-08 found float, repeated wraps and wrong behaviour on the new face (R2 below) |
| E | Air behaviour on the rotated gravity: falls with the camera following (P4), no pass-through on other buildings (P5) | Later; the camera part is now R6 below |
| F | Jumps and web zip on the face (P2/P3/P6), then parkour, swing, combat per the older stages | Partly done: face jump (M21t-ak, landing hand-off M21af-r8), face web zip (M21ai), keyboard input (M21ah-aj). Owner 2026-12-08 issues R3-R5 below |
The stop hop (M15-M18) stays only as a fallback until C/D replace the WR-based WS.
Owner decision 2026-11-26: only a short press of the cancel button (B, released within 0.3 s) cancels the face; a long press and release does not. LB held at a face edge wraps onto the adjacent face (LB replaced B as the wrap button the same day).
Owner decision 2026-12-08: the wrap happens only while LB (keyboard: right mouse = the game's ability modifier) is held;
without LB, leaving a face edge falls along the changed gravity (current behaviour, kept).

## Owner-reported issues 2026-12-08 (build 5ac3584, owner play test; not implemented yet)
Owner report, recorded as reported. No log/video of these runs has been inspected yet, so causes below are HYPOTHESIS
only and each item first needs a log (and a short video where the look matters) before a change.

| Id | Area (phase) | Owner report | Known related evidence / HYPOTHESIS | Done when |
|---|---|---|---|---|
| R1 | Cancel (B/D) | After a dodge (回避) on a wall the hero cannot leave the standing-on-the-wall state | HYPOTHESIS: the dodge enters a hero state that the cancel / walk-off / B return does not cover (no dodge state is in the M21h state map) | Dodge on the face, then B: gravity and body return to world up every time; no stuck face state |
| R2 | Edge wrap (D) | During the wrap the hero floats; holding the right mouse wraps again round to the back of the wall; on the new face the behaviour is wrong | Known: the side face plane is guessed (M21an side check: hero rested 0.65 m from the guessed plane, HYPOTHESIS real face ~0.3 m outside); a wrap request is accepted again while LB stays held (no per-press/per-edge limit); no game raycast, no WR context on the new face | One wrap per LB press (or per edge, owner to choose); no float during the 250-330 ms blend; walk/stop/jump on the new face like on the first face |
| R3 | Face jump (F) | Moving jump: with the direction key held at the landing, sometimes a landing lag and a slide of the landing point | Known: earlier landing lag fixed for standing jumps by the slot-26 hand-off (M21af-r8) and keyboard takeoff fixes (M21ag-ak); the held-key running case is intermittent (M21v/M21t world-down steps after the MOD arc landing) | 10 running jumps with the key held: walking continues at the landing, no lag pose, no slide |
| R4 | Face web zip (F) | Besides the camera, the zip distance becomes too large in some directions | Known: the face-air zip is the MOD zip (M21ai, +0.8 m lift along the normal); the game's own air action is world-horizontal (M10z) and may add its own motion in some directions (HYPOTHESIS) | Same zip distance (within a set tolerance) up, down, sideways and diagonally on the face |
| R5 | Charge jump (F, owner requirement 2026-11-07 items 1-2) | The charge jump on the face does not gain height | Known: on the face the MOD arc replaces the game's jump (fixed ~1.8 m apex); vanilla charge is ~15 m at 0.5 s hold to ~39 m at ~1.1 s | Charge jump on the face reaches the vanilla charge heights along the face normal and lands back on the face (or falls along the face gravity) |
| R6 | Camera (E, P4) | Camera follow is wrong during moving face jumps and face web zips | Known (OBSERVED M11/M16): the game camera does not follow positions that the MOD writes while it overrides the hero position; it catches up when the game regains control | Camera follows jumps, zips and falls on the face smoothly with no catch-up jump |

Owner decision 2026-12-08 (R2 spec, supersedes "one wrap per press"): while LB is held the wrap runs automatically at
every edge reached; each wrap ends by itself once gravity and camera are correct on the new face (no extra press per
wrap). The wrap must also start from the vanilla ground (ground -> wall), not only wall -> wall. During the wrap the hero
keeps the walk/sprint motion and moves seamlessly: no float, no position offset or jump.
Owner 2026-12-08: clear R1-R6 in this order; implementation authorized, continue until the owner stops it.
Owner spec 2026-12-09 (supersedes the LB-only wrap rule above for shallow angles): WS always keeps the surface the hero
stands on level for camera and player. A shallow change of surface (Claude default <= 50 deg, so 45 deg chamfers count) is followed automatically; near a
right angle the wrap happens only while LB is held; without LB gravity and camera stay unchanged.

Proposed order (one problem at a time, each with its own log run):
1. R1 dodge stuck state: it can trap the player, so it goes first.
2. R2 edge wrap: finish phase D (one wrap per press, no float, the new face behaves like the first one).
3. R3 running jump landing with the key held.
4. R4 zip distance by direction.
5. R5 charge jump height.
6. R6 camera follow for face jumps / zips / falls (together with the rest of phase E).
Owner checks with a real pad (LB) stay pending for R2; the keyboard/mouse route is the current test route.

Status 2026-12-08 (Claude keyboard/mouse runs, logs 20261208-085339 .. -110333):
- R1 done (M21ao, VERIFIED-RUNTIME): Left Alt dodge on the face -> B-equivalent cancel -> upright on the street.
- R2 mostly done (M21ap-ay, VERIFIED-RUNTIME on the spawn building): face -> side wrap with no float, one wrap, no fall /
  landing hiccup on the new face (the game's stale fall request is refused until its face idle); ground -> wall wrap
  starts at a roof edge; an edge with no wall below cancels like B (normal fall); with LB held, walking on to the next
  real edge chains the next wrap (top edge -> world up). Open: a ground -> wall wrap onto a flush wall (not found near
  spawn), the camera on the new face (owner eye check), a real-pad LB run.

Owner feedback 2026-12-08 11:36 (videos 11-36-33 MOD, 11-41-49 vanilla wall crawl reference; log 20261208-112636):
- R3: jumping toward the ground direction (down the face): landing lag (the game restarts its run from ~1.3 m/s, M21az);
  the hero leaves the camera view during such jumps.
- Jump in the air on the face (second press -> MOD web zip): no camera follow, landing lag, travel far larger than the
  ground equivalent, the web-zip animation only plays just before the landing (R4/R6).
- R2 wrap is still jerky. Target = the vanilla wall crawl round a corner (video 11-41-49: the body turns round the edge
  continuously, the camera stays centred behind the hero), also at slow walk speed.
- Sprinting into an edge launches the hero into the air and it hangs still while the gravity turns: unnatural. While LB
  is held the hero must never leap off an edge: the sprint continues round the edge.
- After a wrap the WS state is released (must stay on the new face).
- Camera for every face movement: framing, distance and follow must match the vanilla ground camera (now: odd distance,
  camera jerks, hero out of view).

## Owner requirements 2026-11-07 (authoritative, methods free)
Concept: the wall is treated as the ground; WS should perform like ground movement.
Mandatory, in this order unless implementation needs reorder:
1. WS charge jump uses its own motion (the vanilla sprint charge-jump launch), separate from the normal WS jump.
2. Normal jump and charge jump differ in height/speed like on the ground (vanilla curve: normal ~1.8 m, charge ~15 m at
   0.5 s hold to ~39 m at ~1.1 s).
3. The jump goes "up" from the wall (wall = down), and gravity keeps the wall-down direction for a few seconds or until
   landing on another wall/ground.
Afterwards: wall parkour, web zip, etc.
Route plan (analysis/M8_JUMP_PLAN_20261106.md): (a) gravity direction via the game's gravity owner/setter
(SetGravityVector RVA 0x35132A0, chain load64(load64(owner+0xF0)+0xF8)+0x5F4) -> if the hero gravity can be pointed at
the wall, the vanilla jump arc (YBoost/TimeToPeak) may follow it (req. 2+3 with the existing config writes);
(b) charge motion via an in-memory animset entry switch at release; (c) fallback: position-driven (kinematic) jump.
Owner spec change 2026-11-08 (supersedes the L3 lock below): the L3 gravity lock is cancelled. Once WS sets a new
gravity direction, that face is the ground permanently (stopping or walking keeps it) until the hero moves to a new face
(new WS) or presses B (Xbox B; cancel, gravity returns to vanilla). (Owner correction: B, not A.)
Owner additions 2026-11-08 (may come after the current push):
- Gravity lock mode (L3 during WS): stand upright on the wall and walk on it like on the ground, also while stopped
  (owner reference: Nexus Mods marvelsspiderman2 mod 1002; page not reachable from the cloud session). L3 during WS
  cancels the sprint and stands in place; re-pressing the stick walks.
- Keep the wall gravity direction during web wings.
- Keep the wall gravity while stopped after a web zip (owner video C, 2026-11-08: current build resets it).
- Gravity return must be seamless (per frame), and the 8 s means "direction kept for 8 s", never an 8 s delay where
  gravity should reset (landing on ground/another wall).

## Design principle

Current near-term priority is completing the bounded orientation/reversal proof, then establishing safe wall-relative directional locomotion. A validated high-level motion route may replace the deferred low-level writer route; a roadmap is not permission to bypass ownership/lifecycle proof. User-facing controls and tuning follow the relevant demonstrated behavior.

## Agreed overall flow — reconciled 2026-10-31 JST

User's requested sequence recovered from prior project conversation (2026-10-22) is: movement -> wall-relative camera -> wall jump -> corners/ceilings/complex surfaces -> parkour -> swing -> combat -> stabilization.
The older order at the bottom of this document placed camera late; that order is superseded by the reconciled sequence below. Keep useful deferred feature details, not that conflicting global ordering.
Historical v0.x labels described feature milestones, not the current c/r diagnostic build numbers or completion percentages.

Final intent: vanilla WallRun transitions after a delay into a wall-as-ground locomotion stance with a normal ground-sprint-like posture; later wall-relative camera, wall-to-wall jump, parkour, swing, ceilings and wall combat. Finishers transition to ground. These are goals, not implemented claims. Current independent implementation/no third-party binary copying rules remain binding over older reference-use discussion.

Current state: r2 has actual reversal evidence, remaining visible delay; r3 duration-only120ms experiment is queued in CODEX_TURN_SPEED.md. Steering Probe retirement is the separate current tooling task. Existing movement is still supplied by vanilla; reversing WS orientation does NOT establish arbitrary wall-relative input/movement control. Five-second source budget remains diagnostic; continuous stance is not accepted.
R2 log: six completed candidate-to-completion intervals approximately302–322ms, not input latency. No animation owner has been identified.

### Immediate next feature after reversal acceptance

**Wall-relative directional movement and stopping on ONE flat wall.**
Expected play behavior: forward/back/left/right/diagonal directional requests on the same surface, heading following actual travel, stable slowdown/stop and ordinary detach without transform corruption.
First proof is only ONE additional sideways direction on the same flat wall; then its opposite and diagonals. Do not change multiple unknown engine quantities together.
Reuse vanilla contact/gravity where demonstrated sufficient. A bespoke adhesion force is conditional on an observed contact failure, not a mandatory implementation for its own sake.
Zero-speed idle/manual stance is a later substep after contact/lifecycle is proven. Stationary wall hold is not predeclared solved by heading hold.

Before writing movement, identify one authenticated current-build input/motion-request route and its lifecycle/ownership. Prefer a bounded higher-level investigation suggested by existing reference labels. If no route is proven, next task is read-only proof, not guessed Position/velocity patches.
Do not automatically resume c56–c72/c73 low-level publisher scans. Return there only for a concrete necessary unresolved question.

### Acceptance to leave the movement milestone

- Initial entry, straight motion, reversals, sideways and diagonals work on one flat wall.
- Cardinal and diagonal wall orientations are tested; forward/normal/axes remain consistent.
- Near-zero motion does not flicker or turn spuriously. Stop behavior and detach are explicit.
- Surface contact is maintained without unexplained drift/clipping; independent adhesion only if measured necessary.
- A lifecycle review separately resolves the current five-second diagnostic stop before any longer active window. Never merely remove the timeout.
- End/detach, stale identity, death/reload/fast travel restore ordinary behavior under bounded tests.
- Ground-sprint-like posture is visually verified. If required animation changes are unproven, mark that gap; do not label movement milestone complete.
- Only then begin the camera milestone. ModSettings exposes stable controls/values incrementally, not before their meanings exist.

## Polish backlog recorded 2026-11-05 (owner)

- Natural sprint turning on the wall: today direction and facing change instantly (sliding feel). Target: ground-sprint-like turns
  (smoothed heading toward the stick, turn/pivot animation, lean). Not blocking the current milestone.
- Fine facing, standoff distance from the wall, WR->WS transition jitter (M2b notes). Owner 2026-11-06: feet float off the wall, body pitched slightly up (deferred).

## Deferred feature: manual surface-stance hold

Goal: allow the player to remain oriented perpendicular to the current wall/surface even when not sprinting, so WallSprint is not limited to dash-only maintenance of the surface stance.

Desired interaction:

- reserve an otherwise-unused controller button / keyboard key;
- while the control is held or toggled, preserve the surface-relative standing state even at zero speed or walking speed;
- allow stopping on a wall without immediately falling back to ordinary world-up orientation;
- later support walking on the surface under the same maintained stance;
- exact input binding/toggle-vs-hold behavior is intentionally deferred until input integration is safe.

Implementation gate:

1. safe upstream surface-relative movement source established;
2. stationary/low-speed state can be distinguished without fighting vanilla ownership;
3. surface contact/adhesion persistence has a bounded state machine;
4. only then add the manual stance input and idle/walk behavior.

This feature must not be implemented by brute-force final Position writes merely to hold the actor against the wall.

## Deferred feature: surface-relative obstacle / protrusion detection

Goal: while WallSprint is active, detect geometry that protrudes approximately perpendicular to the currently traversed surface and stop or transition before the actor clips through or blindly runs over it.

Desired behavior:

- perform obstacle sensing in the current SurfaceFrame rather than world-up coordinates;
- distinguish the supporting wall/surface from a new face intruding into the actor's forward/tangential path;
- classify a sufficiently different encountered normal as an obstacle/protrusion candidate rather than immediately replacing the support surface;
- stop before the projected capsule/body path intersects a perpendicular ledge, trim, sill, beam, sign, facade detail, or similar geometry;
- retain the current wall-relative stance while stopped when adhesion/manual stance permits it;
- later allow explicit traversal decisions such as step/transition, corner transfer, jump, Web Zip, or detach instead of forcing one behavior for every obstruction.

Likely implementation shape after movement/contact foundations exist:

1. maintain the current support normal and SurfaceFrame;
2. cast/probe along the surface-relative movement direction using the player collision footprint rather than only a single point ray;
3. compare the encountered face normal with the current support normal and movement direction;
4. if the hit represents a sufficiently perpendicular/intruding face within stopping distance, classify it as a blocking protrusion;
5. reduce/cancel tangential movement before penetration and enter a bounded wall-relative stopped state;
6. separately handle support loss, convex/concave corners, traversable slopes and false positives.

Exact probe shape, normal-angle thresholds, stopping distance and transition policy must be derived from real geometry/runtime behavior rather than guessed now.

## Deferred feature: WallSprint Web Zip / Zip Jump integration

Goal: allow the game's existing Web Zip / Zip Jump traversal family to remain usable while the player is in a WallSprint/surface-relative stance.

Desired behavior:

- do not globally suppress vanilla Web Zip input merely because WallSprint is active;
- when a valid vanilla zip target is available, temporarily hand movement authority to the zip action instead of fighting it with WallSprint locomotion;
- preserve enough WallSprint surface context to decide whether the action should return to the previous/nearby surface, transfer to a new surface, or detach into ordinary world-gravity traversal;
- allow a zip endpoint on or near a valid wall surface to reacquire SurfaceFrame/adhesion cleanly;
- support a subsequent Zip Jump / point-launch style action without forcing the actor back to world-up too early;
- define jump impulse and gravity/orientation return relative to the active surface when appropriate, then blend back to ordinary gravity according to the normal detach/gravity-transition rules;
- respect obstacle/protrusion detection so a zip path or landing state does not drive the actor through perpendicular facade geometry.

Preferred integration strategy is state handoff, not simultaneous competing writers:

```text
Surface locomotion / stance
        -> vanilla zip acquisition / launch
        -> zip travel
        -> endpoint classification
              -> reacquire surface
              -> surface-relative Zip Jump
              -> ordinary detach / world gravity
```

The first implementation should reuse authenticated vanilla zip states/functions where practical instead of rebuilding the full web-zip trajectory from scratch. Exact native states and ownership boundaries are intentionally deferred until the movement foundation is complete.

## Deferred feature: adhesion / detach / gravity transition tuning

Expose the major traversal timings/thresholds as configurable parameters once their runtime semantics are stable. Candidate settings include:

- surface adhesion duration / persistence;
- delay before detaching when movement stops;
- manual stance hold behavior;
- detach grace period;
- jump impulse while surface-relative;
- time or condition before a wall-jump returns to ordinary world gravity;
- orientation blend time from surface frame back to world-up;
- transition smoothing / snap thresholds;
- obstacle/protrusion detection distance and angular tolerance once validated;
- Web Zip / Zip Jump WallSprint integration toggles and transition timing once validated;
- other later traversal parameters discovered during implementation.

Exact names, ranges, units and defaults must come from the final implementation rather than guessed values in advance.

## Deferred feature: ModSettings integration

Once the relevant parameters exist and have stable semantics, expose them through ModSettings instead of hard-coded constants.

Planned categories:

### Controls
- manual surface-stance button/key;
- hold vs toggle behavior if supported;
- optional enable/disable toggles for traversal subfeatures;
- optional WallSprint Web Zip / Zip Jump enable/disable controls if needed.

### Adhesion
- adhesion/persistence timing;
- detach grace timing;
- stationary hold behavior;
- related thresholds.

### Jump / gravity return
- 2026-11-06 owner: WS jump and charge jump, first only the ground-sprint-derived variants (sprint jump, sprint charge jump); M8a swaps the jump clip (analysis/M8_JUMP_PLAN_20261106.md). Open choice: keep vanilla vertical-WR web-climb (sling up) jump and use WS jump only on charge jump, or replace it.
- surface-jump parameters;
- delay/condition for restoring world gravity;
- orientation return/blend timing;
- surface-relative Zip Jump transition parameters once semantics are stable.

### Movement / feel
- surface-relative walk/run speed parameters once safe movement control exists;
- transition/interpolation parameters;
- validated obstacle/protrusion stopping thresholds;
- later camera/animation-related tuning only after those systems are implemented.

## Recommended implementation order

| Stage | Scope | Exit condition |
|---|---|---|
| Current | Probe retirement as separate tooling fix; r3 facing-delay experiment and actual-game acceptance | No unwanted probes; reproducible reversal/low-speed behavior |
| 1 Movement foundation | Authenticated safe input/motion route; one flat wall sideways proof; then four-way/diagonal, stop, contact and lifecycle/stance duration; required sprint posture | Movement acceptance checklist above |
| 2 Camera | Wall-relative up, input/view consistency, smooth entry/detach return | Playable camera without disrupting accepted movement |
| 3 Jump | Surface jump, wall-to-wall landing, controlled world-gravity return | Jump/landing/detach distinct and verified |
| 4 Surface changes | Corners, ceilings and complex/curved surfaces one at a time; obstacle/protrusion classification | No tunneling or unsupported surface transfer |
| 5 Parkour / zip | Existing parkour and Web Zip handoff/reacquisition; Zip Jump | Each vanilla action receives exclusive control and returns safely |
| 6 Wall Swing | Swing entry, release and surface reacquisition | No competing movement ownership |
| 7 Wall Combat | Basic wall combat/web attacks, then extensions; Finisher returns to ground | Combat/traversal ownership and recovery verified |
| 8 Stabilization | Regression, compatibility, settings and distribution | Explicit supported behavior/limitations and repeatable install |

Contact validation/basic safe stopping belongs to stage1. Sophisticated protrusion handling belongs to stage4 (bring forward only if an observed blocker makes it necessary). Manual surface hold/walk is a stage1 subgoal after safe zero-speed/contact proof; binding/toggle choice remains deferred. ModSettings is incremental for stable parameters, with final UI/polish late.
Camera is a dedicated stage2 feature; minimum posture correctness belongs to stage1 rather than deferring all animation until the end.

## Non-goals for current movement-ownership research

Do not let this roadmap expand the current bounded task. Until the movement foundation is authorized:

- no new Position writes;
- no input/movement writes;
- no speculative adhesion implementation;
- no speculative Web Zip / Zip Jump hook;
- no speculative obstacle collision rewrite;
- no ModSettings dependency added solely for future UI;
- no camera/animation work.

The roadmap is a reminder of the intended end-state, not permission to skip the current proof sequence.

## Owner requirement 2026-11-06: player-tunable presets (ModSettings)
- Camera distance/height/pivot/FOV, travel speed, turn rate, camera follow rate/delay and similar values must later be adjustable per player in ModSettings, with savable presets.
- Current work (M6) only searches for the DEFAULT preset values (ground-sprint parity). Record each chosen default with its measurement in analysis/M6_TURNING_20261105.md.
- Design note: today the camera values come from a config file baked into the Overstrike stage at Update-WS time. They cannot change while the game runs. A live ModSettings preset needs one of two routes: (a) the native side writes the loaded config values in memory (needs the loaded-asset location), or (b) the native side applies the offsets/speed itself. Native-side values (turn rate 400 deg/s, camera follow 90 deg/s / 10 deg / 1 s) are already single constants and are easy to expose.
- Speed: steering MoveSpeedFast is NOT the travel speed (M6i). The real speed control is still UNKNOWN.
- Camera auto-centering during WS: default OFF (owner), INI WALLSPRINT_CAMERA_AUTOCENTER now, ModSettings toggle later.

## Owner decision 2026-12-14 (evening, supersedes the LB-only wrap rules of 2026-12-08 / 12-09)
- The wrap only while LB is held is cancelled. During WS, a big face where the game's parkour does not start is always
  wrapped onto automatically. Parkour on faces comes first (it decides "no parkour here"). Small objects stay excluded
  from the no-LB air transfer. Face swing speed: a multiplier on face swings (owner choice 1).

## Owner requirements 2026-12-11 (night)
- Step camera (M21hv, solution left to Claude): two surface changes in a short time turned the camera twice, hard to watch. The hero keeps turning with every surface;
  the camera only leans on a short one and follows fully after 0.6 s on it (`include/msm2/cam_step.hpp`, settings CAMERA_STEP_SMOOTH / CAMERA_STEP_HOLD_MS / CAMERA_TURN_DEG_PER_SEC).
- WS on/off switch: default ON. OFF = plain vanilla behaviour, no WS of any kind until it is switched on again. Trigger: a rarely used button pressed several times in a short time, so
  it cannot fire by accident. An active face hold ends like B when it is switched off.
- Part E additions and order (owner, 2026-12-11 23:22): stable web swing and web wings while the gravity is changed are part of E. Inside E the movement features come first:
  1. web swing under face gravity, 2. web wings under face gravity, 3. parkour on faces (obstacles, mounts, vaults), then the rest (combat on faces, ModSettings menu, distribution).
  The order of the other open items (A-C) does not change.
- Parkour on faces (owner, 2026-12-11 about 23:58), required for the final build: parkour on a face works the same as on the ground, together with the camera rework. No special move for one step height. The order is free; the parts must not conflict.
  Known so far: the game's SprintMount did start on faces (15 cases in the logs, steps of about 0.5 m at 6-8 m/s; VERIFIED-RUNTIME); at a billboard edge about 1.5 m high the game requested nothing (one run, VERIFIED-RUNTIME). Why is open.
  The wall climb configuration has ledge tolerances (LedgeNormalTolSprint, VertToleranceClimb, input angles; VERIFIED-STATIC names only); that they decide it is a HYPOTHESIS.
