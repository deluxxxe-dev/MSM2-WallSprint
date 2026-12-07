# M21af: what ends the game's jump state (static analysis of the local exe, 2026-12-07)

Source: the owner's installed `Spider-Man2.exe` (same build the mod admits), read on the owner PC with `dumpbin /disasm`
and the PE/RTTI/.pdata tables. Only derived facts (RVAs, field offsets, constants, control flow) are recorded here; no
function bodies are committed. No game run was involved; M21ae (6d59b19) is still waiting for its owner run.

## State names (VERIFIED-STATIC + earlier runtime capture)
M21z-r5 captured descriptor qword 12 at runtime: 0xB44F0A0 -> 0x5461F08, 0xB459DD0 -> 0x546B998, 0xB44E0B0 -> 0x5460F88.
In the exe these three addresses are the starts of the strings:

| descriptor | name |
|---|---|
| 0xB44F0A0 | `HeroStateJump` |
| 0xB459DD0 | `HeroStateJumpLandIdle` |
| 0xB44E0B0 | `HeroStateFall` |

Correction: earlier analysis called 0xB44E0B0 "ground locomotion"; it is the fall state. "Face air end into 0xB44E0B0"
means the jump state handed over to the fall state, not that the game considered the hero grounded.
The class vtable used in M21z-r6/r7 (RVA 0x5462008, RTTI `HeroStateJumpDismount`) is a neighbouring class, not the jump
state. RTTI vtables: `HeroStateJump` 0x5452E08, `HeroStateJumpLocal` 0x5453148 (70 slots), `HeroStateFall` 0x5460FB8,
`HeroStateJumpLandIdle` 0x54566B0, `HeroTransitionManager` 0x543AF10, `HeroFreeRunTargeting` 0x54371D0.

## Jump state update (HeroStateJumpLocal slot 12, RVA 0x12EACC0) (VERIFIED-STATIC)
- `time_in_state` = game time - double at state+0xE0 (0x367DD60). The threshold from 0xF3E5B0 is 0.2 s (sub-state
  0x3D: a config value).
- When `time_in_state > 0.2`, every update calls `[state+0x110]` vfunc +0x308 with (0, Vec3* from the owner, 0.785 rad,
  1, flag); a true result ends the update (transition taken). Then vfunc +0x4A0 and +0x2B0 (other transitions).
- `[state+0x110]`'s slot 97 = 0x1115180, inside the HeroTransitionManager vtable's function range; the object is the
  transition manager (HYPOTHESIS until the runtime scan confirms the vtable).
- Other inputs seen: state+0x25C compared with 0 and -2.0, state+0x25C / state+0x24C compared with 0.15 and 0.2,
  sub-state state+0x354 (0x0B/0x0C/0x11/0x12/0x27/0x3B/0x3D), bytes +0x365/+0x36D/+0x36F, mover `[[state+0x128]+0xF8]`
  +0x461 and +0x448 (< 2.2). Meanings UNKNOWN.

## Landing transition check (TransitionManager slot 97, RVA 0x1115180) (VERIFIED-STATIC)
1. Returns false if TM+0x7D4 < 0.04.
2. `rec = FRT_get(FRT)` with `FRT = [[TM+0x658]+0x240]`; false if rec is null. `FRT_get` (0x10A2920) first runs the
   FreeRun targeting's lazy update (0x10A20F0, consumes asynchronous query results) and returns FRT+0x5B30 only when the
   byte FRT+0x5B71 is non-zero.
3. Optional: the record point (rec+0x10..0x18 = FRT+0x5B40..+0x5B48) must be within 45 degrees (horizontal) of the given
   direction, and a flag = (point.y - TM+0x714 > 0.42) is passed on.
4. Calls TM vfunc +0x300 (rec, ...) = the landing transition itself.
FRT is `HeroFreeRunTargeting` (functions 0x109E000-0x10A8000 belong to its vtable). The record is written in one place
(0x10A13DC..0x10A1403, plus 0x10A1142): it is built from an entry list (count FRT+0x3F28, 0x58-byte entries at
FRT+0x2328, each with a point, a time-like field +0x50 and a normal-like field +0x48), and +0x5B71 is set only when a
time-like comparison passes. It is cleared at 0x10A1E9A and 0x10A6954.

## What this means for the face-jump lag (HYPOTHESIS, consistent with all M21t-M21ae runs)
The jump state does not end because the mover says "grounded" (X+0x45C/X+0x440 were already grounded in the face hold,
M21z-r9); it ends when the FreeRun targeting has found a landing target from its environment queries. Those queries
follow the game's own (world-down) jump path, so on a sheer facade nothing qualifies until the jump state times out into
`HeroStateFall` (~1.3 s), while near the street or a ledge a target exists early (spot dependence 77-741 ms, delay grows
with height above the street, M21ad).

## M21af diagnostic (read-only, this build)
- A worker thread scans the hero, transform and machine (0x2000 bytes each) and their pointees (0x800 bytes each) once per
  air start, at most 4 times, for objects whose vtable is TM, FRT or the jump state, and logs
  `WS_LAND_TARGET event=scan` with the paths and `frt_via_tm_match` ([[TM+0x658]+0x240] == FRT).
- Every 20 ms tick of the air state (and one tick after): `WS_LAND_TARGET ... found=<+0x5B70> valid=<+0x5B71>
  pt=<+0x5B40..48> n=<+0x3F28> t7d4=<TM+0x7D4> tm_pos=<TM+0x710..718> j24c j25c sub jb` (<= 1500 lines).
- When the record becomes valid: `WS_LAND_TARGET event=record words=` (the whole 0x50-byte record, <= 40). The landing
  transition (TM slot 96, 0x1115320) reads the point rec+0x10..0x18 and the bytes rec+0x44..+0x46; this dump is the layout
  reference for a possible face-landing record.

Decision table for the owner run (street jumps + face A/B jumps):
| Result | Next |
|---|---|
| street: valid 0 -> 1 just before the air end; face hold: valid stays 0 until the ~1.3 s end | the landing target is the blocker: next bounded experiment supplies the landing at our landing (TM landing call or a record at the face) |
| face hold: valid becomes 1 early but the air still lasts | the check passes but another gate (t7d4, the 45 degree direction, vfunc +0x300) refuses: log those inputs next |
| scan finds no TM/FRT | extend the scan (component list of the hero) before any experiment |

## Runtime r1 (log 20261207-212239, keyboard-driven test by Claude, VERIFIED-RUNTIME)
- One face jump (Space on a WS face): `HeroStateJump` 0xB44F0A0 -> `HeroStateJumpLandIdle` 0xB459DD0 after 847 ms.
- The scan (n=1) found only the jump state `js` at hero+0x80+0x378 (vtable 0x5453148 `HeroStateJumpLocal`); TM and FRT
  were not within two levels of hero/transform/machine, so no per-tick `WS_LAND_TARGET` line was written.
- Decision row "scan finds no TM/FRT" -> r2: take TM from `[js+0x110]` (the pointer the jump update calls, VERIFIED-STATIC)
  with a vtable check, then FRT = `[[TM+0x658]+0x240]` as before. Still read-only.

## Runtime r2 (log 20261207-213651, keyboard test by Claude, VERIFIED-RUNTIME)
- Scan: `tm=js+0x110`, `frt=tm+0x658+0x240`, `frt_via_tm_match=1` (vtables HeroTransitionManager / HeroFreeRunTargeting).
- Ground-side jumps (2 from a perch -> 0xB456390 after 664/661 ms; 1 perch-to-roof -> 0xB44FD00 after 840 ms):
  FRT `found=0 valid=0` on every tick, entry count n=1..3, TM+0x7D4 0 -> 0.632 (203 ms) -> 1.0.
- Face jumps on a WS face (5): air 1291/1307/1310/518/1048 ms, all ending in `HeroStateJumpLandIdle` 0xB459DD0 (not Fall).
  FRT `found=0 valid=0`, n=0, TM+0x7D4 stays 0.000 for the whole air. TM+0x710..718 follows the hero position (HYPOTHESIS
  strengthened: it moved up the face jump by jump).
- First perch jump: js+0x25C +9.92 -> -11.67 over 0.59 s (looks like the jump's own vertical speed under world gravity,
  HYPOTHESIS); js+0x24C 33.3 -> 45.6. From the 2nd jump the stored js no longer matched its vtable (state object changes).
- Decision: none of the table rows. The FRT record (slot 97 route) did not end the ground jumps either, so "the face lacks
  a FRT landing record" is REJECTED as the explanation. Open: what ends the ground jump (jump update's other transitions,
  vfunc +0x4A0 / +0x2B0) and why TM+0x7D4 stays 0 on the face.
- r3 (diagnostic only): re-take js every air tick from hero+0x80 -> +0x378 and log the mover `[[js+0x128]+0xF8]` +0x448
  (float, the update compares it with 2.2) and +0x461 (byte).

## Static r3: TM+0x7D4 gates both landing routes (VERIFIED-STATIC, local exe)
- TM vtable 0x543AF10: slot 86 (+0x2B0) = 0x1112340, slot 96 (+0x300) = 0x1115320 (landing transition), slot 97 (+0x308)
  = 0x1115180, slot 148 (+0x4A0) = 0x11235F0, slot 170 (+0x550) = 0x1126070.
- Slot 86 (called by the jump update as +0x2B0) also reaches the landing transition (calls TM vfunc +0x300) and, like
  slot 97, compares TM+0x7D4 with 0.04 (constant at RVA 0x9BC97DC) before it.
- TM+0x7D4 is not stored directly in the TM functions; slot 170 passes `&TM+0x7D4` as the third argument (with [TM+0x10])
  to 0x1450440, a query-like function with two 32-bit tag constants, and uses the returned vector at once. Other writes:
  zeroing at 0x10EE307 / 0x10F13A6 (qword with +0x7D0) and 0x113F60F.
- Runtime r2: TM+0x7D4 ground jump 0 -> 0.632 -> 1.0, face 0.000 for the whole air (VERIFIED-RUNTIME).
- HYPOTHESIS: TM+0x7D4 is the result fraction of that query (1.0 = free); on the face it stays 0, which keeps both
  landing routes closed until the jump state's own ~1.3 s end. Next check: what 0x1450440 queries (direction/length).

## Runtime r3 (log 20261207-215936, keyboard test by Claude, VERIFIED-RUNTIME)
- Standing roof jumps (2): air 718 / 750 ms -> JumpLandIdle, with TM+0x7D4 = 0.000, FRT invalid, mover +0x448 = 9999999
  and +0x461 = 0 on every tick. So TM+0x7D4 does NOT gate the ordinary landing: the TM+0x7D4 hypothesis is REJECTED.
- Face jumps (5): 1047 / 1140 / 1203 / 1282 ms (+1 unmatched), same field values as the roof jumps. js+0x24C/+0x25C follow
  the same curve on roof and face (+0x25C ~ +11 -> -10 at 0.72 s, -18 at 1.0 s), so they do not tell the two apart.
- One perch-to-roof jump (sub-state 28) had TM+0x7D4 0 -> 0.685 (203 ms) -> 1.0 and ended in 0xB44FD00 at 844 ms.

## Static r4: TM slot 148 (+0x4A0) target (VERIFIED-STATIC)
- Slot 148 = 0x11235F0: TM vfunc +0x628 first; TM+0x7A8 through 0x4C1610 compared with two constants; then the target of
  G = [[TM+0x658]+0x258] through the getter 0x114AAE0: record G+0x14458, returned only when byte G+0x1446D != 0 (recomputed
  when G+0x1446E is set); rec+0x19 byte (G+0x14471), rec+4 handle, rec+8..+0x10 point; then the point is compared with
  TM+0x710..0x718 (hero position) along a direction.
- r4 diagnostic (read-only): log G found, G+0x1446D, G+0x1446E, G+0x14471 and the point every air tick.

## Runtime r4 (log 20261207-221315, keyboard test by Claude, VERIFIED-RUNTIME)
- Roof standing jumps 734 / 735 ms, face jumps 797 / 1000 / 1109 / 1203 ms. Slot-148 target G = [[TM+0x658]+0x258] was
  found but its record stayed invalid (G+0x1446D = 0, G+0x1446E = 0, point 0) in every jump, roof included.
- So none of the TM landing routes (slot 97 FRT record, slot 86 / 97 TM+0x7D4 gate, slot 148 G record) ends an ordinary
  standing jump: REJECTED as the face-lag explanation.

## Static r5: the jump state's own landing method (VERIFIED-STATIC)
- RIP-relative references to the `HeroStateJumpLandIdle` descriptor 0xB459DD0 include `HeroStateJumpLocal` vtable slot 28
  (+0xE0) = 0x12EC470 (slot 12 is the update 0x12EACC0).
- Slot 28 first asks `[state+0x110]` (TM) vfunc +0x6D0; then runs the same query 0x1450440 as TM slot 170 with
  `[state+0x10]` and its own output, requires that output >= 0.04 and TM+0x7C0 bit 4 clear, a positive dot product of the
  query vector with `[[state+0x10]]` +0x20/+0x28 (horizontal), `state+0x278 <= 0`, a mover check through
  `[state+0x128]` (0x144E450 / 0x144E3E0 vs a height difference from state+0x300), and then reads the mover
  `[[state+0x128]+0xF8]+0x2BC` - the vector that M21ae saw growing world-down during the face hold.
- HYPOTHESIS: slot 28 is the event-style "landed" handler; who calls it (and whether it is called at all on the face) is
  UNKNOWN. Next diagnostic: a log-only hook on 0x12EC470 (entry count, the decision inputs above, which branch is taken),
  street vs face, under the existing exact-build/AOB guards.

## Runtime r6 (log 20261207-222734, keyboard test by Claude, VERIFIED-RUNTIME)
- `WS_JUMP_LAND_HOOK installed=1`. Slot 28 ran exactly once per jump, at the landing, always returning 1, always called
  from 0x12EBA3B (inside the jump update), state+0x278 = -1, TM+0x7C0 = 0:
  roof/perch 813 / 718 / 718 ms; face 938 / 1063 / 1156 / 1234 ms.
- So the delay is in deciding to call it. Static (jump update 0x12EBA1B): slot 26 (+0xD0, 0x12EC130) is called first; only
  when it returns true is slot 28 called.

## Static r7: slot 26 = the landing predicate (VERIFIED-STATIC)
- M = [[state+0x128]+0xF8] (the mover). al = sign(state+0x25C) != sign(M+0x604) (signs as +-1 with 0 counted as +).
- state+0x278 >= 0 and below a config product (+0x400 * +0x3F4 of a looked-up record) -> false.
- If al: needs bit 0x40 of +0x474 in a component found by type from [state+0x48] (0x11A1690), state+0x278 < 0, and a
  config threshold; otherwise the sub-state (+0x354 in 0x0B/0x0C or 0x38), a record flag, or state+0x24C == 0 decide.
- Result on the accepted paths: M+0x6DC >= 0.
- HYPOTHESIS: M+0x604 is the mover's vertical velocity and M+0x6DC a support/ground value; on the face (hero held, world-down
  contact absent) they flip late. r7 logs them per slot-26 call.

## Runtime r7 (log 20261207-224131, keyboard test by Claude, VERIFIED-RUNTIME)
- `WS_LAND_PRED_HOOK installed=1`. Roof standing jump: M+0x600 = (0, 1); M+0x6DC = -0.013 per 16 ms frame from the take-off
  (-0.628 at 640 ms) and +0.013 at the contact frame, when slot 26 turned true (734 ms). M+0x6DC behaves like a signed
  air(-)/support(+) time in seconds (HYPOTHESIS on the meaning, the values are measured).
- Face jumps (hold=1): M+0x600 = (0, 0); M+0x6DC positive from 15 ms (+1.19 at 1187 ms): the mover reports support the
  whole time. Slot 26 still false until 1094 / 1187 / 1234 ms; the other inputs logged (state+0x24C 26.3, +0x278 -1, sub 3)
  do not change, so the late true comes from the unlogged component flag path (+0x474 bit 0x40 / record threshold).
- The MOD's own face landing (`WS_FACE_FALL event=land reason=contact_abort`) came 0.58-0.74 s after take-off, the game's
  landing 0.46-0.66 s after it: this gap is the face landing lag.

## r8: landing hand-off (bounded behaviour change)
In the slot-26 hook, during our face hold (gbHoldA), in `HeroStateJump`, after the MOD's face landing of the same air, a
false result is returned as true; slot 28 (the game's landing method, with its own checks) then runs. No memory write,
F8 stops it, each override logs `WS_LAND_HANDOFF event=override` (<= 200). Expected: face landing ends the jump state at
the MOD's contact instead of 0.5-0.7 s later. Risk to watch: the land animation/transition from a face pose.

## Runtime r8 (log 20261207-225543, keyboard test by Claude, VERIFIED-RUNTIME)
- Standing face jumps (4) on a glass facade during WS. Air time from HeroStateJump to JumpLandIdle 0xB459DD0:
  594 / 750 / 531 / 578 ms (r7 same kind of jump: 1.09-1.23 s).
- Jumps 1, 2 and 4: `WS_LAND_HANDOFF` 0-16 ms after `WS_FACE_FALL event=land`; slot 28 then ran once and the hero entered
  JumpLandIdle in the same frame (e.g. MOD contact 09.385, hand-off 09.396, state change 09.398).
- Jump 3: the game's own predicate turned true at 531 ms, 28 ms before the MOD contact (no override needed).
- Screenshots 0.6 s and 1.1 s after a take-off: crouched landing, then standing, still on the face. Face gravity kept.
- Remaining: JumpLandIdle lasts ~1.9 s with no input before the face idle 0xB4595E0 returns (same as M21v). Whether the
  hero walks on at once with the stick held after a running (B) jump is the next check.

## M21ag (Claude Code, 2026-12-07)
Runtime (same log 20261207-225543, VERIFIED-RUNTIME):
- Keyboard face jumps (Space) never started the MOD face jump: its trigger is the pad (WGI) A press only. The game's own
  jump ran instead: jump 1 rose from y 43.415 to 45.369 in world y (= along the face, face normal +Z) with no input, then
  fell back onto the plane: a 1.95 m slide per standing jump. No `WS_GRAVITY_FORCE_FACE_JUMP` line in these jumps.
- Virtual pad A jump (14:00:46, MOD arc): arc landing at 0.658 s, game air end 294 ms later; no `WS_LAND_HANDOFF`, because
  only the walk-off fall landing (`WS_FACE_FALL event=land`) set the r8 hand-off time.
- Roof jumps (log 20261207-215936): JumpLandIdle 0xB459DD0 lasts ~1.91 s with no input, the same as after face jumps,
  so its length is not a face-specific lag.
Change:
- The face jump also starts when the hero class state enters HeroStateJump 0xB44F0A0 while pinned on the face (not in
  the landing hold or stop hop). `WS_FACE_JUMP_START trigger=pad_a|game_jump_state`. The arc integrates from the last
  position the MOD set, so the game's first jump step along the face is not kept.
- The arc landing (not the stop hop) sets the r8 hand-off time, so the game lands within a frame of the arc landing.
Decision table: keyboard standing jump in-plane displacement < 0.05 m and `trigger=game_jump_state` -> slide fixed;
game air end (JumpLandIdle) within ~20 ms of `WS_GRAVITY_FORCE_FACE_JUMP_LANDED` for pad and keyboard -> lag fixed.

## Runtime M21ag (log 20261207-231325, keyboard test by Claude, VERIFIED-RUNTIME)
- 3 standing keyboard jumps on the face: `WS_FACE_JUMP_START trigger=game_jump_state` 12-14 ms after the state change;
  the MOD arc ran (apex 1.8 m along the face normal +Z, landing 0.650-0.658 s, in-plane delta 0.000).
- Landing: `WS_LAND_HANDOFF` and JumpLandIdle in the same millisecond as `WS_GRAVITY_FORCE_FACE_JUMP_LANDED`
  (`game_air_end air_after_landing_ms` 13-14, the next tick). Landing lag: gone in this test.
- Remaining slide: world y rose +0.145 / +0.152 / +0.146 m per jump (43.781 -> 43.926 -> 44.078 -> 44.224): the game's
  first jump step (along the face) happened before the state edge was seen, and the arc started from it.
## M21ag-r2
- The gravity tick keeps the positions it wrote in the last 8 ticks; the state hook records the tick count when the
  machine enters HeroStateJump; a keyboard takeoff starts the arc from the position of the last tick before that entry
  (face-standing ticks only, at most 6 ticks back). `WS_FACE_JUMP_START ... ticks_since_entry= rest_back_m=`.
  Decision: world y unchanged (< 0.01 m) after standing keyboard jumps -> slide fixed.

## Runtime M21ag-r2 (log 20261207-232745, keyboard + virtual pad test by Claude, VERIFIED-RUNTIME)
- 3 standing keyboard jumps: `trigger=game_jump_state ticks_since_entry=0 rest_back_m=0.147/0.149/0.147`; world position
  before and after all jumps -180.773, 43.637, 116.239 (no change). Slide: fixed in this test.
- 2 standing pad A jumps: `trigger=pad_a`, world y unchanged. Jump 1: the game used its fall state 0xB44E0B0 (not
  HeroStateJump) and left it itself 20 ms after the arc landing; jump 2: hand-off, JumpLandIdle 15 ms after.
- All 5 jumps: JumpLandIdle within 0-20 ms of the arc landing (r7: 0.46-0.66 s late; pad before M21ag: 294 ms late).
- Not tested: running jumps, other facades, controller hardware (virtual pad only), visual seamlessness by the owner.
- Running pad jump with the stick held (LX=-1, the owner's "B jump stops after landing" case, M21v): takeoff source walk
  (side -5.0 m/s), arc landing 0.675 s, hand-off, JumpLandIdle 2 ms later and back in the walk state 0xB4519A0 114 ms
  after the landing; the hero walked on until the stick was released. The ~1.9 s stall did not reproduce with M21ag-r2
  (HYPOTHESIS: the stall came from the late game landing). Owner confirmation with the real controller still needed.
- The run-and-release attempt ran off the face edge before the jump (walk-off release); not a valid jump sample.

## M21ah: keyboard movement on the face (Claude Code, 2026-12-07)
Runtime (log 20261207-234112, keyboard via SendInput scan codes, VERIFIED-RUNTIME):
- On the glass face (normal +Z) S/D/W moved 4.5-5 m/s, but A (world-down along the face) moved 0.17 m in 1.5 s.
- A keyboard running jump took off with `source=none` (no in-plane velocity) after 1.3 s of running.
- The hero class machine is in 0xB4519A0 exactly while a movement key is held (enter <= 6 ms after key down, leave ~80 ms
  after key up).
Static: faceGuardY()/fallGuard.begin() count the hero as walking only when the pad stick magnitude `wgiStick` > 0.25;
otherwise every world-down step is undone. FaceLocomotionDown and the walk-off velocity cache also need stick > 0.5.
The takeoff/air direction logic reads the pad stick `wgiLx/wgiLy`, which stays 0 with a keyboard.
Change (two parts, combined with the owner's OK):
- gfMoveMag(): pad stick magnitude, or 1 while the class state is the locomotion state 0xB4519A0; used by the fall guard,
  down-walk exemption, walk-off cache and the move sample log.
- Keyboard stick (written by another local session, adopted here): W/A/S/D (GetAsyncKeyState, game window in front) are
  the MOD-side stick `wgiLx/wgiLy` when the pad stick is neutral; INI WALLSPRINT_WS_KEYBOARD_STICK=1, code default 0;
  the game's own input is unchanged. `WS_KEYBOARD_STICK` / `WS_KEYBOARD_STICK_CONFIG` logs.
Decision: A walks down the face at ~4-5 m/s and a keyboard running jump takes off with source walk -> fixed.

## Runtime M21ah (log 20261208-000246, keyboard test by Claude, VERIFIED-RUNTIME)
- `WS_KEYBOARD_STICK_CONFIG enabled=1`; A/D give x=-1/+1 (`src=wgi`).
- A on the face (world-down): y 44.97 -> 38.23 in 1.5 s (~4.5 m/s), `WS_FACE_LOCOMOTION_DOWN event=start`; D back up
  38.23 -> 44.93. Down-walk with the keyboard: fixed.
- Keyboard running jump while walking down (A held): `source=walk` now, but `dir_up=0.905` (up the face): the hero went
  42.3 -> 44.6 in y. The move samples before takeoff all step down (-0.067 m/frame); the newest walk sample was the
  game's first jump step (+0.168 m `rest_back_m`), recorded before the state edge was seen. Landing: hand-off, 24 ms.
## M21ah-r2
- The gravity tick also keeps the walk model's last sample time/velocity per tick; a keyboard takeoff restores them from
  the tick before the game's jump entry and drops newer samples. Decision: keyboard running jump direction = walk
  direction before the jump.

## Runtime M21ah-r2 / zip (log 20261208-011237, keyboard + virtual pad test by Claude)
- VERIFIED-RUNTIME: a second jump press in the air of a face jump (keyboard Space 01:15:47, pad A 01:17:35) made the game
  enter 0xB45E2B0 50-70 ms later (the state M21h saw as the ledge take-off; also entered from the fall 0xB44E0B0 with Space).
  The game's requested up then turned from the face normal to world up over ~0.25 s (the MOD kept substituting the face
  up). After the MOD arc landing the game went 0xB45D6B0 and moved the hero in the world frame (keyboard: 5 m in 0.5 s;
  pad: 12 m in ~1 s), the walk-off detector released it and it fell along the face gravity past the face edge.
- VERIFIED-RUNTIME: the keyboard press never reached the MOD zip (no `WS_FACE_ZIP`); the pad zip logged
  `WS_FACE_ZIP source=none` (neutral stick, no walk model) and gave no impulse.
- The keyboard running jump (D held) was not reached in this run (the hero had fallen to a lower face first).

## M21ai: face air jump press = MOD zip (Claude Code, 2026-12-08)
- `faceAirActionRefuse` (same-face and hold callbacks, after the LB ledge wrap): while the face hold is in the face-jump
  air or the face fall and a jump press (pad A edge or keyboard Space edge, game in front) is <= 600 ms old, the game's
  request for 0xB45E2B0 is refused; the press becomes the MOD zip (keyboard always, pad only in the fall since a pad A
  in the face-jump air already counted at its edge). Without a recent press the game's decision is unchanged.
- The MOD zip without stick / model direction uses the hero facing (Transform+0x20 in the face plane), `source=facing`.
- HYPOTHESIS to verify in game: the refused request does not leave the game in a bad state and the arc landing works.

## Runtime M21ai (log 20261208-013121, keyboard test by Claude, VERIFIED-RUNTIME)
- Standing face jump + Space 0.56 s later: `WS_FACE_AIR_ACTION event=refused_zip input=keyboard press_age_ms=78`, then
  `WS_FACE_ZIP source=facing speed=18`; the hero stayed on the face (no world-frame slide, no fall). The arc landed 80 ms
  after the zip, so the zip moved it only 1.4 m. After the landing the game took the buffered press as 0xB45E2B0 for 2 ms
  and went to JumpLandIdle (no motion).
- M21ah-r2 confirmed: keyboard running jump with D held took off along the walk (`takeoff_v_up=5.36`, source=walk) and
  landed moving (0xB44F0A0 -> 0xB44FD00 in 11 ms).
- Air steering with the keyboard works: D at takeoff, A in the air -> landing 2.1 m down the face (takeoff up 5.4 m/s).
  That jump's game state went 0xB44F0A0 -> fall 0xB44E0B0 in the air and the landing went to JumpLandIdle for 0.5 s with
  A held before walking (open).
- Running up past the top of the glass face (y ~56) fell along the face gravity to the face 16 m lower (current spec).

## M21ai-r2
- The face-air zip adds a lift to 0.8 m along the face normal (vn raised to sqrt(2 g 0.8)) so the zip is not cut by the
  arc landing; the fall zip is unchanged.

## Runtime M21ai (cont., log 20261208-013121 01:35:55-01:36:07)
- Keyboard running jump down (A held): took off down (`takeoff_v_up=-5.26`, source=walk), landed into the landing move
  0xB44FD00 in 9 ms, but the game's own position kept y fixed (56.834) for 0.85 s with A held: the fall guard undid the
  down steps because the keyboard left the pad stick at 0 and 0xB44FD00 is not the locomotion state.
- Sideways (W) run went past the face side edge before the jump and fell along the face gravity (current spec).

## M21aj
- gfMoveMag() also takes the MOD-side stick magnitude (wgiLx/wgiLy: pad, or W/A/S/D when the pad stick is neutral).

## Runtime M21ai-r2 / M21aj (log 20261208-014653, keyboard test by Claude, VERIFIED-RUNTIME)
- Standing face jump + Space 0.45 s later: refused + MOD zip (`source=facing`), the air lasted 1.04 s (0.65 s before) and
  the zip carried the hero 6.06 m along its facing (up the face); it stayed on the face; game landed 24 ms after the arc.
- Keyboard running jump down (A held): landing move 0xB44FD00 in 14 ms and the hero kept walking down at ~3.7 m/s (the
  0.85 s stand-still of M21ai is gone).
- Shift (parkour sprint) on the face: ~10 m/s up the face, the jump took off at 10.1 m/s along the walk. Its landing was at
  the top edge (y ~56); 14 ms later the game entered its jump 0xB44F0A0 again with no press; the MOD did not start a face
  jump (landing hold) and the game's own jump moved the hero 7.4 m in world x within 0.55 s before the walk-off fall.

## M21ak
- The keyboard/game jump edge (class state entering 0xB44F0A0 from another state) no longer waits for the landing hold;
  the takeoff ends the hold.

## Runtime M21ak (log 20261208-020214, keyboard test by Claude, VERIFIED-RUNTIME)
- Shift sprint jump up to the top edge: landing 0xB44F0A0 -> 0xB44FD00 (9 ms) -> 0xB44F0A0 again 14 ms later; the MOD
  started a face jump at once (`WS_FACE_JUMP_START trigger=game_jump_state`, takeoff along the walk 4.9 m/s). No
  world-frame slide (x moved 0.9 m with the walk's side part); after that landing the hero walked past the top edge and
  fell along the face gravity (no LB: current spec).

## M21al: LB edge wrap with keyboard/mouse (Claude Code, 2026-12-08)
- Owner (2026-12-08): the wrap around a face edge only while LB (or its keyboard/mouse equivalent) is held; without it
  the hero falls in the modified direction as now.
- The game's key map (in-game settings, read by Claude): the ability modifier (pad LB action) is the right mouse button.
- Right mouse button (game window in front) is OR-ed into `wgiLbDown` (WGI read path, and the keyboard thread when there
  is no pad read); `WS_KEYBOARD_LB down=`. `WALLSPRINT_WS_EDGE_WRAP=1` again (M21k had switched it off).
- Without LB/right mouse the M21d-j wrap paths only log (`skipped reason=lb_not_held`); behaviour unchanged.
- Known from M21d-j (REJECTED approach): the wrap plane was guessed (travel direction as the new normal, release point as
  the plane point) and put the hero 0.4-3.5 m off the real face; this step only makes the existing wrap reachable with the
  mouse so its current behaviour at the test edge can be measured before it is replaced.

## M21am: LB wrap source direction and the edge fall request (Claude Code, 2026-12-08)
- VERIFIED-RUNTIME (log 20261208-021527): right mouse held, walking up off the top edge: ~1.4 s of fall/landing state
  flicker, then `WS_FACE_EDGE_WRAP ... skipped downward`. The game's request at that edge was the fall 0xB44E0B0 (not
  0xB45E2B0/0xB454950/0xB45D6B0), and the carry-based wrap direction already pointed down the face.
- Change: a `GfLastWalk` record (direction/speed of the last face walk step) is used as the wrap direction when LB is held
  and the record is <1.5 s old with speed >1 m/s; `ledgeWrap` also accepts 0xB44E0B0. Log `WS_FACE_EDGE_WRAP event=armed`.
- HYPOTHESIS: with this the existing (M21d-j) wrap transfer runs at the top edge; its guessed plane is still the REJECTED
  part and is the next replacement (real geometry, not travel direction).

## M21an: wrap onto a world-up face (Claude Code, 2026-12-08)
- VERIFIED-RUNTIME (log 20261208-023139, right mouse + D): `ledge_request state=0xb44e0b0 p=-182.8,53.85,116.3
  n=0,1,0` at the top edge; the upright blend took 328 ms and the hero walked onto the roof (z 116 -> 104.7, y ~53.2).
  The WS hold on n=(0,1,0) then saw a walk-off (plane_d -0.12 m) and re-requested the same face; standing still, the
  game alternated 0xB44E0B0 and 0xB459DD0 every ~0.2 s (fall/landing flicker) until the log end.
- Change: a wrap target with n.y > 0.99 is not held; after the 250 ms up blend `gbEnd("wrap_world_up")` restores the
  vanilla gravity and clears the wrap veto.
- HYPOTHESIS: side edges (building corners, horizontal normal) still use the guessed travel-direction plane (REJECTED in
  M21d-j); they need the real geometry before they can be trusted.
- VERIFIED-RUNTIME (log 20261208-024559): top edge with right mouse: ledge_request (fall 0xB44E0B0) -> 328 ms upright
  blend -> `world_up_end` -> vanilla. Roof at y 53.25 (face top ~54.7); idle 3 s without the fall/landing flicker.
- VERIFIED-RUNTIME (log 20261208-025027): side edge with right mouse + W: ledge_request at x=-183.81 (fall
  0xB44E0B0), n=(-1,0,0); hero walked ~10 m on that face and idled at x=-184.46 (0.65 m from the guessed plane) without
  drift for 10 s. No WR context on the side face arrived (0 `WS_FACE_WR_SAME_FACE` with that normal).
- HYPOTHESIS: the guessed plane through the game's edge-fall point is ~0.3 m inside the real side face here; with the
  game's fall request as the edge signal the error is much smaller than the M21d-j 0.4-3.5 m. A real-geometry check is
  still missing (no game query; only WR contexts, which need wall contact).
- VERIFIED-RUNTIME (log 20261208-025440): no right mouse at the side edge -> `lb_not_held`, fall along the face gravity
  (unchanged spec). Air-reversal jump landings: JumpLandIdle 12-13 ms, 0/2 stalls.
