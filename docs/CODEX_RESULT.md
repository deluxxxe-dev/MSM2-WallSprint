## 2026-12-14 M21km: WS air hit on a steep face transfers without LB (landing-motion version)
- Owner spec 2026-12-14 (answer to the M21kl LB question): in the WS air (swing, swing jump, jump, wings, fall) a hit on a
  face more than 50 deg off the gravity face makes it the new ground without LB. <= 50 deg auto-follow, the ground edge
  wrap (LB only), B/ALT cancel, F8 and "no distance/time end in the air" are unchanged.
- Before: the landing re-pin saw the steep face and stopped with `steep_lb_not_held` (73 times in the c4x logs), so the
  hero kept the old gravity on it (slide, fall/landing swaps, hang cancel): one cause of Freeze.mp4.
- Change (`camera_ref.cpp`, `airSteepTransfer`): in landing mode without LB a steep face now transfers like the LB case.
  - Exception: within 0.5 s or 2 m of running off an edge (natural walk-off, or the game's edge leap 0xB44F4C0 within
    1.5 s before the fall) the transfer still needs LB (`event=skipped reason=run_off_edge`).
  - Roof-like faces (n.y >= 0.7) keep the old landing.
  - Branch: the face-fall velocity of the last frame before the hit; angle to the new face < 35 deg, RT >= 0.5 or Shift,
    stick >= 0.5 -> `sprint`: the in-plane velocity (capped 11.5 m/s) goes into the M21az land carry on the new face, so
    the game's run continues from that speed. Otherwise `land`: the game's own landing plays (no change there).
  - Log: `WS_FACE_AIR_TRANSFER event=sprint|land angle_deg= incidence_deg= rt= v_in= n_from= n_to= point=`.
  - Crawl refusal and WallGrasp are untouched.
- Checks: compile + unit tests (source pin in test_face_wr_start.py updated) passed. Commit `85c1454`.
- Runtime `85c1454` (keyboard, logs 20261214-131217, -131759, -134739):
  - Corner route (manual 5): the long flight landed elsewhere (x -1031) this time; no steep hit. The route is not repeatable.
  - Post face jump up into the cornice (manual 4): the MOD face-jump arc passed through the cornice slope (y 6.65 -> 9.4 at
    z 115.3) and the hero hung inside it until the hang cancel (like B). Face jumps write the position with no hit check,
    so they never reach the steep transfer (open, next item).
  - Lamp wall, Shift+A+Space: Shift in the air started a web swing (keyboard Shift = swing in the air); the swing and its
    76 m release fall landed on a 22 deg face (shallow transfer). No steep hit.
  - Lamp wall, A+Space without Shift: jump past the side edge, no wall, face fall 18 m along -z into the building side
    n -0.94,0,0.35 (70 deg) next to the street. The probe held 3-7 of 9 rays on the side and the rest on the street:
    `near_skip mixed_normals` until the landing re-pin expired; the hero stayed on the old gravity. -> M21km-r1.
- M21km-r1: in landing mode a steep (> 50 deg), non-roof probe group of >= 5 of 9 (and larger than any other group) is
  also a landing target (before: a steep landing needed all 9 rays).
- Runtime `5a91d4a` (log 20261214-141122, lamp wall, A+Space without Shift, VERIFIED-RUNTIME:
  - Jump past the side edge, no wall, face fall 35 m along -z at 30 m/s into the building side.
  - `WS_FACE_AIR_TRANSFER event=land angle_deg=70.5 incidence_deg=16.8 rt=0 v_in=30.00 n_from=0.010,0,1.000
    n_to=-0.939,0,0.344`, re-pin request 156 ms after the contact, ground entry blend 250 ms, then the game's
    JumpLand -> Run -> Idle on the building side. The hero settled 1.1 m onto the new face during the blend (about 3.7 m/s,
    no teleport in the follow trace). Shift was not held, so `land` was correct (incidence 16.8 deg would be `sprint` with RT).
- M21km-r2: face jumps. During the MOD face-jump arc (not swing/wings) a game ray (rayQ, tag 30) from the body centre
  (feet + 0.9 m along the face normal) along the velocity, 0.6 m + 0.1 s of travel long, looks for a face ahead. A steep
  (> 50 deg), non-roof face facing the travel: the arc stops (position held up to 0.6 s), the transfer is requested at the
  hit (same request as the landing re-pin, no run-off exception) and `WS_FACE_AIR_HIT event=transfer` /
  `WS_FACE_AIR_TRANSFER` are logged. Other hits log `event=ignored reason=roof|not_facing|shallow`.
- Runtime `ef8b9a5` (log 20261214-143200, post face jump up, VERIFIED-RUNTIME): 13 ms after the jump start the ray hit
  n -0.709,-0.590,-0.387 (facing into the post wall) 0.12 m from its start, under the cornice: a hit from inside geometry.
  The gravity went onto it (angle 112.8 deg); the face fall then flew 50 m and transferred (`land`, 67.3 deg) onto a wall
  of another building at y 35. -> M21km-r3.
- M21km-r3: no arc hit in the first 0.1 s or closer than 0.3 m to the ray start; a hit must repeat (same normal within
  8 deg, within 150 ms) before the transfer (`event=first reason=confirm_next`). Shallow non-roof faces (10-50 deg) that
  face the travel count as hits too, so a jump up into the 20 deg cornice slope lands on it instead of entering it.
- Runtime `22d28c2` (log 20261214-144942.log, post face jump up, W held, VERIFIED-RUNTIME):
  - Four hits within 0.17 s of the jump start, 0.00-0.14 m from the ray start, normals facing into the wall: all
    `ignored reason=early_or_close`.
  - At 313 ms `first` then `transfer` on the cornice underside n 0,-1,0 (0.8 m ahead, y 9.0): `AIR_TRANSFER event=land
    angle_deg=90.0 incidence_deg=79.9`, ground entry blend 250 ms, JumpLand on the underside.
  - Open: right after the blend the hero dipped 0.37 m away from the underside in 70 ms before rising 1.6 m onto it
    (standoff 0.72 m): the upward speed of the jump is not carried into the new hold.
  - W was still held: the hero walked 4 m out along the underside and off its outer edge; without LB the face gravity
    (up) is kept in the air (owner rule), so the hero fell upward to y 92 (B ends it).
- Sprint branch on the keyboard (logs 20261214-145613.log, 20261214-150608.log): not reached. Shift pressed shortly
  before the expected hit started the game's web swing (Shift = swing in the air; on the pad RT is the swing too), the
  fall ended with `swing_takeover` and the swing carried the hero elsewhere. NOT VERIFIED; the owner's pad test decides it.
- Run-off exception seen (log 20261214-145613.log, VERIFIED-RUNTIME): pressed into a concave corner (hold n 0.344,0,0.939,
  wall n 1,0,0) the hold made 17 ms micro releases; each `AIR_TRANSFER event=skipped reason=run_off_edge since_leave_ms=171-219
  leave_dist=0.56-0.76` kept the old gravity (ground corners stay LB-only, as before M21km); the M21dd stuck watchdog ended
  WS like B after 3 s (pre-existing behaviour).
- M21km-r4 (dip at a jump-hit transfer; log 20261214-144942 05:54:28.96-29.27): at the hold start the hero was 1.7 m off
  the underside with vy 0 while the game's jump state already fell world-down (`j25c` -7.6 to -9.0 m/s); the MOD passed the
  game's position through (set_pos = game_pos + 0.006 m), so the hero moved 0.37 m away before the MOD pull won. Now the
  transfer waits until the confirmed hit is within 0.4 m + 0.05 s of travel (`event=wait reason=far` before), and the hold
  starts with the jump's speed toward the new face (`gfVy0` = the velocity along the hit normal, <= 0, cap 15 m/s).
- Runtime \`a4315e8\` (r4, post face jump, W released 0.45 s after the jump): the confirmed hit on the 20 deg cornice slope
  waited (\`event=wait reason=far dist=1.12\`) and transferred at 0.89 m (\`AIR_TRANSFER event=land angle_deg=20.0
  incidence_deg=81.7\`). During the 250 ms blend the hero slid 3.1 m down the slope (y 7.4 -> 3.76): nothing holds the
  hero in the blend and the game's world-down fall moves it (same gap as the r3 underside dip). The next probe found the
  post face again (20 deg auto follow) and the hero ended at the post foot. NOT OK.
- M21km-r5: a blend lock after a jump hit (\`sp2Detour\`, \`fhLock\`): the hero keeps its in-plane position and closes the
  standoff to the hit plane along its normal in 0.25 s (smoothstep); ends at the hold start (\`event=lock_end
  reason=hold_start edits=\`), on any WS end (B) or after 0.6 s. The hold starts at rest (r4 approach speed removed).
- Runtime \`744dfc6\` (r5, same post jump): the lock held the hero (\`lock_end reason=hold_start edits=57\`), but with the
  feet on the ray-hit plane the game's ground was 0.2 m further out (\`hold_no_hop ground_h=-0.198\`): the probe then found no
  ground (9999999), \`FACE_FALL release\` with plane_d < 0, and the hero went through the cornice into the building. NOT OK.
- M21km-r6: the lock stops 0.35 m short of the hit plane (\`kFhLockStandoff\`); the hold closes the rest as on any entry.
- Runtime \`13ee39e\` (r6, post jump, hit the cornice underside n 0,-1,0): lock held the hero at y 8.70 (0.3 m under the
  underside, 58 edits); at the lock end the game's jump state still carried its own world-down speed (j25c -13 to -14 m/s)
  and the hero dropped 1.6 m (y 7.1) in 0.2 s before the hold brought it up to the underside (y 9.00, JumpLand -> Idle).
  Better than r5 (no fall-through) but the dip is bigger than in r3. NOT OK.
- M21km-r7: the lock lasts until the game leaves its jump state 0xB44F0A0 (\`lock_end reason=game_left_jump\`, cap 0.8 s)
  and its standoff is measured from the hit plane itself (end 0.03 m off), not from the one-frame-old ray position.
- Runtime \`d928f34\` (r7, post jump onto the 20 deg slope near its lower seam): the lock put the hero on the slope
  (\`hold_no_hop plane_d=0.030 ground_h=0.027\`), but the game stayed in its jump state for the whole lock (\`lock_end
  reason=timeout el_ms=801\`); the probes then picked the post face (seam), and the jump's world-down speed slid the hero
  down the post face to its foot (y 6.8 -> 1.4). NOT OK.
- M21km-r8: once the lock is on the face after the hold start it sets \`ffLandMs\` (\`event=lock_land_request\`), so the
  existing landing hand-off (\`lpDetour\`, ground_h <= 1 m) lands the game; the lock then ends with \`game_left_jump\`.
- Runtime \`1d0e0a2\` (r8, post jump onto the cornice underside, VERIFIED-RUNTIME): \`lock_land_request el_ms=271\`, the game went
  straight from its jump to JumpLand 0xB459DD0 and the lock ended with \`game_left_jump\` (324 ms, 71 edits), then Idle.
  Hero y 8.44 -> 8.97 onto the underside without a dip (0.15 m sag after the lock, rest at y 9.00).
- Bug found in the same run: B (Alt) on the underside hold dropped the hero to the street with the camera still upside down
  for good (keyboard steering inverted). The camera up approach \`camUp + (tgt - camUp) * k\` cannot leave an exactly opposite
  up. M21km-r9: opposite targets roll the camera up about the view forward (\`WS_CAMERA_UP event=opposite_roll\`).
- Runtime \`15a7ea4\` (r9): underside jump transfer again clean (\`game_left_jump\` 314 ms, JumpLand -> Idle at y 9.00). After
  Alt the roll started (\`opposite_roll\` cam_up y -0.999 -> -0.995) but 0.6 s later the game's fall camera became the live
  manager (\`WS_CAMERA_REF restore reason=camera_manager_changed\`), the setter stopped calling the exit blend and the new
  manager kept the upside-down up. NOT OK.
- M21km-r9b: an unfinished exit blend whose camera up is still more than 60 deg off world up engages the new manager and
  goes on (\`WS_CAMERA_REF reengage reason=exit_roll\`).
- Runtime \`9ccfa4d\` (r9b): underside transfer clean again (\`game_left_jump\` 314 ms). After Alt the camera stayed upside
  down: the roll moved the up only from y -0.999 to -0.992 (the chord step \`up + (tgt - up) * k\` hardly turns near the
  antipode) and no \`reengage reason=exit_roll\` appeared after \`camera_manager_changed\`. NOT OK.
- M21km-r9c: camera up targets more than 90 deg away now turn by a real rotation about up x target at the normal rate; a
  \`WS_CAMERA_REF exit_roll_check\` line (every 0.5 s while the WS camera is off and the up is still upside down) shows why a
  re-engage does or does not happen.
- Runtime \`ed6f398\` (r9c): the jump onto the 20 deg cornice slope now stays on it (2/2: \`AIR_TRANSFER event=land
  angle_deg=20.5\`, \`lock_end reason=game_left_jump\` 267-274 ms, JumpLand -> Idle at y 7.7-7.9; r7 had slid to the post
  foot). After Alt from the slope (camera up 110 deg off) and from a 160 deg face the camera came back upright. The exact
  underside (180 deg) case was not reached in this run.
- Same run, W held 0.9 s before the jump: the walk climbed onto the slope, the jump started there, and the walk re-pin
  back to the post face (20 deg) ran while the game was still in its jump state: the blend let the jump's world-down
  speed slide the hero 5.2 m down the post face (y 6.58 -> 1.40), the same post-foot ending as in r4 and r7.
- M21km-r10: every face transfer that starts while the game is in its jump state uses the same blend lock
  (\`WS_FACE_AIR_HIT event=lock_start source=transfer_in_jump\`).
- Runtime \`1b2aac9\` (r10, log 20261214-175546, VERIFIED-RUNTIME):
  - W held 0.9 s then jump (the r10 case): the walk re-pin slope -> post face in the jump state used the lock
    (\`lock_start source=transfer_in_jump\`, \`lock_land_request\`, \`lock_end reason=game_left_jump\` 257 ms, glide 0.05 m);
    the hero stayed at y 6.74 on the post face (was: slid 5.2 m to the post foot).
  - Jump from there onto the cornice underside: \`AIR_TRANSFER event=land angle_deg=90.0\`, \`game_left_jump\` 317 ms, Idle
    at y 9.00.
  - Alt on the underside (camera up opposite to world up): \`opposite_roll\`, the rotation reached up y 0.19 before the
    game's fall camera took over (\`camera_manager_changed\`); the camera ended upright on the street (screenshot).
- Runtime \`676c47f\` lamp wall regression (r10): the fall past the side edge still transfers (\`AIR_TRANSFER event=land
  angle_deg=70.0\`) and the hero stays on the building side; but after touching the plane the game swapped fall / JumpLand
  7 times in 0.5 s (hold start plane_d 0.966, ground_h 1.513: the re-pin plane lay 0.55 m off the game's ground; the M21cd
  landing settles closed it).
- M21km-r11: within 1.5 s of an air transfer the hold plane starts on the game's ground when the hero is still in the air
  and the gap is 0.1-0.8 m (\`WS_GROUND_ENTRY event=plane_to_game_ground shift=\`).
- Runtime \`282afa4\` (r11): four lamp-wall attempts did not repeat the fall into the building side (route variance: the
  climb crossed the side edge first; a vanilla state 0xB440A50 cancelled the hold like B; once no transfer). r11 is NOT
  VERIFIED on its target case. One run made a jump-hit transfer from the building side onto a small slanted object
  (n 0.687,0.643,-0.339, y 2.4: likely a car or awning; gap to the game ground 0.87 m, over the r11 cap) followed by the
  fall / JumpLand swap until the hero walked off it. Whether such small objects should take a no-LB transfer is open.
- M21kn (owner video 2026-12-14 19-55-32 + logs 20261214-190304/-194457/-195600): "the fall still lags". In 23 of 29
  game fall entries while pinned with no ground (\`WS_FACE_PINNED_FALL ... ground_h=9999999 air_flag=2\`) the face fall
  started 0.71-0.81 s later: the locomotion-down limit and the land carry held the hero on the face plane past the edge
  (FALL_UNDO undid 0.17-0.26 m of world-down drop per frame), then the 0.1 s world-down window had to fill. In the video
  the hero hangs in the spread pose and the view jerks in that span; the fall pose starts after it. Change: such an
  entry starts the face fall at once with the last in-plane game step (<= 12 m/s), log
  \`WS_FACE_FALL event=release_now reason=game_fall_no_ground\`. Fall-ignore windows still apply.
- M21kn runtime (\`d6d465b\`, log 20261214-2031xx): the lamp wall routes gave no no-ground fall entry (ground_h 44.6 and
  0.56 there), so \`release_now\` was not exercised. A side walk-off there swapped JumpLand / fall every 130 ms with
  ground_h 0.56 (the known flicker). NOT VERIFIED.
- M21ko (owner 2026-12-14 evening: the LB-only wrap is cancelled; during WS a face where no parkour starts is always wrapped
  onto; parkour first): \`wrapWanted()\` / \`wrapWantedBig()\` replace "LB held" at 18 wrap decisions (AUTO_WRAP=1 default).
  Convex edges: the walk-off (game fall request) wraps; the game's edge leap / sprint jump stays parkour (LB still turns it
  into a wrap). Concave: blocked wrap, steep walk re-pin, the game's WR onto another face and the ground-entry early wrap,
  but not within 1.5 s of a climbable face-vault step (<= 2.2 m). Air rules (M21km) unchanged. LB still blocks parkour.
- M21kp (owner choice 1 for the slower face swing): each face swing tick's speed change is multiplied by
  FACE_SWING_SPEED^2 (default 1.4, so about 1.4x the peak speed; capped at 45 m/s), like a stronger gravity along the face.
  Ticks where the mod replaced the velocity, or the change is over 4 m/s, are left alone. Log \`WS_FACE_SWING event=speed_gain\`.
- M21kq (owner 2026-12-14: small objects excluded from the no-LB air transfer): before a jump/fall ray hit transfers, four
  game rays 1.5 m out on the hit plane must find the same plane (normal within 20 deg, within 0.35 m) at least 3 times
  (\`WS_FACE_AIR_HIT event=size verdict=big|small hits=\`); a small verdict blocks that plane for 1.5 s, also for the probe
  landing path (\`AIR_TRANSFER event=skipped reason=small_object\`). LB held skips the check.
- Runtime \`26b6473\` (log 20261214-2108xx, lamp wall side walk-off): M21kn VERIFIED once: \`release_now reason=game_fall_no_ground
  since_ms=32 carry=5.49\` (the face fall began 32 ms after the game's fall entry; was 710-810 ms). The M21ko edge wrap was
  still skipped (\`reason=lb_not_held\`): one LB check in the walk-off wrap was left; M21ko-r1 routes it through
  \`wrapWanted()\` too.
- M21ko-r2 (log 20261214-210834 12:16:19.86-22.07 UTC, VERIFIED-RUNTIME): after an auto walk re-pin onto the lamp building
  side the hero walked down it; at y 2 the straight-down "downward_under" wrap (an LB guess onto an underside) ran without LB,
  found no wall (\`transfer_no_wall\`), and the face fall sank the hero through the street to y -3.645, where he flew 2.8 km
  under the city for 89 s. The two straight-down guesses are LB-only again. Still open: a face fall at a wall foot can sink
  below the street (the street did not stop the written positions).
- Runtime \`382f3db\` (log 20261214-212754): M21ko concave auto wrap VERIFIED once: walking into the lamp building side
  (69 deg) without LB re-pinned onto it (\`REPIN mode=walk kind=wall angle_deg=68.9\`). Billboard step not reached (route).
  New: at a wall's top edge the game's auto traversal 0xB44F4C0 put the hero on the roof and the auto wrap took him back
  down, four times in 1.1 s, then \`transfer_no_wall\` cancel. M21ko-r3: no auto wrap from the vanilla ground or a world-up
  face (gfOn and n.y < 0.7).
- M21kr: under-floor guard (see the code comment; \`WS_FACE_UNDER_FLOOR event=lift|cancel_like_b\`): with a wall's gravity,
  two rays (feet, 0.8 m out) find a floor 0.25-1.0 m above the feet -> glide onto it in 0.25 s and end WS like B.
- Runtime \`0dc556c\` (log 20261214-215642): auto convex edge wrap fires without LB (\`pivot_start\` at the lamp side
  face end, 13:04:30.66) - VERIFIED. There was no face behind; half retry and way back failed and the hero fell world-down
  behind the building (owner watching: "the hero is behind the building"). M21ks: the way back after a half retry went to
  the first guess (every transfer records its start face); a half retry now keeps the real start face
  (\`half_retry_keeps_from\`).
- M21kr false positives (13:08:09.9 cornice slope, 13:08:55.7 wall foot under an overhang): the "floor above the feet"
  rule ended WS like B. M21kr-r1: a crossing check (ray from the feet at the last check to the feet now; up-facing hit
  0.15-6 m above the feet now).
- Runtime \`167926e\` (log 20261214-221929): climb route went astray (start not reset); at a wall top (n 1,0,0) the game's
  edge leap 0xB44F4C0 started and the auto wrap armed during it and wrapped onto a guess (0,0,-1): no wall, cancel like B.
  M21ko-r4: no auto wrap in a game traversal state (0xB44F4C0, 0xB453400, 0xB450DC0) or 0.4 s after one (parkour first).
- M21kt: \`WS_FACE_VAULT event=no_start\` 400 ms after a granted vault request that did not start (state, speed, rise,
  stick, rt, lb). Owner logs 194457 10:46:26.110 (speed 0.71, rise 1.30, drop 10) and 195600 11:06:19.372 (rise 0.50,
  owner turning right) had grants with no start; my runs: 10 of 12 grants started 0xB453400 within 50 ms.
- M21ku (owner: in face-gravity air the hero passes through other buildings): the face air hit ray ignored every
  up-facing hit ("roof"), so with a wall's gravity the arc went through roofs. With a wall's gravity a roof in the way is
  now a landing like any other face hit (transfer to world up; no size check). Small objects (size check) are still
  passed through; walls/undersides were already transfers. Runtime: not yet tested.
- Harness note (log 20261214-224142): climb.sh from the save now enters the game's own parkour onto the wall (0xB453400 ->
  wall crawl 0xB4662B0) before WS; the billboard step run did not happen. Air trick static: AirTrick2Local slot ~42
  (0x12ED670 area) calls the stick-to-world function 0x1450440 at 0x12EE02C (steering in the trick); the trick choice
  itself is not located yet.
- Runtime \`f6c048f\` (log 20261214-230707, lamp wall face jump): 125 ms into the jump the ray hit the lamp head top
  (n -0.058,0.817,-0.574, 0.45 m); M21ku took it as a roof, no wall, cancel like B (regression). M21ku-r1: a roof must
  be near flat (n.y >= 0.94) and pass the size check like walls.
- Runtime \`3cb214b\` (logs 20261214-232552, -233xxx): M21ku-r1 VERIFIED once: the lamp head top was judged small (size
  check hits 0 of 4) and the face jump landed back on the wall. Billboard step (manual route, x -221): vault seen ->
  request ret=1 -> start 31 ms -> 0xB453400 -> step slope re-pin -> wall again, no auto wrap during it (M21ko-r4 VERIFIED
  for this case). Since this session the pad RT reads -1.00 (a second pad seems connected); keyboard moves were
  intermittent.
- M21kv (owner: passes through other things in face air): a hit judged small (no gravity transfer, M21kq) blocked
  nothing. For 0.25 s after it the face air drops the velocity part into it (vg, airVel, dash), so the arc slides along
  it; the gravity stays the face's (\`WS_FACE_AIR_HIT event=block reason=small\`).
- Runtime \`90e67e3\` (log 20261214-235445): lamp chamfer walk re-pin, then a walk off its side: the game fell with no
  ground but the face fall began 0.53 s later (the 0.5 s fall-ignore of the new hold hid the M21kn flag). M21kn-r1: a
  walk-off the MOD saw for this transfer (walk_off_face_fall) does not wait for the fall-ignore. The later auto wrap there
  found no wall; top_retry landed the hero on the street (no cancel).
- Runtime \`d1d88cf\` (log 20261215-002314 15:31:40.388 UTC): M21kv VERIFIED once: the lamp jump hit the lamp head (small,
  n -0.122,0.456,-0.882), \`event=block\`, and the hero landed back on the wall (no pass-through, no transfer).
- Owner spec 2026-12-15: LB decides the edge leap. With LB a run into a convex edge wraps (no 0xB44F4C0); without LB the
  game's edge leap stays (M21cj ground_h >= 1.5 m), with auto wrap off during it and 0.4 s after (M21ko-r4). Runtime
  (log 20261215-003426 15:43:55.754): LB sprint up the lamp wall: auto_jump_edge held=1, wrap onto the roof, leap refused.
- M21kw: that top wrap had no pivot (side-only), the run's 9.2 m/s up lifted the hero 2.8 m over the roof and the held
  Shift started a swing. A top wrap from a vertical face now pivots round the top edge (\`pivot_start source=top\`): end
  0.4 m above the edge line, 0.5 m in over the roof, run speed (<= 7 m/s) turned away from the old face.
- Runtime \`80129ab\` (log 20261215-010519 16:13:47.263 UTC): M21kw top pivot ran (82 edits) and put the hero 0.3 m over
  the roof edge, 1.1 m in (WS_WRAP_TRACE). The roof behind the parapet is ~1.8 m lower (game ground 1.809 at the end),
  so the game fell and the held Shift started its own swing. Side wraps with LB (20261215-005552 16:03:47.874,
  16:03:55.554): auto_jump_edge held=1, pivot_start/pivot_end, no edge leap.
- M21kx (face vault over): every face vault that started was a step (drop = -rise, 12 of 12); the two owner grants that
  did not start were a low wall with ground behind (rise 0.50, drop -0.17) and a ledge over a drop (rise 1.30, drop 10).
  Static (slot 96 0x1115320, 0x1115a59-0x1115a6d): with no actor the game asks for SprintMountToVault 0xB4536F0 first when
  height < 1.1 m, target +0x4B != 0 and +0x48 == 0, else SprintMount 0xB453400. Our target had +0x4B = 0. A low thin
  obstacle (ground 2 m behind its front within 0.35 m of the feet, rise < 1.1) now sets +0x4B = 1 (meaning of +0x4B is a
  HYPOTHESIS; the probe request log now prints target bytes 0x48-0x4B to check it on the ground). The vault states'
  frame on a face is not handled yet: runtime needed.
- M21ky diagnostic: in the face air (or AirTrick2) each caller of the stick-to-world function 0x1450440 is logged
  (\`WS_FACE_AIR_TRICK event=stick_world ret=...\`) to find where the trick kind is chosen (owner: screen up = up).
- M21kz (log 20261215-013934 16:47:06.838-.841 UTC, VERIFIED-RUNTIME): 2 ms after a walk re-pin onto the lamp chamfer
  (not pinned during the transfer) the game's own world-up target (height 1.61, 6.06 m) started SprintMount on the face.
  The refusal of the game's own mount targets now also covers face transfers. M21ky-r1: the stick diagnostic logs each
  caller/state pair once (ten callers run every frame in the jump state).
- Runtime 8ab1564 (same log 16:55:10.352): sprinting sideways off the vertical corner of the south street wall (no LB)
  the game's edge leap was allowed (ground_h 5.27) and the hero fell along the face gravity (-z) 37 m past the building's
  side: per the owner spec (no LB = edge leap, gravity kept), not a pass-through. No face vault-over was met on the
  routes tried; M21kx stays unverified.
- M21kz-r1 (log 20261215-020500 17:17:12.352 UTC, VERIFIED-RUNTIME): 280 ms after a walk re-pin (transfer over, hold not
  yet pinned) the game's own target (height -1.87, 5.31 m) started SprintMount and carried the hero 15 m along the wall.
  The game's own mount targets are now refused during the whole WS on a non-floor face (our face vault calls the original).
- Runtime 6102dee (log 20261215-022627): the ground probe target of a step (height 1.72) had bytes +0x48..+0x4B =
  01,01,01,00 -> SprintMount, consistent with the M21kx reading (+0x4B = 0 gives no vault-over). At 17:31:39.549 the game
  still started SprintMount on the face while pinned with no slot 96 request. Static: HeroTransitionManager slot 105
  (0x1117060, vtable slot found by the qword) takes the targeting best target itself and asks only for SprintMount
  (0x11176C3). M21kz-r2 hooks it (code hash checked) and refuses it during WS on a non-floor face
  (\`WS_PARKOUR_PROBE event=best_request_refused slot=105\`).
- M21la (log 20261215-024234 17:48:02.354-17:50:33 UTC, VERIFIED-RUNTIME): after a run on the south street wall WS stayed
  on at the wall foot (y 1.4). Walking -x it wrapped round a doorway jamb (n -1,0,0, 4.2 m deep) and 1.2 s later round the
  jamb's end onto n 0,0,-1, the back of the street front block inside the building; then it re-pinned onto a downward
  slope and the underside of the street (actor up 0,-1,0 at y 1.0) and walked upside down under the street for 100 m.
  The under-floor guard did not fire (it runs only with wall gravity). A second wrap round vertical edges onto the reverse
  of the face held before the first wrap (within 4 s, > 2 m from the first edge, < 3 m above the WS entry) is now refused
  and WS ends like B (\`WS_FACE_EDGE_WRAP event=behind_refused\`). Still open: a guard for standing on the underside of a
  zero-thickness floor.
- M21la follow-up (log 20261215-031932 18:27:34-39 UTC and a screenshot): the "doorway" is a shallow street alcove with
  glass doors at about z 113.5. A second run wrapped onto the jamb, half_retry, re-pinned onto the door face (n 0,0,1 at
  z 113.6, correct) and then onto n 0,0,-1 at z 115.44 (inner face over the alcove opening); the hero stayed in the
  alcove. In the first run the hero walked along the jamb face past the door plane (z 114.9 -> 110.4) before the second
  wrap, i.e. through the glass. Still open: the face walk does not stop at that glass door (no re-pin onto it there).
- Runtime M21kz-r2 (log 20261215-033213 18:40:39.379 UTC, VERIFIED-RUNTIME): on the lamp chamfer, 380 ms after a walk
  re-pin (not pinned yet), the game's slot 105 mount request was refused; no SprintMount on the face. The game's edge
  leap (sprint, no LB) followed as specified.
- Air trick (owner A, static 2026-12-15, VERIFIED-STATIC unless marked): the call 0x1450440 at 0x12EC52E is in
  HeroStateAirTrick2Local slot 28 = the jump landing method 0x12EC470; its r13b (stick ahead of the hero on xz) only picks
  the moving or idle landing (0xB44FD00 / 0xB459DD0), not the trick. RTTI: HeroStateAirTrick2 vtable 0x545F398,
  HeroStateAirTrick2Local vtable 0x545F540. AirTrick2 slot 10 (0x12C4760) sets five ints +0x4A8..+0x4B8 to 10 and
  registers four animation event handlers; slot 15 and the Local slots read no stick. The state is requested by
  HeroTransitionManager slot 257 (0x1135970), which builds a launch direction from the hero velocity (+0x7A8/+0x7B0),
  called through vtable +0x808 from 0x12ECB10, 0x1439DB7 and 0x143F900. The direction enum kAirTrickDirectionNone/Up/
  Down/Left/Right is reflected (name tables 0xA0A2FA8, 0xA0A5FE8): HYPOTHESIS that the direction is chosen in animation
  graph data. 0x113F440 is the hero input update (stick world direction to hero+0x76C/+0x760/+0x778 each frame).
  Keyboard: E/R/C/X/Z/V/G/T gave no AirTrick2; LMB in a fall gave 0xB443FB0 -> 0xB4455F0 -> 0xB44DE80 (unnamed).
  Not located yet; the pad is needed to log a real trick.
- M21lb (log 20261215-024234 17:48:02.354-02.878 UTC): the alcove glass door was crossed during the wrap pivot and the
  M21gt carry (written positions, not swept; the pinned obstacle rays are off during a pivot). New wall-crossing guard:
  while WS is on (not face air) one game ray follows the hero's movement; a crossed face across the movement (cos < -0.7),
  not parallel to the held face, 0.1-3 m behind, is glided back to 0.35 m in front of it once no pivot or transfer runs
  (no glide if the hero was re-pinned onto that face). Logs \`WS_FACE_WALL_CROSS event=crossed\` / \`glide_back\`.
  Not yet verified in the game.
- M21lb-r1 (log 20261215-042439 19:29:50.719-52.822 UTC, VERIFIED-RUNTIME): walking along the south street wall the guard
  glided the hero back 0.6-0.7 m three times from small trim on the wall (false positives). A crossing now also needs a
  second ray, the same movement 0.8 m out from the held face, to hit the same face (\`event=confirm big=1\`).
- Runtime M21lb-r1 (log 20261215-043925 19:51:06.934-08.367 UTC): walking -x along the south wall at y 4.7 (glass awnings and a
  sign stand out from the facade there, screenshot) the guard glided the hero back twice from faces n ~1,0,0 with the
  0.8 m confirm ray also hitting (big=1); one crossing was not confirmed (big=0) and passed. The hero now stops at the
  awning side instead of walking through it; a vault or transfer onto it is still open. The alcove jamb case did not
  come up again in these runs (entry at x -142.8 gives no WS; at x -140.3 the walk stayed above the alcove).
- M21lb-r2 (same log 19:51:05.136-06.196): unconfirmed crossings every 2 m were the wall's window frames: the feet walk
  0.12 m inside the wall plane. The sweep ray now runs 0.4 m out from the held face, the confirm ray 1.0 m out.
- Runtime M21kn-r1 (log 20261215-051511 20:23:43.326 UTC, VERIFIED-RUNTIME): lamp chamfer walk re-pin, then a walk off
  its side 250 ms after the transfer (\`transfer_no_wall ... walk_off_face_fall\`): the game's Fall request was allowed in
  the same ms (\`WS_FACE_STATE_REQUEST rva=0xb44e0b0 allow=1\`) and Fall began 137 ms later (was 0.53 s with the fall-ignore).
  The auto wrap that followed onto the side face found no wall twice (half_retry, then cancel_like_b at 3.9 m): open.
- M21lc trace (logs 20261215-053438, -054513): the obstacle rays run normally while pinned (low ray 0.35 m off the feet, 0.45 m
  ahead, 1-3 m long). Walking the south wall at y 3.7 and climbing the lamp wall met no obstacle; the thin parts the
  wall-crossing ray met were at the entry (not yet pinned) or 0.1 m deep. No face vault-over target found yet.
- M21ld (log 20261215-055440 21:00:20.079-.330 UTC): climbing the south wall at 9.9 m/s the hero went 0.42-0.45 m into a
  sign (y 4.05) and a sloped glass canopy (y 6.48); the hero was pinned only at y 5.3 and the low obstacle ray started
  0.45 m ahead of the feet, so neither was seen; the wall-crossing confirm ray hit them with other normals (big=0). Now the
  obstacle rays start 0.1 m ahead, and a confirm hit that faces the movement (cos < -0.5) also counts.
- Runtime M21ld (log 20261215-061642 21:22:26-21:23:25 UTC): the same south wall climb saw the thin obstacle at y 3.2-3.5 at
  once (\`WS_FACE_VAULT event=seen height=1.01 ahead=0.13 drop=-0.23\`, a vault-over shape) but the hero was in the entry
  fall/landing (0xB44E0B0/0xB44FD00), where no vault is asked; no crossing. Walking +x at y 4.9 along shop signs
  (screenshot: the hero stands on a sign box under the canopy) the guard stopped him three times at sign box edges
  (\`glide_back\`, confirm cos_move -0.74..-0.96) instead of passing through; no vault: the hits were 45-degree bevels
  (|n.face| > 0.5) or nearer than 0.5 m. The face vault-over (M21kx) stays unverified.
- M21ld-r1 (log 20261215-062510 21:30:49.344-.590 UTC): the entry climb (not yet pinned) went 0.22-0.55 m into three sign
  undersides (y 4.0, 5.1, 6.5) that stand out less than 1 m: confirm hit=0, no glide. The confirm ray now runs 0.7 m off
  the feet (0.3 m beyond the crossing ray, which is itself 0.4 m off, clear of the wall's own frames).
- M21le (log 20261215-065055 21:58:45.416-50.703 UTC, VERIFIED-RUNTIME bug): a second Space in the face air (wall jump from
  the south wall) started the zip pose 0xB45E2B0 -> 0xB45D6B0, which carried the hero onto the street at vy -14.8; the
  face-air hit transfer (not a wrap) left the WS hold on the world-up floor: the hero hovered 0.6 m above it and the game
  flickered fall <-> JumpLandIdle 100 times in 4.6 s until cancel_done. The world-up end (M21an/M21fy) needed geWrapHold;
  now any hold on a world-up face ends after its blend (\`WS_FACE_EDGE_WRAP event=floor_world_up_end\`).
- Air trick input (VERIFIED-STATIC): the PC key binding table (0x1479C00..) gives KEY_BINDING_TRICK_MODE default DIK 0x2D
  (X) or code 0x12F; SWING is DIK 0x2A (LShift), JUMP 0x39. TrickData has fields TrickBase/Up/Down/Left/Right
  (reflected names at 0x582DB08..). Holding X with W/LMB/Space in short face air gave no AirTrick2.
- Air trick on the keyboard (log 20261215-071719 22:19:56-59 UTC, VERIFIED-RUNTIME): W run, Space, hold LShift (swing
  0xB454950), release (0xB45D6B0), then X (trick mode) gave HeroStateAirTrick2 0xB44C120 (vanilla, street spawn).
- M21lf diagnostic: read-only hook on AirTrick2 slot 41 0x12ED670 (state, dt; first 64 bytes SHA-256 checked); the 3rd
  tick of each trick logs the state's +0x200..+0x2FF with the stick (\`WS_FACE_AIR_TRICK event=state_dump\`) to find the
  field of the chosen trick direction (TrickData Base/Up/Down/Left/Right).
- M21lf runtime (log 20261215-073159 22:35:17.949 / 22:35:31.913 UTC): swing release + A + X and + D + X gave AirTrick2
  (W and S runs ended on ledges first). Slot 41 also runs outside AirTrick2 (14 dumps for 2 tricks). Between the A and D
  tricks +0x2CC differed (0x7F589933 / 0x1E03919C; HYPOTHESIS: the chosen trick's anim hash). M21lf-r1 dumps only in
  0xB44C120, +0x100..+0x4FF.
- Face vault requests by speed (all logs up to 20261215-073159, 273 request lines): every granted request (ret=1, 14)
  came at 8.2-12.4 m/s (sprint) except two slow owner cases (3.14 and 0.71 m/s); the walk-speed requests of the
  2026-12-15 keyboard runs (W only, 3-5.7 m/s) were all refused (ret=0) by the game's mount request. OBSERVED-CORRELATION:
  like on the ground, the game's parkour wants a sprint. Face vault tests must hold Shift (sprint).
- Sprint face runs (2026-12-15, log 20261215-151310 and the run before it): up the south wall at 10.4 m/s the game
  started its own Jump 0xB44F0A0 at a 1.63 m overhang (no MOD request; like the ground's jump onto an obstacle), then
  the hero went onto the overhang's underside. Along the wall (A + Shift, 10 m/s) a 1.42 m post was seen only 0.03 m
  before the feet: the low ray had hit its chamfer (n=0.41,0.41,-0.82, |hn.n|=0.82) and front() refused it.
- M21lg: front() accepts a front leaning up to |hn.n| <= 0.82 (in-face part >= 0.55); refusals are logged
  (\`WS_FACE_VAULT event=not_front\`, <= 150). Unit cases added (bevel 0.6/0.8 accepted, 0.5/0.866 refused).
- M21lg runtime (log 20261215-152923 06:35:13.020 UTC): with the chamfer accepted a sprint request (9.1 m/s, step
  rise 0.56, drop -0.55) was granted (ret=1) but nothing started (no_start 406 ms, still run 0xB4519A0). The owner's
  0.50 m grant (20261214-195600 11:06:19.372) did the same; every SprintMount that started was 1.08-1.49 m high.
  Most not_front refusals were ledge tops beside the path (hn mostly along the face's side axis), correctly refused.
- M21lh (experiment): every obstacle under 1.1 m now sets target +0x4B (the game's low-obstacle path, only taken
  under 1.1 m), not only thin ones; the request log's over = 1 thin, 2 step.
- M21lh runtime (log 20261215-155736 07:04:31.925 UTC, VERIFIED-RUNTIME): FIRST face vault over an obstacle. On the
  south wall (n=+z) at 3.6 m/s a thin 0.47 m obstacle (drop 0.19, over=1, +0x4B set) was asked for and granted; 2 ms later
  the game ran SprintMountToVault 0xB4536F0 -> VaultDismount 0xB454C50 -> landing 0xB44FD00 -> run. Two faults:
  (1) it ran 5.4 m toward -x while D (+x) was held: a glide_back 0.46 s before had moved the hero 0.57 m back and the
  vault rays took that as the way; (2) in VaultDismount the hero sank 0.22 m into the wall (plane_d -0.56) and the game
  then moved him 2.9 m up along the wall (0.32 m in one frame, measured v 19-22 m/s), then a face transfer and a fall.
- M21li: no vault seen or asked for 300 ms after a glide_back; during 0xB4536F0/0xB454C50 of a thin-obstacle vault
  (over=1) the hero is kept on or above the face plane where the vault began (\`event=over_plane_hold\`).
- M21li run (log 20261215-161707 07:23:57.380-59.717 UTC, VERIFIED-RUNTIME): a step request (rise 0.35, over=2, 10.2 m/s)
  was granted but nothing started (no_start 406 ms). 1.6 s later, 16 m on, the game started that queued SprintMountToVault
  0xB4536F0; no longer marked as the MOD's (arm cleared), it ran without the face frame toward the old target: the hero
  went 18.7 m off the wall in 0.11 s (native move moved=19.99), then VaultDismount and a fall.
- M21lj: on a face (gfOn, normal y < 0.7) SprintMount / SprintMountToVault requests are refused unless they come within
  400 ms of the MOD's own vault request (\`WS_FACE_VAULT event=stale_refused\`), in the hold, veto, entry and air callbacks.
- M21lj runtime (log 20261215-163505 07:41:15.801 UTC, VERIFIED-RUNTIME): FIRST low face step started. Sprint +x at
  9.8 m/s, step rise 0.46 (top goes on, over=2, +0x4B set by M21lh): granted, SprintMountToVault 64 ms later, in the
  stick's direction, then VaultDismount. No stale start this run. Fault: at 07:41:16.270, mid-dismount, a walk re-pin
  moved the hold onto the 20 deg slope; its hold began writing positions at 16.524 and the hero dropped 4.7 m along the
  wall in two frames (y 6.57 -> 1.86), landing far below the step.
- M21lk: no walk/landing re-pin while native parkour (kind 1) runs (as for swing and wings); the vault plane hold
  (M21li) also covers low steps (over=2).
- M21lk runtime (log 20261215-165116 07:57:29.725 and -170028, VERIFIED-RUNTIME): low face steps (rise 0.37-0.46, over=2) started
  three times in a row, both ways along the south wall (08:06:12.165 A: 1 ms; 08:06:39.690 D: 127 ms), in the stick's
  direction, onto the step (0.4 m out) and off it, landing 0xB44FD00, no re-pin or jump during the move.
- M21ll (run 20261215-170716): a granted thin vault (08:13:42.461, over=1) never started: the wall-cross guard glided
  the hero 1 m back 37 ms later. A 1.07 m obstacle at the building corner with nothing behind (drop 10) was vaulted
  (08:14:05.305); the hero ended 2.5 m off the corner over empty air in a fall/contact-landing loop. Now: no glide while a
  MOD vault is pending (400 ms) or native parkour runs; no low-obstacle path (+0x4B) with no ground behind (drop >= 9).
- M21ll runtime (log 20261215-173204 08:37:58.252 UTC, VERIFIED-RUNTIME): a fourth low step vault (rise 0.39) started at once
  and ended cleanly. Open (older, not parkour): 0.7 s later the game's edge leap 0xB44F4C0 went up through the underside
  of the ledge above (hn 0.52,-0.85,0.06), glide_back moved the hero 1.1 m down, the under-floor guard found him 0.31 m
  under the band's floor and cancelled WS (08:37:59.596-08:38:00.286). Thin-obstacle vault with M21li/M21ll not yet
  re-run (the route did not reach the obstacle at x -176 in three tries).
- Air trick static (VERIFIED-STATIC): AirTrick2 0x12ECF90 reads the trick's data from the current animation node (state
  +0x128 -> +0x50 controller, tag lookups) and copies eight ints from it to +0x2B4..+0x2D0, so +0x2CC is a property of
  the playing trick animation: the trick kind is chosen by the animation graph before this, not by AirTrick2 code.
  0x1135970 (HeroTransitionManager slot 257) only builds launch speeds. M21lm diagnostic: one line per trick
  (\`WS_FACE_AIR_TRICK event=choice\`: +0x2CC, +0x354, stick world of the hero input update 0x113F553, view forward,
  face normal) to compare one key at two camera angles.
- M21lm runtime (logs 20261215-180350 09:05:58.533, 20261215-180738 09:13:15.576, 20261215-181354 09:19:59.091 UTC,
  VERIFIED-RUNTIME, keyboard): swing release + A + X gave the same trick (+0x2CC 0x7F589933, +0x354 56) on the street
  (view +z, stick world 0.914,0,-0.407) and twice after a face swing from the south wall with the camera turned about
  180 deg (view -0.917,0.36,-0.17 / 0.984,-0.03,-0.18; stick world -0.365,-0.931,0 / -0.092,0.061,-0.994). The trick
  kind followed the key, not the camera or the stick world direction (M21lf: D gave 0x1E03919C). In both face runs the
  trick started in world air (face_air=0: the face swing release fell with world down, reason
  world_down_window_acceleration), so the owner's case (trick in face-gravity air, pad) is not reproduced yet. Keyboard
  X with no swing gave no trick before; a pad run in face air is needed (log line \`event=choice\`).
- M21ln: the under-floor guard no longer ends WS like B within 1.5 s of a wall-cross glide_back (the case in log
  20261215-173204 08:38:00.286: our own glide put the hero under the band's top). It still lifts him onto the floor.
- M21lo (log 20261215-183108 09:36:49.208-.356 UTC): the vault rays saw a 0.53 m step 2.8 m ahead; 150 ms later the body
  ray crossed its chamfer 0.76 m and the wall-cross glide took the hero back, so no vault was asked. Within 0.6 s of a
  seen step a crossing under 1.2 m is now left to the vault (\`glide_skip_vault\`); later crossings glide as before.
  Same run: a step request at 09:37:29.599 (rise 0.50) was granted but did not start (pinned=0 at the check).
- Runtime M21lo (log 20261215-185459 10:01:03.004-03.854 UTC, VERIFIED-RUNTIME): on a west-facing wall (n 1,0,0) a 0.57 m
  step vault (over=2, 9.3 m/s) started in 108 ms and ended on the sloped top (dismount 0.38 s, 2.1 m). The harness entry on
  the south wall failed twice (game edge leap at entry, then under-floor cancel at 10:00:18.153 / transfer_no_wall at
  09:52:56): not caused by M21ln/lo (no glide or vault there), open.
- M21lp (same log 10:01:04.011-06.211): at the 43.5 deg edge between that wall and its sloped top the walk re-pin went
  slope -> wall -> slope -> wall every 0.7 s and the hero stood still. A walk re-pin back onto the face the last walk
  re-pin left (within 3 s) now needs the probe stable for 1 s instead of 0.15 s.
- Runtime M21lp (log 20261216-025524 18:14:14.865 / 18:14:58.584 UTC, VERIFIED-RUNTIME): step vaults (rise 0.40 / 0.47, over=2)
  started in 1 / 52 ms both ways on the south wall and landed; no WS cancel in the run. After the first the hero ran along
  the 20 deg band top into its end and the game's edge leap followed (spec B, kept).
- M21lq (log 20261215-185459 10:00:17.446-18.153 UTC): 0.24 s into a ground entry low over the south wall's sloped plinth
  (standoff 0.54, not pinned yet) the game's edge leap started with no press; the hero fell through the plinth top and the
  under-floor guard cancelled WS. The first 0.7 s of a ground/air entry now refuse an automatic jump / edge leap with no
  jump press, pinned or not (\`reason=entry_auto_jump\`).
- Runtime M21lq (log 20261216-032544, VERIFIED-RUNTIME): the south wall entry held (no entry leap); the A step vault
  (18:31:05.741, rise 0.39) started in 2 ms. The D step request (18:31:41.236, rise 0.35, 10 m/s, ahead 2.15) was granted
  and dropped by the game with no refusal logged; WS walked the hero onto the band slope instead.
- M21lr: a granted face vault that has not started after 150 ms is requested again while the step is still due ahead
  (was one request per 400 ms); the request log shows \`retry=\`.
- M21lr runtime (logs 20261216-034206, -034914): not exercised; the A step vaults started at once (18:47:54.341,
  18:55:17.858), the D legs ran onto the band slope lower (y 4.9-5.4) or through the busy facade with no step request.
- M21ls (logs 20261216-025524 18:14:16.121, 20261216-032544 18:31:06.9 UTC): after a step vault the hero walked onto the
  band top (0.4 m ledge, face transfer, not pinned yet) and at its end the game's edge leap threw him under the ledge above
  or 0.66 m off the wall. In the first 0.7 s after a face transfer an automatic jump/edge leap with no press is refused
  unless ground_h >= 1.5 m and LB is up (\`reason=transfer_auto_jump\`), as already for a pinned hold.
- Runtime M21ls (log 20261216-040654, VERIFIED-RUNTIME): M21lo glide_skip_vault ran (19:12:38.278) and the step request
  (19:12:38.355, rise 0.52, ahead 1.06) was granted, but the walk re-pin put the hero onto the step's sloped top 333 ms
  later and the vault never started. 1.6 s later, 12 ms into a re-pin back to the wall (no hold on), the game started that
  dropped request (0xB4536F0) and at once its edge leap.
- M21lt: the stale-mount refusal (M21lj) also covers a face transfer in progress and the 1 s after one; no walk re-pin
  while a MOD vault request waits to start (400 ms).
- Runtime M21lt (log 20261216-042439, VERIFIED-RUNTIME): step vaults started both ways (19:30:46.484 A in 13 ms,
  19:31:14.978 D in 89 ms, rise 0.42 / 0.44); no stale start. The edge leap at the band end still came (19:30:47.741,
  409 ms after the transfer onto the band slope) with no M21ls refusal logged.
- M21lu: the M21ls drop test uses the hero's height over the face the transfer left (0..1.5 m = low ledge end, refused
  whatever ground_h says); both outcomes are logged (\`WS_FACE_STATE_ALLOWED/REFUSED reason=transfer_auto_jump\`).
- Runtime M21lu (log 20261216-044106, VERIFIED-RUNTIME): both step vaults started (19:47:15.142 A in 13 ms, 19:47:35.508 D
  in 142 ms). The band-end edge leap still came (19:47:16.373) but on the same-face request path (pinned=0), which never
  ran the M21lq/M21ls/M21lu rules.
- M21lv: the same-face path runs faceAutoJumpRefuse while no hold is pinned (only the entry/transfer rules act there).
- Runtime M21lv (log 20261216-045912, VERIFIED-RUNTIME): the A step vault started in 14 ms (20:05:34.033); at the band
  end the game's edge leap was refused 6 times (20:05:35.272-.291, transfer_auto_jump, above_left_face 0.08-0.15 m), then
  the wall re-pin (standoff 0.45) glided the hero down in 200 ms, a 39 ms fall and a landing put him back on the wall run
  (20:05:36.478-.517). No under-floor cancel, no glide into the ledge above.
- Thin vault re-run on the east wall x -126.4 (log 20261216-050735): the D leg ran +z into the inner corner with a narrow
  board (n 0,0,-1, about 1.9 m wide, above the recessed entrance) and transferred onto it (20:14:42.899). At its side edge
  the game's jump was allowed (real drop, ground_h 23); the jump landed on the board's plane past its end and the
  fall_from_face_landing refusal held him in mid-air (fall/landing loop) until the contact-abort cancel 3.3 s later.
- M21lw: after a face landing, the fall goes through when the game sees nothing under the feet (ground_h >= 1.5 m, air
  flag 2), logged as \`WS_FACE_STATE_ALLOWED reason=landing_no_ground\`.
- Runtime M21lw (log 20261216-052620, east wall x -126.4, VERIFIED-RUNTIME): THIN VAULT (over=1) ran: request 20:33:18.759
  (10 m/s, rise 0.88, drop 0.19) was dropped, the M21lr retry at 18.908 (retry=1) started SprintMountToVault 14 ms later,
  4.66 m over the obstacle. M21lr retry VERIFIED.
- Same run, way back (D): the step was seen at 3.15 m (20:33:29.101), every later front hit was on its chamfered corner
  (not_front, in-face direction 57 deg off the run), so no request; blocked 1.6 s, then the automatic blocked wrap
  (vault sighting > 1.5 s old) took the obstacle's 1 m side face, the hero ran off it, jumped and was cancelled.
- M21lx: a vault sighting stays usable up to 700 ms (was 250) while the hero has closed in on its edge by 0.5 m.
- M21ly: no automatic (no-LB) blocked wrap onto a contact within 1.5 m of a vault-sized edge seen in the last 5 s
  (\`WS_FACE_BLOCKED_WRAP event=skipped reason=vault_obstacle\`); LB still wraps.
- Runtime M21lx/M21ly (log 20261216-054630, east wall, VERIFIED-RUNTIME): thin vaults (over=1, rise 0.91-1.07) ran both
  ways over two obstacles (z 98.8/97.2 and z 82.8): A 20:53:45.502 (59 ms), A 20:54:14.741 (53 ms), D 20:54:55.682
  (101 ms), D 20:54:57.827 (53 ms). A D leg started 2.5 m before the obstacle (5.6 m/s, no sprint, no game mount call)
  had no vault; M21ly kept the hero blocked there (\`skipped reason=vault_obstacle\`) instead of the wrap and cancel.
- Seen in the same run's entry (20:53:11.398): walking down the east wall at y 9.3 the hero crossed the floor of a ledge
  at y 9.25 (0.85 m out from the wall) and the under-floor guard ended WS like B. Open.
- M21lz (log 20261216-054630 20:57:53.717-.726 UTC): 9 ms after a slope-to-wall transfer the game's jump came on the
  entry request path (no hold yet) and ran 1 s of air. The entry callback now also runs faceAutoJumpRefuse while no hold
  is pinned.
- Seen (same log 21:01:08.7-12.3, open, Part E swing): an edge leap at a wall top with Shift still held turned into a face
  swing; after the swing jump an edge wrap was requested at speed 42 m/s, the top retry entered a roof with standoff
  -5.0 m and WS ended like B (transfer_no_wall); the hero landed on the street.
- Air trick (item 10 / option A) static+runtime (log 20261216-062810 21:35:02.949 UTC, east wall n -1,0,0, face jump with W
  held, face_air=1): the stick-to-world call of AirTrick2 (ret 0x12EE031) and 8 other callers turned W (screen up) into
  0.000,1.000,0.006 (world up = up along the wall, in the face plane); only ret 0x113F6A7 and 0xF5FAC3 gave 1,0,0 (into the
  wall). So in face air the stick is already camera-relative in the face frame. A keyboard face jump peaks at 1.8 m and no
  trick fires in it; edge leaps at the wall top/side ended released (world air) or in a swing (Shift). The camera-angle
  case still needs a longer face air or the owner's pad log (event=choice).
- M21ly-r1 reverted (log 20261216-070005 22:07:40.899): the stored sighting's drop changes between sightings, and the board
  is itself a small face (about 1 m) whose wrap ended in a cancel before; staying blocked there, as on the ground at low
  speed, is kept. A low-speed approach (< 5 m/s) to a vault obstacle gives no game mount call and no vault.
- M21ma (logs 20261216-054706 21:01:10.651-12.265 and 20261216-062810 21:35:56.210-57.266 UTC): a face swing that moved the
  hero along the wall plane (27 m / 10 m) ended in the swing jump; the walk-off armed the edge wrap with the swing travel as
  walk (42 / 8.3 m/s), it fired where the falling hero crossed the plane with no wall (world-up no top, back to face, then
  transfer_no_wall) and WS ended like B. No edge wrap is armed from a swing / swing-jump release
  (\`WS_FACE_EDGE_WRAP event=arm_skipped reason=swing_release\`); a walk speed over 20 m/s is no walk.
- Not a pass-through (log 20261216-054706 20:53:11.398): walking down the east wall bevel at y 9.3 the hero reached the
  ledge top below (floor n 0,1,0); the under-floor guard lifted him onto it and WS ended like B, standing on the floor.
- Runtime M21ma (log 20261216-073007 22:37:57.020, VERIFIED-RUNTIME): face jump + face swing + release: arm_skipped
  reason=swing_release, the face fall landed back on the wall 0.7 s later (contact), no cancel.
- M21mb (same log 22:37:03.322-11.5 UTC): a ground entry out of the game's wall crawl above the east wall ledge held the
  hero 0.764 m off the wall (flag 2, game ground 0.764 = plane_d); the entry's fall-ignore and the land check pinned him
  there and he hovered 0.76-0.82 m off the wall for 8 s (then walked down into the ledge top: under-floor cancel). With no
  transfer, an airborne hero whose game ground matches the plane distance (0.15-1.5 m) glides onto the plane
  (\`WS_GROUND_ENTRY event=air_entry_glide\`).
- Runtime M21mb (log 20261216-074823 22:54:31.432, VERIFIED-RUNTIME): street entry from the air 0.393 m off the east wall:
  air_entry_glide 225 ms, landing pinned on the wall at 22:54:31.702, no cancel; the thin vault A after it still ran
  (22:55:06.621, 73 ms). The wall-crawl ledge entry itself did not recur in this run.
- M21mc (log 20261216-050735 20:14:48.267-.431 UTC): after a cancel like B, while the hold was still restoring (face
  gravity off), the land hand-off kept turning the falling hero's fall into a landing (swaps every 16 ms for 0.16 s in
  mid-air). The hand-off now needs the face gravity on.
- Open (log 20261216-081230 23:29:43-23:33:20 UTC, VERIFIED-RUNTIME): east wall cornice at y 7.8-8.5, z ~94 (vault sighting
  height 0.95, edge -127.37,8.53). From standstill under it (sprint from rest: speed 4.96, no vault) the hero stays blocked;
  once the sighting is > 5 s old (vaultObstacleNear) the automatic blocked wrap takes the 51.8 deg chamfer under the cornice
  (n -0.619,-0.786,0). On it W gives sprint 0xB4519A0 but no travel: the hero moves 0.06 m out and back along the chamfer
  normal every ~0.5 s for 6 s; A/S/D move (A along z, D back onto the wall, S down the wall). Cause not found yet
  (HYPOTHESIS: the game steps up against the cornice face at the chamfer's top and the hold plane pulls him back).
- Air trick in face air (same log 23:20:32, 23:34:28): sprinting up the east wall to its top gives the game's edge leap
  0xB44F4C0 -> fall -> swing 0xB454950 within 70-85 ms, also with LShift released 2.3 s before (req=1 in the swing check;
  kbseq sends no repeats). No AirTrick2 in face air yet; the swing source at the wall top is unknown.
- M21md: the M21ly vault-obstacle rule (no automatic blocked wrap at a vault-sized obstacle within 1.5 m of its edge) now
  keeps a sighting for 60 s instead of 5 s, so a hero blocked under the cornice stays blocked (jump or LB to go on).
- Runtime (log 20261216-084509 23:51:41.221, VERIFIED-RUNTIME): east wall z 101.6 cornice (rise 0.97) step vault over=2 at
  4.57 m/s started (0xB4536F0) and the hero sprinted on up the wall.
- M21me (same log 23:51:43.300-44.283 UTC): at y 23.3 the band's top had its face 4.1 m deeper behind (vault sighting drop
  4.10); the game's edge leap ran, its fall 0xB44E0B0 followed, and the auto edge wrap (armed from the carry) fired 0.42 s
  after the leap, just past the M21ko-r4 0.4 s, onto a guessed world-up top: no top (h 19.99), back to the wall, no wall,
  cancel like B, a 22 m fall. The fall right after a traversal state now counts as part of it: no auto wrap until the game
  leaves that fall (LB still wraps).
- Open (log 20261216-093419 00:42:09.904-12.268 UTC, VERIFIED-RUNTIME): running (not sprinting, 8 m/s) up the east wall into
  the band at y 22-23 (sighting height 1.43): the game's ledge climb-up 0xB440FA0, 15 ms later its edge leap (face fall
  0.26 s, contact 0.76 m past the plane), then 0xB440FA0 again: 1.24 m of travel, then no motion for 1.9 s with W held ->
  WS_FACE_STUCK_STATE cancel like B; the game then perched 0xB440A50. Ledge climb-up on a face does not finish (parity item).
- Not a bug (owner rule M21kj): a face swing released above the wall top (log 20261216-091107 00:24:35.981) flew on with the
  face gravity 144 m over the roofs for 5.7 s and landed on another building's face.
- Runtime M21md (log 20261216-094522 00:52:52-58 UTC, VERIFIED-RUNTIME): blocked under the cornice, `skipped
  reason=vault_obstacle` every second; but 99 s after the sighting (00:54:29.672) the 60 s had run out and the wrap took the
  chamfer. M21md-r1: while the blocked contact stays within 1.5 m of the sighted edge, the sighting is kept alive;
  M21md-r2: idle time has no contact, so the limit is 10 min (the edge distance identifies the obstacle).
- Runtime M21md-r2 (log 20261216-101430 01:23:13-37 UTC, VERIFIED-RUNTIME): blocked under the cornice, 75 s idle, then W:
  `skipped reason=vault_obstacle`, no wrap; Space+W then jumped over it (y 7.65 -> 13.5) onto the face above.
- M21mf (logs 20261216-093419 00:42:09.904-12.268 and 20261216-101430 01:23:56.837-01:24:04.159 UTC): 0xB440FA0 is the game's
  ledge hang/shimmy, not a climb-up: once stuck 1.9 s (stuck cancel), once 7.3 s sideways along the band (z 93 -> 57) into
  its perch 0xB440A50 (cancel like B). On a non-world-up face, pinned in loco/landing, it is now refused
  (`WS_FACE_STATE_REFUSED rva=0xb440fa0 reason=ledge_hang_on_face`): the hero stays blocked at the band as at a ground step.
- M21mb-r1 (log 20261216-103511 01:42:26.902-41.3 UTC, VERIFIED-RUNTIME regression): an air entry from the game's wall crawl
  0xB455650 at the recessed board (x -127.2, z 112.9, y 15.1) glided onto the plane (WALL_LANDED), but the game never left
  0xB455650: W moved nothing, stuck cancel after 9 s, automatic re-entry, stuck again every ~3.5 s (a loop). The glide now
  runs only in the game's fall / jump / swing jump (0xB44E0B0, 0xB44F0A0, 0xB45D6B0). Still open: an entry in 0xB455650
  0.4-0.8 m off the face (the M21mb case at 22:37:03, which went on to hover) has no fix yet.
- M21mg (log 20261216-105252 01:59:36.562-46.331 UTC, VERIFIED-RUNTIME): idle on the crease between a wall (n 0,0,-1) and a
  15 deg overhang (n 0,-0.266,-0.964) at -123.70,24.88,105.03 the walk re-pin went back and forth at the same point every
  1.57 s (landing re-pin, then 4 walk re-pins); with W the (0,0,-1) side then had no wall under the feet (h 33.65,
  walk-off face fall 11.8 m), a 24 deg slope, a wall, no wall, cancel like B. The M21lp back re-pin (to the face just left
  within 3 s) now also needs the hero 0.5 m away from where he left it.
- Runtime (log 20261216-111005 02:16:23-02:17:25.971 UTC, VERIFIED-RUNTIME, M21mg build): blocked under the cornice, Space+W
  over it (walk re-pins chamfer -> wall, no ping-pong), then W up to the band: wrap onto its world-up top (02:17:24.769), the
  hold ended there, and the run went on into the setback wall (new entry at 02:17:25.971). No 0xB440FA0 this time.
- Air trick attempt (log 20261216-111005 02:18:02.105-06.468 UTC): sprint up the setback wall, edge leap, swing 3.7 s up the
  face (40.7 m), released at y 80: landed on the same face 0.21 s later; X+A came after the landing. Face-air trick still
  unreproduced with the keyboard (no long face air without a swing taking over).
- M21mh (logs 20261216-103511 01:42:26.6-41.3 and 20261216-070930 22:18:04.25-08.5 UTC, VERIFIED-RUNTIME): 0xB455650 is
  HeroStateWallRunRangedEntry (VERIFIED-STATIC name list above). A WR request from it became a ground entry; the game never
  left that state (its way out is the WR, then refused as the same face): stuck cancel after 2-9 s, re-entry, again (9 times
  at the board, also before M21mb). From 0xB455650 the game's WR is now kept (`WS_GROUND_ENTRY event=refused
  reason=ranged_entry`), like the M21ej hang state.
- Air trick runtime (log 20261216-111005, VERIFIED-RUNTIME, keyboard): correction to M21lm: the 180738 trick was in
  face-gravity air (gf=1, gravity up 0,0,1, plane_d 0.48; the release label `world_down_window_acceleration` is the face fall
  start, not world air). New: 03:05:43.124 a trick in a face jump (face_air=1, gf=1, n -0.866,0,-0.5) with A gave 0x7F589933,
  as on the street with A (M21lf); 03:06:14.784 a trick in a face fall (gf=1, n 0,0,-1) with D also gave 0x7F589933 (street D:
  0x1E03919C). So in face-gravity air the stick does not pick the trick as on the ground (owner item 10).
- Air trick static (VERIFIED-STATIC): the hero input update calls stick-to-world 0x1450440 twice. Call 1 (ret 0x113F553) stores
  the move direction at input+0x76C and copies it to +0x760 and +0x778; call 2 (ret 0x113F6A7, r8 = r9 = 0, only when a value
  at rsp+0x7C is under a constant) overwrites +0x778. In face air call 1 gives a direction in the face plane (A: 0.184,-0.930,
  -0.318) and call 2 a world-horizontal one (A: 0.500,0,-0.866). M21mi diagnostic: the choice line also logs call 2's output
  (`sw2`) and the raw stick, to see which one the trick follows.
- M21mi runtime (log 20261216-121708 03:28-03:32 UTC, VERIFIED-RUNTIME, keyboard; harness scratchpad runtrick.sh: Shift+D
  sideways run on the face, Space, X + key 250 ms later): face-air tricks (face_air=1 or face fall, gf=1) with A and D all gave
  0x7F589933 (5 of 5 since 03:05); neutral stick gave 0xAA91C7F9. Street (gf=0) by hero-relative stick (sw vs hero Forward/Up
  from the log): forward -> 0xAA91C7F9, back -> 0x2978633B, one side -> 0x7F589933, other side (D, M21lf) -> 0x1E03919C. So in
  face gravity the choice is broken for every non-zero stick, not mapped wrong; changing the stick alone cannot fix it.
- Static (VERIFIED-STATIC): anim tag 59 = kAirTrickDirection (tag name list .data 0xA0A3CE0; enum None/Up/Down/Left/Right). Only
  six code sites set it, all with constants (vtable +0x50 / +0x58 of the anim controller at state +0x128 -> +0x60, value 2):
  0x11A9631, 0x11A9C72, 0x11C7AF5, 0x11C7BF6, 0x131D90E, 0x131D9E7. The hero input update 0x113F440 handles the trick button
  (hash 0xF73D4998) and refers to AirTrick2 at 0x11400B3 but picks no direction there. M21mj diagnostic: the controller's
  slots +0x50/+0x58 are swapped at the first AirTrick2 tick and every change of a tag value on the hero controller in the air
  is logged (`WS_FACE_AIR_TRICK event=tag_set|tag_clr`), to compare the tags at a street trick and a face trick.
- M21mj runtime (log of 2026-12-16 03:49-04:02 UTC, VERIFIED-RUNTIME): the tag hook works (controller vtable 0x5424F58,
  slots 0x33D86D0 / 0x33D8890). Tags 1, 3, 22, 28, 31, 43 change around swings and falls, but no tag changed at a trick
  start (04:01:44.801 AirTrick2, A, world air, 0x7F589933). So the trick choice is not made through this controller's tags
  (tag 59 kAirTrickDirection is only set to a constant elsewhere). Next for item 10: find the graph input the trick node
  reads (state +0x128 -> +0x50 graph controller, see M21lm static), or the code that builds it from input +0x760/+0x778.
- Mount request acceptance (VERIFIED-STATIC, slot 96 0x1115320): refused at once when the target's +0x44 is 0, the input
  flag byte +0x802 has no 0x40 and the 5th argument is 0 (WS passes 0,0,0); with no actor it also refuses a target more
  than 2.25 m above the hero in world Y (0x5332B18), and takes SprintMountToVault only under 1.1 m (0x53119BC, M21kx).
  Runtime fits bit 0x40 = sprint held (HYPOTHESIS): every face request with W only was refused (ret=0, e.g. log
  20261216-111005 02:17:12.137-.441 UTC, 3.6 -> 0 m/s), with Shift held requests were granted even at 0.0-0.3 m/s (log
  20261216-054706 20:56:42.394/.554). So no face vault without sprint is the game's own rule (as on the street).
- Granted but not started (logs 050735 20:14:02, 070043 22:06:51, 082138 23:27:52, 054706 20:56:42 UTC, VERIFIED-RUNTIME):
  all at the east wall cornice z ~94 (rise 0.97, drop -0.81): granted at 9.6-9.8 m/s 2.1 m ahead, then the hero stops 1.0 m
  before the edge (3.8 -> 0.06 m/s in 0.3 s) and the vault never starts. The same step at z 101.6 starts (log 084509).
  HYPOTHESIS: the 52 deg chamfer under that cornice stops the hero before the game's start distance. Open, low priority.
- Air trick rule (VERIFIED-RUNTIME fit of 13 tricks, logs 20261215-180350/-180738/-181354/-213342, 20261216-114723/-121708 and
  the 03:49-04:02 log): the game picks the trick by the hero input direction of call 1 (ret 0x113F553, `sw`) in the camera's
  world-horizontal frame (forward = view with y dropped, right = forward x world up): forward 0xAA91C7F9, back 0x2978633B,
  -right 0x7F589933, +right 0x1E03919C (street 12:38:45/12:40:18 forward/back, 09:05:58 and 04:01:44 -right). In face-gravity
  air `sw` lies in the wall plane (camera-relative, mostly world-vertical): its dot with the camera forward was 0.00 in all
  six face tricks and its right part small and negative, so every stick gave 0x7F589933. `sw2` (call 2) does not fit
  (03:30:52 and 03:31:59 would be back). The chooser code itself is not located (HYPOTHESIS that it reads input +0x760/+0x76C).
- M21mk (owner item 10, option A "screen up = up"): in face-gravity air (face jump or face fall), from a trick press (pad X
  via WGI, keyboard X via GetAsyncKeyState) until 600 ms after it, call 1's output is rebuilt from the stick in that camera
  frame (y 0, same length), so a key or stick direction picks the same trick as on the ground at any camera angle. Log
  `WS_FACE_AIR_TRICK event=remap` once per press.
- M21mk runtime (log 20261216-131728 04:24:14-04:26:35 UTC, VERIFIED-RUNTIME, keyboard, all gf=1 face gravity): W ->
  0xAA91C7F9 (view 0.17,0.99,0 = camera pitched up the wall), S -> 0x2978633B twice, A -> 0x7F589933 twice, D -> 0x1E03919C
  (view -0.98..-0.99,-0.01..-0.09,0.10..0.20). Each key now gives its own ground trick in face-gravity air (before: every key
  0x7F589933). `event=remap` logged once per press. Not checked: pad (owner), more camera angles per key.
- Owner decision needed (same log 04:25:45.639-04:26:47 UTC): a sideways face jump off a wall (n 0,0,-1) past the building
  corner, then a face fall along +z at y 10.9 over the street: z 133 -> 1858 m in ~60 s (out of the map), never landing.
  By owner rule M21kj (keep face gravity until another face or B, however far) this is intended; M21gx (3 s without game
  ground) cannot fire because the street is 10 m below. Left unchanged; to ask the owner whether a limit is wanted.
- M21ml (log 20261216-054706 20:53:11.108-.666 UTC, VERIFIED-RUNTIME bug; the same ledge top y 9.25 also at 20261216
  00:33:05 and 04:01:32): standing pinned on the east wall (up -1,0,0) the hero walked down into a ledge that stands 0.85 m
  out (0.6 m below the feet); the under-floor guard found the feet 0.18 m under its top and ended WS like B. 11 of the 15
  under-floor lifts in the c48 logs since 12-14 were such pinned walks (walkoff=0 face_air=0). On the face that top is a
  wall in the way. A pinned walk (no face air, no walk-off fall) now stops on it: the glide puts the feet 0.35 m above it
  and WS stays on (`WS_FACE_UNDER_FLOOR event=lift walk=1`); a step seen by the vault rays within 0.6 s and under 1.2 m
  deep is left to the vault (`event=skip_vault`). Face air and walk-off falls keep the old lift + cancel like B.
- Runtime M21ml (log 20261216-135534, east wall x -127.2, keyboard, VERIFIED-RUNTIME): two pinned-walk floor crossings on the
  wall's sloped trim (05:08:38.442 y 16.7 n 0.29,0.85,-0.44 depth 0.23; 05:09:28.903 y 12.5 n 0.39,0.77,-0.51 depth 0.15)
  logged `lift walk=1`; WS stayed on and the walk went on (vault request 1.5 s later). Before M21ml both ended WS like B.
  The y 9.25 ledge itself was not walked into this run (the camera made W/S run along z). A walk vault (4 m/s, no sprint)
  was asked three times and refused by the game (no sprint, the M21mi mount rule).
- M21mm (log 20261216-121708 03:28:26.066-.334 UTC, VERIFIED-RUNTIME bug): running up the east wall the wall-cross guard glided
  the hero 1 m back from a sill 29 ms before a face jump took off; the 0.25 s glide wrote the position over the jump arc, so
  the jump stayed on the wall (plane_d 0.04 at 0.25 s; the next jump reached 1.57 m). This was the "jump hugs the wall" case
  of the keyboard trick tests. A wall-cross or pinned-walk glide now ends when the face air starts
  (`WS_FACE_WALL_CROSS event=glide_end reason=face_air`); other restore glides are unchanged.
- M21mm runtime (log 20261216-143352, east wall, keyboard): up-runs with jumps after 0.15-0.75 s of run; no wall-cross glide
  came within the 30 ms before a takeoff (glides came after landings), so `glide_end` was not exercised. NOT VERIFIED.
- transfer_no_wall survey (c48 logs 12-14..12-16): 94 `cancel_like_b` ends. At the hold start the hero was on the new plane
  (|plane_d| < 0.2) in 32 cases (real geometry gaps, e.g. 20261216-124827 04:00:01: a corner wrap at y 1.4 onto a recessed
  entrance, ground 2.5-7.5 m), > 0.6 m off it in 23 cases (the hero left the face during the blend).
- M21mn (logs 20261216-105252 01:59:46.076-.331, 20261216-135534 05:05:32.040-.579 UTC, VERIFIED-RUNTIME): a ledge wrap off a
  sloped face (cornice top n 0,0.41,-0.91 / slope underside 0,-0.39,0.92) onto the side wall had no pivot (the side pivot needed
  a vertical old face, the level pivot |n.y| > 0.95); the hero fell 0.82-0.88 m off the side wall in the 250 ms blend, no ground,
  cancel like B. The side pivot now also runs from a slope (|n.y| < 0.95) onto a vertical face (|d.y| < 0.3).
- Runtime M21mn (log 20261216-145423 11:25-11:27 UTC, keyboard): the route ended on the north part of the east wall at y 3-8, no
  ledge wrap off a slope came up (NOT VERIFIED). Same run, M21ml again (VERIFIED-RUNTIME): walking down the wall foot into the
  plinth top (y 3.5, n 0,1,0) gave two `lift walk=1` 0.5 s apart, then the automatic blocked wrap (world_up, 203 ms blocked)
  put the hero on the street; no cancel like B.
- Harness note: kbseq.ps1 aborts keys unless the game is the foreground window (`fg.log`); a route started from the wrong cwd
  (kit path missing) sent no Enter and left the save menu; the next run's W moved the selection to manual 3 (no save changed).
- M21mo (logs 20261215-195400 10:57:30.799-31.379, 20261215-184726 09:53:38.570, 20261216-062810 21:40:51.201 UTC,
  VERIFIED-RUNTIME): of the transfer_no_wall ends with the hero > 0.6 m off the new plane, the pivot cases (plane_d -0.63..-1.11)
  were top wraps with no roof: `world_up_no_top action=back_to_face` started the way back, but the top pivot went on and ended
  0.4 m over the edge and 0.5 m behind the old face, so the hold on the old face began behind its plane, no ground, cancel like B.
  The way back now ends the pivot (`pivot_end reason=no_top_back`) and glides the hero in 0.25 s to 0.1 m off the old face,
  0.3 m below the edge (`event=no_top_glide`). tools/test_face_wr_start.py pin: three pivot ends.
- Runtime M21mo (log 20261216-203959, south wall x -151..-163, keyboard): no top wrap without a roof came up (NOT VERIFIED).
  Same run (VERIFIED-RUNTIME, by owner rules): walking up the south wall onto the sloped canopy undersides (n 0,-0.39,0.92 ->
  0,-0.76,0.65 -> 0,-0.46,0.89) and an automatic blocked wrap onto a flat underside (n 0,-1,0, y 9.0), the 9.7 m/s run reached
  its end and the game's edge leap was allowed (spec B); with nothing above, the face fall went up for 40 s to y 750 (M21kj:
  keep the face gravity until another face or B); B (Alt) ended it. Owner question kept: limit for a fall into the open sky?
- Fall start lag (owner item 7) in the 12-16 logs: 9 pinned game falls, release after 0.01-1.06 s (median 0.18), 3 over
  0.5 s: 20261216-061823 21:24:34.687 (0.87 s), -105252 01:59:43.555 (0.98 s), -203959 11:43:38.946 (1.06 s).
- M21mp: the M21kn no-ground mark needed ground_h 9999999; the first two had the ground 21 m / 36 m away (flag 2). Now any
  ground >= 1.5 m with flag 2 marks it (a fall with ground near clears the mark), and the mark is used while the game stays in
  that fall (1.5 s, was 250 ms) so a fall inside the 0.5 s fall-ignore of a new hold starts when the window ends. The third
  (after a face jump that landed with no wall, mark set at 11:43:38.946) did not release and the reason is not in the log:
  new `WS_FACE_FALL event=release_held` lists the conditions once per mark after 300 ms.
- Runtime M21mp (log 20261216-205436, east wall walk-off, keyboard): a pinned fall from idle with no ground released at
  203 ms (`release_now since_ms=203`), VERIFIED-RUNTIME; no far-ground or late case came up (release_held not seen).
- M21mq (same log 11:59:19.955-31.083, VERIFIED-RUNTIME): Shift+D, Space, X on the wall went run -> 0xB453400 -> edge leap
  0xB44F4C0. The MOD's face fall released at 21.591 and landed (game_fall_ended) at 21.803, but the game stayed in
  0xB44F4C0 falling at -55 m/s (ground 0.14 m) and the hero stood still 9.3 s until the stuck-state cancel like B. The landing
  hand-off had no air start (only 0xB44F0A0 set it) and did not cover 0xB44F4C0, and game_fall_ended set no face landing
  time. Now the edge leap entry while pinned starts the air time, the hand-off covers 0xB44F4C0 and game_fall_ended sets
  the landing time. NOT yet exercised.
- M21mr (logs 20261216-211459 12:18:10.606-12.097, 20261210-123258 03:35:50-03:36:39, 20261209-044744 20:02:28-48 UTC,
  VERIFIED-RUNTIME): 0xB450DC0 is the game's take-off (on the street ~0.22 s, then its leap 0xB44F4C0 or jump 0xB44F0A0).
  Held on a face (a) from the run at a low obstacle the leap was refused as an auto jump and the hero stood still until the
  stuck-state cancel like B; (b) from the landing 0xB44FD00 with no press (the repeated auto jump of M21bx) the jump was
  refused for 0.2-48 s with the hero frozen. Now (a) the take-off's leap passes (`WS_FACE_PARKOUR event=takeoff_leap_allowed`)
  and (b) the take-off is refused from the landing without a jump press (`reason=landing_auto_takeoff`). NOT yet exercised.
- Open (log 20261216-211459 12:19:56.902-58.270): a jump 0.08 s after a ground-entry transfer onto a wall near an outer
  corner started before the hold was pinned (face_state=other, no face jump); an air trick followed, the face fall released
  and the edge wrap found no wall (transfer_no_wall -> half retry -> cancel like B). Of 13 such early jumps in the c48 logs
  all ended in a face transfer within 3 s; only this one lost WS. Not changed.
- Runtime M21mq/M21mr (log 20261217-021903, east/south wall, keyboard, 3 rounds of runs, jump+trick and swings): no
  stuck-state cancel and no frozen edge leap (VERIFIED-RUNTIME for this run); the take-off case did not come up
  (takeoff_leap_allowed / landing_auto_takeoff not logged), so M21mr itself is NOT exercised.
- M21ms (same log 17:23:21.969-24.516 UTC, VERIFIED-RUNTIME): after a walk re-pin onto the post chamfer (n 0,-0.37,-0.93) the
  game fell with its ground 0.86-1.19 m away (flag 2); M21mp's 1.5 m mark missed it, the hero stood still 2.5 s and the
  stuck-fall cancel ended WS like B. The no-ground mark now starts at 0.75 m (the ground-near limit of the ledge rule and
  the stuck fall). The only stuck-fall cancel in the c48 logs since M21mp. NOT yet exercised.
- Runtime M21mr (log 20261217-023647 17:40:02.120-04.422 UTC, VERIFIED-RUNTIME): Shift+A at the foot of the east wall
  (-127.5,1.4,109.2) went run -> take-off 0xB450DC0 -> `takeoff_leap_allowed` after 219 ms -> edge leap 0xB44F4C0: the hero
  leapt 3 m along the wall, the face fall released, a swing followed and the contact landing put him back on the wall; WS
  kept, no stuck state. (b) landing take-off did not come up. M21ms: no pinned fall with a 0.75-1.5 m drop came up.
- Open (same log 17:43:51.742-52.664): a swing off the east wall carried the hero 5 m from it; at street height a contact
  landing (0.225 s after the release, 1.33 m off the plane) pinned him on a thin object; the game fell at once, the ledge
  wrap pivoted to its side (n 0,0,-1), no wall, half retry no wall, cancel like B. Not changed (thin-object landing).
- M21mt (log 20261217-023647 17:45:20.259-17:48:39 UTC, VERIFIED-RUNTIME): Shift+S into a low wall went SprintMount 0xB453400
  -> hang 0xB4662B0 (ground entry refused, hang_state) -> vanilla WR 0xB467FD0 -> 0xB4666B0 after 0.12 s. 0xB4666B0 (to_vt
  0x1414DC0) is new in the logs; its code sits beside HeroStateWallRunAnimToVaultable / HeroStateWallRunScaledAnimToPoint
  (VERIFIED-STATIC neighbourhood, exact class UNKNOWN): a WR ending in the game's own move to a point. The old-path hold
  started in it and the hero stood at y 13.95; the stuck-state cancel ended WS and a ground entry restarted it in the same
  state at once: 19 cancels in 3 min, no movement. Now WR -> 0xB4666B0 is latched like the climb over the top (M21er: the
  old-path WS ends with world gravity) and no ground entry starts in 0xB4666B0 (as 0xB4662B0). NOT yet exercised.
- Runtime M21mt (log 20261217-030347 18:08:21.927-25.2 UTC, VERIFIED-RUNTIME): the same chain (hang refused, WR, 0xB4666B0
  after 0.12 s) recurred; the old-path WS ended `wr_top_vault` (held 0 ms), the game went on 0xB4666B0 -> WR -> 0xB465AB0 ->
  0xB463C10 and the hero climbed to y 11.27 under world gravity; no stuck cancel in the whole 4-round run (was 19 in 3 min).
- M21mu (log 20261216-211459 12:33:07.657-.914 and 12:19:56.563-58.270 UTC, VERIFIED-RUNTIME): a jump pressed 51-80 ms into a
  face transfer (walk re-pin / blocked wrap) started before the hold (face_state=other); at the 250 ms wall check the game's
  ground was 1.91 m away (the jump height over the new face, flag 2) and the transfer ended like B (`transfer_no_wall`). Of
  the 5 no-wall cancels since 12-16 20:00 local, 2 are this. Now a jump/trick state (0xB44F0A0/0xB44C120) from a press in
  the last 0.6 s with the wall within 6 m counts as wall seen (`transfer_jumped_off`); the hold starts and the face gravity
  brings the hero back. NOT yet exercised; the hold's handling of that in-flight jump is unverified.
- Runtime (log 20261217-033029, 4 rounds): M21mo exercised once (18:33:59.004 `pivot_end reason=no_top_back`, `no_top_glide`;
  the next face transfer kept WS). M21mu not triggered. 3 WS losses: (1) 18:34:09.505-10.924 jump 74 ms after a hold start
  (not yet pinned) -> M21mw; (2) 18:36:13 idle walk-off pivot over a bottom edge, wall 1.52/1.85 m away (> 1.5 m wall
  limit), half retry, cancel (open, geometry); (3) 18:37:07.455-09.700 -> M21mv.
- M21mv: a face jump landed past the wall end (no wall, M21fi); the game was already in its fall when the hold pinned the
  hero, so the M21kn mark (only at the change into the fall while pinned) never came; he stood 2.2 s (ground 7.24 m) until
  the stuck-fall cancel like B. A pinned still fall (< 0.5 m/s, flag 2, ground > 0.75 m) for 0.3 s now sets the mark
  (`still_fall_mark`) and the face fall starts. `release_held` no longer logs during an active walk-off.
- M21mw: the change into the game's jump was read only on its first tick; 74 ms after a hold start the hero was not yet
  pinned, so no face jump started and he flew 12 m on the game's jump (then trick, walk-armed wrap, no wall, cancel). The
  change now stays pending for 400 ms while the game is in the jump and starts the face jump once pinned
  (`WS_FACE_JUMP_START event=pending_jump`). NOT yet exercised (both).
- M21mv-r1 (log 20261217-035418, REGRESSION, VERIFIED-RUNTIME): the M21mv block was inserted between the `stillSince`
  if/else-if branches, so the stuck-fall cancel became the else of the new mark check and fired whenever no still fall was
  timed (19 false `stuck_fall action=cancel_like_b ground_h=-1 speed=99`, 6 WS losses). The block now follows the chain;
  tools/test_face_wr_start.py pins the chain. Same run: M21mw `pending_jump age_ms=110` fired once.
- Runtime M21mv-r1 (log 20261217-041238, 4 rounds, VERIFIED-RUNTIME): no false stuck-fall cancel. M21mr take-off leap
  passed again (19:17:13.381, WS kept). M21mw `pending_jump age_ms=235` fired once, but for a jump that began 19 ms into a
  walk-off (19:17:49.304): it started a second face jump at the contact landing -> M21mw-r1: only a jump that begins on the
  face (no walk-off, no face air) waits. WS losses: (1) 19:17:04.779-08.612 contact/release loop on an edge the game sees
  as no ground (8 swaps in 0.48 s, hang cancel like B; thin-object family, open); (2) 19:17:21.523-22.066 a face jump into
  a floor overhead, under-floor cancel like B (world gravity on a floor; acceptable); (3) 19:19:52.243-53.411 -> M21mx.
- M21mx: after a 64 m face fall the contact landing settled 0.2 m on an unsteady spot with the stick neutral; the 6-tick
  position travel armed the edge wrap (`source=ring`, 1.7 m/s, walk 67 s old), it fired to a side face with no wall and
  WS ended like B. The position travel now arms only while the stick is pushed (M21fq, its origin, walked with W).
  NOT yet exercised.
- Runtime M21mx (log 20261217-043103, 4 rounds, VERIFIED-RUNTIME): 19 face transfers, 2 WS losses (was 3-6). M21mu
  `transfer_jumped_off` fired (19:39:08.478, ground 3.41 m), M21mw `pending_jump` 4 times (156-312 ms). Losses:
  (1) 19:38:13.788-15.331 -> M21my; (2) 19:39:08.226-10.346 -> M21mw-r2 (after the second jump a world-up re-pin found no
  top, went back to the slope 1.1 m off its plane, no wall, cancel; follows from the double jump).
- M21my: a face-swing jump went into the game's fall 0.59 s later; that second walk-off armed the edge wrap with the
  swing's release speed recorded as "walk" (18.3 m/s), the wrap and a half retry found no wall and WS ended like B. A
  walk-off within 1.5 s of a face-swing end now counts as the swing release (no arm, M21ma), and the walk model no longer
  records in the swing states 0xB454950/0xB45D6B0.
- M21mw-r2: a jump off a face top 252 ms before an M21mu transfer onto a slope stayed pending and started a second face jump
  from the slope. A pending jump that began before the current hold (every GRAVITY_TEST start) is dropped.
  NOT yet exercised (both).
- Runtime M21my (log 20261217-045314, 4 rounds, other area, VERIFIED-RUNTIME): 9 face transfers, 1 WS loss, M21mw
  pending_jump once. Loss -> M21mz.
- M21mz: a face jump at a wall foot (stick down) went under the street; the under-floor glide (M21kr) put the hero back on
  it, but its writes ended at 0.25 s while the face air still pushed down: a second crossing started a new glide, the B
  cancel stopped the stores halfway (feet 0.16 m under the street) and the game's fall took him through the world (y -29,
  then the game's teleport). A glide that precedes an under-floor cancel now keeps writing its end point (feet 0.03 m on
  the floor) until the stores stop; the cancel fires at 270 ms (was up to 600). NOT yet exercised.
- Runtime M21mz (log 20261217-051340, 4 rounds, VERIFIED-RUNTIME): M21mz held: an under-floor cancel after a face jump
  down a wall into a sloped roof (20:19:07.688-08.093) left the hero 0.8 m above it, the game landed (JumpLand), no fall
  through. M21my `arm_skipped reason=swing_release state=0xb44e0b0` fired (20:20:46.244). Under-floor cancels after a face
  jump that goes into the floor below stay as designed (M21kr). Loss 20:17:29.804-34.953 -> M21na.
- M21na: after a 42 m face fall the hero landed on a thin object (game push 0.43-0.67 m) whose top the game's ground probe
  along the face gravity misses (ground 6.3 m, flag 2): 20+ pinned/fall/contact cycles in 5 s (visible jitter) until the
  stuck cancel like B. A second face-fall landing within 1.5 s and 0.5 m of the last one, with game air and its ground
  1.5-500 m away, is now a graze (as M21hb-r1): the face fall goes on past the object (`thin_contact_pass`). No ground at
  all (9999999) keeps the hang cancel. NOT yet exercised.
- Runtime M21na (log 20261217-053430, 4+5 rounds, VERIFIED-RUNTIME): 21 face transfers, 5 WS ends; M21na not exercised.
  Three ends are the designed M21kr under-floor end after a face jump with the stick toward a floor right below the hero
  (20:38:08.712, 20:42:26.023, 20:49:12.882); the M21mz hold left him on the floor each time. 1 -> M21nb.
- M21nb: a face fall along +z slid along a side face (n 0.937,0,-0.349, 69 deg off) into the inside corner with it; at the
  landing the probe saw that face 8 of 9, but the landing settle moved the hero and the probe turned mixed (3 of 9) before
  its 150 ms stability, so no transfer: 95 JumpLandIdle/Fall swaps in 5.5 s (ground 0, flag 1), then the hang cancel like
  B (inside-corner family, as M21ki run 2). A hang within 3 s and 1.5 m of a steep (> 50 deg) landing-probe majority of
  >= 7 of 9 now transfers once to that face (`hang_steep_transfer`; the air steep transfer's target) instead. NOT yet
  exercised.
- Runtime M21nb (log 20261217-060146, 4+5 rounds, VERIFIED-RUNTIME): 25 face transfers, 7 B-like ends: 3 designed
  under-floor ends, 1 harness B guard (y > 70), 3 below. M21nb not exercised. M21na `thin_contact_pass` fired at
  21:14:49.751-54.027 but the hero lay on a street obstacle with face gravity +x (mixed normals 3-4 of 9) and the game kept
  pushing back; it ended by `contact_abort_repeat` as before (open: face fall at street level onto a mixed-normal obstacle).
- M21nc: 21:05:06.357-08.696 at a wall foot the wall-cross glide back was cut by a face jump (stick down-right) that went
  4.4 m down through the street; M21kr's crossing ray (from the wall/street junction) saw nothing. Pinned on the wall's plane
  under the street with no game ground at all (9999999, no wall collision there), then an edge wrap found no wall, WS ended
  like B and he fell under the city (y -14.8). New guard: held and pinned on a wall with no game ground at all for 0.3 s, a
  ray from 4 m above the feet straight down that finds a floor 0.15-4 m above them glides him onto it (held end, M21mz)
  and ends WS like B (`under_world`). NOT yet exercised.
- M21nd: 21:12:19.459-.890 after a face jump the hero walked off the side edge of a wall (n -1,0,0); the auto edge wrap onto
  the side (0,0,1) found no wall (something 3.3 m along its gravity) and every fallback declined (90 deg turn, stick
  released): cancel like B. By owner must-have 2 a no-wall with a finite game ground (< 500 m) now keeps the hold and the
  hero falls along that gravity (`face_fall_kept`, as walk_off_face_fall). No ground at all still cancels. NOT yet
  exercised.
- Runtime M21nd (log 20261217-063209, 4+5 rounds, VERIFIED-RUNTIME): M21nd verified once: 21:38:49.496 `face_fall_kept`
  (h 8.649) -> the hero fell 8.7 m along the new gravity and landed by contact on a face at 21:38:50.936, WS kept. Only 1
  B-like end (21:42:25, no ground at all). But level face falls flew far -> M21ne.
- M21ne: face falls along a level gravity flew the hero in straight lines at 30 m/s through the city: 21:36:42-55 (walk-off
  after transfer_no_wall h 9999999, 385 m), 21:39:11-27 (swing release past a wall's end, 380 m), 21:40:52-21:42:25
  (walk-off, 2.3 km out over the water, x -1066 -> -3722, y -3.2). A face fall along a gravity within 60 deg of level that
  has gone 60 m along it with no game ground at all (9999999, flag 2) now ends like B (`endless_fall`). Owner review: the
  must-have keeps the gravity in the air; this caps only a fall that finds nothing ahead. NOT yet exercised.
- Runtime M21ne (log 20261217-065813, 4+5 rounds, VERIFIED-RUNTIME): 22 face transfers. M21ne fired once (22:06:08.641,
  along 60.2 m, n 0.999,0,-0.035), no flight over 80 m along a level gravity. M21nd `face_fall_kept` twice (22:05:56.805
  h 38.8, 22:07:31.721 h 5.4). Ends: designed under-floor (22:02:03), perch 0xB440A50 after an allowed take-off leap
  (22:02:35, M21el rule; open: perch under face gravity is part of the parkour work), M21ne, and -> M21ne-r1.
- M21ne-r1: 22:09:41.505-55.765 a swing release under a downward-facing face fell up 411 m into the sky for 14 s (y 459)
  until an air dodge ended it. The M21ne cap now covers every gravity except one within 30 deg of world down. NOT yet
  exercised.
- Runtime M21ne-r1 (log 20261217-072412, 4+5 rounds, VERIFIED-RUNTIME): 29 face transfers; M21ne-r1 fired for an upward
  fall (22:37:47.700, n 0,-1,0, 60.3 m) and M21ne for a level one (22:35:33.962). M21nd face_fall_kept 2x. Other ends:
  22:28:45.683 a no-wall chain (face_fall_kept, half retry, way back) ending with no ground at all (cancel kept);
  designed under-floor (22:30:47); and -> M21nf.
- M21nf: 22:36:00.897-04.092 after face_fall_kept the hero stood pinned 3.2 s with the game in its fall and its ground
  3.6 m away; the walk frame was invalid after the re-pin (speed read 99), so the M21mv still-fall mark never came and
  the stuck cancel ended WS like B. Without a valid walk frame the still check now uses the hero's own travel over the
  last check (<= 0.2 s). NOT yet exercised.
- Runtime M21nf (log 20261217-075115, 4+5 rounds, VERIFIED-RUNTIME): 23 face transfers. M21nc VERIFIED: 23:06:30.866
  `under_world` (hero y -2.2 under the street y 1.0 after a face jump at a wall foot) -> glide, cancel like B, hero
  stood on the street (y 1.00). M21nf not triggered. Ends: perch 0xB440A50 (23:02:07) and wall hang 0xB4662B0 from
  SprintMount (23:05:34), both designed vanilla-state ends (M21el; parkour work open); under_world; and -> M21na-r1.
- M21na-r1: at street level with a level face gravity the hero lay against the street / a street obstacle; M21na passes
  did not move him and pass/landing cycles shook him 3.5-5 s until the hang or abort-repeat cancel (22:56:40.825-44.365;
  21:14:49.751-54.588 in log 060146). The third pass episode within 1.5 s and 0.5 m now ends WS like B at once
  (`thin_pass_stuck`). NOT yet exercised.
- Runtime M21na-r1 (log 20261217-082247, 4+5 rounds, VERIFIED-RUNTIME): 29 face transfers. M21na-r1 VERIFIED
  (23:30:31.833 `thin_pass_stuck` ended the cycle 1.2 s after it began, was 3.5-5 s). M21ne-r1 VERIFIED twice for upward
  gravity (23:27:23.138, 23:32:53.898). Flights after load are now <= 104 m in the last three logs. Other ends: perch
  (designed), no-ground no-wall cancel, designed under-floor.
- M21ng: log 072412 22:37:43.317-47.701, held under an underside (gravity up) the hero jumped and swung off it; that motion
  is downward and went 14 m through the street, then the upward gravity pulled him back up through it and 60 m into the
  sky (the M21ne-r1 cap ended it). The M21kr under-floor guard now runs for every gravity except a floor-like one
  (n.y > 0.3), so a ceiling hold is covered too. The M21nc under-world guard stays wall-only (under a ceiling the slab top
  above would read as a floor). NOT yet exercised.
- Runtime M21ng (log 20261217-084806, 4+5 rounds, VERIFIED-RUNTIME): 15 face transfers; M21na-r1 thin_pass_stuck again
  (23:57:56). Other ends: a wall-foot land/release cycle against a surface the game's face ground misses (23:56:34 hang
  cancel after 1.5 s, kept as the fail-safe) and -> M21nh. Wall-walk lifts above awnings (M21kr walk) keep the hero on top.
- M21nh: 23:59:22.584-26.481 at a window opening on a wall (face ground 14 m) each face fall was held at 0.1 m by the
  contact probe for its first 0.2 s, the game moved nothing world-down (the hero rested on the sill) and the quiet
  landing ended the fall at 0.2 s (`game_fall_ended`); seven cycles crept 0.7 m and contact_abort_repeat ended WS like B.
  The quiet landing now waits while the game's face ground is > 1.5 m away (flag 2). NOT yet exercised.
- Runtime M21nh (log 20261217-092313, rounds 4-7, VERIFIED-RUNTIME): rounds 4+5 had 0 forced B ends (one 10.5-minute walk
  across a wide wall). Rounds 6+7 (new area x -270..-390): 50 face transfers, 8 B ends: endless_fall cap 2x (designed),
  under-floor (designed), no-ground no-wall cancel, contact_abort_repeat at street level (fail-safe kept), and -> M21nf-r1,
  M21na-r2. M21nh not exercised.
- M21nf-r1: 00:42:53.969-57.358 and 00:46:14: the same stand as M21nf (street, game in its fall, ground 24.8 m along the
  face gravity, position unchanged 3 s) but with a valid walk frame: the game's own fall step is not zero while the hold
  keeps the hero in place, so the still-fall mark never came (no release_held log) and the 3 s stuck cancel fired. The
  still check now always uses the hero's own travel. NOT yet exercised.
- M21na-r2: 00:55:03.397-.971 on a building top the M21na passes were taking the hero through a thin object (face ground
  18.01 -> 17.69 -> 17.47 m) and r1 cut it short. Only a pass episode whose face ground is not >= 0.1 m closer than the
  previous one counts; three in a row end WS like B (the street case would end at its sixth pass, ~1 s sooner than before).
  NOT yet exercised.
- Runtime M21nf-r1/M21na-r2 (log 20261217-100937, rounds 6+7, VERIFIED-RUNTIME): 36 face transfers, 6 B ends: endless
  fall cap (designed), under-floor 2x (designed), two land/release cycles against thin objects the game's face ground
  misses (hang cancel 01:23:23, contact_abort_repeat 01:25:36; fail-safes kept), and -> M21mv-r2. No PINNED_FALL
  stuck_cancel this run.
- M21mv-r2: 01:20:09.831-11.812 standing still at a street wall in the game's fall (face ground 9999999) the mark never
  came and the 1.5 s stuck-fall cancel fired: an older mark that was never used (it is used only within 1.5 s while the
  game is in its fall) stayed set and blocked every new one. A mark >= 1.5 s old is now replaced. NOT yet exercised.
- Runtime M21mv-r2 (log 20261217-104025, rounds 8+9, VERIFIED-RUNTIME): 25 face transfers, 10 B ends. M21mv-r2 VERIFIED
  (still_fall_mark 3x, was 0 in the previous log). Ends: endless_fall cap 3x (face jumps past a wall's side end, face
  gravity kept: designed), under-floor/under-world 2x (designed), no-wall cancel, hang cancel, thin_pass_stuck at street
  level, and -> M21ni (PINNED_FALL stuck_cancel 2x, 01:55:20 and 01:57:12).
- M21ni: 01:57:09.370-12.389 a face fall skimming a flat roof (y 5.49) read the game's world-down step as a contact landing;
  the hero then hung pinned in the game's fall 3 s with nothing along the face gravity (9999999, flag 2) and neither the
  still-fall mark nor a release came. After 1 s of such a stand with the game's face ground > 0.75 m (flag 2) the
  no-ground mark is now set once (`stuck_fall_mark`), so the face fall starts; a release_held log names any blocker. The
  3 s cancel stays for a stand that is still stuck. NOT yet exercised.
- Runtime M21ni (log 20261217-111206, rounds 8+9, VERIFIED-RUNTIME): 32 face transfers, 4 B ends (was 10): hang cancel,
  under-floor (designed), two no-ground-at-all transfer cancels (9999999, kept). M21ni VERIFIED: 02:31:33.748
  stuck_fall_mark -> release_now -> 2.74 m face fall -> contact landing, hero stood (no stuck cancel). No PINNED_FALL
  stuck_cancel and no endless fall this run.
- Runtime M21ni rounds 10+11 (same log 20261217-111206, VERIFIED-RUNTIME): 12 face transfers, 1 wrap_world_up, 0 forced B
  ends. Work paused here by the owner (2026-12-17); build b34cc023 (docs cb630c54+) is installed.
- 2026-12-26 (Claude Code), from the owner's pad play log 20261217-120254 (build b34cc023). Causes are VERIFIED-RUNTIME in logs; the
  fixes compile and pass the source tests but are NOT yet confirmed in the game:
  - M21nj (d4d38727): a face jump past the wall's edge stood about 1 s in empty air (hold for the game's air state 0.3 s + fall-ignore
    0.5 s set again at game_air_end + contact probe 0.2 s). It now goes on as a face fall with the jump's velocity and arms no edge
    wrap (5 of 5 such wraps in the last 40 logs found no wall).
  - M21nk (d4d38727): the running stumble was the 400 ms limit of `near_fall_held` (22 of 24 cases at 0.40 s, ground 0.00-0.15 m).
    A fall request while pinned on the ground is refused without a limit.
  - M21nl (d4d38727): the stuck-state cancel (1.5 s) ended WS inside a long landing move; 4 s in landing states on the ground.
    Landing length by impact speed (60 logs): up to ~12 m/s with stick 0.5 s, up to ~15 m/s without stick 1.9 s, 18-21 m/s 3.3 s.
  - M21nm (eda36b04): a wall-run request naming the back side of the current face (cos -1, point on the plane) is refused.
  - Open: slope ping-pong at a cornice (03:05:46-52).
  - M21no: the contact probe at the start of a face fall lasts 0.1 s instead of 0.2 s when the face ground is > 1.5 m away (398 waits
    without contact in 30 logs; 124 of 141 contacts came within 0.1 s).
- 2026-12-26 in-game check of build 483b9097 (keyboard, log 20261226-150501, VERIFIED-RUNTIME):
  - M21nj: 2 of 2 jumps past an edge went on as a face fall 15-20 ms after the arc (before: about 1 s of standing). Wall case
    06:26:47: in-plane 10.51 m/s kept, normal speed -11.1 -> -13.2 -> -18.3 m/s. Ceiling case 06:26:39: -11.8 -> -12.5 -> -20.6 m/s.
  - M21nk: 06:24:01 fall refused on the ground, the run went on at about 10 m/s with no landing move (1 case).
  - M21no: probe_clean at 0.103-0.111 s with far ground (5 cases), 0.200 s otherwise.
  - M21nl and M21nm: not exercised yet. Pad check by the owner is open for all of them.
- 2026-12-26 M21np-M21nv (static checks pass; the in-game state is given per item):
  - M21np (643cbdcd): after a transfer that found no wall the face fall starts at once (17 old cases stood 0.71 s in the air). Not seen in the game yet.
  - M21nq (04084409): at a slope's top edge a wall ray and a top ray decide between wall, flat top and nothing. Not fired in the game yet.
  - M21nr, M21ns (afda213f): a floor or another contact is not the vault obstacle; a run stopped at an obstacle for 150 ms asks for a vault.
    `blocked_push` seen (07:07:04.917). The game grants a mount from under 6 m/s seldom (40 of 128 downward or sideways requests without
    sprint, 111 of 144 at 6 m/s and more), the same rule as on the street.
  - M21nt (0d00ac67): the stick's world direction decides which blocking surface is faced. `atStickWorld` agrees with the key held (S on the
    east wall: 0,-0.946,0.325).
  - M21nu (0d00ac67): the crawl states 0xB463C10, 0xB463E40, 0xB4633E0 blocked by a ledge no longer end WS after 1.5 s (07:05:28.095, 07:09:10.271).
  - M21nv (20589b96, c719cff1): THE RAYS HIT THE HERO'S OWN BODY (VERIFIED-RUNTIME). Log 20261226-162417: the id at hero object+0x64 is 0x302f5b8,
    the ray hit 0.11 m ahead has id 0x302f5b8. In 45 older logs one id per run moved along with the hero (up to 951 m). Effects found:
    642 wall-crossing glides back (median 0.74 m; 13 per held minute in the owner's log 20261217-120254), of 689 matched crossings 597 with a
    slanted normal; 1539 face-air hits dropped as too close; obstacle rays start inside the legs, so real ledges were hidden.
    Fix: the request ignores the hero's actor slot (0x2BDAF40) and results with the hero's body id are skipped.
    Thresholds tuned before this fix (0.3 m minimum, two equal hits, confirm ray, `not_front`) need a new look.
  - M21nv in-game check (c719cff1, keyboard, log 20261226-163513, VERIFIED-RUNTIME): `ignore_hero match=1 body=0x1046f38`, no `self_hit` line. A 0.97 m
    cornice was seen 4.3 m ahead and vaulted (MountToVault, VaultDismount, landing, run; WS kept). In two exploration rounds 1 glide back, onto a
    real wall (31 in three rounds of the same script before the fix); 4 of 4 vault requests started. A 23 m face fall landed on the wall across the street.
  - M21nw: during the hop onto a wall (`stop_hop`, 0.34 s) the game changed between fall 0xB44E0B0 and landing 0xB459DD0 every frame (27 times at
    07:44:19.732, again in log 20261217-063209). The fall is refused there. Reproduced with Shift+W at the doors (x -144), W released on the wall.
  - Open: after one such entry S moved the hero UP the wall (07:44:20.6-23.6); two other entries at the same place were right. Camera pitch at the
    entry is the suspect (HYPOTHESIS). The `view=` field of WS_ZIP_CAM and WS_CAMERA_EXIT is stale, do not use it.
- M21nx (dea7c4be) and M21nx-r1: a wall run that became a WS hold while the camera looked down turned the picture by 180 deg. The view now turns with the
  reference when the screen up would end reversed (`WS_CAMERA_ENTRY event=up_turn flip=1`).
  - In game, build dea7c4be, keyboard, log 20261226-170406 (VERIFIED-RUNTIME, view matrix): 2 of 2 wall-run entries at forward.y -0.43 gave flip=1 and an upright
    picture (screen up 0,0.86,0.50 on n 0,0,1); 1 wall-run entry at +0.13 gave flip=0, upright. S walked down the wall in all 4 checked entries.
  - The same build also ran the check on the way out of WS (08:09:40.764, flip=1 toward world up). M21nx-r1 leaves world up alone and compares the screen ups.
    Compile and tests pass; NOT built into the DLL, NOT run in the game.
  - M21nw: `fall_in_stop_hop` was not seen in this log (the case did not occur). Fall/landing changes of 0.10 s and 0.05 s (state `other`) remain at the hold start.
- Harness: scratchpad leaptrick2.sh (Shift up at a tall vault sighting, X + key at the leap); triggers read only the new log
  bytes now (tail -c), the old awk over the whole log fired 40+ ms late.
- Still open in M21km: the corner swing case (swing into the wall beyond a corner; the corner route was not repeatable),
  the 0.37 m dip at a jump-hit transfer, the sprint branch on the pad.
## 2026-12-14 M21kl: swing jump height, swing-into-corner freeze, charge jump, air trick stick

- Evidence: owner videos Freeze.mp4, Vanilla-Swing.mp4, WS-Swing.mp4 (all three sampled every 10 frames over their whole length) and log 20261214-082823.
- State names (VERIFIED-STATIC, the static initializer loads the descriptor's name slot +0x60 next to a `lea` of the name string): 0xB44BA00 HeroStateAirDive, 0xB44BC00 HeroStateAirDodge, 0xB44C120 HeroStateAirTrick2, 0xB4596D0 HeroStateIdleChargeJump, 0xB45E2B0 HeroStateWebZip, 0xB4519A0 HeroStateRun, 0xB4595E0 HeroStateIdle, 0xB44FD00 HeroStateJumpLand, 0xB455050 HeroStateWallGrasp, 0xB455650 HeroStateWallRunRangedEntry, 0xB45F6C0 HeroStateZipToWall, 0xB4691D0 HeroStateWingsuitGlide, 0xB453400 HeroStateSprintMount. Earlier notes that call 0xB45E2B0 a ledge take-off or 0xB4519A0 standing are superseded.
- Swing jump height (VERIFIED-RUNTIME, 23:29:54.641-55.6 UTC): after a face swing the game's SwingJump moved the hero up the world 0.456 m in its first frame, 0.28-0.26 m per frame over the next 0.15 s and to 0 at ~0.7 s (`game_step_y`), but the face fall ran its own gravity: `game_step_u=0`, v_u 1.92 m/s at the release. Change: while the released flight from a swing is in SwingJump (first 1.5 s), the velocity along the face up is raised to the game's world-up speed of its own step (`ws::swing::swingJumpLift`, never lowered, at most 30 m/s); log `WS_FACE_FALL event=swing_jump_lift`.
- Freeze.mp4 = 23:32:07.414-11.246 UTC (VERIFIED-RUNTIME): a face swing went round a building corner into the next wall (contact 121 deg, `WS_FACE_BLOCKED_WRAP event=lb_not_held`) and stopped there 22.98 m off the swing's face (three swing_jump requests at the same position). The hold was not pinned at the swing's end, so no release; the landing check then pinned him in the air on the old gravity (`WALL_LANDED plane=ws_position`), he ran into the wall in Fall for 3 s and `stuck_cancel` ended WS. Change: a swing ending more than 2 m off its face is a release flight whatever the pin and the game's air flag (`WS_FACE_NATIVE_MOVE event=end ... pinned face_d`, own log counter; the swing release/end lines also got their own counters, the shared 300 cap had hidden them in this log).
- Charge jump (VERIFIED-RUNTIME, 23:31:43.906-.984 UTC): a pad A with RT held on the face started the face jump at the press; the game entered IdleChargeJump 78 ms later and was in the air 26 ms after that. Change: a pad press with RT >= 0.5 waits up to 200 ms; if the game enters IdleChargeJump the press is the game's (M21co lets its Jump through at the release and M21cp gives the charge height), else the face jump starts as before (`WS_FACE_CHARGE_JUMP event=charging|no_charge_state`).
- Air tricks (owner: they fire, but the stick does not pick the trick and it cannot be stopped; Xbox X + direction). VERIFIED-STATIC so far: HeroStateAirTrick2Local vtable 0x545F540, slot 28 = 0x12EC470 calls the stick-to-world function 0x1450440 (return 0x12EC533) and compares it with the hero forward; the same function is slot 28 of HeroStateJumpLocal (the shared landing method), so it is not the trick choice. Cause (VERIFIED-STATIC in WS code): since M10z-r17 the game gets a neutral pad stick during the face air (`shouldNeutralFaceStick`), so the trick only ever saw a neutral stick. Change: while pad X is held, within 400 ms of an X press, or while the game is in AirTrick2, the stick stays the game's (`airTrickStick`, log `WS_FACE_AIR_TRICK event=stick_passed`). Whether the trick choice and its stop then work as in vanilla needs the owner's pad test (SendInput keyboard tests do not reach this pad path).
- Runtime M21kl (`2e82058`, log 20261214-094957, keyboard: jump off the big wall, Shift 2.5 s): the lift worked in the first two frames (game_vy 3.65/4.87) but then held v_u at 0 while the game's step was 0, so the hero hovered 1.3 s. M21kl-r1 (`51b6e7c`): the lift only applies while the game's own step rises (unit test added).
- Runtime M21kl-r1 (`51b6e7c`, log 20261214-100202): slow swing (release v 3 m/s): lift only in frames 1-2, then a normal fall, landed on the wall after 0.86 s. Run-in swing (W+Shift 1.5 s, Space, Shift 2.5 s; release v 11.9 m/s): game_vy 10.9/14.6 m/s carried (v_u 6.7 -> 14.6 m/s along the face up), landed on the wall after 1.31 s, idle after. No hover.
- Runtime `ce68765` (log 20261214-101702): run-in swing jump carried game_vy 8.97/20.89 m/s, landed on the wall after 1.77 s. `face_lost` 129 of 130 ticks but `face_lost_max_deg=0.0`: the forward row written at a tick is unchanged at the next one; only other row values differ, so no other writer turns the hero back (open item closed as benign).
- Same log, web wings on the big wall (keyboard F in the air): a standing jump + F glided 0.56 s to JumpLandIdle; a downward run (Shift+W 1.2 s, Space, F, W held) glided 11.1 m in 0.90 s at 11-14 m/s (no stall, cf. M21kc), then JumpLand -> Run on the wall.
- Runtime (log 20261214-101702): a sideways swing along the big wall ran past the building corner (ground_h 9999999); the release flight then kept the wall's gravity across open air (owner decision 2026-12-14: no distance/time end) for over 1 km. ALT there gave HeroStateTraversalDodge 0xB45D9B0, which was not a B cancel; F7 did not end it either. `89c775f` adds 0xB45D9B0 to the dodge cancel (`29936bb` updates the source pins). `0f88be7` (M21kl-r2): the far-swing release only while the game's air flag is 2 (234 of 235 logged swing ends had 2; the one ending in a landing had 0).
- Runtime `29936bb` (log 20261214-104002, corner.sh): same corner route, release flights past the corner, ALT after 7.8 s of flight gave AirDodge -> `WS_DODGE_CANCEL` -> `cancel_by_B`, world gravity, landed on the street and idle. The TraversalDodge branch itself was not hit in this run.
- Runtime `29936bb` (log 20261214-104506): keyboard charge on the big wall (Shift+Space 1.2 s) still works with the pad charge wait in place: IdleChargeJump, `allowed`, `launch hold_ms=1219 height_m=39.0`, landed after 3.08 s. The pad path (RT+A) is the owner's test.
- Regression `29936bb` (log 20261214-104836, manual 4 old area): sprint into the post wall -> ground entry, walk up -> walk re-pin onto the cornice slope (n 0,-0.342,0.940, 20 deg), idle at y 8.84. Big wall: top-edge sprint without LB -> the game's edge leap, no wrap, flight, swing, landing, idle; 45 m sideways sprint along the wall with no parkour target and no event.
- Commits: `7707e3d` (swing jump lift), `710190d` (far swing end is a release flight), `1fd6f2d` (charge wait), air trick stick (this commit). Compiles (chk.sh) and unit tests pass (test_face_wr_start.py swingJumpLift, test_face_frame.py airTrickStick). Not yet run in game.

## 2026-12-14 M21kk: face swing facing, release and speed

- Diagnostics (`d14df6f`, `75c62bd`): `WS_SWING_DIAG event=tuning|tick|predict` logs the release check inputs (mode +0x698, angle of the hero below the anchor, threshold, rope, speed, vy +0x59C, transform up/forward, real velocity) and the path-check predictor 0x132C780 (plane tilt, in-plane arc). Hook 0x132C780 installed (sha256 9eca2527...).
- Path check 0x133BCA0 (VERIFIED-STATIC): threshold = lerp([+0x3B8]+0x10, +0x14, (rope - +0x8) / (+0xC - +0x8)) = lerp(50, 5) over ropes 12-20 m (+0x20/+0x24 = 45/67 when 0x113AF20 is true). Mode 0: release when the predictor's tilt <= +0x1C (60) and arc >= 180 - threshold. Mode != 0: release when angle < threshold and vy > 0.
- Release (VERIFIED-RUNTIME, logs 20261214-072224, -073718, -074429, -080719, -081104, -081422): every face swing in these runs was released by the game's own path check (rope 15-19 m at about 27-31 deg, rope 21-26 m at about 5-8 deg); `release_flags` lines match `arc >= 180 - thr`. A long rope needs the hero almost level with the anchor.
- Facing (VERIFIED-RUNTIME, log -074429): during a face swing the transform forward never moved (0.21,0.81,0.55 for 3 s while the velocity turned by more than 90 deg). On a vanilla roof swing, up = (0,1,0) and forward = horizontal velocity.
- Speed (VERIFIED-RUNTIME): a face swing really is slower; this is not the camera. The game's swing gains speed as on the ground: the second chained swing went from 5.6 to 22.5 m/s, more than gravity alone would give. The limit is geometry: the fake anchor is 25 m out from the face and the arc must stay 0.6 m off it, so the drop is at most the hero's distance from the face when the web is shot (2-14 m after a jump off the wall). The vanilla roof swing in the comparison dropped about 31 m with a 57 m rope (24 -> 40 m/s). Chained swings climb away from the face (release 12.2 m, then 28.7 m) and get faster, as swings from higher up do on the ground. No speed change made.
- M21kk fix (`9f11c57`): `ws::swing::faceRows` sets up = n and forward = the velocity in the face plane, turning at most 540 deg/s. The transform rows (never W) are written after each swing tick (`swingFace`). The swing end line gives `face_writes`, `face_lost` (rows changed between ticks) and `face_max_step_deg`. Unit tests in test_face_wr_start.py.
- Apex release (`9f11c57`, HYPOTHESIS, not exercised yet): a face swing in mode 1 whose vy is between 0 and 3 m/s, falling from its peak, with the hero less than 75 deg below the anchor, gets the tuning angles (+0x10/+0x14/+0x20/+0x24) raised to 89 for that one release check, so the game releases through its own path; the old values are restored right after. Logged as `WS_FACE_SWING event=apex_check`. No swing needed it in the three runs below.
- Runtime (`9f11c57`, Update passed, DLL age 23 s, manual 5 checked on screen). Log -080719 (D held mid-swing): the forward axis now follows the planar velocity (end of swing 2: forward (-0.16,0.90,-0.40), planar velocity (-0.14,0.90,-0.41)); face_writes 124/187; face_lost counted every tick, but the forward still tracked the velocity, so the writes take effect (what else writes the rows is not identified). Log -081104 (A held from the jump): forward turned from up the wall to along it (-0.36,0.08,-0.93) with the velocity; the second swing went sideways at up to 23.2 m/s; contact with a side face (0,0,-1), `refly side_only`, two side slides, then a face transfer to n=(1,0,0). Log -081422 (frames grabbed): the pose matches the face gravity (hand up on the web, legs up at the top of the arc). All three ended with a face transfer to n=(1,0,0) and no hang cancel. The inside corner of -181737/-041855 did not recur.
- Apex release (VERIFIED-RUNTIME, log 20261214-082313, a straight jump off the wall then Shift at the top of the jump, so the swing starts with no speed): `apex_check ret=1` at angle 44.0 deg / vy 2.98 (rope 16.6 m, game threshold 24 deg) and at angle 24.6 deg / vy 2.89 (rope 20.8 m, threshold 5 deg). In both cases the game released through its own path right at the apex; without the check both swings would have swung back on the web. A third swing in the chain was released by the game itself.
- 6 s face-jump handover (M21kj): `WS_GRAVITY_FORCE_FACE_JUMP_TIMEOUT` appears in none of the 503 local logs. Under face gravity a jump returns to the wall plane within about 0.7 s, and a jump past the top edge "lands" in the plane with `no_wall` (log 20261214-081929: `FACE_JUMP_LAND event=no_wall`, hold, then a walk-off fall over the roof). The timeout path is practically unreachable; its handover uses the same `airHandoff` path as the swing release, which is verified.

## 2026-12-14 M21ki-r10 runtime: two routes, both fly past the edge and land on the next building

- M21ki-r10 (`3e44d86`, VERIFIED-RUNTIME). Update passed, DLL age 23 s, manual 5 checked on screen both times.
- Log 20261214-065245 (keys held 4.5 s): contact t=4.515 (original_plane_d -111.2), `refly side_only` 0.26 s later, `far_continue` t=5.50, contact t=7.853 (plane_d -220.8), face transfer to n=(1,0,0), hero at (-524.80,121.18,212.95).
- Log 20261214-065554 (keys held 6 s): contact t=5.564 (original_plane_d -132.7), `refly side_only` 0.27 s later, `far_continue` t=5.50, contact t=7.838 (plane_d -220.4), face transfer to n=(1,0,0), hero at (-524.80,105.55,214.24).
- No hang, no B-like cancel in either. Together with -060657 and -063925: four of four runs past this edge since r7/r9. Still not checked: the 6 s face jump handover (M21kj) and the inside corner of -181737/-041855 (not reproduced in six runs today).

## 2026-12-14 M21ki-r9 runtime and M21ki-r10: no-input drift does not disarm the refly

- M21ki-r9 (`30d0bee`, VERIFIED-RUNTIME, log 20261214-063925, keys held 4.5 s). Contact at t=4.382 (21:41:50.800 UTC, original_plane_d -110.4, same place as -062709). `refly_wait`: pinned=1, face_air=0, walkoff=0, stop_hop=0, side_only=1 from 0.109 s, timer 0.214 s at 0.229 s, but the hero had already moved 0.35 m at 0.109 s and 1.02 m at 0.229 s with no input. Refly `side_only` at 51.067 (count 1), three side slides, flight on: `far_continue` t=5.50, contact t=7.847 (plane_d -220.5) on the next building, face transfer to n=(1,0,0), Idle 0xB4595E0 at (-524.80,119.38,214.36). No hang.
- So in -062709 the refly was most likely disarmed by its 1.5 m "walked away" test (OBSERVED-CORRELATION: the drift rate seen here reaches 1.5 m before the 0.25 s timer ends).
- M21ki-r10 (HYPOTHESIS): the 1.5 m test applies only with stick input (|stick| >= 0.3). Unit test: drift with no input still reflies. The r9 diagnostic stays.

## 2026-12-14 M21ki-r8 runtime and M21ki-r9 diagnostic

- M21ki-r8 (`483ed15`, VERIFIED-RUNTIME, log 20261214-062709, keys held 4.5 s). This time the second release went along the wall (v_plane 19.69, v_u 7.80) and the contact came at t=4.481 (21:29:36.251 UTC, original_plane_d -110.0): probe (0,0,-1) c=0.362, side majority (`near_skip mixed_normals c=7`), game ground 0.12-0.45 m with flag 2, `fall_from_face_landing` refusals, Fall/JumpLandIdle swaps, `hang_cancel_like_b` at 40.458 and a world fall to the street. No `refly` in 4 s although the side majority held. The r8 change itself (remembered side only on a probe miss) was not exercised.
- M21ki-r9 (diagnostic, no behaviour change): while a face-fall landing is under 3 s old and no refly starts, log `refly_wait` every 100 ms (at most 80 lines) with pinned, face_air, walk-off, stop hop, the walk-off event, side/stand majority ages, side_only, flag, ground, the 0.25 s timer, the distance from the landing point and the count. If no line appears, the refly block itself was skipped (native move active).

## 2026-12-14 M21ki-r8: the remembered side only when the probe misses

- VERIFIED-RUNTIME (`0853cb5` installed, log 20261214-061536, shorter chain: keys held 4.5 s). Contact at the first building, `refly side_only`, four side slides, flight on: `far_continue` t=5.53 (plane_d -150.3), no cancel. At t=8.041 (21:18:01.231 UTC, plane_d -225.6) the probe found the next building's face n=(1,0,0) (c=0.932, a standable face), but the remembered side (0,0,-1) still slid the hero for another 40 m; landing at t=9.446 (plane_d -266.4), face transfers to (1,0,0) then (0.876,0,-0.481), Idle at (-564.98,116.57,216.95). No hang. The inside corner did not recur.
- M21ki-r8 (HYPOTHESIS): use the remembered side only when the probe finds nothing (`!sideProbed`). A probe that finds any face decides as before.

## 2026-12-14 M21kj runtime: B during a long flight

- VERIFIED-RUNTIME (`0853cb5` installed, log 20261214-061203). Same chain, then ALT (dodge = B) 3.0 s after the keys were released: `b_tap from=0xb44e0b0` at 21:14:25.290 UTC, face fall `end reason=cancel_by_B t=3.306 v_u=-29.999 plane_d=-65.0`, `GRAVITY_FORCE_END reason=cancel_by_B`, world gravity back, landing on the street at (-250.9,0.85,122.1). B still ends a long flight at once.

## 2026-12-14 M21ki-r7 and M21kj runtime: past the edge, 222 m flight, landing on another building

- M21ki-r7 (`0853cb5`, VERIFIED-RUNTIME, log 20261214-060657). Update passed, DLL age 22 s, manual 5 checked on screen. Releases v_u 7.75 and 17.44, `no_ground_continue` t=3.00, contact t=5.501 near (-314.5,103.3,143.3), `refly side_only`, three `side_slide` (the third, t=0.580, from the remembered side while the probe found nothing; its log printed n=0 because it printed the probe hit, fixed below). The hero passed the edge and flew on along the wall gravity.
- M21kj: `no_ground_continue` at t=3.01, 4.02, 5.02 and 6.03, `far_continue` at t=5.50 (plane_d -150.1), no cancel. At t=7.891 (plane_d -221.8) a side slide against n=(1,0,0), contact t=7.922, `face_transfer` to n=(1,0,0) (`WS_GROUND_ENTRY source=face_transfer`), Fall -> JumpLandIdle -> Idle (0xB4595E0) pinned at (-524.80,103.30,212.07), steady for 12+ s. No hang or B-like cancel. The owner rule (keep the face gravity until a landing or B) holds for this flight.
- Log fix: `side_slide` now prints the side used (`probe.side`), not the probe hit.
- Not checked in this run: the 6 s face jump handover (`JUMP_TIMEOUT action=face_fall`) and a dodge (B) during a long flight.

## 2026-12-14 M21kj runtime and M21ki-r7: a missing probe in a refly

- M21kj (`a46e53e`, VERIFIED-RUNTIME, log 20261214-055441). Update passed, DLL age 22 s, manual 5 checked on screen. Same chain: releases v_u 8.22 and 17.42, `no_ground_continue` t=3.01, contact t=5.482 near (-315.3,107.4,143.3), `refly side_only`, three `side_slide` along (0,0,-1). At 20:57:10.001 UTC (t=0.509) the probe found nothing (`side_check probed=0`, d=(0.036,-0.053,-0.014)) and the contact became a landing; `refly no_ground` (ground_h 9999999) at 10.717, contact again at 10.857 with probed=0 (d=(0.002,-0.036,-0.062), mostly along -z), refly limit reached, `slow_hang`/`hang_cancel_like_b` at 13.003, world fall to the street. The hero did not pass this edge, so the long flight without far_cancel was not reached in this run.
- M21ki-r7 (HYPOTHESIS): inside a refly chain, when the probe finds nothing, the last side slid along stands in for it (`sideHitRemembered`, the same refly push and stuck rules). A new ordinary flight forgets it. Unit test M21ki-r7 uses the recorded push.

## 2026-12-14 M21kj: no distance or time limit on face gravity in the air

- Owner rule 2026-12-14: a fall, flight or swing keeps the face gravity until it lands on another face or the ground, or until a dodge (B) cancels it, however far or long it goes.
- Removed the two cancels of a face fall: M21hb `far_cancel` (150 m) and M21gx/M21kh `no_ground_cancel` (3 s without game ground, downward faces). Both now only log (`far_continue` once, `no_ground_continue`).
- The face jump air (`faceAir`) no longer stops after 6 s (`WS_GRAVITY_FORCE_FACE_JUMP_TIMEOUT` used to zero the velocity and count as a landing): it now hands over to the face fall flight with its current velocity (`airHandoff`, same path as a swing release), which keeps the face gravity.
- Swing and web-wing hooks had no distance or time end (only exit, new swing/glide, no hold, other attach). Stuck/hang cancels (no movement) stay: they are not distance or time limits on travel.
- Checks: chk.sh compile OK, M21kj source asserts, unit tests unchanged. Runtime: pending.

## 2026-12-14 M21ki-r6 runtime: the edge contact flies on

- M21ki-r6 (`f81b231`, VERIFIED-RUNTIME, log 20261214-053635). Update passed, DLL age 23 s, manual 5 checked on screen. Swing releases at the swing end (v_u 8.30 and 18.19). `no_ground_continue` t=3.00, contact t=5.497 near (-312.9,104.2,143.4), `refly side_only` 0.27 s later, then four `side_slide` against (0,0,-1) within 0.45 s (push 0.031, 0.012, 0.100, 0.100). The hero passed the edge and flew on at y=104.19 along the wall gravity, 15.5 m per 0.55 s (x -313.8 -> -446.5), `no_ground_continue` at t=3.01, 4.02 and 5.02 of the new fall, then M21hb `far_cancel` at t=5.50 (plane_d -150.3) and a world fall to the street near (-453,21,188). Six state changes in that window: no Fall/Land loop, no hang cancel. Owner choice ("do not count it as a landing, keep flying") met for this edge.
- Open: the flight ends only by contact or the 150 m `far_cancel`, after which the hero falls in world gravity; review with the owner whether that end is acceptable or should end differently. The inside corner of -181737/-041855 and the standable ledge cases (both seen under the M21ki chain regression) need a recheck with the fixed release; the ledge landings in -043706/-044013 stayed normal.

## 2026-12-14 M21ki-r6: a refly slides along a side wall

- M21ki-r5 (`64fac77`, VERIFIED-RUNTIME, log 20261214-052227). Same long flight and contact at t=5.495 near (-313.7,104.3,143.1). Every `side_check` had the probe normal (0,0,-1), c=0.362, clean=1, but the correction d=desired-actual was exactly along the face up (0.1345,-,-0.0522 = 0.144 x up; later 0.0915, 0.0519, 0.0755 x up): the game blocks the whole step along the face gravity and never pushes sideways, so `push >= 0.95 * horizontal` (0.36 here) always failed. Two reflies, then ordinary walk-offs and `slow_hang`/`hang_cancel_like_b` at 20:24:58.966.
- M21ki-r6 (HYPOTHESIS): during a refly fall (`probe.sideOnly`), a clean contact whose probe is such a side (c 0-0.5, both near vertical) slides along it: the push along the face up (0.01-0.6 m) is the side push (at most 0.10 m off the wall) and the velocity into the wall is removed (existing M21jx slide). Less than 0.3 m of travel per 1 s ends the slide and the old landing runs. Ordinary falls keep the M21jx rule. Unit test M21ki-r6 covers the recorded push, the stuck limit and the reset.

## 2026-12-14 M21ki-r5: side contact diagnostic

- M21ki-r4 (`d85c544`, VERIFIED-RUNTIME, log 20261214-050928). Update passed, DLL age 22 s. Same long flight (no_ground_continue t=3.01, contact t=5.495 near (-312.8,102.5,143.4)). Each refly now fell at once (probe_used 0.0000), but the next contact came after 0.084 and 0.200 s (game_push_u 0.041 and 0.033), again a landing; still no `side_slide`. Ordinary walk-offs then crept to x -319.8.
- M21ki-r5 (diagnostic only): `WS_FACE_FALL event=side_check` logs, at each clean contact without LB, the probe normal, its cosine to the face up, the correction (desired - actual), the push along the hit and its horizontal size, so the failing `sideHit` condition can be named. No behavior change.

## 2026-12-14 M21ki-r4: a refly falls at once

- M21ki-r3 (`d13b33d`, VERIFIED-RUNTIME, log 20261214-045540). Update passed, DLL age 22 s. The swing release is back at the swing end: 19:58:00.599 and 04.004 UTC, flight with v_u 7.85 and 17.77, swing 2 47.20 m. The M21kh long flight recurred: `no_ground_continue` at t=3.01, contact at t=5.413 near (-310.8,104.8,143.3). `refly side_only` fired 0.28 s later and again at 10.180 (count 2), each ending in another contact 0.21-0.31 s later about 1 m further (x -310.8 -> -313.6). During each refly v_u stayed 0 and plane_d -0.150 until `probe_clean` at 0.206 s, then the first push back landed. After the count limit, ordinary walk-offs crept on to x -319.8 and `slow_hang`/`hang_cancel_like_b` came at 18.429 (9 s after the first contact). No `side_slide` in the run.
- M21ki-r4 (HYPOTHESIS): a refly starts with the release probe already clean (no 0.1 m bounded test), so the face fall moves at once and a push from the side wall can reach the M21jx side slide. Retest the same chain: after `refly`, look for `side_slide` or a real landing instead of repeated contacts.

## 2026-12-14 M21ki-r3: fix the native-move chain broken by M21ki

- M21ki-r2 (`4b0ba56`, VERIFIED-RUNTIME, logs 20261214-043118, -043410, -043706, -044013 and -044312). Three normal wall landings and two landings on a standable ledge near the corner (probe majority (1,0,0), idle after 1.1 s): no refly in any of them. At 19:45:39.019 the inside corner recurred and `refly reason=side_only` fired 0.28 s after the contact, but the face fall never started (still pinned, Fall/Land swaps, hang cancel at 44.173).
- Cause (VERIFIED-STATIC, own regression): M21ki inserted the refly decision between `if (nmLand && (nmKind == 2 || nmKind == 3)) {...}` and its `else if(nmLand)` chain. That chain then hung on the new `if(!nmLand&&nmKind==0)`, so whenever no native move was active the `else if(nmRelease...)` swing release and the `else if(reflyNow...)` start were unreachable. Every run since `d801055` therefore released swings through the ordinary walk-off detector 0.42-0.45 s after the swing end (flight=0) instead of at the swing end. The M21ki-r1/r2 corner analysis was made under this regression; r2 (arm on every face-fall contact) stays as the owner's rule applies to any face fall.
- M21ki-r3: the refly decision moves before the chain and also yields to `nmRelease`. Source asserts check the order. Retest: swing release at the swing end again (flight), no-ground and side-only refly start a face fall.

## 2026-12-14 M21ki-r2: arm the refly on every face-fall contact

- M21ki-r1 (`7545bad`, VERIFIED-RUNTIME, logs 20261213-183119 and 20261214-041855). Update passed, DLL age 23 s. Run 1 landed cleanly on the next wall (idle after 1.1 s, no refly). Run 2 (19:21:38.561-47.298 UTC) hit the same inside corner as -181737: probes 6 of 9 on (0,0,-1) (side majority), game ground 0-0.2 m, `steep_lb_not_held`, hang cancel after 6.7 s. No refly: swing 2 ended in SwingJump and the face fall began 0.42 s later through the ordinary walk-off detector, which leaves `flight=0`, so `FlightRefly` was never armed. In the M21kh run the fall began at the swing end (flight=1).
- M21ki-r2 (HYPOTHESIS): every face-fall contact landing (not contact_abort) arms the refly; all other conditions are unchanged.

## 2026-12-13 M21ki-r1: a contact that only touches a side also flies on

- M21ki (`d801055`, VERIFIED-RUNTIME, logs 20261213-181425 and -181737). Update passed, DLL age 22 s, manual 5 checked on screen both times. The long flight did not recur: both releases after swing 2 went toward the wall (v_u -0.36 and -0.39). Run 1 landed on the next wall at t=2.66 (transfer to n=(0.996,0,-0.087), idle after 1.1 s, two state changes). Run 2 touched an inside corner at t=1.60 (09:20:04.939 UTC): probe groups (0,0,-1) x4-8 (69 deg off, capsule 0.36 m) and (1,0,0) x1-5 (21 deg off, 0.93 m), game ground 0-0.23 m with flag 1/2. No `refly` (ground never reached 0.6 m); `cornerSupport` refused (wall 21 deg is outside its 5-18 deg and the side distance 0.36 >= 0.35). 6 s of fall refusals and settles, then `hang_cancel_like_b` at 10.826.
- M21ki-r1 (HYPOTHESIS): `probeSideMajority` marks a probe frame with at least 5 of 9 normals more than 45 deg off the face. Within the same 3 s after a flight contact, a side-only probe (side seen in the last 100 ms, no support majority for 250 ms) also starts the refly (`reason=side_only`), so the hero slides along the side (M21jx) to the next surface. The no-ground path, limits and count are unchanged.

## 2026-12-13 M21ki: a flight contact with no support flies on

- Evidence: M21kh run above (log 20261213-175316). The contact at 08:55:55.333 UTC counted as a landing, but the near re-pin probes had a majority normal (0,0,-1), 69 deg from the face, and the game's ground along the face gravity grew 0.08 -> 0.148 -> 0.738 m with air flag 2. The landing fall refusal held the hero 1.5 s (`stuck_release`), Fall/Land swaps followed and `hang_cancel_like_b` dropped him 105 m.
- M21ki (HYPOTHESIS, owner choice: "do not count it as a landing, keep flying"): `FlightRefly` arms at a flight's contact landing (not contact_abort). Within 3 s, if the hero is pinned and not in a swing, glide, hop or face air, and the game reports flag 2 with ground >= 0.6 m for 0.25 s while the hero moved < 1.5 m, the face fall starts again with zero carry (`WS_FACE_FALL event=refly reason=no_support`). At most two per 10 s; otherwise the existing landing, refusal and hang handling are unchanged. Unit test M21ki covers the recorded case, flag/ground/time/travel limits and the count. Retest: same chain; expect `refly` about 1 s after the edge contact, then a later contact or a normal landing, and no hang cancel.

## 2026-12-13 M21kh: keep face gravity across a gap from a wall

- M21kh (`337d73e`, VERIFIED-RUNTIME, log 20261213-175316). Update-WS exit=0, Install mods refreshed the DLL (21 s). Manual 5 loaded after checking the row on screen (the list first highlighted manual 3). bigwall5.sh reached y=18.54 on n=(0.932,0,-0.362). Upward chain with Shift+W: swing 1 at 08:55:44.106 UTC from v=(2.06,10.14,-0.83), 187 ticks, 25.12 m; swing 2 at 46.717 (+0.195 s after release), 260 ticks, 46.59 m. Release at 49.842 with v_u=17.2. At 52.847 `no_ground_continue t=3.00 plane_d=-56.2 ny=0.000` instead of the earlier cancel; the flight went on and made contact at t=5.486 (original_plane_d=-130.7) near (-315.2,105.4,143.3).
- After that contact (not caused by M21kh, known OPEN C "Fall/landing pose swaps"): `near_skip why=mixed_normals n=(0,0,-1)`, the actor up became world up, 176 Fall/Land state swaps from 08:55:57.396, then `hang_cancel_like_b swaps=8` at 58.897 and a world-gravity fall of 105 m to the street (y=1.00 at 02.644). The contact was most likely a building edge with no standing support.

- VERIFIED-RUNTIME (M21kg build, logs 20261213-104723 and -144228): three face flights ended with `no_ground_cancel` after 3.00-3.01 s with plane_d -55.7, -70.4 and -76.4 m (the M21gx no-ground timer cancelled the face gravity like B). The M21kg retry result itself was not recorded by the run that made it.
- M21kh (HYPOTHESIS): M21gx was written for an upward escape under an overhang. The 3 s no-ground cancel now applies only when the face points down (n.y < -0.01 or not finite); on walls and up-facing faces it logs `no_ground_continue` and the flight goes on. M21hb's 150 m `far_cancel` stays. Unit test (test_face_walkoff.py) and source asserts pass. Change written by the previous agent and finished, committed and tested by Claude Code.

## 2026-12-13 M21kg: preserve chained entry velocity across retries

- M21kf (`f83d3c5`, VERIFIED-RUNTIME, log 20261213-103140). Full update passed, DLL age 2.2 s. Manual 5 reached the big wall in 34 s. At 01:34:06.227 UTC first jump carried 10.31942 m/s, 169 ticks and 24.90 m, no retries. Second swing at 08.650 with 4.66981 m/s, peak 22.08, moved 47.16 m. Last sample forward 44.47 m, lateral -0.11. No early game_fall_ended. At 14.851 no_ground_cancel t=3.00 and plane_d=-55.1, then street landing. Review this recurring cutoff. Same-state retries following an ordinary jump are still unit-tested only.
- Street comparison incomplete. At 01:34:50.867 the run became SprintMountToVault then VaultDismount, Land and two SprintMount to edge jump sequences. At 01:35:20.447 Jump, 21.105 native swing, then ground entry to +x wall at 23.053. The swing had traveled about 35 m horizontally before wall entry. In the following chain at 24.079 SwingJump to swing carried 21.78439 m/s, followed by 1, 0 and 1 tick exits and zero requests at the same point within 16 ms. First retry before swing_takeover at .093, two more after. Swing lasted 14 ticks and moved 0.26 m. The next swing at 24.521 started at 7.78908 m/s.
- Across another +x wall, facing +z at 01:36:55.373, Fall to swing at t=0.373 had 9.65 m/s in-plane speed, but zero at entry. At 01:37:34.924 ordinary jump to swing carried 10.43687 m/s and at 36.401 the second carried 12.38641 m/s. Contact t=0.360, another release after 247 ms, contact t=2.161, idle facing -z. Inspect support and yaw on landing.
- M21kg (HYPOTHESIS): preserve the same 50 ms retry window for a successfully reconstructed flight entry. The first retry may precede takeover. Preserve source identity in from_jump and check that a nonzero request is never replaced.

## 2026-12-13 M21kf: preserve a jump across immediate swing retries

- M21ke (`37be304`, VERIFIED-RUNTIME). Update passed, DLL age 3.5 s. Manual 5 reached the big wall in 34 s. Log 20261213-101401. All three glides and four swings had zero WS_FACE_FALL_UNDO lines. At 01:16:42.855 UTC upward entry 10.26 m/s, moved 10.04 m in 59 ticks. Downward from y=51.19 and 70.70 at 01:17:25.172 and 01:18:52.165: entry 10.06 and 10.10, moved 7.02 and 7.36 m vs 2.90 and 3.77 in -094728, y velocities at Land -10.46 and -10.94 vs -0.18 and -0.20. Continued walking on the wall after all three.
- Downward Shift held through 01:20:16.346 and 01:21:08.512: two separate 5.79 s swings, each released only on key up. Both swung back at about 14.5 m forward, finished about 2.9 m forward, then made contact after 0.667 and 0.656 s. Compare to a matched ground input and investigate early release on the upward route.
- At 01:22:27.117, downward with an explicit 260 ms Shift break: first swing 10.36 m/s, 13.84 m displacement. SwingJump 28.340, second entry 28.628 (+0.288 s) with 8.38917 m/s. Second displacement 25.65 m, last sample 24.18 forward, 0.00 lateral. No game_fall_ended. Contact t=1.176, same_surface after 156 ms, stable idle at (-212.51,1.91,107.92).
- M21kf (HYPOTHESIS): log -100206 showed Swing restarting with zero velocity at the same point 2, 15 and 16 ms after entry from Jump. Reuse only an ordinary jump's original velocity on zero-request retries within 50 ms, after at most one swing tick and under 1 cm movement on the same face. The deadline never extends. Check jump_retry and restart_speed on repeated starts.

## 2026-12-13 M21ke: preserve downward movement during native flight

- M21kd (`ff69aa1`, VERIFIED-RUNTIME). Update passed, installed DLL age 2.2 s. Save 1 automatic still at 79%, timestamp 09:48. Manual 5 to big wall in 35 s. Log 20261213-100206. At 01:04:34.702 UTC first swing entry carried 10.84993 m/s, but three exits after 1, 0 and 1 ticks within 16 ms lost the speed. All three at the same position and still in Swing. First sustained swing 199 ticks, 25.41 m from zero. Check same-state retries.
- First sustained release 01:04:37.399. Lateral speeds relative to jump direction were about -0.1 m/s at last sample, native exit and estimated handoff. Next swing at 37.616 (+0.217 s), prepared=actual=4.53204 m/s, peak 22.17, moved 43.23 m. At t=2.67 s forward 41.95 m, sideways -0.31 vs -12.40 in -093132. Second release also kept lateral speed near -0.1. No early game_fall_ended. At 43.391 no_ground_cancel at t=3.01 and plane_d=-55.8, then world gravity and ground idle at (-240.29,9.25,111.00). Retest release after a clean start and review the cutoff.
- VERIFIED-RUNTIME: WS_FACE_FALL_UNDO speed_over_9 during downward wings in -094728, 32 logged corrections totaling 5.149 m at 00:50:38 UTC and 26 totaling 4.279 m at 00:52:02. Upward glide had none. Downward swing at 00:34:49.675 in -093132 reached the 100-line limit, 45.004 m of logged corrections.
- M21ke (HYPOTHESIS): the first move in a frame passes native flight through, but subsequent calls still undo fast world-down movement as walking falls. Preserve game y only if the current swing or glide still owns the frame, with no transfer. Retest wings both ways, downward swing, contact and walking.

## 2026-12-13 M21kd: keep the last measured swing velocity

- M21kc (`39bcd03`, VERIFIED-RUNTIME). Update passed, installed DLL age 4.5 s. Manual 5 reached y=17.55 in 35 s. Log 20261213-094728. At 00:49:56.721 UTC both glide speeds were 0.5 m/s before carry. Entry 10.14924 m/s, first step up 0.174 m, moved 9.68 m in 59 ticks vs 2.67 m in -091617. Land, continued up to y=51.22. Downward at 00:50:38.290 and 00:52:01.987 entries 10.16271 and 10.09518 m/s. First steps down 0.190 and 0.172 m. Moved 2.90 and 3.77 m in 49 ticks, both reached Land. Actual y stopped at 38.041 and 55.747 while requested steps still pointed down and cuts stayed zero. Inspect downstream movement and clearance.
- At 00:52:53.365, SwingJump to glide at +0.218 s: v_plane=8.247, v_u=-2.615, glide started with only 0.5 m/s. No ordinary jump carry as intended. The wall ended, height changed from 3.08 to 17.02 to 9999999. Glide continued along rotated gravity after input release, reaching (-561,490,1070) before test shutdown. Close the glide explicitly with F in short test sequences. Check zero-like SwingJump entries separately from healthy fast entries. Do not assume Wings ends on releasing W.
- Logs -084913, -085349 and -093132: first swing release had nearly zero lateral motion, but the next movement estimate gained +3.1, -2.9 and -3.6 m/s respectively. In -093132 at 00:34:06.501 UTC release v=(8.80,4.77,-3.42), then at .516 estimated v=(3.90,6.35,-5.36). Actual vs simulated velocity can differ greatly on collision (00:34:54.594, -37.61 vs zero in y).
- M21kd (HYPOTHESIS): exclude the first displacement in SwingJump from the swing velocity estimate if an earlier valid sample exists. Check lateral velocity, repeated forward input, speed, contact, and obstructed release. Keep the original estimator for other transitions and for a swing with no previous sample.

## 2026-12-13 M21kc: ordinary jump to wings

- M21kb (`69ef813`, VERIFIED-RUNTIME). Update passed, installed DLL age 2.8 s. Manual 5 reached y=19.14 in 34 s. Log 20261213-093132, 00:34:04.345 UTC: swing 1 from_jump=1, prepared=actual=10.46305 m/s, tick 4 speed 10.32, moved 24.80 m in 163 ticks. SwingJump at 06.516, swing 2 at 06.715 with 7.43397 m/s. Peak 21.98, moved 43.66 m. Last sample 38.57 forward and -12.40 lateral relative to jump direction. Swing 3 at 09.707 with 8.77721 m/s, moved 3.08 m. Contact t=2.972, 26.2 degree transfer to idle at (-273.33,105.72,96.23).
- Downward chain 00:34:48.783 UTC: 6.74, 7.56 and 9.77 m/s on entry. Third swing ground height reached 30.28 m. At 4.83 of 4.94 s travel was 2.62 m forward, 2.52 sideways and -27.67 normal despite reported speeds up to 44.25 m/s. Check obstruction and framing. Contact t=0.373 and idle at (-301.20,92.17,92.00).
- Downward repeat at 00:35:40.460 UTC: entries 10.46, 6.29 and 7.53 m/s. Contact_abort t=0.199 at the second start, landing re-pin disarmed by flight_takeover. Swing 2 traveled 5.32 m forward, 11.16 sideways by 2.92 s. Swing 3 ended in contact t=0.639, same_surface then idle at (-301.20,60.39,93.62). No early game_fall_ended. Entry speed verified, steering still open.
- M21kc (HYPOTHESIS): reconstruct ordinary jump velocity for wings as for swing when both glide velocities are below 1 m/s and the jump has over 2 m/s planar speed. Check jump_speed, initial displacement, steering and landing both ways, plus an already moving glide from SwingJump.

## 2026-12-13 M21kb: carry an ordinary jump into swing

- M21ka (`6a0ef06`, VERIFIED-RUNTIME). Full update succeeded, DLL age 2.4 s. Save 1 automatic entry showed 79% Spectacular again. Manual 5 reached the wall in 34 and 36 s after the position check. In log 20261213-091212 swing 2 began at 00:14:48.666 UTC (+0.208 s, 3.57389 m/s). Displacement 43.40 m, lateral component 0.12 m at the last sample. Contact t=3.647 then a 21.6 degree landing transfer at 00:14:55.359. Idle varied by about 0.12 m in x. A later run across that wall went over the edge and triggered no_ground_cancel at t=3.00, plane_d=-76.4. Check the automatic cutoff against the owner's gravity requirement and the original M21gx out-of-map case.
- Log 20261213-091617: upward and downward jump speeds of 10.21 and 10.06 m/s in the plane, but both glides started with about 0.5 m/s almost entirely along the normal. Glide displacements 2.67 m in 53 ticks and 2.21 m in 48 ticks. Both led to Land and locomotion. No walk re-pin during either glide. Check glide entry speed separately.
- Downward sprint jump at 00:21:01.911 UTC, speed 10.205 m/s. Swing 1 at 02.160 had zero velocity, swing 2 at 03.392 carried 5.70739 m/s. Swing 3 via 0xB44BA00 then Fall at t=1.088 received zero, outside the M21js window, while the face fall still had v_u=-29.960 and v_plane=1.535. No walk re-pin or no_hold in the chain. Contact after 2.227 s, landing transfer after 156 ms and idle at (-270.28,33.35,146.40). The original -085349 corner was not reached.
- M21kb (HYPOTHESIS): carry the current face jump planar and gravity velocities into the first swing when the request has no velocity. Reuse the bounded initialization check and exclude stop hops, zips, dash and stale jumps. Check from_jump, entry speed, travel and landing.

## 2026-12-13 M21ka: keep walk re-pins out of native flight

- M21jz (VERIFIED-RUNTIME, 20261213-085349): 23:56:45.341 UTC, walk re-pin by 10 degrees during swing. At .356 the swing ended with no_hold. The transfer entered hold with air flag 2 and 6.408 m to the ground.
- M21ka (HYPOTHESIS): the pinned release handoff allowed a walking surface change during flight. Reset the stable probe interval and discard any previous landing arm while swing or glide owns movement. Leave parkour, walk and post-release contact active. Check for an uninterrupted downward swing, glide and subsequent landings.

## 2026-12-13 M21jz runtime and shorter test route

- Test kit: do not confirm the load automatically. Four down inputs selected manual 2 during the old-route check. The automatic save showed 75%. A screen check, two more down inputs and another check confirmed manual 4 at 79%. Loaded the original position in -085952. The manual 5 route refuses that position before sending keys. No existing manual save was overwritten or deleted.

- VERIFIED-RUNTIME (`2db8a55`). Update-WS passed, installed DLL age 2.2 s. Created Save 1 manual 5 at 08:48 JST in the empty new-data row near (-203.68,0.85,113.02), log 20261213-084218. Manual 1-4 still listed. In -084913 and -085349 it loaded at (-194.565,7.442,117.654). The automated run took 38 s from the spawn check to pinned idle on the big wall (08:54:47-55:25 JST). Manual 4 took about four minutes just to reach the street approach in -084218.
- Log 20261213-084913, 23:52:10.539 UTC: swing 2 at +0.193 s with initial=0 and prepared=actual=6.78159. Displacement 43.87 m, contact t=2.295. Steep re-pin refused at 23:52:15.815 for n=(0,0,-1), 44 swaps in 3187 ms, hang_cancel_like_b and ordinary street landing. Neither side_slide nor corner_support. Inspect the contact probe before deciding whether to continue flight.
- Log 20261213-085349, 23:56:00.940 UTC: swing 2 at +0.200 s, initial=0.00686223386, prepared=actual=6.68745, carried=1. Peak 21.90 m/s, moved 43.24 m. First contact at t=3.204, later a 21.2 degree transfer and pinned idle on glass. Neither chain had an early game_fall_ended. Relative to takeoff, the last sampled lateral displacements of swing 2 were +11.94 and -11.78 m respectively. Restart precision is verified, steering remains open.
- On the downward attempt from (-273.33,102.37,94.57), a walk re-pin started a transfer at 23:56:45.341 while native swing was running. The swing ended at tick 87 with no_hold. The subsequent SprintMount (0xB453400) stopped and the watchdog cancelled WS at 23:56:49.737.

## 2026-12-13 M21jz: check residual speed at motion start

- M21jy (`bd86f6b`, VERIFIED-RUNTIME, log 20261213-082518). Full update passed, DLL age 3.3 s. Big wall, y=19.26. SwingJump 23:30:49.636 UTC, swing 2 at .839 (+0.203 s). The fall ended as swing_takeover with 6.137 m/s in the plane and -2.330 m/s normal. No game_fall_ended. Prep had (-1.07,5.32,3.69), but start had (-0.00,-0.00,0.00), carried=0. Speed was 1.47 at tick 4, peak 21.95 m/s, displacement 41.76 m. Both attach samples moved 6.50 m once. Contact t=1.904, shallow transfer 21.2 degrees after 156 ms to x=-216.71, pinned idle.
- Downward swing there moved 5.73 m over 409 ticks and reversed direction in mid-swing. Contact t=0.686. A normal jump beside the corner at z=139 returned to the face and locomotion then idle. Neither corner_support nor side_slide occurred. The target corner at x=-288.6 was not reached.
- M21jz (HYPOTHESIS): the initializer can leave a tiny velocity that fails the exact-zero result test. Preserve the exact-zero request gate. Only replace an initializer residual below 0.01 m/s when a prepared velocity of at least 0.10 m/s exists. Keep exact-zero behavior and the 30 m/s cap. Log restart_speed before and after the existing write, including the initial magnitude at higher precision.
- Direction comparison (OBSERVED-CORRELATION): in 20261213-023456 with hold=0 and forward held, the sampled facing changed about 0.6 degrees between 17:43:33.816 and 34.360 around the 34.010 restart. This was an airborne transition out of WS. With hold=1 in -080458 at 23:14:15.068-15.609, the corresponding angle was about 75 degrees with the same stick. These are different routes. Test slow restarts with held direction and check steering separately.

## 2026-12-13 M21jy: look for support beside a steep wall

- M21jx (`473b39a`, VERIFIED-RUNTIME, 20261213-080458). Update-WS passed, Install mods refreshed the DLL (2.5 s). Section 6 from y=17.12. SwingJump 23:10:49.057 UTC, second start at .267 (+0.210 s, carried=1, 6.94 m/s), swing_takeover t=0.210. No game_fall_ended. Swing 2 reached 21.77 m/s at tick 100 and moved 43.66 m. Contact t=3.281 then pinned at (-269.25,100.15,96.80). Both sampled attaches moved 6.50 m inward, then held steady. The local targets were 7.50 m below the requested points. Whether this difference causes the shift remains untested.
- Downward chain 1 reached three swings, then contact t=1.001 and same_surface, ending at (-276.80,77.30,60.27). LB took two corners on the way back. Chain 2 from (-270.01,99.66,85.98) with no LB moved toward positive z this time. After three swings and two takeovers, contact t=1.645 at 23:14:21.517. No side_slide logged, so the original graze is still open. Landing re-pin expired at 23:14:23.032 after mixed_normals. At 23:14:24.723-25.332, seven normals (0,0,-1) had projected capsule distance 0.15 m and two (1,0,-0.002) had 0.85 m. Eight swaps in 1.50 s, hang_cancel_like_b, then ordinary ground at y=71.
- M21jy (HYPOTHESIS): during a landing without LB, a near-aligned wall at capsule distance can support the hero even when a much closer perpendicular side accounts for most of the samples. Require two coherent groups, 2-4 supporting normals, the existing 150 ms stability check and no active transfer, pivot or blend. Look for corner_support, shallow transfer, idle and no hang. Unit coverage includes the recorded geometry and rejected inputs. Runtime pending.

## 2026-12-13 M21jx: distinguish a side push from landing support

- VERIFIED-RUNTIME (M21jw log 20261213-043414, 19:42:45.272-50.612 UTC): after the downward chain the face normal was (0.986,0,-0.166). Contact at a projected push of 0.0472 m led to a steep re-pin refusal for (0,0,-1). Two further contacts had the same refusal, then hang_cancel_like_b. No LB input.
- HYPOTHESIS: a wall almost parallel to the fall path pushed the hero sideways. The component of that push along face up could trigger the landing probe. In a clean fall without LB or an active transfer, slide for one step only when a near-vertical probe confirms a steep wall and the horizontal correction points along its normal. Preserve tangent motion and the existing face gravity. Check side_slide, ordinary landings, repeated swaps and any later cancellation.

## 2026-12-13 M21jw repeat after restarting the game

- VERIFIED-RUNTIME (`6b04b6d`, log 20261213-044444). Same test save and section 6 big wall input from y=20.42. Both swings logged matrix_reused at tick 1. First swing 24.62 m in 205 ticks. SwingJump at 19:52:05.672 UTC, second start at .897 (+0.225 s, carried=1, 6.48 m/s). The fall ended as swing_takeover at t=0.212. No game_fall_ended in this log.
- Swing 2: 21.85 m/s at tick 100, 19.24 at tick 200, 43.50 m over 226 ticks. The first attach shifted 6.49 m, then all remaining 25 samples agreed to log precision. The late stall did not recur in either M21jw big wall run. The initial shift remains.
- Final face fall reached contact after 3.388 s at 19:52:12.060 UTC. A face transfer followed, with pinned idle on glass at (-273.47,103.98,98.03) by 19:52:13.199. Position remained stable for over 50 s and the game window showed the hero standing on the glass. Keyboard runs do not establish controller feel or frame-by-frame visual smoothness.

## 2026-12-13 M21jw runtime: sustained swing and follow-up landings

- M21jw (`6b04b6d`, VERIFIED-RUNTIME, log 20261213-043414). WSL quick check, walk-off test and Update-WS passed. Install mods refreshed the DLL (3.1 s). Section 6 on n=(0.932,0,-0.362) from y=19.17: two swings, both matrix_reused at tick 1. First displacement 25.04 m in 190 ticks. SwingJump at 19:41:02.975 UTC, swing 2 at 19:41:03.194 (+0.219 s, carried=1, 6.76 m/s), then swing_takeover at .206. No game_fall_ended in the chain.
- Swing 2 reached 21.90 m/s at tick 100 and 19.46 at 200, moving 43.79 m over 232 ticks. In M21jv from y=16.71 it reached 0.71 m/s at tick 100 and moved 5.95 m in 322 ticks. The computed world attach in M21jw moved once by 6.50 m along the normal, then all 26 later samples matched (-192.67,71.36,87.83) at log precision. In M21jv it moved as much as 32.44 m from the initial sample. Check the one-time shift and repeat before closing the stall. The two starts and paths differed.
- After swing 2, face fall reached contact at t=3.265, then a second release with no input reached contact in 0.504 s. Transfer to another wall, pinned idle at (-273.34,102.99,96.28). M21jv check: at 19:41:11.317 the walk age was 5.33 s and v_plane=0.000. Two more idle releases at ages 4.88 and 6.71 s also had zero planar speed.
- Downward test 1: 406 ticks, 9.44 m displacement, speed 9.40 at tick 200, 1.26 at 300 and 7.24 at 400. Contact after 0.388 s. Downward test 2 from y=99.74: three swings with two swing_takeover events. The last two moved 18.06 and 16.89 m in the native move trace. Contact after 3.062 s. Without LB, steep_lb_not_held for n=(0,0,-1) at 19:42:45.442, 47.871 and 49.136. Two idle releases, Fall/JumpLandIdle swaps and hang_cancel_like_b at 19:42:50.612, then street landing. Preserve the owner's no-automatic-steep-wrap rule when investigating support and the pose loop.

## 2026-12-13 M21jw: avoid turning the same swing matrix twice

- M21jv (`1a28988`, VERIFIED-RUNTIME, log 20261213-041746). Full Update-WS passed and Install mods refreshed the DLL (2.7 s). The section 6 big wall chain started from y=16.71. At 19:23:51.261 UTC swing 2 began 0.221 s after SwingJump with carried=1, 8.45 m/s, followed by swing_takeover. No game_fall_ended. The final fall made contact after 0.686 s and the hero stayed pinned on the same wall for over 90 s. No idle release reproduced, so the stale carry change is covered by the native test only. Sampled positions still varied along the normal.
- Swing 2 moved only 5.95 m over 322 ticks. It peaked at 10.10 m/s, fell to 0.71 at tick 100 and was at 0.41 by tick 320. The world attach went from (-189.31,46.37,103.82) on tick 1 to (-203.88,37.87,128.41) at 16 and (-197.56,49.63,106.05) at 24. The raw local position stayed at (-195.37,46.37,106.17) over those last two ticks.
- M21jw (HYPOTHESIS): the native matrix refresh may leave the last turned matrix intact. If the 16 floats read back exactly match our last successful write, keep the world matrix rather than compounding the turn. Accept new transforms, including translation changes. Look for matrix_reused and check world attach stability, displacement, drift and landing.

## 2026-12-13 M21jv: expire old walking velocity at idle release

- VERIFIED-RUNTIME (M21ju log 20261213-035439, 19:06:52.706 UTC): a release after landing armed the wrap with source=carry, lb=0, speed=5.41, walk_age_s=6.65. The later fall began with v_plane=5.414. The walk age is a separate direction cache, not a timestamp for each carried sample.
- The walk-off selector had an upper time cutoff but no lower bound on sample age. M21jv (HYPOTHESIS) discards walking samples older than 0.5 s when input magnitude is at most 0.5. Keep held-input obstacle behavior and explicit swing/glide release velocity. The native walk-off test checks 2 and 415 idle frames at 16 ms, plus the existing held-input case. This targets stale speed only. The loss of support still needs investigation.

## 2026-12-13 M21ju runtime: wing clearance and ParkourPivot retest

- M21ju (`ba1164e`, VERIFIED-RUNTIME, log 20261213-035439). WSL quick check, full Update-WS and Install mods passed. DLL age 3.0 s. On the big wall n=(0.932,0,-0.362), gliding up from y=10.68 led to Land with ground_h=0 after 0.64 s. Continuing to y=36.88, turning toward (-5.1,14,-13.1) for a 2070 ms sprint, then walking 285 ms and using the section 6 upward wings input produced a 44.49 m glide over 199 ticks with no cuts. The reported height changed from about 6 m to over 41 m. A face transfer ended the glide, followed by Land and pinned idle at (-272.76,68.91,72.33).
- M21jr retest: traversed toward +z for 890 ms, turned down. From (-271.51,69.22,80.08) n=(0.940,0,-0.342), used the section 6 swing input downward. SwingJump at 19:03:44.032 UTC, contact_carried at t=0.120 with 18.65 m/s planar, Land at .184, then repeated flight_carry refusals through t=0.323. At .400 ParkourPivot entered after the window. The parkour takeover logged game_fall_ended at t=0.371, flag=2 and ground_h=-0.454 on exit. After 0.02 s of parkour, Fall, Land, a 20 degree re-pin and locomotion led to idle at y=17.60. No freeze or watchdog cancellation. The second swing did not start. This was a real contact sequence, distinct from swing-to-swing takeover. Inspect the corner and pivot before changing the time window.
- M21jt retest: direct swing to wings recorded wings_takeover at t=0.205 at 19:04:42.509 UTC and reached Land after 2.54 s. Later takeovers at 0.223, 0.189 and 0.533 s. From (-305.20,62.60,64.24) continued upward input barely changed y, ending at z=71.52.
- M21ju clearance: from there turn toward +z, sprint 900 ms, tap Space 150 ms, keep Shift for 3200 ms, release Shift, wait 180 ms, tap F 200 ms and keep W for 3500 ms. At 19:06:42.032 UTC the glide started at (-357.73,61.80,87.08). All four sampled X+0x440=9999999 frames had cut=0. At tick 117 the step along x was -0.351 m. At tick 143 live height was 3.38 m, then tick 150 limited -0.455 m to -0.205 m at the wall. This was the only cut over 150 ticks and 35.46 m. Land at 19:06:44.427, then pinned locomotion and idle at .786 of the next second.
- Separate idle issue: while stationary at (-386.76,61.42,115.00), the re-pin probes reported seven world-up normals and two +x. About 4.93 s after idle the state changed to Fall then JumpLandIdle, then Fall at 19:06:52.509 with no input. Face fall released at .706. M21gx no_ground_cancel at 3 s restored world gravity. Investigate the rim and loss of support. The glide itself reached Land.

## 2026-12-13 M21ju: current ground distance for wings

- M21jt (`13ff6ee`, VERIFIED-RUNTIME, log 20261213-033428). Update-WS passed. DLL age 2.5 s after Install mods. On the big wall at (-227.68,52.11,84.44), the section 6 wings input produced a normal jump and glide (walkoff=0), not the M21js edge leap. The glide lasted 109 ticks (1.39 s, 11.10 m). After exit into 0xB455050 came contact_abort at +0.008 s, Fall/Land swaps, slow_hang and hang_cancel_like_b at 18:41:39.347 UTC. This landing issue is independent of the new entry branch.
- Repeated the LB wrap to n=(-1,0,0), then two downward swings. Swing 2 carried (0,-5.37,17.14) m/s. On the switch to wings, the game started glide at 18:43:34.758, the contact probe landed at .768 and the native move recorded walkoff=0 at .770. At the first tick X+0x440 was 9999999 and X+0x6E0 was 50. The cached plane gave dist=-3.94, cutting the step to -0.050 m along x instead of letting it travel +0.011 m. The hero moved back to x=-244.07, with dist=0 and cut=1 still sampled at tick 1432. No ground was reported.
- Closed and reopened wings. At 18:44:09.063 UTC the active fall ended as wings_takeover (t=0.550, v_u=-18.894, plane_d=-4.837), with no game_fall_ended. Closing wings again produced a face fall. M21gx no_ground_cancel at 3.00 s (-76.5 m) restored world gravity. The hero landed on the street. The original edge-leap setup still needs a direct retest.
- M21ju (HYPOTHESIS): use the game's current X+0x440 when applying the glide step limit. Keep the old plane only on unavailable or invalid readings. Verify no forced correction over empty space and landing on a measured face.

## 2026-12-13 M21jt: wings takeover during an edge fall

- M21js (`95922a6`, VERIFIED-RUNTIME, log 20261213-031537): Update-WS passed and Install mods refreshed the DLL (5.2 s). Section 6 from height 18.44 on n=(0.934,0,-0.357) produced five swings, four SwingJump restarts with carried=1 and swing_takeover, no game_fall_ended during the chain. Swing 2 started at 18:20:56.453 UTC (+0.212 s) at 10.50 m/s, reached 11.11 at tick 4 and moved 5.59 m in 48 ticks. Swings 4 and 5 lasted 18 and 22 ticks. Contact at 18:21:01.068 after 0.445 s of face fall, back to pinned idle on the same wall.
- Edge test: moved across that wall to (-227.96,51.52,84.60), turned up and used the section 6 wings input. Edge leap at 18:22:19.199 UTC. At 18:22:20.244 WingsuitGlide took over an active fall (t=0.626), logged game_fall_ended and moved the plane to the hero. Glide exited with zero ticks, flag=2 and ground_h=0.197. After contact_abort came Fall/Land swaps, stuck_release at 18:22:23.281 and cancel_by_B at 18:22:24.851 without a B input. The hero fell to the roof at y=53.15.
- From the roof an LB wrap took the hero from n=(0,0,-1) to (-1,0,0) at (-239.89,57.42,103.49). Downward chain: seven swing entries with six takeovers. The second started at 18.18 m/s. The one Fall restart was at +0.940 s, outside the new window. No short Fall restart or ParkourPivot reproduced. Substantial sideways drift (z=103.49 to -12.07), contact after 1.504 s on another wall. Pinned idle x samples alternated between -192.000 and as far out as -192.284 at fixed y=27.726 and z=-12.070. Check actual visual motion separately.
- M21jt (HYPOTHESIS): use the M21jq handoff for WingsuitGlide too. Check for wings_takeover, plane continuity, glide duration, state changes and actual contact. The near-wall glide may still end early.

## 2026-12-13 M21js: carry through an intermediate Fall

- M21jr (`b82c074`, VERIFIED-RUNTIME, log 20261213-025431). Update-WS passed and Install mods produced a DLL 2.5 s old at verification. The edge leap took a different route, ending on n=(1,0,0). Two downward chains there did not encounter ParkourPivot or reason=flight_carry. The M21jq pivot case is still unverified.
- Near the edge, swing 2 at 18:03:46.586 UTC had 0.70 m/s from the initializer, so the zero-only guard left it alone. Contact at t=0.205 followed 3 ms later. Swing 2 moved 2.06 m in 402 ticks, then released and reached contact after 0.465 s. The stall persists.
- Farther along that wall at 18:05:20.063 UTC swing 2 carried (0,-5.40,19.23) m/s and ended after nine ticks. At 18:05:20.206 the swing released into 0xB455050, then Fall at .329. Swing 3 started at .351 with zero velocity despite 3.75 m/s planar flight speed. This chain ended on the wall by contact at 18:05:25.908. Neither downward chain produced game_fall_ended.
- M21js (HYPOTHESIS): allow a zero-request swing from Fall to use a released swing's velocity within 0.35 s. Preserve the SwingJump window and exclude ordinary falls and released glides from the new route. Inspect the preceding state, carried speed, short releases and final contact.

## 2026-12-13 M21jr: ParkourPivot during a released flight

- M21jr (HYPOTHESIS, log 20261213-023456 at 17:43:30.562 UTC): while the existing 0.35 s carry window is active, defer the Land-to-ParkourPivot request for a released flight with planar speed above 2 m/s and LB up. Check for reason=flight_carry, followed by contact or continued travel. If the request recurs after the window, inspect contact and pivot motion before considering any broader change.

## 2026-12-13 M21jq runtime: swing, wings and edge leap

- M21jq (`a217369`, VERIFIED-RUNTIME, log 20261213-023456). Full Update-WS passed and Overstrike installed MSM2-WS-v0.1c48.script. The DLL was 2.4 s old at verification. At height 18.06 m on n=(0.932,0,-0.362) the section 6 input produced six swings. All five restarts carried velocity and ended the previous flight as swing_takeover. No game_fall_ended during this chain. Swing 2 began 0.214 s after SwingJump at 11.34 m/s, reached 12.03 m/s at tick 4 and moved 6.05 m in 57 ticks. The plane stayed on the wall at takeover. After the last release, contact at 17:40:41.567 UTC ended 0.484 s of face fall and the hero returned to pinned idle on the same wall. Swings 3-5 were short (22, 22 and 18 ticks), with lateral drift. One run does not establish that the late stall is fixed.
- At 17:41:19.825 UTC the next upward sprint reached the edge before the intended wings input. The game allowed edge leap 0xB44F4C0, followed by face fall and contact at +1.797 s from release, then Land and locomotion on another wall. On that wall, downward and upward wings glides lasted 0.636 and 0.607 s. Both entered Land with flag=0, ground_h=0.008, then locomotion and idle. No Fall/Land swaps in either trial. The earlier intermittent issue remains open.
- Separate downward swing on n=(0.941,0,-0.337): at 17:43:30.304 UTC SwingJump led to Land at +0.154 s during active flight. ParkourPivot (0xB450DC0) started from Land at +0.258 s via same_face. The parkour takeover logged game_fall_ended at +0.262 s. The hero stayed fixed despite forward input until M21em cancelled the hold at 17:43:32.068. This case did not reach a second face swing. Recheck premature pivot entry during released flight.

## 2026-12-13 M21jq: keep the face plane through swing takeover

- M21jp (`fab6b8c`, VERIFIED-RUNTIME, log 20261213-021917): swing 2 began at 17:25:26.840 UTC with carried=1, v_game=(1.50,-6.44,3.86) m/s, 7.05 m/s at tick 4 and 8.75 at tick 20. It slowed to 0.47 m/s at tick 120 and moved 5.97 m over 330 ticks (4.264 s). No extra shift was visible in the sampled tick 15-45 records. Final release reached the same wall by contact after 0.706 s. Initial velocity is restored in this run. The later stall remains open.
- M21jq: 13 ms after that second start, the native move took over a flight 4.09 m off the wall. The landing branch moved the reference plane out to the hero for one frame and logged game_fall_ended. End the flight as swing_takeover and preserve the measured plane. Check the event, plane continuity, speed, late stall and subsequent release to contact.

## 2026-12-13 M21jp: initialize the chained swing's motion

- M21jo (`afe3178`, VERIFIED-RUNTIME, log 20261213-020403): five swings, ending in a 2.656 s face fall to contact on a different wall. Swing 2 prepared (-5.65,5.17,3.76) m/s at 17:09:06.714 UTC. The initializer returned zero, speed was 0.99 m/s at tick 4, and displacement was 4.15 m. Swings 3 and 4 lasted just 18 and 19 ticks. Supplying the start parameter alone did not preserve speed.
- M21jp (HYPOTHESIS): if the initial request and initialized velocity are both zero during a carried restart, apply the bounded, rotated flight velocity once in the existing swing velocity field. Inspect carried, readback speed, tick 4, later displacement, exit and face contact.

## 2026-12-13 M21jn and M21jo: carry speed into the next swing

- M21jn (`ea65942`, VERIFIED-RUNTIME, log 20261213-014639): Update-WS passed and Overstrike installed v0.1c48. On the big wall, three swings ran for 79, 172 and 149 ticks. The first SwingJump at 16:53:17.523 UTC passed the next check at +0.229 s (opened=1, hunt=1, ret=1). Swing 2 started at zero speed despite 5.756 m/s of planar travel 36 ms earlier. At +0.241 s the native move took over the flight and logged game_fall_ended. This event followed the zero-speed start by 12 ms. The last release reached contact after 0.651 s.
- M21jo (HYPOTHESIS): use the released flight velocity for the frame and motion start when SwingJump requests exactly zero within the first second of active flight. Reject invalid or excessive speed. Test the second swing's game velocity, subsequent travel and face contact. If the request reaches preparation but the game still starts at rest, check the motion initializer.

## 2026-12-12 M21jm: chained-swing runtime check

- M21jm (d9b64d6): Update-WS completed (exit 0, M21jm PASS) from a3510e9, including d9b64d6. Overstrike installed MSM2-WS-v0.1c48.script and the DLL was 3.6 s old at verification. Big wall keyboard test (log 20261212-115607, VERIFIED-RUNTIME, two attempts): the sustained swings lasted 82 and 73 ticks and entered SwingJump at 03:03:20.489 and 03:04:35.803 UTC. Neither produced game_fall_ended at about +0.2 s. Both entered face fall via world_down_window_acceleration, ended that fall at face_transfer and reached Land with hold=1 and face_state=pinned at +0.944 and +0.919 s. No post-SwingJump swing began while Shift was held, so entry speed remains unverified. The second attempt also logged several 0-1 tick starts before its sustained swing.
- M21jn: in log 20261212-115607, both SwingJump intervals showed the swing check returning 0 before the point search, with bit 31 set and 2.43-4.08 m of ground height (VERIFIED-RUNTIME). Apply the existing scoped swing-start gate and point search in SwingJump while the face walk-off is active. HYPOTHESIS: the point search can run while the first swing still carries speed. At runtime, check opened=1 and hunt, then a second swing start with speed before landing. If the check opens but the start still fails, inspect the next failing gate. MinGW compilation and M21jn source assertions passed. Runtime check pending.


## 2026-12-12 M21ja-M21jg: swing and wings on a wall, second round

- M21iz (arc clearance) result (log 20261212-073526): the swing still reached the wall 0.45 s in and ended in a landing after 36 ticks (VERIFIED-RUNTIME).
- M21ja (`c02e78f`): during a face swing the hero is kept 1.2 m off the face (was 0.05 m). M21jd (`e01c343`): within that distance the swing's velocity into the face is dropped. Result (log 20261212-075626): the swing ran 57 ticks; after the landing, swings that started right at the face ended within 0-22 ticks.
- M21je (`dd76330`): no made-up swing point less than 1 m off the face.
- M21jb (`c02e78f`): a glide may reach the face (gap 0). A glide kept 0.05 m off slid along the wall for 2 s; with gap 0 it landed after 0.4 s (two runs, logs 20261212-075626, -081242). M21jc: the glide's landing check reads X+0x6E0, which counted the height above the wall (1.77 -> 0.10 m) (VERIFIED-STATIC + RUNTIME).
- M21jf (`81cfe72`): per-tick swing trace. Result (log 20261212-083426): each tick the hero moved along -n by an amount growing 0.02 m a tick (0.30 m in the last one), outside the swing's step. It began with `WS_GRAVITY_FORCE_REAPPROACH d=2.119` 0.2 s into the swing: the hold's REAPPROACH unpinned the hero and its own fall pulled him into the face (VERIFIED-RUNTIME). An M21jf clamp on 0x13364B0 was dropped before testing: that hook is the facing output.
- M21jg (`e96e308`): REAPPROACH waits while a native move (climb, swing, wings) runs. Result (log 20261212-085534): no extra move into the face (extra_n 0), the hero stayed 1.6-3.4 m off the wall for the whole swing (cuts 0), 76 ticks, 5.5 m up the wall, then SwingJump, fall and landing on the wall. Wings still land (0.65 s).
- M21jh (`a6de93f`): the made-up swing point uses the game's ground height (X+0x440 along the turned gravity) instead of the hold's plane, which is moved out to the hero at the end of a swing. Result (log 20261212-091133): swings chain while Shift is held (4 swings in 6 s).
- M21ji (`f5d9524`): swing and glide planes also come from the game's ground height. Result (log 20261212-092919): chained swings no longer clamped (cuts 0), but swing 2 hung for 4 s.
- M21jj (`e91764f`): during a swing or glide the hold's plane is kept on the real face (game ground height below the hero). Swing 2 had begun in the pinned hold, which kept the hero on its moved plane and stepped the plane out after him. Result (log 20261212-094600): swing 2 falls in the game frame again but moves little (0.6 m) and ends after 40 ticks.
- M21jl (`ec81dcd`, log 20261212-103005, VERIFIED-RUNTIME): log-only swing track and release flags. At both releases byte +0x719 = 0 and +0x4F4 ~1500, so the release came from the path check 0x133BCA0 or the input flag (sil), not from the other two flags. Swing 1: 70 ticks, speed up to 9-10 m/s, rope 25.9 -> 23.6 m. Cause of the hanging second swing: 0.2 s after the swing jump (hero flying 8.25 m/s up the face, 3.3 m off it) the walk-off quiet landing (`land reason=game_fall_ended`) pinned him in the air with speed 0; swing 2 started at rest, was pushed back ~0.03 m a tick along the wall by something outside the swing step, and its speed collapsed.
- M21jm (`d9b64d6`): a flight released from a swing or glide (FaceWalkoff::flight) is not ended by the quiet landing for 3 s; it ends by face contact. test_face_walkoff.py and the source asserts pass. See the runtime check above.
- M21jk (`a835fcd`): both swings end through the game's release check (0x13323E0 -> SwingJump, reason 255). Log-only hook on the swing path check 0x133BCA0, one of the release flags (VERIFIED-STATIC). Result (log 20261212-100354): MinHook refused the hook (`WS_FACE_SWING_PATH event=hook_bad mh=8`, MH_ERROR_UNSUPPORTED_FUNCTION), so no path log. Swing 1: 82 ticks, 6.5 m, cuts 0. Swing 2 (started at the top of the swing jump, v 0): 285 ticks, 3.6 m; after 0.5 s the game's displacement was a steady +0.01 m a tick along game up (toward the anchor) with |v| < 0.6 m/s, no plane steps and no REAPPROACH: the game's own swing dangles and reels in when it has no speed (VERIFIED-RUNTIME, one run; cause inside the game's swing not found).
- Next for the swing: find a hookable point for the release flags (the caller 0x13323E0 is hooked; read the flags after 0x133BCA0 returns, e.g. by checking +0x4F4 and the path result from inside srDetour), and decide how a swing from rest should start (a start speed, or anchors further ahead when the hero is higher).

## 2026-12-12 M21is-M21iz: web swing on a wall

- M21is (`469951e`): the swing start check 0x111BF60 left at once because bit 31 of TM+0x7C0 was set in a jump off a wall (0x90000000; the bit is also seen without the mod). It is cleared for that one call during a jump or fall with the face hold on. Result (log 20261212-050530): the point search is now asked (VERIFIED-RUNTIME).
- M21it (`7158bd5`): log of the point search 0xF49540. On a roof it gave point = base point +0xFBF4 plus (0, +0xFC24, 0), alt = base point, vec = surface normal, int 0 (VERIFIED-RUNTIME, one sample).
- M21iu (`c63efed`): on a wall the point search answers with a made-up point (in world terms "up" and "ahead"); the swing frame (M21ip) turns it into "out from the face" and "ahead along the travel". The swing starts on a wall (VERIFIED-RUNTIME, logs 20261212-055920, -061749).
- M21iv (`a64d75d`) / M21iw (`d3a6b2d`): the motion side of the swing starts 3 ms before the visible side, with the attach point in world terms and no matrix yet (VERIFIED-RUNTIME). The motion start now builds the face frame; the visible start uses it. Result: the motion runs in the face frame (event=start, samples).
- M21ix (`f9f50c7`) / M21iy (`dafb9e3`): the swing still ended after 14 ticks. Log: SwingJump came from the swing's own release check 0x13323E0 (caller 0x1332C3E). VERIFIED-STATIC: at 0x13325B4 it forces a release when bit 31 of TM+0x7C0 is set. The bit is cleared for that call during a face swing. Result (log 20261212-070917): the swing lasts until Shift is let go (3.8 s, 11.8 m), then the hero lands on the wall (VERIFIED-RUNTIME, one run).
- M21iz (`fd9d58d`): in that run the arc dipped into the wall after 0.4 s and the hero slid on the face for 3 s. The made-up anchor is now 25 m out, and its distance ahead is limited so that the arc's lowest point stays 0.6 m off the face (unit tested; in-game check pending).
- Web wings (same session, log 20261212-050530): one glide started 1.8 m off the wall landed on it after 0.4 s (first landing on a face, one run). Afterwards fall and landing swapped 5 times in 1.3 s (the known pose swap item).

## 2026-12-12 morning: M21ii ... M21iq

Numbers are degrees per drawn frame on the screen, taken from outside the game at about 1 kHz (VERIFIED-RUNTIME unless noted).

### Edge pivot and landing
- M21ii / M21ij: no step back of the hero and no camera jump when an edge pivot starts. The game's camera blender is called with `force=1` very often at distance 0; only a forced call with a real distance is a jump.
- M21il (DLL `7b315ab`, log 20261212-024743): a landing on an underside glides (`underside_glide`), at most 0.03 m per frame (was 0.51 m in one frame).

### Parkour over an obstacle on a face
- M21ik, M21ik-r1: the mod finds the step with rays and asks the game for its own climb; ledge data and ledge frame are replaced with the face's. The request is queued, the state starts about 45 ms later, so the data stays armed until then.
- M21im (DLL `7de9df0`, log 20261212-023748): the game flattened the hero's facing to the world's level plane and he left the climb sideways. The facing is replaced in 0x351DC70 while the mod's climb runs (`WS_FACE_VAULT event=facing`). Seen: the hero runs straight on up the wall.
- M21in, M21io (DLL `560fb3c`, log 20261212-030753): the camera's follow point ran up to 1.37 m ahead and came back in one frame. Its distance and speed are limited now (`WS_CAMERA_FOLLOW event=limited`). Climb over the 1.3 m step: 1.13 per frame (was 4.77).
- Post corner, same DLL (log 20261212-031533): the three frames of 4 degrees are gone.

### Left on these routes
- The hero is pushed out by 0.2-0.4 m two or three times at the post corner (n -0.63,-0.46,0.63); single frames up to 4.2 degrees.
- Recess beside the post: the game pulls the camera to 0.85 m; single frames up to 4.8 degrees.

### Web swing and web wings on a face (part E)
- Keyboard (VERIFIED-RUNTIME): swing = Shift held in the air; Space held in the air is the web zip; web wings = F in the air.
- M21ip (DLL `c2ecf92`): the game's swing runs in a frame turned so that the face's normal is its up. Two of its nine functions start with a VEX instruction that MinHook cannot decode; all nine stayed off (all-or-nothing install, VERIFIED-RUNTIME).
- M21ip-r1 (DLL `9eef99c`): own 8-byte trampoline for that start (`include/msm2/vex_hook.hpp`, unit tested). All nine hooks on (VERIFIED-RUNTIME).
- Swing on a wall: does not start (VERIFIED-RUNTIME, logs 20261212-034816 / 041716). M21ir log: the ground height check passes (1.7-8.7 m), but the swing point search is not even asked; one of three early gates in 0x111BF60 is closed. The next build logs the three gates.
- M21iq / M21iq-r1 (DLL `0486354`, log 20261212-041716): web wings start on a wall and glide along it (first glide on a face, VERIFIED-RUNTIME). MinHook refused the input step 0x14430B0 (status 8); the inputs are turned before 0x1444F60, its only following call.
- Left: the glide does not land on the face. It is held 0.05 m off it and its speed into the face grew to 9.5 m/s (M21iq-r2 removes that part; built, not run). Its landing checks read velocity and ground data in world terms (VERIFIED-STATIC, 0x1439CB0, 0x143F9C0).
- M21iq-r2: a glide in the face air is no longer ended and restarted by the native move tracking.

## 2026-12-11 night (2): M21hu-r1 ... M21ib

Built and checked in the game with DLL `b6fec33` (log 20261211-225031) unless noted:
- M21hu-r1 (VERIFIED-RUNTIME, 2 of 2): LB off the outer edge of a level underside wraps to the side face (`pivot_start source=level_face`). Screen: max step 5.45 deg; the real wall was 0.79 m inside the guessed plane.
- M21hv step camera: lean, return and commit seen on real 40 deg faces. A real step (ground, low wall, top) is not checked yet.
- M21hw presets and live reload: Comfort and back to Default applied within about 1.5 s (VERIFIED-RUNTIME).
- M21hx on/off switch: 2 presses do nothing, 3 presses toggle, OFF on a face ends like the cancel button, the vanilla wall run stays vanilla while OFF (VERIFIED-RUNTIME with F7). Pad button not tested.
- M21hy / M21hz game collision rays: hits are correct after about 16 ms; a ray that hits nothing never returns a result (VERIFIED-RUNTIME).
Written after that build:
- M21hz-r1: the look-ahead uses the hero's own velocity. M21hz-r2: a ray without a result after 45 ms is a miss.
- M21ia: the game's own parkour and web swing run untouched on a face (`FACE_PARKOUR`, `FACE_SWING`).
- M21ib: the wrap ends on the real wall found by a ray (`WS_RAYS event=pivot_wall`).

Finding (VERIFIED-RUNTIME, position samples at 1 kHz, runs w10 / post2): during a walk on a face the hero is, for about 10 ms of each 14 ms frame, lower than at the end of the frame. The gap grows frame by frame
(0.01 -> 0.17 m on a flat wall, 0.09 -> 0.35 m during a transfer) and then drops to 0 at once; the camera target follows the upper place. This matches single-frame hero jumps of 0.15-0.2 m.

### DLL `18886ea` (log 20261211-233734)
- M21ib (VERIFIED-RUNTIME, 1 run): LB off the underside's outer edge, max 1.40 deg per frame on the screen (was 5.45).
- M21hv on a real step (VERIFIED-RUNTIME, wall -> underside of a billboard -> billboard face): lean, commit, lean, commit. Two hero jumps were left (1.48 m, 2.5 m).
- Sudden close camera (VERIFIED-RUNTIME): after a wrap the hero stands 0.9 m deep in a recess, its side is in the line from the hero to the camera, and the game pulls the camera from 4.2 m to 0.7 m in 4 frames.
- Walk onto another face (VERIFIED-RUNTIME, older DLL): 0.15-0.22 m hero jump at each hold start.

Written after that build, not run in the game yet:
- M21ic: after a walk transfer the new hold is landed from its first frame (`WS_GROUND_ENTRY event=walk_pin`).
- M21id: the pivot corner must be a grounded point of the walked face; a true wall up to 1.2 m outward is used; grounded means up to 0.35 m.
- M21ie: the line between the camera and the hero's coming place is checked by ray; a blocked line turns the view (`CAMERA_CLEAR_VIEW`, log `WS_CAMERA_CLEAR`).
- M21if (log only): what the game's parkour sees on a face and on the ground (`WS_PARKOUR_PROBE`).

Parkour on faces (owner goal), VERIFIED-STATIC: the request for SprintMount / MountToVault (`HeroTransitionManager` slot 96, 0x1115320) takes the height as ledge.y - hero.y and the direction from x/z only
(limits 1.1 m and 2.25 m). `HeroFreeRunTargeting` (component +0x240) and its step-up check also build their sweeps along the world's Y. Ledge grabs use authored ledge data.
HYPOTHESIS: on a face the game therefore rates or places the targets wrong. The probe decides.

### DLL `d352c20` (log 20261212-001443)
- M21ic (VERIFIED-RUNTIME): `walk_pin` came at walk transfers; hero step at a transfer 0.10-0.14 m (was 0.15-0.22 m).
- M21id (VERIFIED-RUNTIME, 1 run): billboard step with LB, largest hero step 0.118 m (was 1.48 and 2.5 m).
- M21ie was faulty (VERIFIED-RUNTIME): the ray hit the hero's own body at 0.03-0.13 m and the camera turned by itself. Switched off by the ini for the rest of the run.
- New: 1.61 m backward jump 0.35 s after a pivot. Cause: the post-pivot anchor was still active on the next face.
- New: a diagonal exit off the underside took the travel direction as the wall and turned twice (89 + 72 deg).
- Step camera on the billboard step: lean, commit, lean, commit (15:27:09.68-10.28). Cause: the look-ahead of the next face was applied to the face the hero still was on. One frame moved 4.31 deg; cause UNKNOWN.

### Build `9483ffe` (installed 2026-12-12 00:44, runtime results in the next entry)
- M21if (log only): `WS_PARKOUR_PROBE event=request | targets`.
- M21ig: the post-pivot anchor ends with the next face request (`pivot_anchor_end ... next_face=1`); with LB a ray from beyond the edge finds the real wall (`event=edge_known`); the camera check starts 0.9 m
  from the look point, needs two blocked results and changes at most once per second.
- M21ih: the step camera looks at the face the hero is turning to, so a short step should end with `event=return`.
- Reusable findings (parkour internals, collision rays, camera, test method): deluxxxe-dev/MSM2-Wisdoms, `docs/MOVEMENT_CAMERA_MODDING_GUIDE.md` (pull request 2, merge pending).


# M21hu - travel direction on level faces (LB wrap off the cornice underside)

DLL of commit d2e6cdd, run 20261211-212624. VERIFIED-RUNTIME unless noted.

- Fourth LB+A run from the slope top (12:53:31-34.4): slope -> post face -> bevel -0.457,-0.764,0.456 -> underside 0,-1,0, then off the underside's left edge at x -189: `fall_kick started=0`,
  walk-off release 0.30 s later, wrap request 0.64 s after the game's fall. The hero was 1 m lower by then: no wall (h 8.358), WS cancelled, street. Up to 19 deg per frame on the screen.
- Cause (VERIFIED-STATIC + log `walk_age_s=0.96`): `faceBasis` has no up direction for a level face (|n.y| > 0.98), so `FaceWalkModel::observe` never records a walk there and `gfEdgeValid`
  stays false. Every LB wrap off such a face was late. Over all logs 55 of 58 `fall_kick` lines have started=0 (other causes included).
- Change: on a face with |n.y| > 0.95 the edge direction comes from the game's own steps (walk state, stick held, averaged, kept 0.3 s; log `level_face_walk`). `ledgeWrap` swings the hero off
  such a face with the M21fs pivot round the last grounded point (log `pivot_start source=level_face`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS.
- Runtime of M21ht, M21hu: not run yet.

# M21ht - no top try at an inner corner that faces the walker; runtime of M21hr

DLL of commit d2e6cdd, run 20261211-212624. VERIFIED-RUNTIME unless noted.

- M21hr PASS at the failing place (x -165.2, n 0,-0.391,0.920): the stand stays at y 8.8520 (was creeping to 8.965). The LB+A walk goes slope -> post face -> 45 deg chamfer ->
  35 deg face, no step through the underside and no cancel.
- LB+A from the slope top at x -170 (three runs, y 8.70-8.84): slope -> underside -> bevel -> upper wall, no stop. Measured once on the screen: max 1.33 deg per frame.
  The old stop at the post corner (x -182, y 7.75-9.1) did not come up in these runs.
- The stuck landing state after walking out from the slope did not come up: six short S/A/D presses, W, W+A, W+D, sprint W+D, all without LB, each back to walk and idle.
- W+A / W+D against the underside without LB does not slide sideways (0.00 m in 2.5 s). For comparison, on the street against a wall the game slides 0.29 m in 2 s. No change planned.
- M21hs: not triggered (no `overhang_push` line).
- New (12:43:51.239-.846): LB walk up-left on the chamfer into an inner corner (probe 5x -0.707,0,0.707 and 4x 0.174,0,0.985). The edge was taken as a top: 90 deg turn, `world_up_no_top`,
  back 0.33 s later. Over all logs with `top_probe` (21 requests with a result, 19 of them up): 4 tops were real, and their probe shows the same 9x old face as most failures, so the
  probe cannot tell a real top in general. Only the opposed side group is used.
- M21ht: a side group (>= 3) against the horizontal travel (dot < -0.3) next to >= 3 normals of the old face holds the hero at the edge (log `top_opposed_side`). Straight up still tries the top.
- Test tooling incident: a leftover route script mixed its keys into the title menu and a new game started (autosave in slot 4, empty before; left as is). Key scripts now take a lock and stop when the
  game's log changes.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS (the M21gr assert was updated: two stores of geSideFarMs).
- Runtime of M21ht: not run yet.

# M21hr - the push along a downward face is not a fall; M21hs - keep the push out of an underside; runtime of M21ho, M21hj

DLL of commit 7621524. VERIFIED-RUNTIME unless noted.

- M21ho PASS at its original case: three stops at the slope top without LB (x -170.91, y 8.79-8.80, n 0,-0.342,0.940): `event=held` each time, no `stuck_cancel`, no fall.
- M21hj / M21hp (top.sh 260.6): `walk_off_face_fall`, then a face fall released to the world, landing after 0.6 s. No way back, no swaps on the edge.
- Post corner with LB+A at y 5.4: passes the 45 deg chamfer (-0.707,0,0.707) and the next 35 deg face (-0.985,0,0.174) without a stop.
- New failure (run 20261211-204616 12:08:13-15.7), LB+A along the cornice slope n 0,-0.391,0.920 from y 8.96:
  - Standing, the game pushed the hero 0.168 m out along the normal every frame (0,-0.066,+0.155) and snapped him back. The fall guard undid the world-down 0.066 m,
    so the hero crept up the face (this is the idle drift that M21ho limits).
  - Walking, `FALL_UNDO speed_over_9` undid 0.13, 0.14, 0.26, 0.39, 0.51 m in five frames. The hero went through the underside (y 8.85 -> 10.0), no wall was found and WS was cancelled.
- M21hr: on a face with n.y < -0.1 the part of the step along +n is taken out before the guard and added again after it (log `event=normal_push_kept`).
- M21hs: on a face with n.y < -0.2, in the game's walk with flag 0/1 and |ground_h| < 0.6 m, a step under 0.6 m is not undone (log `event=overhang_push keep=`).
  HYPOTHESIS: the 0.13-0.51 m steps are the game pushing him out of the underside. The log line shows the whole step, the ground height and the flag.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS.
- Runtime of M21hq, M21hr, M21hs: not run yet.

# M21hp - no way back after a walk-off; M21hq - step back from a rim; runtime of M21hk, M21hl, M21hj

DLL of commit 3824f0b. VERIFIED-RUNTIME unless noted.

- Corners at y 43-44: LB walk 0.89 / 1.55 / 0.99, LB sprint back 2.87 / 1.47 / 1.44 deg per frame. The 2.87 is at the start of the run with the camera 1 m away.
- M21hk PASS: the sprint pivot ended 0.23-0.32 m off the wall and glided on; the 2.8 deg swing after the last corner is gone.
- M21hl: no two-frame slow-down at the pivot ends of this sprint (max step 1.47 / 1.44).
- M21ho: `WS_FACE_IDLE_ANCHOR` held twice at a normal stop (0.10-0.12 m); the stop stays smooth (0.126, 0.047, 0.036, 0.026, 0.012 m per frame). The slope corner itself not run yet.
- M21hj fired (11:14:29.684 `walk_off_face_fall`), but 0.37 s later the no-ground fall took the way back all the same and the hero swapped fall / landing on the edge.
  M21hp: a transfer that ended as a walk-off gets no way back any more.
- M21hq (11:19:28-31.938): the hero stopped on the very end of the cap (half of the capsule past it, game ground 5.7 m away, flag 2): fall / landing swaps for 1.5 s, hang way
  back, no wall, WS cancelled. Change: neutral stick, 0.6 s in fall / landing without moving 0.2 m, flag 2 and no ground within 0.75 m -> glide back 0.3-1 m to the
  place he walked on before (`rim_step_back`, two tries per 10 s).
- Standing on a raised strip the position alternates by 0.17 m along the normal inside a frame (game down, MOD back). Not visible: the hero on the screen moves < 2 px in 25 captures.
- Test tooling: keys went into the Windows search panel when it was in front (20:29-20:31). The key sender now sends nothing unless the game window is in front.
- M21hm, M21hn, M21hi, M21hh: not triggered in these runs.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS (two older assertions updated).
- Runtime of M21hp, M21hq: not run yet.

# M21hl - no slow-down at the pivot end; M21hm - next edge right after an inner corner; M21hn - short step over a ridge; M21ho - idle hero stays in place

DLL of commit 1782acd. VERIFIED-RUNTIME unless noted.

- Corner at y 35 (one corner): LB walk 1.27, LB sprint 1.16 deg per frame. LB walk at y 44-47: 1.04 / 3.14 / 0.91 / 4.50. The 4.50 is one frame in which the camera distance went
  3.47 -> 1.74 m; the turns themselves stay below 1.8.
- M21hl (runs of 784cad7, 10:05:00.26, 10:05:01.69): at the pivot end the hero slowed from 5-8 m/s to 3.4 m/s for two frames (2.4-2.7 deg). The pivot ended with half of the run speed
  and the carry began there. Change: 75 %.
- M21hm (10:32:42.84-43.99): LB sprint, inner corner onto a 2 m wide face. The auto jump request at its far edge came 0.18 s after the new hold (0.8 m past the edge). M21hg-r1
  refused it without starting the wrap, the re-pin window refused the fall 0.08 s later, the hero ran 2.2 m into the air: no wall, WS cancelled. Regression of M21hg-r1.
  Change: pinned, LB, flag 2 and no ground within 1.5 m pass both refusals; the last-grounded point is also kept during the glide.
- M21hn (10:38:44.134-47.763): 0.3 s step over the cap of the leaning wall. The stick was up 83 ms later, so the M21he-r1 rule did not count and the way back took him to the end
  of the slope: 8 fall / landing swaps, hang cancel. Change: a walk within the last 0.5 s counts as walking (also for M21hj).
- M21ho (10:54:20.146-23.451): inner corner of the cornice slope and its underside, no LB, stick released. The game's idle (ground_h -0.152, flag 1) pushed the hero 1.07 m up the slope
  through the underside in 0.35 s. No ground inside: `stuck_cancel` after 3 s, he fell to the floor inside the building (y 9.0) and the next WS began on the back
  side of a wall (n 0.985,0,-0.174). This is the old open item "stuck_cancel at the slope top"; M21gu (way back to the last grounded place) did not fire.
  Change: while pinned, idle and with a neutral stick the hero stays within 0.1 m of where the idle began (face plane only), log `WS_FACE_IDLE_ANCHOR`.
- Old area, LB+A from the slope at y 8.8 (10:52:54-53:07): slope, underside, bevel, chamfer, upper wall without a stop.
- M21hi, M21hj, M21hk: not triggered in these runs.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS (older assertions updated to the new expressions).
- Runtime of M21hl, M21hm, M21hn, M21ho: not run yet.

# M21hi - ground wrap with no wall; M21hj - walk re-pin past the end of a face; M21hk - glide for a small gap after a pivot

DLL of commit 784cad7. VERIFIED-RUNTIME unless noted.

- M21hg-r1: LB sprint back over the corners at y 43-44 (10:05:00-03): three pivots, the automatic jump refused at two of them, no hop, no automatic traversal, WS kept.
  In the run before, 0xB453400 was refused once (10:00:43.915 `reason=lb_auto_traversal`, the older M21ha rule).
- LB walk over the corners at y 43-44: 1.00 / 1.54 / 1.54 / 0.86 deg per frame. Sprint back: 3.00 (camera 1.05 m away) / 1.51 / 1.51 / 2.82.
- M21hi. LB ground wrap off a lip that sticks out (10:00:26.720, p -103.418,41.250,276.443): nothing under the new face (ground_h 4.6 -> 9.2, flag 2). The fall was
  refused for 1.5 s, the hero ran 5 m down an empty plane, flipped to an underside that is not there and was thrown 18 m.
  Change: a ground wrap with no wall within 1.5 m no longer refuses the game's fall (`ground_wrap_no_wall`).
- M21hj. Walk up the leaning wall at x -89.7 without LB (10:09:23.364 and 10:16:05.310, two spots): the re-pin took the 20 deg steeper top strip, the hero walked past its end in
  the blend, no wall, WS cancelled like B. The M21gf way back (`action=way_back`) is in no log of this folder: it needs the pinned flag, which is not set yet at the
  first frame of a hold. Change: the flag is not needed there, and with the stick held the face fall runs instead of the cancel (`walk_off_face_fall`).
- M21hk. The 2.82 deg frames of the sprint: the pivot ended 0.146 m outside the wall with the game already grounded (flag 0), so no glide ran and the hero swung 0.1 m across
  the wall normal in every frame for 0.3 s. Change: the glide also takes a gap of 0.03-0.3 m with a grounded hero.
- M21hh, M21hb-r1, M21he-r1: still not triggered (the M21hj cancel came first).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS (three older assertions updated to the new expressions).
- Runtime of M21hi, M21hj, M21hk: not run yet.

# M21hg-r1 - no automatic traversal during a transfer; M21hh - faster landing re-pin; runtime results of M21hb, M21hf, M21hg, M21ha

DLL of commit 077ddcb. VERIFIED-RUNTIME unless noted.

- M21hf PASS (run 20261211-183526, 09:37): two pivots with `overshoot=0.000` ended 0.26 / 0.21 m above the wall (was 0.83).
- M21hg fired (09:37:12.547 `reason=wrap_auto_jump`), M21ha fired for the first time (09:37:12.486 `lb_auto_traversal`). No hop along the wall in that wrap.
- New in the same sprint: 0.1 s after the next pivot start the game went into its automatic traversal 0xB453400 through the same gap (hold off during the transfer). It carried
  the hero 6 m off the face, 0xB4662B0 followed and WS was cancelled (09:37:14.026-.837). M21hg-r1: 0xB453400 is refused as well, and the 0.6 s also run from every
  face transfer.
- M21hb PASS (run 20261211-183909, 09:42:37.959-39.371): off the leaning top without LB, fall of 15.9 m, stop at the wall opposite (`down_face_hit graze=0 ground_h=0.134`), re-pin
  after 0.16 s, upright. Before: 220 m through buildings. The graze branch (M21hb-r1) has not run yet.
- M21hh (run 20261211-184320, 09:46:59.868): the same from the 29 deg slope (up 0.876,-0.482,0). The landing re-pin came 1.11 s late and the landing settle slid the hero 4 m up the wall.
  HYPOTHESIS: the probe was mixed on the window frames. Change: a landing takes a shallow group of >= 5 of 9 normals; 60 ms instead of 150 ms from a face leaning down; the
  skip reason is logged for landings too.
- M21he-r1: not triggered (no fall on the cap within 3 s of a transfer in these runs).
- Walk over the corners at y 42: 0.90 / 2.84 / 1.27 / 0.75 deg per frame. The 2.84 is one frame at the inner corner with the camera distance going 3.3 -> 2.7 m.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS (M21db assertion updated to the new expression).
- Runtime of M21hg-r1: see the entry above; M21hh: not triggered yet.

# M21hg - no automatic edge jump during an LB wrap; M21hb-r1 - a graze on the roof edge is no landing

Run 20261211-181634 (VERIFIED-RUNTIME, DLL of commit fe6807d):

- M21hg. LB sprint over the upper corner, 09:22:50.709:
  - The first auto jump request (0xB44F4C0) started the wrap and was refused. The hold ended for the transfer 2 ms later; the same request came again by the entry
    callback, which has no jump refusal, and the game went into its jump.
  - Camera sampler: hero y 44.09 -> 44.84 -> 43.36 within 0.6 s (the hop goes along the new wall, sideways for the camera), then the landing 0xB44FD00 held him
    51.30-52.40 with W pressed. The same 0.75 m hop is in run 20261211-171755 08:19:42.
  - Change: for 0.6 s after an LB edge wrap starts, 0xB44F0A0 / 0xB44F4C0 without a jump press is refused in all three callbacks (`reason=wrap_auto_jump`).
- M21hb-r1. Walk past the leaning top (up 0.972,-0.236,0) without LB, 09:19:59.765:
  - No fall through the building. At 09:20:00.013 a push of 0.08 m from the low roof edge counted as landing (`down_face_contact`), game ground 5.2 m away, flag 2.
  - He swapped fall / landing for 6.6 s, then the hang cancel ended WS.
  - Change: with flag 2 and the game ground > 1.5 m away the push is a graze, the fall goes on (`down_face_hit graze=1`).
- Walk with LB over the three upper corners at y 44.4: 1.20 / 2.51 / 2.43 deg per frame. The hero step is even (0.08-0.12 m); the camera is only 1.5-2 m away in the 2 m nook.
  At y 42 the same corners gave 1.27 / 1.56 / 1.38.
- M21he-r1 and M21hf were not triggered in this run.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS (two older assertions updated to the new expressions).
- Runtime of M21hg, M21hb-r1: not run yet.

# M21he-r1 - no way back while walking over a ridge; M21hf - pivot with no overshoot

- M21he-r1. Comparison of all logged `no_ground_way_back` uses (VERIFIED-RUNTIME logs):
  - Lost WS: 08:42:32.261, 08:50:12.410, 09:04:12.589 (2026-12-11). Stick held (0,1), hero 0.29-0.32 m behind the plane of the former face.
  - Worked: run 20261210-141657 05:45:18.072, run 20261211-161355 07:21:33.477. Stick neutral.
  - The case it was made for (run 20261210-113808) had the hero about 1 m in front of the former plane.
  - Change: with the stick held (> 0.5) and the hero > 0.1 m behind the former plane the way back is skipped; the walk-off detector starts the face fall. The 0.6 s ground
    time rule of M21he is removed.
- M21hf. Run 20261211-173810 08:44:45.596: `grounded_age_s=0.003 overshoot=0.000` was handled like "no grounded point", pivot end 0.6 m further out, glide 0.83 m
  (other corners 0.17-0.28 m). Change: grounded within 0.1 s and within 5 cm counts as a grounded corner.
- Camera distance jump (4-5 m to 1-2 m in two frames): also seen with the hero standing still and only the mouse turning the view (i3.txt 2.09 s, VERIFIED-RUNTIME); the camera
  then slides along a fixed plane (z 279.45). Reading: the game's own camera collision (strong evidence, not proven). No change.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS (the M21be-r1 assertion was updated to the new expression).
- Runtime of M21he-r1, M21hf: not run yet.

# M21he - no way back from a face the hero really walked on

- Run 20261211-173810 08:42:32.261 and run 20261211-174655 08:50:12.410 (VERIFIED-RUNTIME): low wall top at x -89.4, y 11.5. The hero went over the 34 deg
  slope (n 0.832,-0.554,0) onto the cap (n 1,0,0), stood or walked there 1.0 / 2.2 s, then walked off its real edge without LB. `no_ground_way_back` sent him
  to the slope behind him: `transfer_no_wall`, WS lost.
- In a third crossing (08:43:30.8) the pinned fall came more than 3 s after a transfer: the walk-off detector released it 0.2 s later, face fall, landing. That is the
  wanted behaviour.
- Earlier uses of this path came 0.56-0.67 s after the transfer. Now: with >= 0.6 s of ground on the new face (sum, `geFaceGroundSec`) the way back is skipped.
- Not covered: the case of run 20261210-150745 (2.97 s) is now skipped by this rule too, not only by the 2.5 m distance.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS.
- Runtime of M21he (VERIFIED-RUNTIME, DLL of commit 7195481, 09:04:12.589): FAIL. The same loss came 0.63 s after the transfer with about 0.35 s of ground. The ground
  time does not separate the cases; replaced by M21he-r1 above.

# M21hc-r2 - the glide also right after a pivot; runtime results of M21hd, M21hc-r1

- Run 20261211-171755 (VERIFIED-RUNTIME, DLL of commit 860f404), upper part of the corner building, outer - inner - outer corner:
  - M21hd PASS: LB sprint back over all three corners without loss (08:19:42.34, 42.70 `decision=inner_corner old_plane_d=-1.643`, 44.16); carry added 0.44 m.
    Before: through the wall, WS cancelled.
  - M21hc-r1 PASS: walk, inner corner 1.51 deg per frame (was 2.34), hero step 0.13 m (was 0.30).
  - Sprint, inner corner: hero step 0.32 m in one frame; no glide ran there, the pivot 0.36 s before blocked it (its settle time and its running glide).
  - Same place: the camera distance went 4.0 -> 1.0 m within two frames (14.9 deg on the screen). The wall is 1-2 m behind the hero there; that this is
    the game's own camera collision is a HYPOTHESIS. Open.
- Run 20261211-172201, 08:26:01.4: walk over the top of the low wall (x -89.8, up 1,0,0) without LB, landed on the opposite building (14.5 m). The leaning top
  (up 0.972,-0.236,0 at z 267-270) was not reached, M21hb stays open.
- M21hc-r2: only a pivot of the same transfer blocks the glide after a face change; a glide of the former face is replaced.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS.
- Runtime of M21hc-r2 (run 20261211-173810, VERIFIED-RUNTIME), same three corners: walk max 1.27 / 1.56 / 1.38 deg per frame; LB sprint input back 1.09 / 1.65 /
  0.99 deg per frame, inner corner hero step 0.225 m (was 0.32). The camera distance jump (14.9 deg) did not come back in this one pass; its cause is still open.
- Standing still on that wall for 3 s: hero position constant to 1 mm, camera within 0.7 mm.

# M21hd, M21hc-r1 - the carried run stops at a wall, inner corners at once, no lift-off after an inner corner

- Run 20261211-170237 (VERIFIED-RUNTIME, DLL of commit d8f5ac6 = M21hc), upper part (y 44) of the corner building with an inner corner between two outer ones:
  - Walk with LB: three wraps in a row (08:04:06.06 outer, 07.63 inner by `BLOCKED_WRAP`, 08.24 outer), no loss. Outer ones 0.91 and 1.54 deg per frame.
  - Inner corner: 2.34 deg per frame; after the hold start (08:04:07.894, ground_h -0.032, flag 0) the hero was not pinned for 0.16 s, came off by 0.17 m
    and was pulled back (0.30 m in one frame).
  - Sprint with LB back over it FAILED (08:04:20.58-22.14): after the first wrap the M21gt carry pushed the hero 2.07 m on, through the wall of the inner
    corner; the next edge was found inside the building, `transfer_no_wall`, WS cancelled.
- M21hd: the carry ends at a WR request for a wall across the run (`wall_ahead`) or when the game sets the hero back by > 0.05 m (`pushed_back`). With LB
  such a wall, >= 0.5 m off the plane of the face just left, is taken as an inner corner at once (`decision=inner_corner`), not after the 1 s block.
- M21hc-r1: the glide after a face change also runs with the wall already at the feet, until the landing pins the hero.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS.
- Runtime of M21hd, M21hc-r1: not run yet.

# M21hc - glide after a face change without a pivot; runtime results of M21gw, M21gp-r2

- Run 20261211-163345 (VERIFIED-RUNTIME, DLL of commit 7480a1c = M21hb), old area, cornice and left chamfer:
  - M21gw PASS: 07:49:52.763 `ledge_skipped reason=wall_under_feet ground_h=1.468`; before (run 20261211-105621) a world-up try started here.
  - M21gp-r2 PASS: same moment `glide_start h=1.468 ms=500`, `glide_end reason=done`.
  - M21gx PASS again (07:35:09, 07:39:48). Face fall onto the opposite building with up 0.940,0,-0.342: landed (`contact`, 19.3 m).
  - No `stuck_cancel` on the cornice slope in 4 s of standing and the walk on. Top edge of the billboard to the roof: 1.13 deg per frame at most.
  - New finding: 35 deg walk re-pin onto the billboard (07:50:35.06): the game's ground was 0.481 m further in, the hero sank and came back twice
    (0.15-0.2 m, 2.9 deg per frame on the screen); the follow point stayed up to 0.6 m off.
- M21hc: the M21gp glide also runs after a face transfer without a pivot (ground 0.05-1.0 m further in, flag 2, |n.y| < 0.3), and the follow point's offset
  fades out with it (`WS_GROUND_ENTRY event=repin_glide`).
- Not seen yet at runtime: M21gr, M21gu (`restore_ground`), M21gz-r1, M21ha, M21hb (`down_face_contact`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS.
- Runtime of M21hc: not run yet.

# M21gz-r1, M21ha, M21hb - set-back wall, automatic traversal at a corner, face fall through buildings

- Run 20261211-160822 (VERIFIED-RUNTIME, DLL of commit 3688095 = M21gp-r2), corner x -103.6 z 279.4:
  - 6 measured wraps (3 walk, 3 sprint), all clean: hero on the screen at most 1.04-1.23 deg per frame, follow point 0.10-0.13 m off, hero step
    at most 0.23 m, glide 0.17-0.28 m. A glide start above 0.7 m (the M21gp-r2 case) was not seen.
  - Upper part (y 40-45), where the wall is set back by 2.4 m: 07:11:18.309 the half-angle retry ended with plane_d -1.740 and ground_h 0.044; the
    game's plane was outside the 1.0 m limit of M21gz, the hero was moved 1.79 m in one frame. M21gz-r1: limit 3.0 m.
  - Same place, sprint with LB back over the corner, 07:11:31.700: the game started its automatic traversal 0xB453400 2.3 m onto a thin slab; two wraps
    found no wall and the camera was pressed to 1 m. M21ha: with LB and no jump press this state is refused for up to 0.4 s.
- Run 20261211-161355 (VERIFIED-RUNTIME, same DLL), 07:21:44.579-52.53: hold on a face that leans out 14 deg (up 0.972,-0.236,0), face fall without LB past
  the top edge toward the next building (ground_h 14.7). The hero went 220 m through the buildings at 30 m/s until `no_ground_cancel t=7.95`.
  - Cause (static, code): the M21fl / M21gj rule for downward faces (up.y < -0.2) drops every contact. The samples show the push as the game's world fall
    alone (game_step_u = game_step_y * up.y).
  - M21hb: that share is taken off; a rest > 0.02 m per call is a real contact and lands the fall (`down_face_contact`). A flat underside is as before.
    A face fall of more than 150 m is cancelled (`far_cancel`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS.
- Runtime of M21gz-r1, M21ha, M21hb: not run yet.

# M21gp-r2 - glide onto the wall up to 1.5 m; runtime results of M21gu-M21gz

- Runs 20261211-154927 / -155241 / -155535 (VERIFIED-RUNTIME, DLL of commit 09bdbee), corner at x -103.6 z 279.4, view matrix sampled from outside:
  - M21gy PASS (2 walk, 2 sprint wraps measured): follow point distance max 0.10-0.14 m (was 0.80); hero on the screen -8.6..2.2 deg with at most
    0.9-1.4 deg per frame (was a 13 deg swing that reversed at 2 deg per frame).
  - M21gv PASS so far: no `MOTION_LEVEL` / wrong `RELEVEL` in 9 wraps; the hold normals stayed 1,0,0 and 0,0,1.
  - M21gx PASS: walk past the corner without LB, face fall, `no_ground_cancel t=3.00 plane_d=-76.2`, normal landing on the street.
  - 1 of 5 sprint wraps failed (06:54:13): no measured overshoot, pivot end 0.868 m off the wall, over the 0.7 m glide limit; the hero ran on in the
    air for 1 s, a false corner followed and WS was cancelled.
- M21gp-r2: the glide takes up to 1.5 m (the wall-seen limit), 0.2 s up to 0.35 m, then longer (0.5 s at most). `probeFace` limit 2.4 m (measured from
  the capsule, 0.86 m above the feet; it read 1.556 m here).
- Not seen yet at runtime: M21gr, M21gu (`restore_ground`), M21gw (`wall_under_feet`), M21gz (`plane_to_ground`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS.
- Runtime: see the entry above.

# M21gu - M21gz - wall normal from the game's probe, camera follow in a wrap, no push-off, end of endless falls

- Run 20261211-152700 (VERIFIED-RUNTIME, DLL with M21gr-M21gt), 06:28:33 walk wrap, 06:28:44 LB sprint wrap:
  - M21gt PASS: speed 0.024-0.092 m per frame through the pivot and 0.08-0.11 after it (was 0.004 for 0.4 s); `carry_end reason=done`.
  - M21gs PASS: `auto_jump_refused`, the hero stayed at y 15.96 (was +1.7 m). M21gp-r1 PASS: no hand-over step.
  - New: 06:30:36 the hero turned into the building in the middle of the wall. Cause: M21bg read the relief (+-0.1-0.17 m over 1 m) as tilts of
    -5.9 / 4.0 / 8.8 / -4.7 deg and left the hold normal at 0.996,0,-0.092 on a wall 1,0,0 (probe: 8 of 9 normals right).
- Run 20261211-153420 (VERIFIED-RUNTIME, same DLL), camera node `[camera object + 0x8D0]` (+0x30 position) sampled from outside the game:
  - The follow point left the hero by up to 0.8 m in the pivot, all of it along his up; on the screen he went 10 deg away and back in 0.35 s.
    VERIFIED-STATIC: in mode 0 RVA 0x105F4D0 moves the hero position along his up to the height of the last ground point (gravity component +0x6A0).
  - 06:36:23.03: hold plane 0.46 m in front of a grounded hero (h 0.007): pushed 1.5 m off the wall in one frame.
  - 06:36:27 on: a face fall past a corner met nothing and went on for 55 s (1.5 km out of the map).
- M21gv: a probe normal (>= 5 of 9, hit within 1.5 m) replaces the walk estimate and levels a hold 0.5-10 deg off at any time (`RELEVEL source=probe`).
- M21gw: a fall request with that same wall right under the feet (0.3-1.5 m) is no corner: the hero glides back (`reason=wall_under_feet`).
- M21gx: a face fall > 3 s with no game ground for 1 s is cancelled like B (`no_ground_cancel`).
- M21gy: in the pivot (and <= 0.6 s after it in the air) the last ground point goes with the hero (`WS_CAM_GROUND_POINT`).
- M21gz: a hero grounded at the hold start is the truth, the plane is moved to him (`plane_to_ground`).
- M21gu (PINNED_FALL `stuck_cancel`, run 20261211-112837): a still hero who lost the ground glides back to his last grounded place (`restore_ground`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS.
- Runtime: see M21gp-r2 above.

# M21gr / M21gs / M21gt - no jump in a wrap, run speed kept round the corner, walk-off waits at a far-side corner

- Run 20261211-150317 (VERIFIED-RUNTIME, DLL with M21go/M21gp/M21gq), same corner, three wraps (06:04:58, 06:05:30, 06:07:32):
  - M21go PASS: hero up per frame 1.2, 2.9, 4.4, 5.9, 6.5, 7.3, 7.6, 7.7, 8.6, 8.1, 8.4, 7.2, 6.0, 4.3, 2.9, 1.0 deg (was 4.8, 3.4, 9.1, 4.8, 5.5, 11.4 ...).
  - M21gp PASS: `glide_start h=0.259 / 0.322 / 0.242`, `glide_end reason=done`; the +-0.2 m shake along the new normal is gone. One 0.056 m step stayed at the hand-over.
  - M21gq PASS: sprint + LB over the corner: `auto_jump_edge ... started=1`, overshoot 0.148 m (was 5.963 m).
  - New finding (sprint wrap): 18 ms after the wrap start the game entered its jump 0xB44F0A0 and the hero rose 1.7 m along the edge during the pivot.
  - New finding (walking wrap): the run speed stops at the corner (0.081 -> 0.004 m per frame) and comes back over about 0.4 s.
- M21gs: the auto jump (no press within 300 ms) is also refused for 1.5 s after a wrap request while the face hold is off (`auto_jump_refused`).
- M21gp-r1: the glide starts at the hero's current position (no hand-over step).
- M21gt: the pivot starts with the run speed, turns it into the new face's direction and leaves with half of it; for 0.3 s more the hero is kept at least on that run while the stick is held and a wall is under him (`carry_end reason=...`). Cap 7 m/s.
- M21gr (open item from run 20261211-105621): with LB held the walk-off waits within 2 m of a `top_side_far` corner for 1.5 s (`walkoff_wait reason=top_side_far`), so it no longer starts the world-up try M21gd avoids.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS (M21gt with a numeric continuity check).
- Runtime: M21gs/M21gt/M21gp-r1 PASS in run 20261211-152700, see M21gu above. M21gr: not run yet.

# M21go / M21gp / M21gq - the rest of the wrap judder, and the late edge with LB + sprint

- Run 20261211-144433 (VERIFIED-RUNTIME, DLL with M21gm/M21gn), the owner's corner (x -103.5, z 279) at y 30, wraps at 05:47:55.2 and 05:51:47.4, `WS_WRAP_TRACE` per frame:
  - Camera (M21gn): 0.3 -> 4.4 -> 0.2 deg per frame, no plateau and no hard stop. PASS.
  - Hero up (M21gm): the turn takes 0.25 s (`blend_ms=250/265`, was 328) but the steps are uneven (4.8, 3.4, 9.1, 4.8, 5.5, 11.4 deg). The gravity setter is not called for the hero in the turn, so the block only got the worker's values.
  - New finding: for 0.2 s after the pivot the hero moves -0.13..+0.23 m to and fro along the new normal. He is unpinned 0.249 m outside the real wall; the game's fall and the plane clamp work against each other.
- M21go: the first hero SetPosition call of a frame writes the turn's up into the gravity block; the worker writes only when no such call came for 50 ms.
- M21gp: after a side pivot with the game's ground 0.03-0.7 m away, the hero and the hold plane glide onto it together in 0.2 s (`glide_start` / `glide_end`). In 45 logged pivots of 12-10/12-11 that height matched the later rest position below 0.7 m.
- M21gq (run 20261211-141102 05:13:53.999): sprinting with LB over the corner the game asked for its auto jump, not its fall. All 100+ requests were refused and no wrap started; the hero ran 5.96 m past the corner in the air, then no wall, WS cancelled. With LB and no ground (flag 2, >= 1.5 m) the auto jump now starts the wrap (`auto_jump_edge`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS.
- Runtime: PASS in run 20261211-150317, see M21gr above.

# M21gm / M21gn - the wrap turn of the hero and the camera is continuous (owner video 2026-12-11 14-19-21)

- Owner: the hero and the camera rotate with visible steps at an LB wrap.
- Evidence (video 854x480 at 60 fps, matched to run 20261211-141102 wraps 05:17:18.115 and 05:17:22.920):
  - Camera (OBSERVED, image motion per frame): 1 -> 9.6 -> 15.8 -> about 18 px, constant for 0.65 s, then 18.6 -> 0.2 px in one frame. This is the fixed 150 deg/s rate (M6z) with no ramp.
  - Hero (VERIFIED-STATIC): the up blend of a wrap/entry ran on the 100 ms worker tick with GetTickCount64, so the 0.25 s turn had 3-4 steps. VERIFIED-RUNTIME: `blend_ms=328` in every wrap.
  - Latency: request -> start 77 and 88 ms, turn end -> new hold about 78 ms more.
  - Not explained yet: image stalls at video frames 97-98 (then a double step) and uneven steps at 377-382.
- M21gm: the up is computed per gravity-setter call from a QPC clock (great-circle turn, same eased fraction as the pivot position). A requested transfer and a running turn are handled on the 10 ms poll; a turn to world up keeps the 100 ms tick because its end test needs a fresh vertical speed (M21ge).
- M21gn: during the wrap/entry camera turn the rate ramps (1200 deg/s^2, max 240 deg/s); 90 deg still takes about 0.6 s. Other camera turns keep 150 deg/s.
- Diagnostic: `WS_WRAP_TRACE` (read-only, 12 wraps per run): t, phase, position, hero up / requested up / camera up angles, camera yaw/pitch, follow distance.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS, with a new numeric test of the turn function (5-170 deg).
- Runtime: not run yet.

# M21gl - an empty probe does not make a rising edge a top (new location, owner save 13:34)

- New test location (owner save "Save 1 manual 1", 2026-12-11 13:34): a low roof at (-90.7, 12.6, 259.0) next to a taller building, across the street from a white stone building.
- Run 20261211-134917 (VERIFIED-RUNTIME, DLL c48 with M21gk):
  - 04:57:00-11: WS entry from the roof onto a wall n 1,0,0 (x -103.4).
    - Shift+W ran up-right to its vertical side edge (z ~284.7) without LB: `armed source=carry lb=0`, `skipped reason=lb_not_held`.
    - The hero fell along the face gravity (-x) for 7.5 s and about 205 m (y rose 16 -> 26.8 from the carried speed).
    - He landed by contact on another building's wall at x -313.7 (`FACE_FALL event=land reason=contact`); WS went on, actor Up 1,0,0.
    - No-LB vertical edge spec: PASS.
  - 05:00:04-08: the same run with LB held.
    - At that vertical corner (travel dir.y 0.599) M21gh gave `top_from_side`, but the top probe held only zeros (point 0,0,0, no normals).
    - Then world up found no top (16.2 m), back_to_face, top_retry, no top again, back_to_face, `transfer_no_wall h=3.889 ... cancel_like_b`.
    - M21gh had been tuned at the cornice, where the probe was always filled.
- Change (one, M21gl): M21gh only counts a probe with >= 3 unit normals. Otherwise `top_from_side_skipped reason=probe_empty` is logged and the side edge path stays.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21gl PASS.

# M21gi runtime retest - not triggered; new open items

- Run 20261211-105621 02:04:51-05:12 (VERIFIED-RUNTIME, DLL with M21gk, cwall.sh):
  - Cornice wall top: `world_up_no_top ground_h=3.816 ... set_back_face ... vy=-4.45` (M21ge-r1 falling rule).
  - The set-back transfer started 0.54 m off the chamfer face and held, so M21gi (`set_back_undo`) was not needed.
  - At the left corner of that face: `top_side_far dist=2.948 ... action=hold_edge` (M21gd).
  - 0.4 s later the LB walk-off path (`armed source=walk`, dir.y 0.710, snapped to world up) started a top wrap at the same corner anyway; it bypasses the M21gd hold.
  - Then world up, `world_up_no_top ground_h=11.492 ... back_to_face ... vy=-17.57`, `transfer_no_wall h=11.108 ... cancel_like_b`, and a street fall. OPEN: the walk-off top path needs the same far-side-face hold as ledgeWrap.
- Run 20261211-112038 02:27:22 (cwall.sh): the setup climb failed (hero on the street); no data for M21gi.
- Run 20261211-112837 02:35:10-13 (cwall.sh): at the slope top (inside corner with the underside) the climb stopped. Then `fall_kick ground_h=9999999` and `PINNED_FALL event=stuck_cancel ms=3000 ... cancel_like_b`. OPEN: check whether this stuck cancel fires in normal no-LB play at that corner.
- Earlier, run 20261211-104702: the test hung at the title menu (lock screen; input did not reach the game).
- M21gi stays unverified at runtime: in three set-back cases (M21ga run, 21:52; run 22:44; run 02:04) the set-back face held, and the failing case seen once (run 20261211-092xxx 00:31:35) has not come back.

# M21gk runtime check - PASS

- Run 20261211-104959 01:55:36-42 (VERIFIED-RUNTIME, DLL with M21gk, nolbu2.sh):
  - LB+W onto the underside; LB up at 37.248; W off its outer edge with no LB: `skipped reason=lb_not_held`, `down_face_push lb=0 ... action=face_fall`.
  - The hero fell upward along the face gravity, y 8.6 -> 33.5.
  - ALT at 39.360: `WS_DODGE_CANCEL event=b_tap from=0xb44e0b0` (machine -> 0xB44BC00), then `cancel_by_B`.
  - World gravity was back: the hero peaked at y 36.6 and fell to the street (y 1.0, 42.05).

# M21gk - the air dodge counts as B (M21gj runtime PASS)

- Run 20261211-102253 01:28:18-54 (VERIFIED-RUNTIME, DLL with M21gj, nolbu.sh; LB was released late, so the underside -> front wrap ran with LB):
  - Without LB, W up the billboard front (0,0,1) to its top edge: `skipped reason=lb_not_held`, then the face fall along -z.
  - After 3.1 m: `FACE_FALL event=land reason=contact` on the building wall behind (z 116.2, same normal). WS went on: W climbed it to y 108.
  - S then walked down to the billboard top corner, where ALT gave `cancel_by_B` (on the face).
- Run 20261211-103015 01:34:57-36:30 (VERIFIED-RUNTIME, DLL with M21gj, nolbu2.sh): LB+W onto the underside, LB up 0.5 s later, W off its outer edge.
  - `down_face_push lb=0 ... action=face_fall` repeated with no cancel; the hero fell along the face gravity (+y) from y 8.3 to 470 (M21gj PASS).
  - The ALT in that fall: 0xB44E0B0 -> 0xB44BC00 -> 0xB44E0B0 (HYPOTHESIS: air dodge). It was not taken as B.
- Change (one, M21gk): entry into 0xB44BC00 during a face hold counts as a B tap, like the roll 0xB451430 (M21ao).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21gk PASS (M21ao assert updated).

# M21gj - no-LB edge: the hero steps off and falls along the face gravity (owner spec 2026-12-11)

- Owner spec:
  - Without LB the hero is not stopped at an edge.
  - He falls along the face gravity, which stays until a new WS (entry, wrap, landing re-pin) or B.
  - LB behaviour is unchanged.
- Runtime survey (VERIFIED-RUNTIME):
  - Run 20261211-094339 00:58:22-36 (nolb.sh): W without LB at the cornice slope top (n 0,-0.351,0.936) did not move the hero (y 8.81).
    - The underside above (0,-1,0) forms an inside corner of 69.5 deg with the slope, so this is not an edge to step off. The walk is blocked there (> 50 deg turns need LB).
    - `fall_refused` (M21ew) is the game's idle fall request with its ground near (flag 0/1); it is not an edge stop.
  - Run 20261211-100331 01:09:30-50 (nolbside.sh): the climb went onto the slope instead of staying on the post face, and D walked along the slope to x -144. The vertical edge was not reached; that test moves to the new location.
- Static: the only no-LB edge stop found is M21fl's `down_face_push lb=0 ... action=cancel_like_b` at the convex edge of a downward-facing face (underside, slope).
  - The side walk-off without LB already falls along the face gravity (M21al/M21cc).
  - ledgeWrap, near_fall_held, hold_edge, top_hold and set-back are LB-only.
- Change (one, M21gj): that no-LB cancel is replaced by the face fall going on (`action=face_fall`, no contact landing from the push).
- Kept: the stuck cancels (M21ee still fall, M21fg-r1 3 s pinned fall, M21dd/M21cc hang swaps). They act only when the hero does not move, as the owner's way out of a stuck hold.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21gj PASS.

# M21gi runtime check - not triggered

- Run 20261211-094339 00:49:39-50:21 (VERIFIED-RUNTIME, DLL with M21gi, cwall.sh): the climb stage stopped at the slope edge without LB (`WS_FACE_OVERHANG event=fall_refused ny=-0.342`). The script's B then cancelled WS, and the later path went to other faces.
  - `set_back_undo` did not occur; M21gi stays unverified at runtime.
- Next: owner spec change for edges without LB (see M21gj).

# M21gi - a failed set-back transfer goes back to the walked face (M21gh, M21ge-r1, M21gg runtime PASS)

- Run 20261211-092600 (VERIFIED-RUNTIME, DLL with M21gh):
  - bb.sh:
    - `rearm_keep_point p=...,120.732 now=...,123.054`, then the pivot at z 120.205 and `pivot_ground_plane ground_h=1.328` (M21gg PASS).
    - Billboard top `world_up_end ground_h=1.793 vy=-2.45` was kept as a top (M21ge-r1 PASS).
  - cwall.sh:
    - `top_from_side dir=-0.512,0.690,-0.512` (M21gh PASS), then world up, then `world_up_no_top ground_h=11.554 ... set_back_face ... vy=-7.98`. The hero had fallen 2 m in the up blend.
    - The set-back transfer started 2.6 m off the chamfer face, below its bottom: `transfer_no_wall h=7.997 ... cancel_like_b`, street fall.
- Change (one, M21gi): a no-wall within 1.5 s of a set-back transfer goes once onto the face walked on (edge point, old normal) and sets the no-top memory, so that edge is held (`action=set_back_undo`). top_retry is skipped there.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21gi PASS.

# M21gh - a rising edge with no side face in the probe is a top (M21gg runtime PASS, M21ge-r1)

- Run 20261211-090303 (VERIFIED-RUNTIME, DLL with M21gf/M21gg):
  - bb.sh, M21gg: underside -> front `pivot_start source=walkoff k=...,120.298` then `pivot_ground_plane ground_h=1.431` (front face found), then the climb to the billboard top. PASS.
  - bb.sh, M21ge regression at 00:02:41.792: the real billboard top read `ground_h=1.547` with the hero falling at the blend end and was taken as no top (set-back onto the building wall 3 m behind, climb to y 39.4).
    - M21ge-r1: the falling no-top limit is now 3 m (cornice case 4.707 m); both `world_up_no_top` lines log vy.
  - cwall.sh, 00:09:17.798-19.242: at the cornice wall top the travel had dir.y 0.689 (< 0.7), so the side square guess -0.707,0,-0.707 was taken with no side face in the probe.
    - The hero fell 2 m in the blend; a landing re-pin onto -0.838,0,0.546 found no wall (h 3.569), then cancel like B and a street fall.
    - M21gh: on a vertical face, travel rising > 0.5 with no side group in the probe is a top edge (`top_from_side`), so the world-up / set-back / way-back path runs.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ge-r1 / M21gh PASS.

# M21gg - a quick LB walk-off re-arm keeps the first release point

- Run 20261211-084008 23:45:05-09 (VERIFIED-RUNTIME, DLL with M21ge, bb.sh): underside -> front face with LB.
  - The first release (`armed source=carry`, 07.359) did not leave the plane by 0.08 m.
  - At 07.776 a second release re-armed the wrap from the hero's new point. The pivot k was then at z 122.30, while the real front face is at z 119.27 (`pivot_ground_plane` in run 20261211-062234).
  - Result: `transfer_no_wall h=3.425 ... cancel_like_b`, and a street fall.
- Change (one, M21gg): a walk-off re-arm within 1 s with LB held, while not yet requested, keeps the first release point (`rearm_keep_point`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21gg PASS.

# M21gf - no-wall after a shallow transfer tries the way back before the cancel

- Run 20261211-084008 23:39:40.4-40.9 (VERIFIED-RUNTIME, DLL with M21ge, cwall.sh): falling off the cornice bevel, the walk re-pin took the cornice wall -0.707,0,0.707 at y 11.1, just under its bottom.
  - 328 ms later: `transfer_no_wall h=4.165 ... cancel_like_b`, street fall.
- Change (one, M21gf): before that cancel, the M21en way back (`faceWayBack`) to the face the shallow transfer came from is tried (`action=way_back`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21gf PASS.

# M21ge - a falling hero after the up blend is no top

- Run 20261211-081334 23:19:15.5-16.4 (VERIFIED-RUNTIME, DLL with M21gd, cwall.sh): at the cornice wall top the travel had dir.y 0.680, so the edge was taken as a side edge.
  - The square guess -0.707,0,-0.707 found no wall (h 2.0). top_retry then went to world up.
  - The world-up blend ended with `ground_h=4.707` while the hero was already falling (vy -11 at the retry). Below 5 m this counted as a top, the hold ended, and the hero fell to the street.
- Change (one, M21ge): with ground > 1.5 m and the hero falling (vy < -2 m/s), the world-up end is also "no top" (the real billboard top read 1.66 m while rising). `world_up_end` logs vy.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ge PASS (M21fy assert updated).

# M21gd - outside corner with only a far side face: hold at the edge

- Run 20261211-075526 23:01:30-34 (VERIFIED-RUNTIME, DLL with M21gc, cwall.sh). This time the bevel edge took the probe target -0.707,0,0.707 (ledge transfer), so the test's A-release trigger (re-pin only) did not fire and A stayed held.
  - At the left corner of the -0.707 face (y 16.5): `top_side_far dist=2.549`, then world up, then no top (14.7 m), then back_to_face onto the old plane.
  - That plane went past the face's end. A walked the hero further into the air, giving a second no-top try at x -197.7 (side dist 6.4), then back_to_face, then `transfer_no_wall h=4.606 ... cancel_like_b`, and a street fall.
- Change (one, M21gd): a top edge whose probe holds only a far side face (>= 1 m, M21gb-r1) is an outside corner with a gap. The fall request is refused and the hero holds at the edge (`top_side_far ... action=hold_edge`) without a world-up try.
- Test tool: cwall.sh also releases A on a ground entry onto -0.707,0,0.707.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21gd PASS.

# M21gc - no carried fall speed after a no-top transfer (M21gb-r1 runtime PASS)

- Run 20261211-073756 22:44:13-21 (VERIFIED-RUNTIME, DLL with M21gb-r1, cwall.sh):
  - Cornice wall top: `world_up_no_top ground_h=13.314 ... set_back_face`.
  - Left corner of the set-back face: `top_side_far dist=2.462` (the side face is not taken), then world up, then `world_up_no_top ground_h=13.351 ... back_to_face`.
  - The way back started with vy -10.2 (the world fall during the up blend). The hero slid 4.5 m down the face (fall_kick h 3.9) to a landing re-pin on -0.985,0,0.174 at y 10.65.
  - WS stayed the whole time; W then climbed to y 20.7.
- Change (one, M21gc): after a no-top transfer (set-back face or way back), the face fall starts with no carried speed (`gfNoTakeoff`, as after a lifted pivot).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21gc PASS.

# M21gb-r1 - the side face of a top edge must be within 1 m

- Run 20261211-072112 22:26:38-41 (VERIFIED-RUNTIME, DLL with M21gb, cwall.sh).
  - M21ga again: `world_up_no_top ground_h=13.074 ... action=set_back_face`.
  - Then at the left corner of the set-back face: `top_side_probe n=-0.985,0,0.174 count=9`, then the side pivot.
  - But that face lay 3.2 m from the corner: the probe ray hit it far past the edge (probe point -191.727,14.896,103.958 vs edge -194.456,14.896,106.686).
  - The result was `transfer_no_wall h=3.716 ... cancel_like_b` and the hero fell to y 6.9.
- Change (one): the M21gb side face must lie within 1 m of the edge point along its normal; otherwise `top_side_far` is logged and the world-up path (set-back face / way back) stays.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21gb-r1 PASS.

# M21gb - top edge with a side face in the probe is a side wrap (M21ga runtime PASS)

- Run 20261211-070356 22:09:35-48 (VERIFIED-RUNTIME, DLL with M21ga; cwall.sh: slope, then LB, then A until the cornice wall re-pin, then W).
  - Path: underside -> bevel -> cornice wall -0.707,0,0.707 (y 11.6), then a top wrap at y 14.1.
  - `world_up_no_top ground_h=13.541 ... action=set_back_face p=-189.295,14.131,111.917`: the hero went onto the billboard chamfer face 1.47 m behind and stayed in WS (M21ga works).
  - 22:09:42.115: moving up-left (dir 0.712 up) past the left corner of that face, the edge was again taken as a top, although the probe held 9x the side face -0.985,0,0.174.
    World up found no top (14.3 m), and the way back dropped the hero 4.5 m along the face to a landing re-pin on -0.985,0,0.174 (y 11.2). WS stayed; W then climbed on to y 21.9.
- Change (one, M21gb): at a top edge, a side group in the probe (as in M21fn: >= 3 matching, > 15 deg from the old face, horizontal, along the horizontal travel > 0.3) makes it a side wrap onto that face (`top_side_probe`).
  - A straight-up top with only a parallel face behind (billboard) still goes to world up.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21gb PASS; walkoff tests PASS.

# M21ga - no top but a set-back parallel face: transfer onto it

- Run 20261211-064552 21:52:16-21 (VERIFIED-RUNTIME): from the side face (-0.985,0,0.174, y 13.2) LB+W climbed onto -0.707,0,0.707 and on to y 25.
  - So above the cornice wall top (y 14.3) there is no flat top. Instead there is the billboard chamfer face, parallel and 1.47 m behind; the top_probe of the earlier runs saw it (9x -0.707,0,0.707 at 1.47 m).
- Change (one): at a top wrap, the probe's parallel face 0.3-4 m behind the edge (>= 5 of 9 normals) is kept.
  - If the world-up blend then finds no top (> 5 m), the transfer goes onto that face (same normal, plane at the probe point; `world_up_no_top ... action=set_back_face`) instead of back to the old face.
  - The probe read at top wraps is no longer capped with its log.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ga PASS.

# M21fy-r2 - the no-top way back goes to the face walked on

- Run 20261211-062831 21:34:35.0-36.4 (VERIFIED-RUNTIME): at the cornice wall -0.707,0,0.707 top edge (y 14.3) the travel had dir.y 0.691, so the edge was taken as a side edge.
  - The square guess -0.707,0,-0.707 found no wall (h 1.618). top_retry then went to world up, which had no top (`world_up_no_top ground_h=9.232`).
  - The way back used gbFrom, i.e. the failed side guess. It found no wall again (h 16.9), was cancelled like B, and the hero fell to the street.
- Change (one): the M21fy way back uses the edge's own face (gfEdgeN, the face walked on before the edge).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fy-r2 PASS.

# M21fy-r1 / M21fz - no-top limit 5 m; no B-like cancel during a wrap pivot

- Runtime check (run 20261211-062234 21:27:34-47, VERIFIED-RUNTIME, DLL with M21fy-r1/M21fz): slope, then underside, then the walk-off pivot onto the billboard front, then LB+W up to the top.
  - `world_up_end blend_ms=329 ground_h=1.677 flag=2` (real top kept); then a WS entry on the building wall behind (y 38.5).
  - No B-like cancel during the pivot (only `fall_on`).

- Run 20261211-060418 21:10:10.6-12.6 (VERIFIED-RUNTIME, M21fy): at the real billboard top (y 33.8) the hero was still rising (vy 5.9 m/s).
  - The game ground after the up blend read 1.664 m, so M21fy sent him back to the face (`world_up_no_top ground_h=1.664`).
  - He then walked up the face plane above the billboard (no surface there) to y 37, and the same happened again (ground_h 3.657).
- Change M21fy-r1: the no-top limit is 5 m (measured: real top 1.66 m, no top 13.4 m), and the edge hold radius is 4 m.
- Same run 21:10:00.760 (VERIFIED-RUNTIME): the walk-off pivot onto the billboard front started at t 0.26 s of the face fall. The fall was still running at 0.35 s, so `down_face_push lb=1 t=0.350 action=cancel_like_b` fired inside the wrap. The next entry absorbed it, but only by timing.
- Change M21fz: while a wrap pivot or a transfer request is running, the up-face fall goes on (no B-like cancel).
- Corner run 20261211-055810 21:03:52-58: LB walk on the underside, then the bevel, then the cornice wall; at its edge a face fall, then a landing re-pin onto the side face -0.985,0,0.174 at y 13.6 (stayed in WS). The top-wrap case did not occur in this run.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS; walkoff tests PASS.

# M21fx/M21fy - top wrap with no top goes back to the face

- M21fx (diagnostic): probe groups are logged at every top wrap (`top_probe`).
  - Billboard top (run 20261211-053246 20:38:48.781, real top): 9x 0,0,1 at a point 3 m behind the edge.
  - Cornice wall top at the chamfer (20:45:31.393, no top): 9x -0.707,0,0.707 at a point 1.47 m behind the edge.
  - Both show the probe going into the old face's direction and hitting a parallel face behind the edge, so it cannot tell a top from no top.
- Runs 20261211-051225 20:21:08.2-10.9 and 053246 20:45:31.4-32 (VERIFIED-RUNTIME): LB walk across the cornice underside, then the bevel, then the cornice wall -0.707,0,0.707, then a top wrap at y 14.2.
  - After the world-up blend the game ground was 13.4 m below (`skipped_far_ground ground_h=13.437`), and the hero fell to the street (y 1.0).
- Change (one, M21fy): at the end of a world-up blend the game ground (X+0x440 / flag X+0x45C) is read.
  - With flag 2 and > 1.5 m the hold is kept, and the hero is sent back to the face he left (`world_up_no_top ... action=back_to_face`).
  - Top wraps within 1.5 m of that edge are held at the edge for 3 s (`top_hold reason=no_top_recent`).
  - `world_up_end` now logs ground_h/flag.
- Billboard run (053246 20:38:37-49): slope, then underside (69.5 deg), then the walk-off pivot onto the front, then LB+W 7 s up to the top (y 33.8), then world up. The hero then sprinted 3 m onto the building wall behind (WS entry n 0,0,1 at y 38.7).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fx/M21fy PASS (the world-up assert was updated); walkoff tests PASS.

# M21fv/M21fw - repin group diagnostic; no world-up guess at the top edge of a non-vertical face

- M21fv (diagnostic): a walk re-pin from mixed probe normals now logs every normal group with its count, its dot with the last walk direction and the capsule's signed distance (`WS_FACE_REPIN event=groups`).
  - Why: run 20261211-041820 19:24:35.901 re-pinned at the post chamfer corner (y 7.74) onto n=0.672,-0.018,0.740, which faces back along the walk.
  - The pivot onto the chamfer -0.741,0,0.672 followed 0.6 s later. It is not yet known whether that normal is a real surface.
- Run 20261211-045135 20:00:18-22 (VERIFIED-RUNTIME, keyboard RMB(LB)+A): on the cornice underside the hero went onto the bevel (n -0.629,-0.456,0.629), then reached its top edge (`ledge_request ... dir=-0.607,0.794,-0.032 n=0,1,0`).
  - The up-travel rule turned the gravity to world up in the air at y 11.6; the hero fell to the chamfer at y 4.
  - An earlier run (20261211-044515 19:50:55) re-pinned onto the cornice wall -0.707,0,0.707 at the same place instead.
- Change (one, M21fw): the world-up guess for up-travel at an edge is kept only for (near-)vertical old faces (|n.y| < 0.3).
  - From a non-vertical face the probe X+0x1C0 must show >= 3 matching normals that differ from the old face by > 15 deg and point along the travel (dot > 0.3). That normal becomes the target (`top_nonvertical_probe`).
  - Otherwise no wrap is started (`ledge_skipped reason=top_nonvertical_no_probe`).
- Test tooling: kbseq.ps1 now re-fronts the game before a key-down when it is not in front (fg.log), and centres the cursor before RMB down.
  - Run 20261211-041820 19:57:49 showed `WS_KEYBOARD_LB down=1` and then `down=0 src=both` 10 ms later (the game not in front): that is why RMB+A sometimes did not move the hero. This was a test-input problem, not a mod one.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fv/M21fw PASS; walkoff tests PASS.

# M21fu - camera map refuses a setter matrix with parallel rows; chamfer side walk PASS

- Run 20261211-035626 19:03:24-41 (VERIFIED-RUNTIME, DLL with M21ft-r4, keyboard): on the post face (n 0,0,1, y 6.58), RMB(LB) held, then A 1.2 s, then D 1.2 s.
  - A walked the hero sideways at nearly constant height (y 6.58 -> 6.25 over ~35 m). Re-pins: `kind=wall n=-0.707,0,0.707 angle_deg=45.0` at x -182.4 (the chamfer), then `n=-0.985,0,0.174`, then `n=-0.819,0,-0.574`.
  - Each re-pin was followed by `WRAP_FWD event=writing ... cam_up=<new n>`. D walked back along the same faces (y 6.0 -> 6.8).
  - The earlier M21fd descent on the chamfer (y 6.07 -> 3.36) did not come back (probably fixed by M21fp; not isolated).
- CAMERA_MAP_CHECK (diagnostic) explained (VERIFIED-RUNTIME rows): the setter m0 matrix rows on faces are degenerate, row 0 = -row 2.
  - Billboard run 025711: r0=1,0,0, r2=-1,0,0. This run: r0=0,-1,0, r2=0,1,0.
  - All eight hypotheses then predict +-row 0 directions. That gives the 90 deg errors when walking along the face's up (billboard) and 0/180 deg when walking along row 0 (this run).
  - validMask stayed 0x0, so the map never steered the walk.
- Change (one): `CameraFaceMap::coherent` refuses a matrix whose row 0 and row 2 are (anti)parallel (|dot| >= 0.95), so such a matrix can never admit or choose a candidate. A zero row 0 is still allowed (row-2 hypotheses).
- Checks: syntax check (-Werror) OK; tools/test_face_camera_map.py (new M21fu degenerate-matrix case) PASS; tools/test_face_wr_start.py M21fu PASS; walkoff tests PASS.
- Open: twice, RMB+A right after a step (S, or a fresh landing) did not move the hero for 4 s. The mod read lb=1 and stick=-1,0, but the game stayed idle (0xB4519A0/0xB4595E0). It was not reproduced in the controlled test (it moved after ~0.3 s). Cause unknown.

# M21ft-r4 runtime - LB wrap underside -> cornice front face PASS

- Run 20261211-025612 18:02:19-42 (VERIFIED-RUNTIME, DLL 02:56, keyboard: cornice slope, then RMB(LB)+W 2.3 s).
  - The chain: walk re-pin slope -> underside (`n=0,-1,0 angle_deg=69.5`); then `armed source=ring dir=0,0,1`; then `pivot_start source=walkoff`, then `pivot_end edits=63`, then `pivot_ground_plane ground_h=1.018 plane=-166.291,9.342,119.200`, then `GRAVITY_TEST start n=-0.002,0,1.000`, then WALL_LANDED 0.15 s later; then `pivot_anchor_end clamps=163`.
  - The hero stays on the front face at (-166.291, 9.342, 119.199) for 20+ s, and the game reaches idle 0xB4595E0 2 s after the landing. After the landing the game swaps fall/landing for ~0.1 s, then settles.
  - Gravity: the new face normal (0,0,1); the two turns (slope -> underside 69.5 deg, underside -> front 90 deg) add up to 160 deg from the slope.
  - Camera: the setter's reference row 1 is -0.002,0,1.000 (the camera up equals the new face up). WRAP_FWD turned cam_up through -0.818,0.575.
  - Not judged on screen: the screenshots after the turn show tree foliage around the camera (the hero is hidden).
- Same run 18:03:42-46: RMB(LB)+W 1.5 s on the front face walked the hero up the face (y 9.34 -> 15.75; it is a tall billboard face, no edge reached).
  - Screenshot after it: the hero stands on the billboard, the billboard is the floor and the camera is level to it; W went along the camera forward.
  - CAMERA_MAP_CHECK logged 90 deg errors for all directions in that window (diagnostic not understood yet; the walk itself went forward).
- Same run 18:04:33-38: RMB(LB)+W 3.5 s walked the hero to the billboard's top edge (y 33.5). There `ledge_request ... n=0,1,0`, then `world_up_end blend_ms=328`, then the hold ended (held 135.5 s).
  - The hero stands on the roof ledge (y 33.0). Screenshot: upright, camera level.

# M21ft-r4 - in-plane anchor for 0.8 s after a lifted walk-off pivot

- Run 20261211-023714 17:43:35.85-36.6 (VERIFIED-RUNTIME, DLL 02:37 with M21ft-r3): `pivot_ground_plane ground_h=1.031 plane=-166.534,9.342,119.264`, and the model's vy was 0 (FORCE_SAMPLE frame 1 vy 0.00).
  - Even so, the written position went down 2.8 m in 0.12 s along the front face (CAM_FOLLOW last_w y 8.87 -> 6.10); the game's in-plane fall still reached the output.
  - WALL_LANDED came at y ~6, below the 9.06-9.4 front face; the hero then slid onto the post face.
- Change (one): for 0.8 s after the pivot-ground plane, the SetPosition output (after gfStep) keeps only the motion along the new face normal. In the face plane the hero stays at the pivot end point (`postPivotClamp`, end log `pivot_anchor_end clamps=N`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ft-r4 PASS (the camFollow call assert was updated).

# M21ft-r3 - no carried takeoff speed in the face fall after a pivot

- Run 20261211-021936 17:25:50.4-51.6 (VERIFIED-RUNTIME, DLL 02:19 with M21ft-r2).
  - Sequence: pivot_start, then pivot_end (edits 67), then `pivot_ground_plane ground_h=0.798 plane=-165.534,9.453,119.272` (the real front face, 0.8 m in), then WALL_LANDED 0.14 s later.
  - But the face-fall model took the game's world fall in its first 4 frames as a takeoff speed (vy) and kept it (~20 m/s; the game was in its fall state through the edge and the pivot).
    - The written y went 9.19 -> 7.09 in 0.1 s (CAM_FOLLOW last_w), past the front face before reaching it.
    - Then `settle_plane_in h=3.930`, then FALL_UNDO, and the hero ended on the post face again.
- Change (one): after a pivot-ground plane the face fall starts with vy = vh = 0 for its first 4 frames (`gfNoTakeoff`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ft-r3 PASS.

# M21ft-r2 - after a lifted walk-off pivot, the hold plane goes onto the game's ground

- Run 20261211-020118 17:07:00-03 (VERIFIED-RUNTIME, DLL 02:01 with M21ft-r1): `pivot_start source=walkoff k=-166.521,8.842,119.871 back_m=0.42`, then `pivot_end edits=66`, then `GRAVITY_TEST start n=-0.008,0,1.000`.
  - At the hold start the game's ground along the new gravity was still 1.00 m away (flag 2; earlier runs 1.35/1.37 with the end 0.35 m further out). The real front face lies ~1 m in from the pivot end.
  - The hold plane sat on the hero, so the hold counted him as landed (WALL_LANDED). It passed the game's world fall (28 m/s, in the new face plane) through as walking, and he slid 4.6 m down.
- Change (one): when a lifted (walk-off) pivot ends with the game in the air (flag 2) and its ground 0.15-1.5 m away, the hold plane is put on that ground (`pivot_ground_plane`). The hold then starts as a face fall onto it (the face fall ignores the game's displacement).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ft-r2 PASS (the M21ap assert was updated).

# M21ft-r1 - walk-off pivot corner at the pulled-back edge, lift 0.5 m

- Run 20261211-014412 16:50:05-08.6 (VERIFIED-RUNTIME, DLL 01:44 with M21ft, keyboard): same LB route.
  - Same pivot as before: `pivot_start source=walkoff k=-165.609,8.847,120.199 standoff=0.353`, then `pivot_end edits=64`, then `GRAVITY_TEST start n=-0.007,0,1.000`.
  - The hold plane (point 9.197,120.599) was 1.35 m off the front face (game ground 1.35, flag 2). The hero fell 4.6 m along it (28-30 m/s) onto a lower ledge (y 4.33).
  - On this path the edge lies behind the release point by the detector delay (back_m 0.23, the same pull-back the plane uses), not the M21ar 0.3 m out.
- Change (one): the corner is the pulled-back release point (no +0.3); the lift is 0.5 m (the corner was 0.21 m below the real underside, y 9.06).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ft PASS.

# M21ft - the walk-off pivot ends 0.35 m onto the new face

- Run 20261211-011951 16:32:51-55 (VERIFIED-RUNTIME, DLL 00:49 with M21fs, keyboard), cornice slope, then RMB(LB)+W 3.5 s:
  - The walk re-pin took the underside (`n=0,-1,0 angle_deg=67.0`).
  - M21fs ran: `pivot_start source=walkoff k=-174.841,8.936,120.230 edge=-1,0,0`, then `pivot_end edits=66 blend_ms=329`, then `GRAVITY_TEST start n=0.004,0,1.000`.
    - The gravity is the front-face normal; the camera turn ran (`camera_turn_calls=26`, WRAP_FWD cam_up turning 0,-0.803,0.596).
  - The pivot ended on the edge line itself, 0.12 m below the real underside (y 9.06; hero y 8.94). There was no front face under the feet (game ground 1.37 m, flag 2).
    - The game's world fall took the hero 2.8 m down (FALL_UNDO speed 21-31).
    - The face gravity (-z) then pulled him 5 m onto the post face (z 115.4, y 6.7).
- Change (one): the walk-off pivot's end point is lifted 0.35 m onto the new face (along -n0, blended in with the swing; new `GePivot::lift`, 0 for the other pivots).
- Separate problem (open): the relaunch helper's profile Enter hit an empty slot and started a new game in slot 6 (`slot6-autosave.save` 01:06). Slot 1 (autosave 00:50) is untouched. The helper now hovers slot 1 first. Slot 6 is left as it is.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ft PASS (two pivot-formula asserts updated).

# M21fs - pivot for the walk-off LB wrap from a non-vertical face

- Run 20261211-003158 15:37:22-24 (VERIFIED-RUNTIME, DLL 00:31 with M21fr, keyboard), cornice slope, then RMB(LB)+W 4 s:
  - The walk re-pin took the underside (`n=0,-1,0 angle_deg=67.0`).
  - M21fq/M21fr worked: `armed source=ring speed=2.15 dir=-0.007,0,1.000`, then `request ... n=-0.007,0.000,1.000` (the cornice front face). The target is right now.
  - During the 328 ms ground-entry up blend nothing held the hero (no pivot on the walk-off request path). The game's world fall dropped him 4.4 m (y 9.06 -> 4.63, velocity_estimate y -16.4), below the thin front face.
  - `transfer_no_wall h=4.216 ... action=cancel_like_b`, and the hero dropped to the street.
- Change (one): from a non-vertical face (|n.y| >= 0.3) the walk-off wrap request starts the M21ar pivot (`pivot_start source=walkoff`).
  - It swings round the axis n0 x d through the release point on the old plane; the real face is assumed 0.3 m further out; end standoff 0.4.
  - It also arms the M21bc camera turn.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fs PASS.

# M21fr - LB edge wrap off a non-vertical face: walk direction of the current face, in-plane target

- Run 20261211-001527 15:20:40-46 (VERIFIED-RUNTIME, DLL 00:14 with M21fq, keyboard), cornice slope, then RMB(LB)+W:
  - The LB walk re-pin took the underside again (`n=0,-1,0 angle_deg=69.5`, `GRAVITY_TEST start n=0,-1,0`).
  - At the underside's front edge the walk-off armed with `source=walk dir=-0.001,0.936,0.351 walk_age_s=1.21`. That was the slope's last walk, not the underside's.
  - The ledge wrap's M21e snap (written for vertical faces: world y > 0.7 -> roof) turned it into `n=0,1,0`. The transfer then ended as world-up ground (`world_up_end`) and the hero dropped to the street (y 0.85).
  - M21fq's 0.35 s LB fall_on limit was not reached (the wrap request came at 0.248 s).
- Changes (one failure, two causes):
  - The LB wrap takes the stored walk direction only if it was taken on the current face (stored normal within ~8 deg). Otherwise the M21fq ring direction is used.
  - On a non-vertical face (|n.y| >= 0.3) the wrap direction is first put in the face plane, then the old snap runs.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fr/M21fr-b PASS (the M21am assert was updated).

# M21fq - LB edge wrap direction from recent positions; LB fall_on on a downward face limited to 0.35 s

- Runtime check of M21fo/M21fp (DLL 23:57, run 20261210-235829 15:03:01-05, VERIFIED-RUNTIME, keyboard), post entry onto the cornice slope, then RMB(LB)+W 1.5 s:
  - The LB walk re-pin took the flat underside: `REPIN request mode=walk kind=slope n=0,-1,0 angle_deg=69.5` (02.784). `GRAVITY_TEST start n=0,-1,0`: the face gravity is the new normal. M21fo/M21fp PASS for the re-pin.
  - Held W then walked the hero 4.3 m out along the underside to the cornice's front edge (z 116.1 -> 120.35, a 90 deg convex edge). The game lost its ground (03.714).
  - The walk-off armed with no direction: `armed source=carry lb=1 speed=0.00 dir=0,0,0 walk_age_s=6.79`; the walk model gave none on the underside. So the LB ledge wrap never ran.
  - M21fl's LB `fall_on` then let the face fall go on upward through the cornice (y 8.4 -> 19.2, plane_d -11.9). The LB release then ended the hold (M21fl lb=0) and the hero dropped to the street.
- Changes (one failure, two guards):
  - With LB and no usable wrap direction at the walk-off, the travel of the last 6 written pinned positions (`gfRestRing`) gives the direction (`armed source=ring`).
  - With LB on a downward-facing face, `fall_on` lasts at most 0.35 s of walk-off (time for the ledge wrap); after that the hold ends like B (`down_face_push lb=1 ... action=cancel_like_b`).
- Camera level after the re-pin (M21fp): not judged in this run (no screenshot during the 0.9 s on the underside).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fq PASS; tools/test_face_walkoff.py PASS.

# M21fp - LB turns have no angle cap; transfers level the camera

- Owner instruction (2026-12-10, during the M21fo update): with LB held, the turn may be more than 90 deg. After the turn, gravity must point straight under the player and the camera must be level.
- Changes (one requirement, two places):
  - Walk re-pin: the M21fo 90 deg cap is removed. With LB any stable probe surface is taken; without LB the 50 deg limit stays.
  - Transfers (walk re-pin, blocked wrap, way back) now also arm the M21bc 2 s camera turn (preserve flags off, so the view follows the turned reference up).
    - Before, only ground entries and the edge-wrap pivot armed it. After a transfer the view kept its world orientation while the up turned.
  - Gravity: a transfer already sets the hold normal (gbN) as the face gravity up (`WS_GRAVITY_TEST start n=...`). To check at runtime.
- M21fo was not deployed (the update was stopped). It ships with M21fp.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fo/M21fp PASS (the M21fd assert was updated).

# M21fo - with LB held, the walk re-pin also takes 50-90 deg

- Run 20261210-230108 14:07:07-16 (VERIFIED-RUNTIME, DLL 22:53, keyboard): post entry onto the cornice slope (n 0,-0.351,0.936), then RMB(LB)+W 1.5 s.
  - The game slid the hero 1.75 m out along the flat underside (z 116.21 -> 117.97, y ~8.96).
  - M21fh capped the flag-1 plane steps (`flag1_cap total=0.640`, first runtime trigger). The hero then stood under the underside in the M21ew `walkoff_wait` (ground_h -0.37, flag 1), probe 8x 0,-1,0.
  - No LB wrap ran: the blocked wrap needs the hero blocked (it was sliding), and the walk re-pin stops at 50 deg (the turn is 67 deg).
- Change (one): in walk mode, a stable probe surface 50-90 deg from the hold is taken while LB is held (owner spec: near right angles only with LB). Without LB the 50 deg limit stays; landing re-pins are unchanged.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fo PASS.

# M21fn - side ledge wrap target from the probe when it sees the next face

- Case: run 20261210-223810 13:42:51.997 (M21fm run 3 below). At the post chamfer -> side edge (35 deg convex), the ledge wrap used the horizontal travel direction (-0.707,0,-0.707, the square guess); the real face is -0.985,0,0.174. The no-wall chain dropped the hero 3.6 m.
- Change (one): for a side ledge wrap (horizontal target), `ledgeWrap` reads the probe X+0x1C0 first.
  - It looks for the largest group (>= 3 of 9, matching within 5 deg) of side normals (|y| < 0.3) that differ from the old face by > 15 deg and point along the travel (dot > 0.3).
  - If found, the group's normal replaces the square guess (`EDGE_WRAP event=probe_target`). The pivot uses it unchanged.
  - Top/bottom edges and the no-probe case are as before.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fn PASS.
- Runtime (DLL 22:53, run 20261210-225355 13:59:50-52.7, VERIFIED-RUNTIME), same recipe as run 3: same sequence, no `probe_target` (the probe had no side group at the ledge request). Not triggered.
- Found in the same run: after the walk re-pin onto the chamfer, held A (LB) moved the hero diagonally down (dir -0.450,-0.771,-0.450), so it reached the chamfer's lower end instead of the side edge.
  - `WS_CAMERA_WRAP_FWD`: on the post face the forward was 1,0,0 with block_right 0,-1,0. After the transfer new_fwd 0.707,0,0.707, then `arm base=override` with block_right 0.543,-0.641,0.543.
  - Open: the forward re-expression after a walk re-pin onto a vertical chamfer gives a tilted right axis.

# M21fm - walk re-pin uses the majority probe normal

- Run 20261210-220856 13:14:05-13:14:27 (VERIFIED-RUNTIME, DLL 22:08, keyboard), post entry at y 8.45, then RMB(LB)+A held 7 s:
  - The hero walked along the post face (n 0,0,1, y 7.9) and stopped at the 45 deg chamfer corner, x -182.18 (the open "post corner stop").
  - With A held there, the probe X+0x1C0 held 4x the chamfer -0.71,0,0.71, 2x the bevel -0.66,-0.35,0.66 and 3x 0.71,0,0.71. Contact was empty, ground_h 0.16, flag 0.
  - The walk re-pin needs all 9 normals within 5 deg of the first, so nothing ran.
  - The previous run (20261210-215206) passed the same corner, because the probe there was clean.
- Change (one): in walk mode, when the normals disagree, the largest group (>= 4 of 9, strictly larger than any other group) is used.
  - The standoff/angle/stable checks after it are unchanged. Landing re-pins still need all 9 to match.
  - Log `near_skip why=majority` (only in the near-air case, like the other near_skip lines).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fm PASS.
- Runtime run 1 (DLL 22:24, run 20261210-222531, VERIFIED-RUNTIME): the Shift+W entry carried on into the slope re-pin (51.779) and up to the slope/underside corner (y 8.97).
  - With LB+A held, the game's loco steps were 0 for 5.4 s (13:31:57.9-32:03.3, plane_d -0.23, state 0xB4519A0, no MOD event), then the hero moved 8 m and walk re-pinned to the post face.
  - `near_skip why=majority n=0,-1,0 c=5` was seen once (the underside group, which did not pass the later checks).
  - The chamfer corner was not reached in this run.
- Runtime run 2 (run 20261210-223224 13:37:26-31, VERIFIED-RUNTIME): the hero passed the corner at y 6.0 with a clean probe: walk re-pin to the chamfer -0.707,0,0.707 (28.942), then to the post side -0.985,0,0.174 (30.680). It ended at x -188.6 with no cancel. Majority not used.
- Runtime run 3 (run 20261210-223810 13:42:51-53.5, VERIFIED-RUNTIME), entry at y 5.0:
  - Walk re-pin to the chamfer at x -182.3 (51.102).
  - At the chamfer -> side edge (35 deg convex), the LB ledge wrap fired first (51.997, walk dir -0.449,-0.772,-0.449, mostly down) with the square guess -0.707,0,-0.707.
  - Chain: `transfer_no_wall` -> `back_to_face` -> `transfer_no_wall` -> `face_fall`, then a walk re-pin to -0.985,0,0.174 (53.490).
  - The hero dropped y 5.0 -> 1.4 on the way. The M21fe half turn comes after face_fall in the chain, so it did not run.
- The y 7.75-9.1 corner stop (majority case) did not recur in these three runs.

# M21fl - on a downward-facing face the game's world-down push is no face-fall contact

- Run 20261210-215206 12:57:31-12:58:08 (VERIFIED-RUNTIME, DLL 21:45, keyboard), post entry at y 8.5, then RMB(LB)+A held 7 s:
  - The hero passed the post corner under the cornice this time: walk re-pins slope -> bevel -0.457,-0.764,0.456 (33.156) -> flat underside 0,-1,0 (34.041).
  - It then walked off the underside's edge.
  - With LB, the releases ended in `contact_abort` 2-3 ms later (game_push_u 0.24 and 0.76), so the ledge wrap (`armed source=carry lb=1`) never ran.
  - After LB was released, each release "landed" (`contact`, original_plane_d -1.67..-1.80) and the hero rose from y 9.8 to ~35 in 27 cycles, until the M21fg-r1 `stuck_cancel` at 08.133.
- Cause (VERIFIED-STATIC + runtime): `faceFallContact` reads a step along +up as a push from the surface. On a face with up.y < 0, the game's own world-down fall is such a step.
- Change (one): in `faceFallContact`, when up.y < -0.2:
  - With LB the fall goes on (`down_face_push lb=1 action=fall_on`), so the ledge wrap can take it.
  - Without LB the hold ends like B (`down_face_push lb=0 action=cancel_like_b`, once per 500 ms).
  - Interim for the open owner decision on no-LB walks past a convex edge onto an upward-gravity fall.
- Post corner open item: passing the corner was seen this run (same recipe as before). Not changed.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fl PASS; tools/test_face_walkoff.py PASS.

# M21fk - the third contact_abort at one spot within 5 s ends the hold like B

- Run 20261210-213340 12:35:31.6-40.2 (VERIFIED-RUNTIME, DLL 21:33, lamp wall low at y 6, A + jump + zip from x -153.1):
  - The zip landed 1.4 m past the side edge at x -159.7: `JUMP_LAND event=no_wall ground_h=3.301`.
  - Each face fall release was pushed back within 0.1 m (`land reason=contact_abort` at 33.791, 35.278, 37.092, 38.725, 40.123). The hero hovered there 6.5 s until the M21dd hang cancel dropped it to the street.
- M21fj runtime in the same run: no `game_fall_ended` land right after a release (the five ends were all contact aborts).
- Change (one): `faceFallContact` keeps the last three contact_abort times/positions. When all three fall within 5 s and 0.5 m, the hold ends like B. Log: `WS_FACE_FALL event=contact_abort_repeat`. Same end, ~3 s sooner.
- Open: why the game pushes the hero back there (HYPOTHESIS: the capsule rests on the corner trim while the game's ground ray misses it).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fk PASS; tools/test_face_walkoff.py PASS.
- Runtime (DLL 21:45, run 20261210-214620 12:48:50-57, VERIFIED-RUNTIME), high zip (y 22) past the side edge:
  - `no_wall ground_h=20.645` at 50.277, then one release at 50.674 (0.40 s) with no `game_fall_ended` land. M21fj PASS.
  - The face fall flew 25 m and landed (contact). Two more release/contact cycles (6.8 m, 8.0 m falls) followed on the next building's surfaces.
  - The low case (contact_abort repeat) did not reproduce, so M21fk has not triggered yet.

# M21fj - the walk-off quiet landing needs 0.2 s of walk-off

- Run 20261210-210525 12:07:19.404-19.889 (VERIFIED-RUNTIME, DLL 21:04): after the M21fi no-wall zip landing, the first release came as the game's fall began (window speed 3.0).
  - The game's world-down steps paused, and three quiet frames ended the walk-off at t 0.050 (`land reason=game_fall_ended`).
  - Two more releases followed (19.672 with window speed 0, then 19.889) before the real fall.
- Change (one): `FaceWalkoff::step` takes the quiet landing only after >= 0.2 s of walk-off. The M21ep foot case lands at 0.2 s instead of ~0.05 s.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fj PASS (the M21ep assert was updated).

# M21fi - no 0.5 s fall-ignore wait after a face jump/zip landing with no wall under it

- Run 20261210-205208 11:54:01.4-04.6 (VERIFIED-RUNTIME, DLL 20:44, lamp wall, keyboard, no LB): from x -155.6, A + jump + zip.
  - The zip went sideways (`source=camera_view` dir_side 0.995, speed 18). It carried the hero 11.5 m to x -167, 8.7 m past the side edge (x -158.3).
  - The arc landed on the held plane (z 199.57) with no wall there: game ground 22.9 m, flag 2.
  - The hero hovered 0.7 s: landing 02.401, game fall 02.800, `FACE_FALL release` 03.108.
  - The face fall (face gravity -z, no LB, M21cr) then carried him 29 m along the building side onto a ledge of the next building at z 170.5.
- Change (one): at a face jump/zip landing, game flag 2 with ground > 2 m sets the fall-ignore time to now (it was landing + 0.5 s). The walk-off check runs at once. Log `WS_FACE_JUMP_LAND event=no_wall`.
- Open / owner decision: zipping past a side edge without LB leaves the face. The face-gravity flight afterwards follows M21cr; same item as the no-LB convex edge cases.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fi PASS.
- Runtime (DLL 21:04, run 20261210-210525 12:07:18.0-22.8, VERIFIED-RUNTIME), same A zip from x -155.1:
  - `WS_FACE_JUMP_LAND event=no_wall ground_h=25.304 flag=2 zip=1` at 18.987; first `FACE_FALL release` at 19.404 (0.42 s, was 0.71 s).
  - A `game_fall_ended` land at 19.453 and two more releases (19.672, 19.889) followed before the free fall.
  - The face fall then went 25 m along -z and landed (contact) at z ~179. There the game swapped landing/fall (`PINNED_FALL` plane_d 0.33-0.80) and the M21dd hang cancel ended WS after 1.5 s.
- Open: the extra fall release/land cycles right after a no-wall landing (~0.5 s); the hang after a long face-gravity flight landing on another building's surface.

# M21fh - flag-1 plane step-outs capped at 0.8 m per hold

- Cause of the walk out under the cornice underside (run 20261210-192653 10:32:57.787-57.925, VERIFIED-RUNTIME): four `WS_FACE_PLANE_STEP event=out` steps with flag 1 (d 0.34-0.37 m) moved the held slope plane 1.43 m out with the hero.
  - These steps are the M21ew-r1 rule (on a downward-facing face, flag 1 with the game's ground within 0.3 m counts as standing).
  - A held W had slid the hero along the flat underside, and the game then stayed in its landing.
  - M21ew-r1's own case needed 0.71 m.
- Also checked: the 0.85 m drift during the slope stand (run 20261210-202022) was the W press carrying the hero up the slope for ~1 s until the underside stopped it at y 9.00. After that, game_pos stayed within +-0.03 m. Not a separate bug.
- Change (one): the flag-1 step-outs of one hold (keyed on `gfContactGen`) stop at 0.8 m in total; the next one logs `WS_FACE_PLANE_STEP event=flag1_cap`. Flag-0 steps are unchanged.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fh PASS (the M21ew-r1 assert was updated to the new condition).
- Runtime (DLL 20:44, run 20261210-204502 11:49:42-11:50:40, VERIFIED-RUNTIME, keyboard, no LB): post entry, then the walk re-pin onto the cornice slope.
  - W W: the hero stopped at the underside (y 9.07). S went back down and re-pinned to the post face. A/D walked 2.6-2.7 m along the face.
  - Back on the slope: A A D D A gave 3.3-3.7 m each along the slope; W stopped again at the underside.
  - 36 `fall_refused`, 0 stuck/cancel, game idle 0xB4595E0 after each move.
  - No flag-1 step-out happened in this run (two flag-0 steps at the entry), so the cap itself was not exercised. The walk out of run 192653 did not reproduce.

# M21fg-r2 - the M21fg probe check is reverted (the M21fg-r1 stuck cancel stays)

- Run 20261210-200426 11:09:31.6-35.9 (VERIFIED-RUNTIME, DLL 20:03): post entry, then the W walk re-pin onto the cornice slope n 0,-0.391,0.920 (31.597).
  - At 32.417, 0.8 s later, while the hero stood on the slope: `fall_allowed reason=ground_not_held_face probe_same=0` (ground_h -0.237, flag 1). The probe X+0x1C0 held no slope normal although the hero stood on the slope.
  - The game fell. 3 s later the M21fg-r1 `stuck_cancel` ended the hold and the hero dropped to the street (y 1.0).
  - A regression: the M21ew slope stand had been stable.
- Change (one): the M21fg probe condition is removed; `overhangFallRefuse` is back to M21ew/M21ew-r2.
  - The M21fg-r1 3 s stuck-fall cancel stays as a safety net. Here it worked as written: the hero did not stay stuck.
- Open again: walking out from the slope under the flat underside leaves the game in its landing (run 20261210-192653). The probe X+0x1C0 cannot tell whether the hero stands on the held face there.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fg-r2 PASS, M21fg-r1 PASS.
- Runtime (DLL 20:19, run 20261210-202022, VERIFIED-RUNTIME): post entry, then the W re-pin onto the cornice slope.
  - The hero stood there 8 s without input: 25 `fall_refused`, no `stuck_cancel`, game idle 0xB4595E0. The slope stand works again.
  - Seen: the hero crept 0.85 m up/out along the slope in those 8 s (y 8.60 -> 8.96, z 115.45 -> 116.22). Not followed up yet.

# M21fg - the M21ew fall refusal needs the ground under the feet to be the held face

- Case: the finding below (run 20261210-192653). The M21ew refusal kept the game in its landing for 20+ s against the flat cornice underside, a concave 67 deg turn from the held slope.
- Change (one): `overhangFallRefuse` also reads the walk re-pin probe (X+0x1C0, 9 normals). It refuses only when at least 5 of them are within 15 deg of the hold normal.
  - Otherwise the game's fall goes ahead. Log `WS_FACE_OVERHANG event=fall_allowed reason=ground_not_held_face probe_same=...` (1/s, capped 40).
  - The M21ew-r2 walk-off wait is unchanged.
- To check at runtime: the M21ew underside stand (the probe sees the held underside) must still be refused and stay stable; the concave case should leave the landing.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fg PASS.
- M21fg runtime (DLL 19:44, run 20261210-194520 10:49:40-10:53, VERIFIED-RUNTIME), post entry at y 8.73, W re-pin onto the cornice slope n -0.002,-0.351,0.936:
  - The M21ew underside stand did not reach the refusal here (1 `walkoff_wait`, 0 `fall_refused` while standing on the slope).
  - A second W took the hero 1.5 m out under the flat underside (z 116.24 -> 117.74, y +0.03). `fall_allowed reason=ground_not_held_face probe_same=0` (2 logs), then the landing refusal's `stuck_release` (1.5 s) let the fall through.
  - Worse than before: the game stayed in its fall for 2+ min while the pinned hold undid its world-down steps (`FALL_UNDO speed_over_9`, fall speed ~40, `fall_blocked=1`). S/W/A/D moved the hero < 0.01 m; before M21fg, D still moved it 0.6 m.
- M21fg-r1 (one change, safety net): a pinned hold whose game stays in its fall for 3 s with the hero moving < 0.3 m is cancelled like B. Log: `WS_FACE_PINNED_FALL event=stuck_cancel`.
  - The M21dd hang cancel only sees fall/landing swaps.
  - Open: the root cause, the walk out from the slope along the concave underside, is not fixed.
  - Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fg-r1 PASS.

# Finding (no code change) - stuck in the landing state against the flat cornice underside (concave 67 deg, no LB)

- Run 20261210-192653 10:32:30-10:33:20 (VERIFIED-RUNTIME, DLL 19:11, keyboard, no LB), post face entry at y 8.45:
  - W 0.6 s led to a walk re-pin onto the cornice slope n 0,-0.391,0.920 (23 deg, 44.487).
  - Short S/A/D presses then moved the hero 2 m out, under the flat cornice underside (n 0,-1,0).
  - Slope -> flat underside is a concave 67 deg turn, so no re-pin without LB. The probe there holds only 0,-1,0 and 0,0,1.
- From 10:32:57.3 the game stayed in its landing 0xB459DD0 for 20+ s.
  - Its ground was the flat underside 0.12-0.16 m away along the slope gravity (flag 2).
  - The M21ew refusal (`OVERHANG fall_refused` 60, `walkoff_wait` 40) kept refusing its fall. The landing settle restarted every ~240 ms (0.025 m each, 25 starts).
  - The plane follow had moved the held plane out with the hero (`FORCE_PLANE changed ... ws_position_minus_0.5n`, plane_d -0.03), about 2 m off the real slope.
  - A then did not move the hero (no loco state); D moved it 0.6 m. B still cancels.
- Open: M21ew refuses on any near ground, not only on the held face. HYPOTHESIS: restricting it to a ground whose probe normal matches the held normal would let the game's fall/slide resolve this concave corner. Not changed yet (the 50 s underside stand of M21ew must keep working).

# M21ff - the camera angle hold also runs while standing/walking on a face

- Zip check, run 20261210-184343 09:45:05-18 (VERIFIED-RUNTIME, DLL 18:14, lamp wall, keyboard):
  - The neutral zip went up 6.3 m (`source=facing`, fine).
  - The S zip (S 0.7 s, jump, zip) went sideways: dir up 0.298 / side -0.955. The S walk and its jump takeoff were already sideways (takeoff_v side -4.78).
  - Cause: between the S press (10.094) and the jump (10.863), the camera yaw +0x2CC turned -3.04 -> -1.28 (100 deg) and the pitch 0.18 -> 0.98.
  - A later plain S walk went straight along the camera's new direction.
- Cause (VERIFIED-STATIC): `angleHold` (M6v, the auto-centring-off hold for WALLSPRINT_CAMERA_AUTOCENTER=0) is skipped while `gbAirCam` is set.
  - M10p set gbAirCam at the hold start to allow re-centring in the air phase. It is cleared only at the hold end.
  - Since the hold became the standing face hold, the angle hold never ran on a face: `WS_CAMERA_SETTER angle_hold_writes=0` for the whole run (0-52 per session today).
  - So the game's follow turned the camera behind the walking hero.
- Change (one): the hold is skipped only while gbAirCam is set and the hero is in the face air (`gfFaceAirNow`: jumps and zips, where the M21du zip centring runs).
- Also seen (minor, no change): `WS_ZIP_CENTRE event=start` logs the previous zip direction. The centring starts on the jump press, about 9 ms before the new zip direction is stored, and reads the direction again each call.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ff PASS.
- Runtime (DLL 18:58, run 20261210-185922, VERIFIED-RUNTIME): `angle_hold_writes=1111` (was 0); the hold now runs on the face.
  - The S jump took off mostly down (v up -4.65 / side -1.83; it was side -4.78 before).
  - But the 0.42 s of jump air before the zip press still turned the yaw -3.04 -> -1.65, and the zip again went mostly sideways (landing up -4.80 / side -8.27).
- M21ff-r1 (one change): the hold is skipped only while a MOD zip is in the face air (`faAirZipMs` set and `gfFaceAirNow`), where M21du centres the camera.
  - In a plain face jump the hold now keeps the camera. The hold re-captures after the zip, since its 300 ms gap check resets it.
  - Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ff PASS (assert updated).
- M21ff-r1 runtime (DLL 19:11, run 20261210-191158 10:13:17-33, VERIFIED-RUNTIME), same sequence:
  - Neutral zip: up 6.2 m.
  - S zip: the yaw moved only -3.04 -> -2.82 (12 deg; it was 80-100 deg). Takeoff v up -4.80 / side -1.39, zip landing up -11.26 / side -3.41: down the wall. PASS.
  - Jump + W zip: M21du had centred the camera on the S zip (yaw 0.388, view down the wall), so W (camera forward) zipped down -9.37. Camera-relative, as specified.
  - A plain S walk afterwards went up the wall (toward the camera). `angle_hold_writes=1390`. No cancel or hang.
- Regression check with the hold on the face (DLL 19:11, run 20261210-192041 10:22:01-02.6, VERIFIED-RUNTIME): RMB+Shift+A round the lamp wall's left edge.
  - `pivot_start` -> `pivot_end camera_turn_calls=30` -> walk re-pin to -0.939,0,0.344 at 0.49 s -> 11 m along the side face.
  - The screenshot after the wrap shows the camera looking up the new side face. The wrap camera turn still works.
  - Run 20261210-191828: a mouse move gave `manual=18`, and the hold released for the mouse.
- Walk directions with the hold (run 20261210-192431, VERIFIED-RUNTIME), keys held 1.2 s each in the order A D A D W S:
  - Every move was 5.0-5.5 m at a constant 10.3-10.8 deg off the world axes; the second A/D pair repeated the first.
  - The offset is the camera yaw left by the entry; the hold now keeps it constant instead of letting the follow turn it.

# Analysis (no code change) - the walk direction on a face follows the camera yaw about the face normal

- Run 20261210-183227 09:33:5x (VERIFIED-RUNTIME, DLL 18:14, lamp wall n 0.02,0,1, keyboard, no mouse):
  - A 1.5 s: 7.2 m along -x and 0.52 m down. D: back 7.2 m and 0.58 m up. W 1 s: 4.1 m up and 0.33 m along -x.
  - So the stick frame is about 4.5 deg off the world horizontal.
  - A screenshot showed the camera looking up the wall with no visible roll.
- `WS_CAMERA_MAP_CHECK` at 09:34:07: setter rows r0 -0.022,-1.000,0 (the M21bf forward), r1 0.022,0,1 (up), r2 -0.997,-0.081,0.021.
  - r2 is the camera right. It is not r0 x r1 (-1,0.022,0.022) but carries the camera's yaw about the face normal (about 5 deg).
  - The walk follows it (`errors_deg ... 5.85`).
- Conclusion: the tilt is the camera-relative stick, as on the street (W goes where the camera looks). A mouse turn corrects it.
  - The 15 deg on the post (run 20261210-181444) is the same effect after the transfers turned the camera.
  - Not a code item. Owner check with a pad/mouse is in the R6 camera item.

# Runtime check - LB wraps at the top and bottom of the lamp wall (no code change)

- DLL 18:14 (M21fe), keyboard, RMB = LB, VERIFIED-RUNTIME.
- Top, run 20261210-182735: RMB+Shift+W for 6 s from y 31.9.
  - 09:29:00.120 `ledge_request n 0,1,0` at y 62.8 -> 328 ms blend -> `world_up_end` -> `GRAVITY_TEST restore reason=wrap_world_up`.
  - The hero then ran 20 m onto the roof (end -158.6, 61.0, 179.4). PASS.
- Bottom, run 20261210-182931: RMB+S for 6 s from y 23.3.
  - 09:30:55.229 at the foot: `BLOCKED_WRAP request kind=world_up dist 0.40 blocked_ms 203` -> `world_up_end` -> street.
  - The held S then walked away from the wall on the street, and W walked back to it (no WS entry without Shift). PASS.
- Side zip near the left edge, run 20261210-182531: the A zip landed on the same face 11.5 m along (no side-edge landing, no hang).
  - The following walk-offs without LB flew along the face gravity (55 m and 31 m) to the next building (spec: no wrap without LB).
  - M21fa `slow_hang` stays without runtime proof.

# M21fe - a side ledge wrap with no wall retries the half turn before the B cancel

- Run 20261210-173720 08:47:53.5-57.4 (VERIFIED-RUNTIME, DLL 17:36, LB+D walk on the post chamfer -0.707,0,0.707 back toward the post face 0,0,1 at y ~7.1).
  - The D walk climbed as it went (y 5.7 -> 7.1 over 5 m).
  - At the vertical edge between the two faces (45 deg, convex) the walk re-pin did not run: the probe there also holds the cornice underside normals. The game ended its ground (`PINNED_FALL`, 55.678).
  - The LB ledge wrap took the square guess n 0.707,0,0.707 (`pivot_start edge 0,1,0`), then `transfer_no_wall h 7.723 flag 2 action=cancel_like_b`.
  - After the cancel the hero moved 1 m into the post (z 114.3 -> 112.9, behind both faces) and fell to y 1.0 inside the building.
  - The owner saw the inside (outside visible as through glass, empty tiles) and spotted the wall clip.
- Change (one): in the M21cn/M21do no-wall chain, a side ledge wrap (walk dir |y| <= 0.3) that finds no wall retries once, before the B cancel.
  - The retry target is the half turn: normalize(old normal from the transfer + guessed normal), through the hero position. Here that is exactly 0,0,1.
  - It needs the half turn to be >= 10 deg from the old face. There is a 3 s cooldown, and a second no-wall still cancels like B.
  - Log `transfer_no_wall ... action=half_retry n=... from=...`.
- Not changed: the square guess itself. The probe point does not update while standing, so no probe normal could be confirmed at the ledge moment.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fe PASS.
- Runtime (DLL 18:14, run 20261210-181444, keyboard, VERIFIED-RUNTIME): the 45 deg edge wrap did not recur in four tries, so `half_retry` was not triggered (no runtime proof yet).
  - LB+A along the post face toward the chamfer corner stops at x -182.17 to -182.37 whenever the hero is at y 7.75-9.1, below the cornice. Seen three times this session.
  - At y 6.1-7.1 it passes, and the walk re-pin moves to the chamfer.
  - At the stop: the contact X+0x160 is empty while pushing (two reads). The probe X+0x1C0 mixes n 0,-1,0 (cornice underside), -0.71,0,0.71 (chamfer), 0.71,0,0.71 (a bevel facing +x) and -0.46,-0.76,0.46, so the walk re-pin (all 9 within 5 deg) never runs.
  - D, W and S still move from there. The owner reads it as an obstacle at the corner. HYPOTHESIS: the cornice moulding round the post corner blocks the body.
  - Open: auto-follow round that corner under the cornice (spec: <= 50 deg is automatic).
- Stick tilt on the face (pre-existing, camera dependent, VERIFIED-RUNTIME): a held A on n 0,0,1 rose 2.7 m over 10 m (about 15 deg) in this run.
  - In run 20261210-165702 (DLL 17:10, before M21fd) an LB+Shift+A on the lamp wall fell 3.4 m over 13 m.
  - The M21fd forward stayed constant through four transfers here (0.024,-1,0 on the face, 0.025,-0.936,-0.351 on the slope), so the tilt is not an M21fd drift. The keyboard has no camera correction.

# M21fd - a face transfer also turns the camera forward input (M21bf)

- Run 20261210-171919 08:25:36.6-41.5 (VERIFIED-RUNTIME, DLL 17:10, keyboard). LB (RMB) + A side walk on the post face n 0,0,1 at y 6.07:
  - 3 s of level walk along -x, about 5.6 m/s.
  - 39.916: walk re-pin onto the 45 deg chamfer -0.707,0,0.707 (`standoff=0.524`, 328 ms blend, `hold_no_hop plane_d 0.720 ground_h 0.810 flag 2`).
  - The game stayed in its loco 0xB4519A0: the fall request at 40.267 did not become a state change, and `WALL_LANDED` came at 40.351. No fall pose this time (the 12-09 corner case had 0.68 s).
  - The held A then walked the hero down the chamfer: y 6.07 -> 3.36 in 0.56 s, only 0.8 m sideways (`LOCOMOTION_DOWN dir_cos=0.786`). Camera map check 180/0/90 -> 171/9/142.
- Cause (VERIFIED-STATIC + M21bf HYPOTHESIS): the ground-entry start arms the M21bf forward re-expression only when it is not a transfer (M21cf). The edge wrap arms it at its pivot.
  - A walk re-pin (or concave) transfer turned the up but left the constant forward input. On a 45 deg turn, the camera-relative left became mostly down.
- Change (one): a transfer that is not an edge wrap pivot also arms `camFwdArm` (the chained-wrap path keeps an active override).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fd PASS.

# Runtime check - directional jumps and air input on the face (no code change)

- Run 20261210-171258 08:14:15-44 (VERIFIED-RUNTIME, DLL 17:10, lamp wall n 0,0,1, keyboard, no LB).
- Input: key held 0.5 s -> Space 0.12 s -> key held 0.25 s more -> second key held 0.9 s.
- Takeoff (all six): v_n 10.9 off the face, in-plane 4.975 m/s along the stick, flight 0.65 s, landing back on the face.

| keys | delta_up | delta_side |
|---|---|---|
| D then D | 0.17 | -3.25 |
| A then A | -0.48 | 3.23 |
| W then W | 3.16 | 0.27 |
| S then S | -3.45 | -0.27 |
| D then A (air reverse) | -1.26 | -1.15 |
| W then S (air reverse) | 1.12 | 1.20 |

- Movement-input jumps go in the stick direction, and air input steers them: a reverse key cuts the travel to about one third.
- No fall, cancel or hang in the run.
- Vanilla reference, run 20261210-171538 (VERIFIED-RUNTIME, street near the spawn, D held 0.5 s then Space, transform +0x30 sampled every 20 ms):
  - takeoff -> back to street height in about 0.7 s, peak +2.0 m, horizontal 3.6 m (about 5 m/s).
  - The face jump (4.975 m/s in-plane, 0.65 s, 3.2-3.4 m) matches it within about 10 %.
  - The W trial landed on a street object (y 1.5-1.9 flicker) and is not used.

# M21fc - the walk re-pin after a wrap waits 300 ms instead of 1 s

- Ground-equivalent sprint check, run 20261210-165431 (VERIFIED-RUNTIME, lamp wall n 0,0,1, keyboard, 1.6 s each):
  - Shift+S 13.4 m, Shift+W 13.5 m, Shift+A 15.6 m (about 8.4-9.7 m/s). No auto jump mid-face.
  - Past the left edge, Shift+A (no LB) got `EDGE_LEAP allowed ground_h=1.819` (M21cj), then the face-gravity flight to the building across (spec without LB).
- LB wrap check, run 20261210-165702 07:58:20.6-23.9 (VERIFIED-RUNTIME), RMB+Shift+A round the same edge:
  - `pivot_start` -> `ledge_request` n -0.997,0,-0.072 -> 328 ms blend -> `hold_no_hop plane_d=0 ground_h 0.056 flag 0`, idle on the side face. No leap, no fall. PASS.
  - The wrap normal is the square-to-face guess. The real side face is -0.939,0,0.344 (24 deg off, a 66 deg corner).
  - The walk re-pin moved there only at 23.904, because M21cs waits 1 s after the hold start (22.695).
- Change (one): the walk re-pin wait is 450 ms after a transfer and 300 ms after a hold start (was 1 s each, not runtime-derived).
  - The blend is still excluded, and the probe normal must stay 150 ms.
  - The old face is > 45 deg from the new plane, so the re-pin cannot go back to it.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fc PASS (the M21cs assert updated).
- Runtime (DLL 17:10, run 20261210-171053 08:12:15.6-17.1, VERIFIED-RUNTIME), same RMB+Shift+A wrap at y=40.6:
  - Wrap onto -1,0,0.003, then `hold_no_hop` at 16.007. The walk re-pin to -0.939,0,0.344 (19.9 deg) came at 16.499, 0.49 s after the hold (was 1.2 s).
  - Second blend 328 ms, `hold_no_hop ground_h=0.000 flag 0`, idle at 17.058. No fall, no cancel. PASS.

# M21fb - remove the M21eb zip view diagnostic

- The M21eb `WS_ZIP_VIEW view=...` line (+0xD44 view projected on the face vs the chosen zip direction, up to 60 per session) served the handedness question of the view-based zip.
- M21ec settled that question, and M21ey (yaw/rows first, VERIFIED-RUNTIME W/D zips = walk direction) closed it.
- Change (one): the block is removed. `WS_ZIP_VIEW event=from_angles` (M21ec-r1) stays.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fb PASS (the M21eb assert now checks the removal).
- Runtime smoke (DLL 16:46, run 20261210-164856, VERIFIED-RUNTIME): W and D zips on the lamp wall: `from_angles` -> `camera_view` dir 0.995/0.101 and 0.947/0.322, landings 11.69/1.18 and 10.92/3.67; no `WS_ZIP_VIEW view=` line, no hang/cancel.

# Finding (no code change): slow walk on the cornice underside

- Run 20261210-162340 07:28:20-07:30:15 (VERIFIED-RUNTIME, topost2 + face.py + Shift+W, walk re-pin onto n -0.002,-0.351,0.936):
  - RMB+W with the camera toward the building: loco 0xB4519A0, no position change in 3 s.
  - W after a +88 deg camera turn: 0.38 m in 1.5 s (Forward 0.999,0.041,0.018). W after turning back: 0.20 m.
  - The game's own speed was 5.80 m/s (`GROUND_TURN_RATE mean_speed`), but its steps were 0.01-0.02 m in the plane with +-0.03-0.10 m along the normal per call (`FACE_MOVE_SAMPLE`).
  - External read (memsamp, 0.1 s): contact X+0x160/+0x16C 0,0,0 (nothing pushed against), ground_h 0.085-0.105, flags 01010000.
  - No `FALL_UNDO`, no `OVERHANG` refusal during the walk.
- HYPOTHESIS: the game's own move/collision step is what stops the walk on a face whose gravity has an upward world part. Nothing in the MOD logs shows a refusal or undo.
- M21ef (LB straight down onto the panel underside) could not be retried from here: the walk does not reach the underside's outer edge.
- Next: read the game step (mover +0x600 / walk frame) per frame while walking there, or test a steeper downward face.

# R4 zip distance: vanilla reference measured (no code change)

- Vanilla air zip on a roof, run 20261210-161731 (VERIFIED-RUNTIME, 18 ms external reads of the hero transform +0x30, keyboard W + Space + Space):
  - Horizontal speed 7.4 m/s at the jump, then 15.3 / 16.0 / 16.1 m/s in the three 0.465 s spans after the zip, with no decay until the hero left the roof.
  - Vertical +4.5 m/s, then falling.
- MOD face zip: 18 m/s along the face with exponential decay (tau 0.5 s, `faceAirStep`), plus the walk velocity.
  - About 6.3 m from the zip itself in the remaining 0.6 s of air.
  - Totals 10-13.6 m from takeoff in every direction (117 logged zips, see M21ey).
- Conclusion: the direction dependence is gone (M21bb one zip per air, M21ec/M21ey direction). The face zip does not cover more distance than the vanilla zip over the same time.
- Owner check left: whether the face zip should keep the vanilla 16 m/s without decay (longer zips), or stay as is.

# Analysis (no code change): corner fall pose and the side-edge plane creep

- Corner fall pose, run 20261209-221132 13:13:44.509-45.185 (VERIFIED-RUNTIME, LB side walk round the 45 deg post chamfer):
  - 0.19 s: the game entered its fall with no state request (nothing to refuse) until the walk re-pin transfer (44.697).
  - 0.33 s: the transfer blend.
  - 0.15 s: after the blend the hero was still 0.737 m off the new plane (ground_h 0.828, flag 2) until the landing move 0xB44FD00 (45.185).
  - Total 0.68 s of fall pose. Shortening it needs either an earlier re-pin (before the game's ground ends) or a blend that ends on the new plane; neither is changed yet.
- Side-edge creep, run 20261210-160309 07:04:43-57 (VERIFIED-RUNTIME): the 0.05 m plane steps after `chain_cap` come from the M13 plane follow. It moves the plane 25 % of the hero's distance per frame after five quiet frames, so it only follows the hero, who sank in during each fall/landing swap. The cause is the swap itself; M21fa now ends such a hang within about 3 s.

# M21fa - the hang detector also counts slow swap bursts

- Run 20261210-160309 07:04:43-56.964 (VERIFIED-RUNTIME, the M21ez corner landing):
  - The fall / landing swaps came in bursts: 77 in 10 s after the key release, with gaps > 0.5 s.
  - The M21dd window restarts on a 0.5 s gap, so it reached its 1.5 s only at 07:04:56.964 (`hang_cancel_like_b`), 14 s after the landing.
  - Meanwhile the hero crept 1.5 m.
- Change (one): a second, slow window: >= 16 swaps over >= 3 s, gaps up to 2 s, < 2 m of travel.
  - It ends the hang the same way (M21en/M21es way back, else cancel like B). Log `slow_hang`.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21fa PASS (the M21dd assert updated to the new condition).
- Runtime (DLL 16:16, run 20261210-161731, VERIFIED-RUNTIME): W, D and A zips on the lamp wall all landed on the face, mid-wall (D at x -153.5).
  - The corner landing did not repeat, so `slow_hang` / `chain_cap` were not triggered: no runtime proof yet.
  - After the A zip (landing y 62) the game asked for its vanilla state 0xB440A50 at the top edge, and the M21h rule ended WS like B (07:19:28.374, existing behaviour).

# M21ey runtime + M21ez - total cap on the landing settle while the game swaps fall / landing

- M21ey runtime (DLL 15:48, run 20261210-154852, VERIFIED-RUNTIME, lamp wall n 0,0,1), `source=camera_view` via `from_angles`:
  - W: walk up 0.995 / side 0.10 -> zip 0.995 / 0.104, landing 11.46 / 1.12.
  - D: walk 0.945 / 0.327 -> zip 0.944 / 0.330, landing 10.91 / 3.77.
  - The zip now follows the walk direction.
- Found in that run (06:50:17.8-25.9, VERIFIED-RUNTIME):
  - The D zip landed just past the lamp wall's side edge (x -159.1). The game's contact was on the side face (`near_skip mixed_normals` n 0.990,0,0.142).
  - The game then swapped fall 0xB44E0B0 / landing 0xB459DD0 for 7.5 s (A did not move the hero).
  - Each swap opened a new settle window: 36 windows, inward moves summing to 6.9 m. The 1.5 m cap is per window.
  - The plane point went from z 199.57 to 197.43, and the hang cancel dropped the hero 40 m.
- Change (one): the inward settle is also capped at 2 m in total while the game stays in its fall / landing / landing-move / zip-air states. It resets on any other state or when not pinned. Log `chain_cap`.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ez PASS (the M21dl `act` assert now matches the prefix).
- Runtime (DLL 16:02, run 20261210-160309, VERIFIED-RUNTIME): the same W then D zips reproduced the corner landing (x -159.0, z 197.8, y 52).
  - `chain_cap moved=2.000` at 07:04:44.690. The settle stopped there; it no longer drove the plane metres into the building.
  - Still open: the game kept swapping fall 0xB44E0B0 with landing 0xB459DD0 / landing move 0xB44FD00 for 14 s (07:04:43-57). Meanwhile the plane point still crept in 0.05 m steps from another plane-follow path (z 198.42 -> 197.96), and A moved the hero up to y 61.
  - It ended with `cancel_by_B` at 07:04:57.034 with no logged trigger (a watchdog whose log cap was used up, HYPOTHESIS). The hero stood upright on the next roof's parapet (screenshot).
  - Next: find the plane-follow path that still creeps, and why the zip landing past a side edge is treated as ground (flag 1) by the game.

# M21ey - R4: the face zip direction from the camera yaw first

- R4 distance check (VERIFIED-RUNTIME, all `WS_FACE_ZIP` in logs 20261208-011237 .. 20261209-230106, 117 zips):
  - Moving zips (model / camera_view sources) land 10.1-12.1 m (side), 10.4-12.7 m (down) and 11.0-13.6 m (up) from the takeoff, in 0.8-1.0 s.
  - Larger values (14.0-15.7 m) appear only in the 12-08 builds before M21bb (one zip per air).
  - Standstill zips (`source=facing`) land at about 6 m.
  - So the distance no longer depends on the direction in a way the logs show. A clean vanilla street reference is still missing: one sample gave 8.1 m takeoff -> landing with 0.55 s position sampling (run 20261210-153441 06:36:05.563-07.042).
- Found in that run (06:37:07.283-07.728, VERIFIED-RUNTIME): W walk up the lamp wall n 0,0,1 with the camera looking mostly into the wall (+0xD44 view 0.499,-0.174,-0.849).
  - The walk took off up 0.988 / side 0.157.
  - The zip used the +0xD44 projection and went up -0.328 / side -0.945 (dot with the walk -0.47).
  - Yaw +0x2CC (-2.981) with rows +0x210 gives -0.158,0.987,0 (dot 1.000). That matches the M21ec-r1 runs 225432 / 225745, where the yaw path also matched the walk.
- Change (one): the yaw/rows view is read first; +0xD44 is only the fallback.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ey PASS.

# M21ex - the way back needs the hero near the transfer point

- Run 20261210-150745 06:09:07.880-11.4 (VERIFIED-RUNTIME, keyboard Shift+W up the lamp wall):
  - A walk re-pin moved the hero from the lamp chamfer (n 0.344,0,0.939) onto the main wall (n 0,0,1) at y 31.7.
  - He kept running up to y 54.9, where the game fell at the roof edge (ground gone, flag 2).
  - 2.97 s after the transfer, M21es `no_ground_way_back` sent him back to the chamfer normal. That infinite plane was 0.6 m away, but the face itself ends 23 m lower.
  - Result: `transfer_no_wall` -> cancel like B -> a 50 m drop to the street.
- Change (one): `faceWayBack` (M21en/M21es) also needs the hero within 2.5 m of the transfer point (the re-pin point of the new face, stored at the transfer as `geToP`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ex PASS (M21en asserts relaxed to the new statement shape).
- Runtime (DLL 15:23, run 20261210-152420, VERIFIED-RUNTIME): Shift+W 5 s up the lamp wall from y 31.9. There was no chamfer transfer before the top, so the way back was not exercised.
  - The hero ran over the top (y ~55) and flew 1.4 s along the face gravity (walk-off release, v_plane 10).
  - He landed upright on the facade across the street at y 72.6 (`face_transfer` n 0,0,1, screenshot).
  - No `no_ground_way_back`, no cancel. The exact 150745 sequence (chamfer re-pin, then top fall within 3 s) is not reproduced yet.

# Runtime: M21ew / -r1 / -r2 PASS (standing and walking on the cornice underside)

- Run 20261210-140513 (VERIFIED-RUNTIME, keyboard).
  - Shift+W entry on the post base face, then a walk re-pin onto the underside n -0.002,-0.351,0.936 (20.5 deg, 05:07:05.611).
  - The hold stayed on that face for 50 s: idle 0xB4595E0 and loco 0xB4519A0 alternated with W pulses (05:07:08.9-55.9).
    - No fall/landing swap.
    - No REAPPROACH.
    - No hang cancel.
  - Logs: `OVERHANG event=fall_refused` (flag 0-2, ground_h -0.15..0.11), `event=walkoff_wait` (ground_h 0.04-0.07).
  - The pulses walked him past the underside's far edge. The game's ground was gone (9999999), so the stuck-fall cancel ended WS at 05:07:55.938 (`cancel_like_b`), and he landed on the cornice top at y 9.0.
  - That end is the existing no-LB convex-edge behavior (the open owner question), not M21ew.
- Visual check, run 20261210-145007 (06:06:00.150, n -0.002,-0.351,0.936): the hero stands upright on the dark soffit with the camera behind him (screenshot, no fall pose).
- Before M21ew, the same face hung within 1-5 s in all 16 recorded entries.

# M21ew-r2 - on a downward-facing face with the game's ground near, the walk-off waits

- Runtime M21ew/-r1 (VERIFIED-RUNTIME):
  - Run 20261210-134632:
    - Base face, walk re-pin onto n 0,-0.391,0.920 (04:48:35.179). Fall refused from 35.744, plane step-out at flag 1 (`PLANE_STEP event=out d=0.355 flag=1`).
    - W was still held, so the hero walked past the underside edge. The ground was gone (9999999), so that fall was not refused (as designed).
    - The stuck-fall cancel then dropped him onto the cornice top at y 9.0, not the street.
  - Run 20261210-134917:
    - Walk re-pin onto n 0,-0.457,0.890 (27 deg, 04:52:53.377). The fall was refused and the plane stepped out at flag 1 (d 0.451, 0.358).
    - The game then stayed idle 0xB4595E0 for 11 s with no swap and no REAPPROACH.
    - From 04:52:55.6 the game moved the hero world-down 0.21 m per frame (`FALL_UNDO speed_over_9`, flag 1, ground_h -0.29), and the fall guard undid it.
    - At 04:53:04.399 the walk-off fired (`release reason=world_down_window_acceleration`), followed by fall/landing swaps.
- So on the underside the game applies its world fall even in idle. This fits the HYPOTHESIS that it does not count that contact as ground.
- Change (one): the walk-off waits (no time limit) while all of these hold:
  - pinned, face n.y < -0.2;
  - the game's ground is near (flag 0/1, |h| < 0.6 m).
  - Log: `WS_FACE_OVERHANG event=walkoff_wait ground_h= flag=`.
  - A real edge (ground gone, flag 2) still releases.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ew-r2 PASS.

# M21ew-r1 - on a downward-facing face the plane steps out to the hero at flag 1 (no 1 Hz REAPPROACH)

- Runtime M21ew (run 20261210-132925, VERIFIED-RUNTIME, post base face -> walk re-pin onto n 0,-0.391,0.920):
  - `WS_FACE_OVERHANG event=fall_refused` started at 04:31:29.038 (ground_h -0.201, flag 1).
  - The 70/s fall/landing swap became a 1 Hz cycle: landing 0xB459DD0 for ~0.85 s, then fall for ~0.15 s.
  - There was no hang cancel; the screenshot shows the hero standing on the underside. S walked him back down onto the base face (walk re-pin, 04:31:59.138).
- Cause of the cycle: `WS_GRAVITY_FORCE_REAPPROACH d=0.713 reason=off_followed_plane_gt_0.3m_0.2s` once per second.
  - The hero stood 0.71 m outside the followed plane with flag 1, and M21bh's step-out only accepts flag 0.
  - REAPPROACH unpins the hero, and the fall request is allowed while unpinned (`face_state=other` at each fall).
- Change (one): in the M21bh step-out, flag 1 with the game's ground within 0.3 m also counts as standing, on a downward-facing face (n.y < -0.2) only. `WS_FACE_PLANE_STEP` now logs the flag.
- VERIFIED-STATIC lead for the HYPOTHESIS that the game treats downward normals as a ceiling:
  - dumpbin scan of Spider-Man2.exe .text: 24 byte stores to `[reg+45Ch]` (the mover air flag X+0x45C).
  - 16 of them cluster at RVA 0xBFAACC-0xC02DD4, the likely ground-classification code to read next.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ew-r1 PASS (M21bh assert updated).

# M21ew - refuse the game's fall on a downward-facing face while its ground is near

- Evidence: run 20261210-131039 04:14:19.672 (VERIFIED-RUNTIME). On the cornice underside n -0.665,-0.342,0.664 the game went idle, then 95 ms later asked for its fall with its ground right there (`PINNED_FALL ... ground_h=-0.002 air_flag=1`).
  - Allowed, that fall became the fall/landing loop that ended in `hang_cancel_like_b`.
  - It is the same failure as the 16-entry table in the previous section.
- Change (one): `overhangFallRefuse` in the hold and veto callbacks refuses the fall request 0xB44E0B0 when all of these hold:
  - pinned, not in the face air, not walking off, no stop hop;
  - face n.y < -0.2;
  - the game's ground is near (flag 0/1, or flag 2 with -0.6..0.75 m).
  - Log: `WS_FACE_OVERHANG event=fall_refused n= ny= ground_h= flag= state=` (first and every 100th refusal per 2 s window, cap 60).
  - A real edge (ground gone) is not refused, so the ledge wrap and the walk-off still get the request.
- HYPOTHESIS to check in game: with the fall refused, the game keeps idle/loco on the underside.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ew PASS.

# Runtime analysis: the game cannot stand still on a downward-facing face (no code change)

- Run 20261210-131039 (VERIFIED-RUNTIME, keyboard):
  - Post chamfer n -0.707,0,0.707. Walking up, the head met the slab n 0,-1,0 at y 8.45 (`BLOCKED_WRAP lb_not_held`); the hero stood there stably (idle 0xB4595E0, 10 s+).
  - A later W climb was taken by the walk re-pin onto the cornice underside n -0.665,-0.342,0.664 (20 deg, 04:14:16.236).
  - After the stick was released the game went idle -> fall -> landing swaps (21.6). `hang_cancel_like_b` followed at 23.321; the hero fell to the street.
  - The M21en way back was not taken. The hero was about 1.47 m off the chamfer plane (computed from the entry point; the old-face point is not logged).
- All entries onto faces with n.y < -0.03 in the last 120 logs (outcome = first end event after the entry):
  - n.y -0.34 to -0.54: 16 entries.
    - 0 settled.
    - 9 ended in `hang_cancel_like_b`, `stuck_fall` or `cancel_like_b`.
    - 1 ended in `hang_way_back`.
    - 2 ended in a hold restore.
    - 4 walked on to another face.
  - No entries between n.y -0.03 and -0.34 are on record, so the threshold is unknown.
- History: before M21cw the walk re-pin kept the old face on this 23 deg underside (`slope_kept`), and the hero still looped fall/landing (20261209-092918). Neither following nor keeping the face lets the hero stand there.
- HYPOTHESIS: the game classifies a contact with a downward world normal as a ceiling, whatever gravity the MOD substitutes, so it never keeps idle or loco grounded on it. Not verified: needs the game's ground/ceiling classification (static analysis) or a mild-overhang test face.
- Open (owner decision with that finding): what WS does at an overhang reached by a shallow change.
  - Today: follow, then a hang or stuck-fall cancel, so the hero falls with world gravity.
  - Alternatives: block the walk before it (the hero stays below, like the slab case), or a way back from any distance.

# M21ev - cleanup: remove the M21dg blocked-scan dump

- The once-per-block unit-vector dump `WS_FACE_BLOCKED_SCAN` (10 per process, ~1.8 KB each) found the contact layout.
  - The blocked wrap now reads that contact directly (X+0x160 / +0x16C; M21dh, M21eo PASS 20261210-111912).
- Change (one): only the dump at the end of `blockedScanStep` is removed. The block detection and the LB wrap are unchanged.
- Runtime 20261210-130548 (VERIFIED-RUNTIME, blocktest): `BLOCKED_WRAP event=request kind=world_up dist=0.40 blocked_ms=203` (04:07:34.946), then the street hold. The DLL has no `WS_FACE_BLOCKED_SCAN` string.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py all PASS (M21dg assert now checks the removal).

# M21eu - cleanup: remove the M21cq / M21cq-r1 mover dumps

- The landing dumps `WS_GROUND_NORMAL_SCAN` / `WS_GROUND_NORMAL_RAW` (12 per process, ~1.8 KB each) were only there to find the contact layout.
  - That layout is known: X+0x160 point, X+0x16C normal (M21cr, VERIFIED-RUNTIME), and it was used again today in run 20261210-121008.
- Change (one): the block is removed. No behaviour depends on it (read-only logging).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py all PASS (M21cq asserts now check the removal).

# Runtime: M21ce and M21bg seen working in today's runs (no code change)

- M21ce (VERIFIED-RUNTIME, run 20261210-123258): after the walk-off contact landing at 03:35:44.082:
  - `WS_FACE_LAND_SETTLE event=start h=0.110 since_landing_s=0.154` (44.236)
  - `event=end reason=grounded_flag` (44.252, flag 1)
  - That run had 25 start/end pairs and no stuck landing.
- M21bg (VERIFIED-RUNTIME, runs 20261210-120716 and 123724): `WS_CAMERA_WRAP_FWD event=arm` at each hold, then `writing` (e.g. new_fwd -0.014,-0.834,0.551), then `end` at the hold end (847 and 2155 writes).

# Runtime: M21bk vanilla_wr branch PASS; M21er-r1 PASS with the default ini

- Run 20261210-123724 (VERIFIED-RUNTIME, keyboard, ground entry on).
- Setup: WS on the lamp wall at y 34.1, then dodge (B cancel), then Shift+W held through the fall.
  - The B block (1.5 s) vetoed 162 WR requests.
  - At its end: `WS_GROUND_ENTRY event=fast_fall decision=vanilla_wr vy=-16.86 ground_h=16.30 flag=2 need_m=18.6` (03:39:05.307). The game started its WR 0xB467FD0.
  - This resolves the M21bk UNKNOWN: X+0x440 is valid 16 m above the ground (flag 2).
  - No crash. The game was alive afterwards.
- The vanilla WR ran up to the roof (0xB4507C0 at 07.558). `WS_GRAVITY_TEST restore test=2 reason=wr_top_vault` (07.961): M21er-r1 also works with the default ini.
- Keyboard note: the vanilla WR needs Shift (sprint) held toward the wall; W alone gave no WR request.

# Runtime: M21em PASS; walk-off from the lamp ledge crosses the street (spec); M21bk still not reached

- Run 20261210-123258 (VERIFIED-RUNTIME, keyboard, ground entry on).
- Attempt at M21bk (B-cancel at y 26.9 on the lamp wall, then W): the fall landed on the ledge at y ~10 after 1 s (`crawl_contact` entry). No WR request, so `fast_fall` was not logged.
- Then W walked the hero down the wall (camera-relative dir -0.5,-0.866) and off the ledge edge without LB.
  - 03:35:43.254: walk-off.
  - First face-gravity fall: 5.6 m along -n, landing at 44.08 (`steep_lb_not_held` n -0.939,0,0.344).
  - Second release at 49.056: 20.2 m along -n, landing at 50.19 on the other building (70 deg off, `concave_lb_not_held`, kept the old normal).
  - The game then sat in 0xB450DC0, hero at (-168.68, 20.87, 172.13), for 48 s with the stick neutral.
  - This matches the owner spec (no LB: the face gravity is kept). It is listed for the owner as a play-feel question.
- M21em PASS: W held for 1.5 s with no movement gave `WS_FACE_STUCK_STATE event=cancel_like_b state=0xb450dc0` (03:36:39.001).
  - The hero fell to the street (y 0.85) and stood (0xB4595E0).
  - 0xB450DC0 is the fourth game state the hold cannot run.

# Runtime: M21er-r1 PASS

- Run 20261210-123021 (VERIFIED-RUNTIME, keyboard). `WALLSPRINT_WS_GROUND_ENTRY=0` was set for this run only; the installed ini was restored to 1 afterwards.
  - Same lamp-wall sprint as before.
  - At 03:31:36.698 the climb over the top ended WS: `WS_GRAVITY_TEST restore test=1 reason=wr_top_vault held_ms=0`. The hero stood on the roof with world gravity.
  - With W still held, a short vanilla WR on a higher wall part of the roof followed: 0xB467FD0 -> 0xB468CD0 -> idle, then the hold test=2 with n 0,0,1.
  - The hero then stood on that wall at y 64.9, the old-path WS as designed (screenshot: camera turned 90 deg).

# M21er-r1 - latch the WR -> top-climb change (the state moves on before the hold starts)

- Run 20261210-121755 (VERIFIED-RUNTIME). Setup: keyboard; `WALLSPRINT_WS_GROUND_ENTRY=0` set in the installed ini for this test only, so that a sprint into the lamp wall gives the vanilla WR again.
  - 03:19:04.470: WR 0xB467FD0, `GRAVITY_TEST armed`.
  - 07.890: 0xB4507C0 (climb over the top).
  - 08.212: 0xB454950.
  - 08.320: `GRAVITY_TEST start` (hold with the wall normal). The hero then stood pinned at y 59.3.
  - M21er missed it: by the time the hold started, the current state was no longer 0xB4507C0.
- Also seen (20261210-121514 03:16:38.919-39.328): 0xB441FF0 -> 0xB4507C0 after a street obstacle vault. So 0xB4507C0 is not only the WR top climb.
- Change (one): the change WR 0xB467FD0 -> 0xB4507C0 is latched (`gWrTopVaultMs`). A hold start within 2 s of it ends WS (`wr_top_vault`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21er-r1 PASS.

# Runtime: the post "chamfer" is the underside of a cornice (geometry item resolved)

- 20261210-121008 (VERIFIED-RUNTIME, external read of the mover at rest):
  - Sequence: post base face n 0,0,1 → walk re-pin onto n 0,-0.391,0.920 → W on → stop. The game then swapped fall/landing about 70 times per second.
  - Hero (-150.72, 10.29, 117.08).
  - Contact X+0x160 (-150.72, 9.00, 118.23), normal X+0x16C (0, 1, 0): an upward floor 1.3 m below and 1.15 m outward.
  - Ground height 9999999, air flag 0x102.
  - Reading: the 23 deg "chamfer" faces downward. It is the underside of a cornice that sticks out above the base face, and its outer edge leads (about 113 deg, convex) onto the cornice top at y 9.0.
  - Walking past that edge without LB kept the hero pinned on the extended underside plane. The plane's gravity (0, +0.391, -0.920) has an upward part, so the hero hovered 1.3 m above the cornice top with no ground along gravity. M21dd then ended WS like B.
- 20261210-120716: the same route ended in `hang_cancel_like_b` 5.4 s after the transfer. The hero was 2.4 m from the base face, so the M21en/M21es way back (1 m) did not apply.
- Still open (design): what WS should do when the hero walks past a convex edge without LB onto a plane whose gravity points partly up.
  - Today: pinned on the virtual plane, then the safety cancel.
  - Spec reading (M21cr): gravity unchanged, so a face-gravity walk-off. That would carry the hero up and into the wall above the cornice.

# M21et - a slightly negative ground height at the transfer check counts as a wall

- Run 20261210-115429 (VERIFIED-RUNTIME, post base face n 0,0,1).
  - Shift+W entry (02:56:23.214), then a walk re-pin onto the chamfer n -0.002,-0.351,0.936 (20.5 deg) at 24.693.
  - The game then went 0xB453400 -> 0xB44F4C0 with the stick neutral.
  - 330 ms after the transfer, the no-wall check read h -0.059 flag 1 and cancelled like B (`transfer_no_wall ... action=cancel_like_b`, 25.026). The hero fell to the street.
  - The rule was `gh >= 0`, so the feet 6 cm into the surface read as "no wall". M21cn had already seen h -0.015 at a real wall.
  - M21es did not run (no no-ground fall).
- Change (one): `wallSeen` accepts heights from -0.5 m.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21et PASS.

# M21es - a no-ground fall right after a shallow transfer goes back to the previous face

- Run 20261210-113808 (VERIFIED-RUNTIME, keyboard, post base face n 0,0,1 at z 115.33):
  - Shift+W entry (02:41:53.570), then W up the face.
  - 02:42:05.691: walk re-pin onto the chamfer n 0,-0.391,0.920 (23 deg) at y 8.6.
  - 0.7 s later (06.398) the game went into its fall 0xB44E0B0 with no ground (ground_h 9999999, flag 2).
  - The pinned hero stayed in that fall 3.4 s (moved +x 6.7 m while W was held) until `stuck_fall action=cancel_like_b` (09.776).
  - This is the chamfer item again, in its fall form instead of the hang form.
- Change (one):
  - The M21en way back is now a shared `faceWayBack` (same rules: pinned, shallow previous face, within 1 m of it, once per 10 s).
  - In a pinned fall with no ground (flag 2, > 0.75 m) within 3 s of a transfer, it runs at once: `WS_FACE_FALL event=no_ground_way_back`.
  - A second such fall within 10 s keeps the stuck-fall cancel.
- HYPOTHESIS: walking on into the slab underside (67 deg from the chamfer, no LB) is what removed the game's ground.
- Also from 20261210-113509 02:36:35-45 (top edge, no LB, Shift+W): `EDGE_LEAP allowed` let the game leap over the top at 9.9 m/s up the face.
  - The face gravity then carried the hero 83 m across the roof (z 199.6 -> 116.2) and up to y 100, because the face gravity does not slow the upward motion.
  - It landed on another wall, n 0,0,1 (`ground_entry` test 1), pinned and standing.
  - This matches the M21cr spec (no LB: gravity unchanged). The 40 m rise is listed for the owner.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21es PASS (M21en assertion updated).

# M21er - a WR that ends by climbing over the top ends WS (no hold)

- Run 20261210-095356 00:56:18-29 (VERIFIED-RUNTIME, towall): Shift+W from the street.
  - A vanilla WR went up the lamp wall (old WR path, `armed test=1`, y 1.5 -> 61 in 3 s) and ended in 0xB4507C0, the climb over the top edge (y 61 -> 65.5).
  - The hold started at 21.572 with gravity n 0.002,0,1 (plane point y 60.55). The hero stood on the roof under that sideways gravity (`face_state=released`); S moved it along the roof.
  - It then went onto a perch, and M21el ended WS (`WS_FACE_VANILLA_STATE event=cancel_like_b state=0xb440a50`, 00:56:29.234). That is an M21el runtime PASS.
- Change (one): when the old-path WS ends while the game is in 0xB4507C0, WS ends with the world gravity (`restore reason=wr_top_vault`) instead of starting the hold. HYPOTHESIS: 0xB4507C0 is the top climb; it was seen once.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21er PASS.

# Runtime: M21eo blocked wrap from a standstill PASS; M21bk vanilla branch still not reached; M21eq-r6 PASS

- 20261210-111912 (VERIFIED-RUNTIME, lamp wall n 0.022,0,1, x -144 with no ledge below): S down the face without LB, then a stop at the wall foot (pinned, plane_d -0.01..-0.22).
  - RMB(=LB) then S from the standstill: `WS_FACE_BLOCKED_WRAP event=request kind=world_up n=0,1,0 point=-143.347,1.000,200.468 dist=0.40 blocked_ms=203` (02:20:57.353), face transfer to world up (57.383).
  - The hero walked out onto the street (z 207.4), then standing idle. M21eo: PASS.
  - M21ep (the release left at plane_d -0.06): the hero stayed pinned at the foot, so it did not reproduce and is still not directly verified.
- 20261210-111242 (VERIFIED-RUNTIME): the landing-move entry on the ledge kept refusing the crawl start (`on_face=1` at n=150 in 0xB44FD00), then the run went up the face and the hero transferred onto the 20 deg face n 0.344,0,0.939 standing. M21eq-r6: PASS.
- 20261210-111458 (VERIFIED-RUNTIME): B cancel from y 27.7 with W held.
  - The hero fell to the street in 1.4 s. The 1.5 s B block covered almost all of the fall, and no WR request came in the 0.6 s after it.
  - No `fast_fall` line. The M21bk vanilla-WR branch still needs a fast fall that is not a B cancel (e.g. a swing into a wall); it has not been reached by the keyboard tests so far.

# M21eq-r6 - the landing states count as the face run/idle for the crawl refusal

- Run 20261210-110036 (VERIFIED-RUNTIME, M21bk fast-fall attempt: lamp wall y 31.8, ALT then W held).
  - Keyboard dodge cancel worked again (`WS_DODGE_CANCEL event=b_tap`, block 1.5 s).
  - The hero landed on the ledge at y 9, so there was no fast WR request and no `fast_fall` line. The M21bk vanilla-WR branch is still not exercised.
  - The landing move 0xB44FD00 then asked for the crawl start, and the `crawl_contact` entry started (02:01:57.684, standoff 0.40).
  - The crawl start kept coming in 0xB44FD00. That state was not in the uncapped set, so it hit the cap (150 at 58.422), and the hold went into the crawl family (58.423).
- Change (one): the landing 0xB459DD0 and the landing move 0xB44FD00 join the run/idle set with no refusal cap.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21eq-r6 PASS.

# M21eq runtime - standing entry from the ledge and from the street (crawl start refused)

- Runs on the M21eq-r5 build, lamp wall n (0, 0, 1). All three cases below are VERIFIED-RUNTIME PASS: no crawl state, standing pose, no `FACE_FALL release`, no `STUCK`.
  - 20261210-105049: ledge (y 9), Shift+W.
    - The game's WR request became the entry (01:52:13.955, standoff 0.51); one `crawl_refused_entry`.
    - The game stayed in its run 0xB4519A0 up the face to y 21.4, then standing idle 0xB4595E0, pinned.
  - 20261210-105244: ledge, Shift+W. This is the case that failed in run 040713.
    - The crawl start came from idle before any run; `crawl_context p=-148.420,10.000,199.577 n=0.002,0,1` → `request source=crawl_contact` → start (standoff 0.40).
    - The hero ran up to y 16.8, then idle.
  - 20261210-105432: street, walk (no Shift) into the wall.
    - `crawl_context` → `crawl_contact` entry (standoff 0.60).
    - The game asked for the crawl start every frame for the whole walk up the face (`on_face=1`, about 210 refusals per second, 01:56:27.0-30.0).
    - The hero walked up standing to y 7.0, then idle, pinned.
- Still open: why the game keeps asking for the crawl start while walking on the face (HYPOTHESIS: its wall probe still sees the face ahead). The refusal costs nothing visible.

# M21eq-r5 - no cap on the crawl refusal while the hero runs or idles on the face

- M21eq-r4 runtime 20261210-103201 (VERIFIED-RUNTIME): from the street the crawl context now reads right
  (`crawl_context p=-150.031,2.001,199.533 n=0.002,0.000,1.000`) and the `crawl_contact` entry started with standoff
  0.449 (01:34:35.980). r4 offsets: VERIFIED-RUNTIME. After the gravity turned (36.301) the game asked for the crawl
  start every frame (150 refusals in 0.75 s) while the hero walked up the face standing (y 1.7 -> 3.5); at the cap the
  crawl was allowed (36.733) and the hero fell off the face (`WS_FACE_FALL event=release` 37.031). far_plane did not fire.
- Change (one): while the face gravity is on and the game is in its run/idle (0xB4519A0 / 0xB4595E0) the crawl start is
  refused without a cap; the log line repeats every 150 refusals with `on_face=1`.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21eq-r5 PASS.

# M21eq-r4 - far request planes are dropped; crawl context offsets fixed

- M21eq-r3 runtime 20261210-101923 (VERIFIED-RUNTIME, same ledge sprint): the first crawl request was refused and its
  context was read at the WR layout (+0x2C): `crawl_context p=199.586,0.002,0.000 n=1.000,0.000,0.000`. That plane started
  an entry with standoff -352.4 m (01:21:00.919) and the hero ended at (906.5, 3.4, 157.2). The crawl context is shifted by
  12 bytes: point at +0x24 (z = 199.586 matches the WR point -152.9, 10.0, 199.586), normal at +0x30 (0.002, 0, 1).
  `crawl_refused_entry` ran (n=1 at 00.885). The ledge question itself was not answered in this run.
- Changes (both for this one bug):
  - (a) The crawl context is read at +0x24 and +0x30.
  - (b) Safety guard: a ground entry (not a face transfer) whose plane is more than 3 m from the hero is dropped (`WS_GROUND_ENTRY event=refused reason=far_plane`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21eq-r4 PASS.

# M21eq-r3 - the crawl start is refused while an entry runs and in the first 1 s of a hold

- M21eq-r2 runtime 20261210-100611 (VERIFIED-RUNTIME, ledge y 9 at (-152.8, 9.0, 200.0), Shift+W into the wall): the
  game's WR request became the entry this time (01:08:00.933 request, 01.040 start, standoff 0.33), the 30 armed crawl
  refusals ran (00.989-01.114), then the crawl start was allowed at 01.126 with hold=1, before the gravity test start
  (01.368): crawl family again (0xB463E40, 0xB463C10, 0xB465FB0, WR, 0xB465AB0) = crouched hold. No `crawl_context` line
  (the r2 path did not run: the WR request came first).
- Change (one): `crawlEntryRefuse` refuses 0xB4635E0 in the hold, veto, entry and same-face callbacks while the entry veto
  window runs or for 1 s after the hold start; at most 150 refusals per 2.5 s. Log `crawl_refused_entry`.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21eq-r3 PASS.
- Test tooling (not repo): an Esc injected by the keyboard script reached the Claude app and interrupted the session
  three times; Esc is no longer injected. The game launch hung while PSPC SDK helpers of a killed game ran; they are
  now stopped before each launch.

# M21eq-r2 - the crawl start request's context is tried before the mover contact

- M21eq-r1 runtime 20261210-040713 (VERIFIED-RUNTIME): the 30 refusals came at 19:09:54.433-.566 while the game was still
  in idle 0xB4595E0 (before the run), with no mover contact, so no `source=crawl_contact` entry; the crawl family and the
  old WR path followed again (crouched hold).
- Change (one): at a refused crawl start the request's context (+0x2C point and normal, as for the WR request) is read
  first (logged as `WS_GROUND_ENTRY event=crawl_context` for the first refusals), then the mover contact. HYPOTHESIS: the
  crawl context has the same layout as the WR context (not verified).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21eq-r2 PASS.

# M21eq-r1 - the refused crawl start starts the entry from the mover contact

- M21eq runtime 20261210-035317 (VERIFIED-RUNTIME, same ledge sprint): 30 `crawl_refused` in 131 ms (18:55:55.219-.350,
  state loco 0xB4519A0), then the crawl start was allowed and its WR request became the entry (55.376/55.437); the game
  stayed in the crawl family (0xB463E40, 0xB465FB0, WR, 0xB465AB0, crawl idle 0xB463C10): still crouched. The WR request
  only comes from the crawl start.
- Change (one): at a refused crawl start the entry is requested from the mover contact (X+0x160 point, X+0x16C normal,
  wall-like |n.y| < 0.3), log `WS_GROUND_ENTRY event=request source=crawl_contact`; the run state stays.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21eq-r1 PASS.

# M21eq - the crawl start is refused while the ground entry is armed

- Run 20261210-033658 (VERIFIED-RUNTIME, keyboard): ALT (the game's dodge) on the face at y 25.5 -> `WS_DODGE_CANCEL
  event=b_tap` -> B cancel -> landing on the wall ledge at y 9 (M21ao keyboard dodge cancel: PASS). Then Shift+W from the
  ledge into the wall 0.5 m away: loco 18:40:26.588 -> crawl start 0xB4635E0 (26.616) -> 0xB463E40 -> 0xB465FB0 -> WR
  0xB467FD0 -> old WR path `armed test=2` -> 0xB465AB0 -> crawl idle 0xB463C10, hold start 28.515: the hero stayed
  crouched (screen) and W moved it in the crawl (0xB4635E0/0xB463E40, ~2 m/s).
- An automatic A in the crawl (M21l, `WALLSPRINT_WS_CRAWL_STAND`) was switched off by the owner (M21n: the automatic jump
  to stand looked unnatural), so it is not used. Tried and reverted before commit: the same A from the per-frame step.
- Change (one): in the entry callback (no hold, entry armed) the crawl start request 0xB4635E0 is refused, so the run goes
  on to the game's WR request = the standing ground entry; at most 30 refusals per 1.5 s (no freeze), log
  `WS_GROUND_ENTRY event=crawl_refused`. HYPOTHESIS until the runtime check.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21eq PASS.

# Runtime M21ep build (run 20261210-033132, no code change)

- Side walk-off without LB, then RMB+A during the slide: 18:34:23.025 landing re-pin with LB at 69.6 deg onto the
  building side n -0.939,0,0.344 (VERIFIED-RUNTIME). S 8 s to the foot: one release and a contact landing
  (18:34:56.685 / 57.009), face_state stayed pinned (22 lines). The -0.06 m case of M21ep was not reproduced (open).
- Standstill RMB+S at the foot: 18:35:24.650 `BLOCKED_WRAP request kind=world_up` -> restore wrap_world_up, hero on the
  street (y 1.0). M21ek PASS on a second face.

# M21ep - a face fall that stops just inside the original plane still lands

- Run 20261210-031454 (VERIFIED-RUNTIME): on the building side (after the LB recovery) W/D/jump fine, then S 10 s down:
  walk re-pin 18.7 deg onto n -0.779,0,0.626 at y 4.8 (18:19:24.338), and at the foot 18:19:26.684 `FACE_FALL release
  ... v_u=0 v_plane=0 plane_d=-0.050`. The hero stood at y 1.494 (air flag 0, ground 0.065 m, external read) with
  plane_d -0.06 for 30 s and the hold stayed `face_state=released` even while walking up 6.6 m afterwards: FaceWalkoff
  lands only when the hero is > -0.05 m from the original plane.
- Change (one): the quiet landing allows up to 0.3 m inside the original plane.
- Checks: syntax check (-Werror) OK; test_face_wr_start.py M21ep PASS; test_face_walkoff.py (deep quiet-landing refusal at
  -1 m) and test_face_locomotion_down.py PASS.

# Runtime notes, runs 20261210-031047 / 031454 (M21eo build, no code change)

- Side walk-off without LB from the lamp wall at y ~41-48 (both runs, VERIFIED-RUNTIME): face-gravity fall along -z,
  landing on the building side n -0.939,0,0.344 (`steep_lb_not_held`), then land/release repeated every ~1.3 s while the
  hero slid along it. Without input (031047 18:14:08.921) M21dd `hang_cancel_like_b` ended WS and the hero fell 40 m
  to the street (world gravity). As specified (no LB = no near-right-angle transfer), noted for the owner.
- With LB+A during the slide (031454 18:18:03-04.6): `ledge_skipped ground_near` twice, then `ledge_request` onto
  n -1,0,0.002, then the landing re-pin (20 deg, automatic) onto n -0.939,0,0.344 at 18:18:06.134: the hero stood on the
  building side with matching camera (screen checked). LB recovery: PASS. M21eo itself was not the path (no blocked
  wrap request), still open for a runtime check.

# M21eo - LB into a wall contact with no last travel direction

- Run 20261210-025640 (VERIFIED-RUNTIME, keyboard, lamp wall n 0.102,0,0.995): W walk, jump, W+jump+zip (12.5 m up,
  `WS_FACE_ZIP ... source=camera_view`, landing facing hold), D/A: no cancel, no stuck. PASS.
- Same run: D held 5 s walked off the side edge without LB (`EDGE_WRAP skipped reason=lb_not_held`), the hero fell
  ~58 m along the face gravity, landed on a building side n -0.939,0,0.344 (`steep_lb_not_held`), slid once more and came
  to rest against it with the old gravity (camera rolled 90 deg, as the spec keeps the face gravity). LB+W: ledge skipped
  (ground near); LB+A: `BLOCKED_WRAP skipped reason=not_facing_travel dir_ok=0 facing=1.00`; LB+D: ledge wrap onto
  n -0.995,0,0.102 at 18:00:52.465.
- Change (one): with no last travel direction a non-floor contact (X+0x16C, present only while pushing) counts as faced.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21eo PASS (M21ek assert relaxed to the prefix).

# Runtime M21en-r1 (run 20261210-025126, no code change)

- Base face entry at x -171.2, then W+A 0.9 s: walk re-pin 17:54:53.027 onto n 0,-0.342,0.940 (20 deg) at y 7.54;
  at rest the mover contact stayed at y 8.75 z 119.00 (normal 0,-0.940,-0.342, the slab lip; same contact point in all
  three runs), air flag 1/2; 17:54:58.469 `hang_cancel_like_b` (the hero was > 1 m from the base face: after the cancel
  it fell straight down at z 119.3), as M21en-r1 specifies. Way back within 1 m not reproduced yet (open).
- Open: why the hero stands out at the slab lip (z 119) on these overhang faces is not understood (geometry of the
  post's lower edge unknown; the root positions do not fit a plane through the re-pin point).

# M21en runtime + M21en-r1

- Run 20261210-023611 (VERIFIED-RUNTIME): same chamfer at x -181: walk re-pin 17:40:21.221, rest, 17:40:26.266
  `hang_way_back n=0,0,1 since_transfer_ms=4969`, transfer back with standoff 2.531 m (the hero stood at z 117.83, the
  base face is at z 115.33; mover contact normal 0,-0.921,-0.391 at y 8.75 z 119.00), then 17:40:26.659
  `transfer_no_wall h=1.820 ... cancel_like_b`. M21en fired but could not help at that distance (0.5 s later cancel).
- M21en-r1 (one change): the way back only when the hero is < 1 m from the old face plane; else cancel like B at once.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21en-r1 PASS.

# M21en - a hang right after a shallow face transfer goes back to the previous face

- Run 20261210-021527 (VERIFIED-RUNTIME): base face n 0,0,1 (z 115.3) under the post, climbing x -177..-180: walk re-pin
  onto n 0,-0.391,0.920 (23 deg) at y 8.6. External read of the mover (X+0x160/0x16C/0x440/0x45C) at rest there:
  contact normal 0,-1,0 at y 9.00 (the slab underside), ground_h -0.19..-0.31, air flag 1/2. The face is a ~0.45 m
  chamfer between the base face and the underside, too narrow to stand. The game swapped fall/landing for 1.5 s and
  M21dd-r1 cancelled like B (17:21:25.072 and 17:23:58.195); the hero fell to the street (face gravity lost).
- Change (one): a hang within 8 s of a shallow (<= 50 deg) face transfer requests the transfer back to the face it came
  from (normal and plane point kept at the transfer start), log `WS_FACE_LAND_STUCK event=hang_way_back`. Once per 10 s;
  a second hang still cancels like B.
- Same run, M21ej VERIFIED-RUNTIME: 17:23:26.430 `WS_GROUND_ENTRY event=refused reason=hang_state state=0xb4662b0`; the
  game then went to its own wall run 0xB467FD0 and WS started from it (armed test=2) on the same face.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21en PASS (M21dd assert updated).

# Runtime notes, run 20261210-015950 (no code change)

- Building corner at (-174, 1, 173.4) (VERIFIED-RUNTIME 16:56:45-48 of run 015147): standstill RMB+S on the wall
  n -0.27,0,0.96 -> ledge transfer to the side face n -0.96,0,-0.27, `settle_end reason=no_ground`, way back, then
  `transfer_no_wall ... action=cancel_like_b` -> B cancel -> landing on the street. Ends safely; no hang.
- Slanted canopy south of the post, x -178.6 (VERIFIED-RUNTIME 17:08:47-17:11:23): sprint entry on the base face
  n 0,0,1 at z 115.3, climb, slope repin (23 deg, no LB) onto n 0,-0.391,0.920: PASS for the shallow rule.
  Open: after the stick was released on that face the game state flickered fall/landing every frame for ~0.2 s
  (08.731-08.939, `PINNED_FALL ... ground_h=-0.558`, `LAND_HANDOFF override`), then settled. Open: the camera sat at
  the hero's head under the canopy looking at the sky (camera collision), no view of the face.
- Same face, walking up: blocked by n 0,1,0 at 113 deg -> `lb_not_held` (no wrap), as specified; RMB+W -> world_up wrap
  (17:11:23.295, point -176.56,9.00,118.60) -> restore. PASS. Open (HYPOTHESIS, WS cause not shown): with W still held
  the hero walked on to (-181.2, 9, 112.8), behind the base face line, fell into a closed ground-floor space of the
  building and could not leave (owner: needs a checkpoint load). Position samples in the log were too sparse to see
  where the hero crossed the facade.

# Runtime M21ek / M21em check (no code change)

- Run 20261210-015147 (VERIFIED-RUNTIME, M21em build, keyboard, 24 screen captures at 100 ms): normal entry on the
  wall n 0.015,0,1; S without LB to the foot (y 1.404), then from a standstill RMB+S: 16:54:11.980
  `WS_FACE_BLOCKED_WRAP event=request kind=world_up ... blocked_ms=203`, `face_transfer`, `restore reason=wrap_world_up`;
  the hero walked on along the street (y 0.85). M21ek: PASS.
- Captures: while standing at the foot the camera sat against the hero's back (the street pushes it in, camera
  collision); at the transfer the view turned within ~0.5 s and then kept looking up the wall (`WS_CAMERA_EXIT` pitch
  0.17 -> -0.83 rad). The exit blend keeps the world view while the up turns to world up (M6y design); S walks toward
  the camera, which was looking up the wall, so the upward view is the kept view (OBSERVED-CORRELATION, not changed).
- M21ej / M21el / M21em were not triggered in this run (no hang, perch or stuck state occurred).

# M21em - stuck-state watchdog during a hold

- Runtime 20261210-013717 16:39:39-16:40:15 (VERIFIED-RUNTIME, M21el build, keyboard): loco -> 0xB453400 -> jump
  0xB44F0A0 -> 0xB455650, entry on n -0.250,0,0.968, then `face_transfer` onto n 0.002,0,1 at 16:39:41.826 with the game
  still in 0xB455650. No further state change; S, then RMB+S, moved nothing for 30 s+ (p -147.128,15.961,199.631).
  Third state the hold cannot run, after 0xB4662B0 (M21ej) and 0xB440A50 (M21el).
- Change (one): while pinned in a hold (not face air, not walk-off), a stick >= 0.5 held for 1.5 s with the game never in
  loco 0xB4519A0 and < 0.1 m of travel ends WS like B (`WS_FACE_STUCK_STATE event=cancel_like_b`). A hero blocked by an
  obstacle stays in loco, so it is not affected.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21em PASS.

# M21el - a vanilla perch or wall hang during a hold ends WS like B

- Runtime 20261210-012110 (VERIFIED-RUNTIME, M21ek build, keyboard):
  - 16:23:39-56: an entry while rising (vy 7.14) walked over the top of a lower wall part (y ~22) and landed on a surface
    90 deg off (`steep_lb_not_held n=-0.939,0,0.344`); with S the game swapped landing/fall 8 times in 1.5 s and the
    existing M21dd guard ended WS (`hang_cancel_like_b`). Not stuck; the geometry there is not analysed (open).
  - 16:25:37-16:26:03: after an entry at the wall foot, walking on the face went landing move -> 0xB44F4C0 ->
    0xB453400 -> perch 0xB440A50 on a street lamp (y 7.44, screenshot: crouched, camera tilted). Face gravity stayed and
    S/RMB+S moved nothing for 25 s. 0xB453400 during a hold went back to loco in ~0.55 s in 5 earlier runs.
  - M21ek itself was not exercised in this run (the foot test was not reached).
- Change (one): entering the perch 0xB440A50 or the hang 0xB4662B0 during a hold ends WS like B
  (`WS_FACE_VANILLA_STATE event=cancel_like_b`), leaving the hero in the vanilla perch/hang with world gravity.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21el PASS.

# M21ek - LB wrap into the street from a standstill at the foot of a wall

- Runtime 20261210-010741 (VERIFIED-RUNTIME, M21ej build, keyboard; normal entry from loco, M21ej itself not exercised):
  - S without LB 16:09:52-55: `WS_FACE_BLOCKED_WRAP event=lb_not_held n=0.001,1.000,0.000` (x3), the hero stayed on
    the wall at y 1.404 (spec). With M21ei the sideways slide no longer replaced the walk direction.
  - From a standstill at the foot, RMB+S 16:10:11: `skipped reason=not_facing_travel dir_ok=0` -> no wrap.
  - Walk up 12 m, then RMB+S down 16:11:21.250: `request kind=world_up ... blocked_ms=203`, `face_transfer`,
    `restore reason=wrap_world_up`; the hero walked on along the street (y 0.85). M21ei: PASS with LB.
- Change (one): without a last walk direction, a floor contact (n.y >= 0.7) is checked against world down in the face
  plane (a floor contact appears only while pushing into it, M21dh).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ek PASS.

# M21ej - no ground entry from the game's wall hang state 0xB4662B0

- Runtime 20261210-005038 15:53:01-25 (VERIFIED-RUNTIME, keyboard Shift+W into the wall n 0,0,1): loco 0xB4519A0 ->
  0xB453400 -> 0xB4662B0 (screenshot: vanilla upright wall hang), then the WR request 0xB467FD0 from it became a ground
  entry (`hold_no_hop ... air_flag=2 state=0xb4662b0`, first time in all logs). Every later WR request was refused as
  same face, the game stayed in 0xB4662B0 and S/A moved nothing for 20 s+ (position fixed -153.800,4.775,199.558).
- Change (one): while the game state is 0xB4662B0 the WR request is not turned into a ground entry (the game's WR is
  kept, `WS_GROUND_ENTRY event=refused reason=hang_state`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ej PASS.

# M21ei - a deflected slide does not renew the walk direction

- Runtime 20261210-003638 (VERIFIED-RUNTIME, M21eh build, keyboard):
  - With LB (RMB+S) 15:39:12.681: `WS_FACE_BLOCKED_WRAP event=request kind=world_up n=0.001,1.000,0.000 dist=0.40
    blocked_ms=203`, then `GROUND_ENTRY ... source=face_transfer` and `WS_GRAVITY_TEST restore reason=wrap_world_up`;
    the hero walked on along the street (y 0.85). M21eg + M21eh: PASS (concave wrap into the street with LB).
  - Without LB (S only) 15:39:51-53: the hero stayed on the wall at y 1.40 (spec: no wrap without LB). But the street
    turned it into a sideways slide at ~2.4 m/s (wall n -0.113,0,0.994), and that slide became the last direction
    (`skipped reason=not_facing_travel dir=0.994,-0.000,0.113 facing=0.00`): with LB this foot would not wrap.
- Change (one): a fast travel that turns more than 60 deg from the last direction with the stick unchanged (< 0.1 per
  axis) is a deflection by the obstacle and does not renew the direction.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ei PASS (M21dp assert updated to the new store).

# M21eh - blocked = no progress along the last fast walk direction

- Runtime 20261210-002132 15:24:33-38 (VERIFIED-RUNTIME, M21eg build, keyboard RMB+S): walking down a wall (n 0,0,1)
  into the street, the hero reached y 1.404 and then slid sideways along the street at ~0.5 m/s (x -151.5 -> -150.0)
  while the key was held. Each 200 ms window had >= 0.05 m of travel, so no block, no `WS_FACE_BLOCKED_WRAP`.
  A second push from the foot had a 0.40 m contact (M21eg limit passed) but `dir_ok=0` (no walk before it).
- Change (one): the last travel direction is renewed only by travel >= 1.5 m/s, and the blocked window ends only on
  >= 0.05 m of progress along that direction (slow sideways sliding no longer hides the block).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21eh PASS.

# M21eg - LB wrap from a blocked walk into the street (contact distance in the face plane)

- Runtime 20261209-235626 15:07:56-15:08:12 (VERIFIED-RUNTIME, keyboard RMB=LB + S): walking down a wall (n -1,0,0)
  the hero stopped at the street (y 1.403, `WS_FACE_LOCOMOTION_DOWN event=end speed=0.000`) and stayed on the wall;
  no `WS_FACE_BLOCKED_WRAP` line at all. External read of X+0x160 while pushing (same run): contact point
  -241.606,1.000,85.420, normal 0,1,0; feet -240.19,1.40,85.42 -> 1.47 m, over the M21dh 1.2 m limit (along the face
  normal 1.42 m, in the plane 0.40 m). The body stands along the face normal, so the street touches it there.
- Also seen (OBSERVED-CORRELATION, 4 blocked scans in 3 runs): X+0x16C = 0,1,0 only when blocked against the street.
- Change (one): the contact limit is 1.2 m in the face plane with -0.5..2.0 m along the face normal (was 1.2 m straight).
  The facing-travel (< -0.5) and angle (> 50 deg) conditions are unchanged; without LB nothing changes.
- Test environment note: an injected right click went to the Claude app window under the cursor (foreground changed,
  `WS_KEYBOARD_LB down=0 src=both`), so RMB tests now first move the cursor over the game.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21eg PASS.

# M21ee - a pinned fall that does not move is cancelled like B

- M21ed first run 20261209-232120 (VERIFIED-RUNTIME): 14:23:35.013 `downward_under` at y 8.18 -> underside transfer;
  the hero had dropped 1.3 m before the gravity turned, so M21cn saw the underside 1.736 m away (> 1.5) -> M21dx way
  back -> settle refusals -> the pinned hero slid down the old plane to the street (y 1.603, z 119.19) and stayed 11 s
  in the game's fall (ground 3.4 m away along the face gravity, `fall_kick started=0` every 1.5 s): stuck.
- Change (one): a pinned game fall that has not moved (< 0.5 m/s) for 1.5 s with the game ground > 0.75 m away is
  cancelled like B (log `stuck_fall`). The underside distance threshold is the next step.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ee PASS.
- Runtime 20261209-233447 (VERIFIED-RUNTIME): same route; underside wrap 14:37:01.237, no surface at the check (h 1.515,
  vy -5.77 at the start), way back; the hero had meanwhile risen under the panel (y 8.85, z 116.47), then slid down the
  old plane to the street: 14:37:05.091 `stuck_fall ... speed=0.044` -> B cancel -> landing -> idle on the street at
  14:37:07.630 (was 11 s+ stuck). M21ee: PASS.
- M21ef change (one): for an underside hold (n.y < -0.9) the no-wall limit is 3 m instead of 1.5 m.

# M21ed - LB straight-down travel wraps onto the underside (experiment)

- Bottom-edge open item. Run 20261209-230458 (VERIFIED-RUNTIME): walking straight down the post face n 0,0,1 the face
  ends at y ~8 over the ~4 m deep underside of the panel (the base face is at z 115.3); the walk-off fell along the
  face gravity onto the base face.
- Change (one): with LB held, travel with dir.y < -0.7 (and horizontal share < 0.4, else M21dw) wraps onto the underside
  n 0,-1,0 (the top-edge rule mirrored, ceiling walk), log `downward_under`. M21cn checks the surface after the wrap;
  no surface -> M21dx way back -> M21dy face-gravity fall. Without LB the old downward skip stays.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ed PASS.

# Runtime M21cu concave corner check (no code change)

- Without LB, run 20261209-230458 14:07:08.4-16.5 (VERIFIED-RUNTIME, keyboard W down the post face n 0,0,1 with the
  camera looking down it): the face ends at y ~8 (walk-off, face-gravity fall, release, landing on the inner face
  z 115.3, `REPIN same_surface`), then walking on into the street (concave 90 deg): no transfer, the hero stayed
  pinned at y 1.403 on the face (no game WR request, so no `concave_lb_not_held` line; outcome as specified).
- With LB, run 20261209-230756 14:10:13.658 (VERIFIED-RUNTIME): same route with RMB (LB) pressed before the street:
  `GROUND_ENTRY event=start n=0,1,0 from=-0.015,0,1 source=face_transfer`, the hero then stood and walked on the street
  (y 1.0) with world gravity. M21cu: PASS for both cases on this corner.

# M21eb / M21ec - the face zip direction from the live camera view

- M21eb diagnostic, run 20261209-222634 (VERIFIED-RUNTIME): after 2 s of sideways walking (fresh model, 0.4 s) a D zip
  went model dir -0.314,0.950,0 and the camera view +0xD44 projected on the face n 0,0,1 gave f -0.965,-0.264,0:
  sy*f + sx*(f x n) matched at 0.999 (the other handedness -0.999). A W zip (model 0.28 s old) matched +f at 0.947.
  The model flipped its handedness between the two zips (h 1 -> -1, mirror_agree 51/63): it is not reliable.
- M21ec change (one): the zip direction is sy*f + sx*(f x n) from the live view when its projection on the face is
  >= 0.35 (source `camera_view`); otherwise the old sources (camera map, model, facing) are used.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21eb/M21ec PASS.
- Runtime 20261209-224039 (VERIFIED-RUNTIME): manager +0xD44 read 0,0,0 in that session (14 of 16 WS_ZIP_CAM lines), so
  the zip fell back to the model (source=model). M21ec-r1: when +0xD44 is not a unit vector the view comes from the
  setter mover yaw +0x2CC and rows +0x210 (M21dt fit, in-face part sin(y) r0 + cos(y) r2); log `from_angles`.
- Runtime (DLL with r1, VERIFIED-RUNTIME, keyboard D + double Space on the post face n -0.707,0,0.707):
  225432 13:56:52.193 yaw -2.331 (camera along the face) -> `source=camera_view` dir up 1.000 (= the fresh model),
  captures: the hero zips to screen right. 225745 14:00:00.321 after a mouse turn to yaw -0.990 (camera looking down
  the wall) -> dir side 0.979 / up 0.203; captures: the hero walks and zips to screen right, then the M21du centring
  turns the view to the travel (yaw -0.990 -> -2.544 in 0.6 s, no camera input). Stick-relative zip: PASS.
- Landing facing (owner item "turns sideways at landing"), run 20261209-230106 14:03:24.4-27.1 (VERIFIED-RUNTIME): W
  zip down the post face with the camera looking down it: zip dir -0.145,-0.979,-0.145 (camera_view), body forward at
  the landing up -0.979 / side 0.205 (= zip), zip_hold_stick hand-off to the walk with W still held; captures: the hero
  lands and walks on away from the camera, no sideways turn. HYPOTHESIS: the owner's sideways turn came from the stale
  model zip direction differing from the game's camera-relative walk direction (fixed by M21ec). Owner run pending.

# M21ea - an unrequested pinned fall at a corner starts the LB wrap

- Run 20261209-214202 12:44:10.453-11.543 (VERIFIED-RUNTIME): LB side walk from the post chamfer toward the front face;
  the game went from locomotion into its fall with no state request (ground_h 0.218, flag 2). ledgeWrap and the M21dz
  step settle never ran (ground 1.0 m away 0.26 s later, rising to 1.9 m: an edge, not a step); the fall slid the hero
  world-down for 1.09 s until the fall detector release and a landing on the front face.
- Change (one): while that pinned fall runs with LB held and no wrap for 1.5 s, the face frame calls the wrap once the
  game's ground is gone (flag 2, >= 0.75 m); log `fall_kick`.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ea PASS.
- Runtime (DLL 22:02:58, VERIFIED-RUNTIME): M21dz verified - 220610 13:08:20.495 step gap fall (h 0.047-0.064) settled
  at once (`step_gap gap_ms=0`), landing move 70 ms later (was 0.29 s in 183334). Corner falls 220859 13:11:07.383
  (h 0.411) and 221132 13:13:44.509 (h 0.480): settle at once, the walk re-pin onto n 0,0,1 110 ms later, 329 ms
  transfer blend, landing move after 0.67 s (was 1.09 s with a fall-detector release in 214202). The ground stayed
  under 0.75 m, so M21ea did not fire (not yet runtime-verified). Remaining: the fall pose during that transfer blend.

# M21dz - a step gap fall on the face settles at once

- Run 20261209-183334 09:35:56.057-56.349 (VERIFIED-RUNTIME): on the post face a step gap (game ground 0.098-0.132 m
  further in) moved the game from locomotion straight into its fall 0xB44E0B0 with no state request (no veto, no
  ledgeWrap call). The M21dk step settle waited 200 ms, so a 0.29 s fall pose played before the landing move.
- Change (one): in the fall state the step settle starts at once; the landing states keep the 200 ms wait.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dz PASS.
- Runtime 20261209-205618 / 205907 (DLL 20:55:47): the 0.1 m step gap was not reproduced. 205618 10:58:27.244 had a
  pinned fall at ground_h 0.011 flag 0 (below the 0.05 m settle band) that the game ended itself after 42 ms; 205907
  stopped before the corner. M21dz is not yet runtime-verified.

# M21dy - a failed way back keeps the face-gravity fall

- Run 20261209-202436 (VERIFIED-RUNTIME): M21dw side wrap at 10:26:46.4 area worked; at the post bottom corner
  (10:26:49.419, y 7.96) downward_side found no wall (h 45.026), M21dx went back to the face (10:26:49.761), which
  also had no wall (h 1.598, the hero was past the corner) -> cancel like B -> world gravity street landing.
- Change (one): within 1.5 s of a way back, transfer_no_wall logs `action=face_fall` and leaves the fall along the
  original face gravity (the pre-M21dw outcome; owner must-have 2) instead of the B cancel.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dy PASS.
- Runtime 20261209-203823 (VERIFIED-RUNTIME): 10:40:31.969 downward_side side wrap with no fall (y 25.5);
  10:40:34.471 bottom corner downward_side -> no wall -> back_to_face -> no wall (h 1.718) -> `action=face_fall`, no B
  cancel; the hero came down the face and walked on at y 1.53 until a later plain side corner with no wall
  (10:40:36.498, the existing M21bd cancel_like_b rule, unchanged).

# M21dx - a downward_side wrap that finds no wall goes back to its face

- Run 20261209-201114 (VERIFIED-RUNTIME): M21dw at 10:13:24.517 wrapped a diagonal-down sprint over the post side corner
  with no fall (n -0.707,0,0.707 -> 0.707,0,0.707; before M21dw a 0.45 s fall). At 10:13:27.326 the same rule fired at
  the bottom of the post face (n 0,0,1, y 8.0): no wall (h 42.142) -> cancel like B -> street fall (before M21dw that
  spot was a downward skip and the hero fell along the face gravity, run 183656 09:39:14.727).
- Change (one): within 1.5 s of a downward_side wrap, transfer_no_wall goes back to the face it left (same transfer
  request, log `action=back_to_face`) and downward_side stays off for 3 s there.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dw/M21dx PASS.

# M21dw - LB diagonal-down travel over a side corner wraps sideways

- Owner re-take logs 20261209-174559 / 174707 / 180219 inspected: vanilla crawl reference sessions (one WS entry and
  one B cancel in 174707, no wraps/zips); nothing to act on.
- Run 20261209-183656 09:39:11.515 (VERIFIED-RUNTIME): LB sprint across the post chamfer moved the hero diagonally
  down (game steps up -0.13 / side -0.07 per frame); at a vertical side corner the `downward` rule (dir.y < -0.7)
  skipped the wrap, a 0.45 s fall/landing played and the wrap came at the next request (sprint jump, dir.y -0.38).
- Change (one): with LB held and a horizontal share >= 0.4 the downward travel takes the side edge (horizontal part);
  log `downward_side`. Without LB or with steeper travel the old rule stays. M21cn still checks the wall after it.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dw PASS.

# M21dv - injected (Parsec) mouse moves count as camera input

- Owner run 20261209-173246 (VERIFIED-RUNTIME): every WS_MOUSE_LL event of the owner had injected=1 (Parsec). The
  low-level mouse hook ignored injected WM_MOUSEMOVE, so the camera-input check (M7a angle hold, M21du zip centring)
  never saw the owner's mouse look; M21du would have fought the owner's mouse during a zip.
- Change (one): an injected move counts when its cursor point differs from the previous move's point.
- Runtime 20261209-195628 09:58:44.45-44.96 (SendInput mouse during the zip, VERIFIED-RUNTIME): WS_ZIP_CENTRE start,
  then `event=manual input=mouse` 71 ms later, end reason=manual after 4 writes; the game's own centring did not run
  afterwards (pitch 0.177 -> 0.198, no swing), matching the owner's vanilla description (no centring while operated).
  Not yet tested with the owner's real Parsec input or a pad right stick.
- Checks: syntax check (-Werror) of camera_ref.cpp and actor_writer.cpp OK; tools/test_face_wr_start.py M21dv PASS.

# M21dt / M21du - zip camera swing: diagnosis and MOD zip centring

- M21dt diagnostic (runs 20261209-191018 and 192500, VERIFIED-RUNTIME): the camera setter up input r8 stays on the face
  normal through the whole jump and zip (no world-up turn reaches the camera). During the MOD air zip the game's own
  centring moved the view angles mover+0x2CC/+0x2D0: 17 deg yaw for an up-the-face zip (191018) and 91 deg yaw / 63 deg
  pitch in 0.6 s for a sideways-up zip (192500). This is the camera swing of the owner videos: the game aims as if the
  travel were in its world frame (pitch toward the zip's world elevation) while the angles live in the face frame.
- Mapping fitted from 192500 (two samples, within 0.1 rad, VERIFIED-RUNTIME correlation): with reference rows
  r0,r1,r2 at mover+0x210 (r1 = face normal), view = cos(p)sin(y) r0 - sin(p) r1 + cos(p)cos(y) r2.
- M21du change (one): while the face air has a MOD zip and no mouse / right-stick camera input, the yaw turns to the
  zip direction (atan2(z.r0, z.r2), tau 0.12 s, <= 6 rad/s) and the pitch stays at its zip-start value, written every
  setter call; camera input ends it for that zip (owner spec: vanilla centres only when the camera is not operated).
- Runtime 20261209-193925 09:41:48.8-49.4 (captures, VERIFIED-RUNTIME): WS_ZIP_CENTRE start yaw -1.853 target 2.852,
  end at landing yaw -3.415 (= target), pitch held 0.178, 28 writes; the camera stayed behind the hero along the zip
  instead of swinging to the platform. Not yet tested: the camera-operated case (mouse during the zip), pad stick.
- Note: on the post save a zip up the post face crosses the post top and the hero falls onto the next building
  (geometry of this test spot, also before M21du).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dt/M21du PASS.

# Runtime 2026-12-09 18:33-18:58 (Claude-run, keyboard SendInput, post save)

- M21dr (run 20261209-183334 09:35:55.430-55.524, VERIFIED-RUNTIME): LB side walk round the post corner: near_fall_held
  (ground_h 0.439 flag 2), no fall state, re-pin onto n 0,0,1 94 ms later. PASS for this corner. A later step gap on the
  new face (09:35:56.057, flag 0 h 0.098) still entered the game's fall through a path that does not reach ledgeWrap
  (state change logged before any ledgeWrap call): open (mid-face ground loss).
- M21dq (run 20261209-183656 09:39:11.515, VERIFIED-RUNTIME): LB side sprint (Shift) on the post: settle_end
  reason=no_ground ground_h 0.789 after 111 refusals; the request went on to ledgeWrap, which skipped it as `downward`,
  so a 0.45 s fall/landing played before the pivot (0.1 s later via the sprint-jump request). The glass-building
  corner of the owner video was not reproduced from this save.
- M21ds (run 20261209-185450 09:57:21.1-22.1, screen captures, VERIFIED-RUNTIME for this run): at the jump peak / zip
  start the hero stayed fully in frame (before the change, run 183656: cut at the top edge). The camera swing right
  after the zip start (mode 1, ~0.4 s) is still there: open.

# M21ds - face air camera: follow-point lag along the face normal clamped to 0.35 m

- Owner videos WEBZIP.mp4 0.4-0.7 s and ZIP-CAMERACONTROL.mp4 0.8-1.1 s: the hero leaves the top of the screen when the
  air zip starts. Reproduced in run 20261209-183656 09:43:21.75-22.09 (screen captures every ~0.1 s, VERIFIED-RUNTIME):
  the zip (second jump press) starts at the face-jump peak (delta_n 1.8 m); the camera follow point (manager +0x88)
  lagged 1.0 m (M21bl clamp) and, in about one trace sample in three, 1.8 m (the game's own mode-0 value held at the
  take-off plane) below the hero along the face normal. In mode 1 (zip) the game follows the hero itself.
- Change (one): during MOD air, the lag of the follow point along the face normal (gfN0) is clamped to 0.35 m; the 1.0 m
  total lag clamp is kept.
- Also seen (not changed yet): right after the zip start the camera swings ~90 degrees and back within ~0.4 s
  (captures 22.20-22.51); body facing vs travel and the vanilla zip camera centring are still open.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ds PASS (two M21bl assertions updated).

# M21dr - LB corner walk: near-ground fall request held up to 400 ms

- Corner.mp4 1.6-3.6 s / 9.6-12.4 s = log 20261209-173246 08:34:43.900-44.345 (VERIFIED-RUNTIME): walking round a
  building corner with LB, the game asked for its fall with its ground still 0.07 m away (flag 1); M21di skipped the
  wrap and let the fall play (fall pose, contact_abort land, landing move 0xB44FD00); the wrap started 0.45 s later at the
  next fall request. This is the corner lag / jerk the owner saw (hero visibly airborne mid-wrap).
- Change (one): in that ground_near case with LB held, the fall request is refused for up to 400 ms (log
  `near_fall_held`), so the hero stays pinned until the game's ground is gone and the wrap starts at once; after 400 ms
  the fall is allowed as before (M21di protection kept).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dr PASS.

# M21dq - wrap settle window ends when the game's ground is gone (sprint fall at the second corner)

- Owner videos 2026-12-09 (all inspected start to end, 0.25-0.4 s frame sheets): Corner.mp4 (MOD LB walk/sprint round
  a glass building), cRAEL-rEFERENCE.mp4 (vanilla crawl round corners: ~0.4-0.8 s, continuous, no pause, crawl pose
  throughout), WEBZIP.mp4 / ZIP-CAMERACONTROL.mp4 (face zips), JumP Success.mp4 (face jumps, owner OK). Log of the test
  session: 20261209-173246.
- Corner.mp4 19.2-20.4 s = log 08:35:03.7-04.5 (VERIFIED-RUNTIME): after the wrap at 08:34:59.5 the hero sprinted on
  without idling, so the M21au settle window (refuse the fall request until face idle or 20 s) stayed open; at the next
  real edge the game's ground was gone (ground_h 9999999, flag 2) and 915 fall requests were refused; the hero ran 8.1 m
  past the edge on the held plane until the settle ended by its own edge rule (0.8 s), the ledge wrap (overshoot 8.125,
  back 0) found no wall (h 9.172) -> cancel like B -> fall to the street.
- Change (one): in `wrapSettleRefuse`, a fall request with the game's ground gone (flag 2 and > 0.75 m or not finite)
  ends the settle window and is passed on (edge wrap with LB, walk-off without). Log `settle_end reason=no_ground`.
- Also found (not changed yet): the walk corner lag / fall pose at the wrap: M21di skips the first edge fall request
  when the game's ground is still near (08:34:43.900 h 0.070 flag 1, 08:34:52.541 h 0.164 flag 2), so the game enters its
  fall pose and the wrap starts 0.14-0.45 s later.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dq PASS.

# M21dp - LB blocked wrap only toward an obstacle facing the travel

- Runtime 20261209-172445 08:28:50-52.4 (VERIFIED-RUNTIME): first M21dh firing. Walking up the chamfer n -0.707,0,0.707
  with LB, the hero stopped (state 0xB4451D0); X+0x160 gave n 0.707,0,0.707 at 1.20 m, square to the travel (up), not
  facing it; the wrap went there, found no wall (h 9.838) -> cancel like B -> fall to the street.
- Change (one): the travel direction before the block is kept (last in-plane move >= 0.05 m); the contact must face it
  (dot < -0.5), else `WS_FACE_BLOCKED_WRAP event=skipped reason=not_facing_travel`.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dp PASS (M21dg assertion updated).

# M21dh attempt and a bottom-edge finding (20261209-171616)

- M21dh still not exercised: WS entry from the street only works by walking off a roof edge with LB (a wall touched from
  the ground gives the vanilla crawl 0xB463C10), and no LB + blocked state on a face was reached.
- New open item (VERIFIED-RUNTIME 08:18:53.284): LB + W walk down the chamfer n -0.707,0,0.707 of the post to its lower
  end at y 8.3 (open space 7 m above the street below): ledge request dir -0.532,-0.659,-0.532 (down-diagonal, above the
  -0.7 "downward" skip) -> side wrap guessed n -0.707,0,-0.707 -> no wall (h 31.115) -> cancel like B -> world fall to the
  street (y 1.0). The right target would be the underside (n 0,-1,0, ceiling walk), which WS does not support (pure
  downward edges are skipped). Not changed: skipping the wrap would keep the horizontal face gravity in the fall (31 m
  sideways fall); the cancel to world gravity is the safer end until ceiling walking exists.

# M21do runtime PASS (20261209-171153)

- Keyboard LB + S walk (route start with RMB held, S 16 s): 08:14:08.481 ledge request dir 0.727,0.686,0.012 -> side
  pivot n 1,0,0.016 -> hold ground_h 41.101 flag 2 -> `transfer_no_wall ... action=top_retry dir_y=0.686` -> world-up
  transfer 08:14:08.969 -> game fall 0.12 s -> landing move -> locomotion on the top at y 33.000 (z 116.6), walking on.
  No cancel (VERIFIED-RUNTIME). Before (152046): cancel like B and a 1.1 s fall onto the same top.
- Same run, unchanged by design: 08:14:22.205 horizontal side ledge wrap (dir 1,-0.013,0) found no wall (h 5.142) ->
  cancel like B (M21cn; direction y below 0.3, no top retry).

# M21do - top retry after a side ledge wrap finds no wall

- Runtime 20261209-152046 06:23:58.411-59.490 (VERIFIED-RUNTIME): LB walk up-right on n 0,0,1, ledge request with dir
  0.715,0.699,0 (top only above 0.7) -> side pivot to n 1,0,0 -> hold with game ground 17.888 m (flag 2) -> M21cn cancel
  like B; 1.1 s later the hero landed on the top (y 33.39 -> 34.30): the edge was a top edge.
- Change (one): when the M21cn no-wall check fires within 1.5 s of a ledge wrap whose walk direction y was 0.3-0.7, one
  top request (world up at the same edge point, as a top ledge wrap sets it) replaces the cancel (at most once per 3 s;
  not while a transfer runs). Log `transfer_no_wall ... action=top_retry`. Otherwise the cancel is unchanged.
- HYPOTHESIS: the world-up transfer from the side hold lands the hero on the top as a direct top wrap does.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21do PASS.

# M21dn runtime (20261209-165831)

- Installed build verified (`plane_realign` string in scripts/WallSprint.dll). Same route, 7 zips: no stall, no
  `stuck_release`, no hang cancel, 24 refusals in the whole run (161552: 201 in one stall). `plane_realign` did not fire:
  the two large settles (08:00:53.887 h 1.479, 08:01:28.103 h 1.049) have no `end` line (the settle state was reset by
  the following landing/transfer, HYPOTHESIS), so M21dn itself is not exercised yet; the stall did not recur.
- Note: an Update-WS started inside a 600 s tool timeout hung without writing its log (no build); rerun in the
  foreground fixed it. Check the installed .script time after every update.

# M21dn - plane realign at the settle end (1.5 s stall after a large settle)

- Runtime 20261209-161552 07:18:13.891-15.370 (VERIFIED-RUNTIME): the settle moved hero and plane 1.06 m in; the hero
  stopped at the real surface (game ground 0.072, flag 0) and drifted 0.09 m out over 1.6 s, the plane stayed inside the
  wall (plane_d +0.24), the game requested its fall every frame (201 refusals) and the landing pose held 1.5 s until the
  M21df release. HYPOTHESIS: the plane inside the wall makes the game's landing ask for the fall.
- Change (one): when the settle ends on the ground (flag != 2 or h <= 0.02), the plane is moved out through the hero's
  transform position if the hero is 0.02-0.6 m outside it. Log `WS_FACE_LAND_SETTLE event=plane_realign d=`.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dn PASS.

# M21dm / M21dk runtime check (20261209-161552)

- M21dm VERIFIED-RUNTIME (07:18:13.572): zip landing 1.289 m above the game's ground on the chamfer; settle started 14 ms
  after the MOD landing, hand-off and the game's landing at 125 ms (M21dl run: 0.64 s; before both: 1.1 s); moved 1.06 m.
- M21dj again at landing (since_face_land_ms=0) for 4 of 7 zips; 2 zips ended past the face's real end (ground ~4 m,
  no LB) and fell 0.55-0.61 s along the face gravity to the next surface (no-LB spec).
- M21dk first firing (07:18:15.600): `step_gap h=0.352 gap_ms=208`, settled 0.305 m and the fall/landing flicker ended;
  no hang cancel, WS kept.
- Open (found here, not changed): after the 1.06 m settle (ended grounded_flag h 0.072 flag 0) the game requested its
  fall every frame for 1.5 s with flag 0, ground_h 0.14 and plane_d +0.24; `fall_from_face_landing` refused it (201
  refusals) until the M21df release at 15.370, then M21dk settled. A 1.5 s stall in the landing pose after that zip.
- Open: the top-edge diagonal (dir y 0.699 < 0.7 -> side wrap -> no wall -> cancel) needs a better edge-type signal than
  the walk direction; not changed yet.

# M21dm - landing settle also in the zip air state; M21dl runtime pass

- M21dl VERIFIED-RUNTIME (20261209-160316 07:05:37.958): same chamfer spot, `WS_FACE_LAND_SETTLE event=start h=1.458`,
  hand-off and landing 0.64 s after the zip landing (before 1.1 s). The settle only began at 38.406 because the game
  stayed in its zip air 0xB45D6B0 for 0.43 s.
- Same run, not changed: a zip that ended past the face's real end (07:05:55.7, game ground 4.04 m, no LB) fell 4 m along
  the face gravity to the next surface (no-LB spec: no wrap); M21dj hand-off at landing again at 07:06:06.170 and 16.653.
- Change (one): the landing settle window includes 0xB45D6B0.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dm PASS (M21cd assertion updated).

# M21dl - landing settle up to 1.5 m (R4 zip landing lag, second cause); M21dj runtime pass

- M21dj VERIFIED-RUNTIME (20261209-155029 06:53:26.775): `WS_LAND_HANDOFF event=override since_face_land_ms=0
  state=0xb45d6b0`, the game's landing 0xB459DD0 in the same frame as the MOD zip landing (before: 146-221 ms later).
- Second zip lag cause (VERIFIED-RUNTIME, 155029 06:52:47.715 and 153529 06:37:51.357, same spot on the chamfer): the
  game's ground was 1.216 m further in at the zip landing; hand-off skipped (> 1 m, M21cl) and the settle off (> 0.6 m);
  game fall after 0.42 s, release after 0.7 s, contact landing 0.42 s later.
- Change (one): settle cap 0.6 -> 1.5 m (`kSettleMax`), both for the height gate and the moved distance.
- M21dk not exercised in 155029 (the route went through different face transfers; no `step_gap` event).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dl PASS (one older assertion updated).

# M21dk - step-gap settle on the face (owner "drops off at an empty spot")

- Runtime 20261209-153529 06:38:48.7-53.0 (VERIFIED-RUNTIME, keyboard S walk on the chamfer n -0.707,0,0.707, 3 s after a
  zip landing): the game's ground X+0x440 stayed 0.546-0.547 m (flag 2) while the hero moved 3 m along the face, so a
  parallel surface lies 0.55 m further in (a step, not an edge: an edge would make the height grow with travel). The plane
  kept the hero above it: fall/landing-move loop every 140 ms (fall refused), M21df `stuck_release` at 51.511, M21dd
  `hang_cancel_like_b` at 53.011, WS ended and the hero dropped 10 m. Same symptom as the owner's mid-face drop.
  This run is also the first runtime firing of M21df and M21dd-r1 (both as designed, but the end result is a drop).
- M21dj (zip air hand-off) was not exercised in that run: zips 1, 3, 5, 6 had the game landing before the MOD landing,
  zip 2 had the game ground 1.2 m away (no hand-off by M21cl) and fell 0.4 s to the next surface.
- Change (one): the M21ba/M21cd landing settle (lower hero and plane along the normal toward the game's ground, <= 0.6 m)
  also runs outside the landing window when the pinned hero (not face air, no walk-off) has been 0.05-0.6 m above the
  game's ground with flag 2 for 200 ms in the fall, landing or landing-move state. Log `WS_FACE_LAND_SETTLE event=step_gap`.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dk PASS.

# M21dj - zip landing hand-off (R4 web zip landing lag)

- Owner R4 "web zip: sometimes a lag until the landing" (video 13-29-24), log 20261209-132518 (VERIFIED-RUNTIME):
  - zip -> MOD face landing was steady at 0.57-0.61 s (13 zips in 4 logs);
  - after the MOD landing the game stayed in its zip air 0xB45D6B0 for 14-70 ms (04:26:18.5, 25.7, 37.9, 43.4) or
    146-221 ms (12.700 -> 12.921, 20.699 -> 20.851, 23.088 -> 23.261, 45.710 -> 45.871, 47.992 -> 48.138);
  - in the slow cases the slot-26 land predicate (`WS_LAND_PRED`) returned false while the state's vertical speed j25c
    was still positive (3.3 -> 1.3 -> -0.07) and then true by itself; the M21bq hand-off covered only 0xB44F0A0/0xB44E0B0.
  - The predicate does run in 0xB45D6B0 (43 calls in that log; 05:21:11.774 in 20261209-141918 returned true itself).
- Change (one): the hand-off also covers 0xB45D6B0 (same conditions: face hold, MOD face landing of this air, game
  ground <= 1 m, no walk-off).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dj PASS (two older assertions updated).

# M21di runtime check and open items (Claude, 2026-12-09)

- M21di PASS (runtime 20261209-152046 06:23:00.172, same LB + S sequence as 150816): `ledge_skipped reason=ground_near
  ground_h=0.114 flag=0`; the hero kept walking along the face n 0,0,1 for 13 m (x -182 -> -168.5) with no cancel.
- Same run, chained LB wraps round the stone band and its pillars near (-147..-153, 30.8, 116.2..119.9): ground wrap
  -> n 1,0,0 -> re-pin 45 deg -> n 0,0,1 -> re-pin 45 deg -> ledge wrap -> n -0.707,0,0.707 -> re-pin n 0,0,1, all with
  a wall seen (ground_h <= 0.79), no cancel (VERIFIED-RUNTIME, keyboard).
- Open (found in this run, not changed yet):
  - Top edge walked diagonally (06:23:58.411, dir 0.715,0.699,0): d.y 0.699 is just under the 0.7 top threshold, so the
    side wrap (n 1,0,0) was chosen; no wall (h 17.9) -> cancel like B. The edge type is guessed from the walk direction.
  - Real side edge of a thin face (06:23:03.669, x -168.2): no wall square to the walk direction (h 48.3) -> cancel like B
    (M21cn as designed; the face may be a thin board).
  - M21dh (LB blocked wrap): not yet exercised in game (no LB + blocked state reached in 3 runs).
  - M21df (stuck landing release) and M21dd-r1 (hang cancel): not reproduced since.

# M21di - no face wrap on a fall request while the game ground is near

- Runtime 20261209-150816 (Claude: entry on the post, then LB + S for 10 s, VERIFIED-RUNTIME; the same sequence in
  20261209-150421 06:06:35.8):
  - S walked down the chamfer (n -0.707,0,0.707) onto the post front (n 0,0,1, walk re-pin 06:10:21.03);
  - 0.5 s later the game asked for its fall while its ground was 0.145 m away with the grounded flag 0
    (`WS_FACE_PINNED_FALL ... ground_h=0.145 air_flag=0`, M21da `near_ground_wait`);
  - with LB the edge wrap took that request as the edge (06:10:21.562 `ledge_request dir=0.879,0.477,0 n=1,0,0`), found
    no wall (`transfer_no_wall h=2.373`) and WS was cancelled like B; the hero fell to the street.
- Change (one): in the face hold a fall request with the game ground near (flag != 2 or ground_h < 0.75) does not start
  the edge wrap (`WS_FACE_EDGE_WRAP event=ledge_skipped reason=ground_near`). A real edge (flag 2, no ground near) still
  wraps.
- M21dh (LB blocked wrap) is in the build too and still needs its runtime check (no blocked + LB state was reached).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21di PASS.

# M21dh - LB wrap onto the surface the hero is blocked by (mover contact normal)

- M21dg runtime (20261209-144946): no `WS_FACE_BLOCKED_SCAN` came, because the hero shook 0.15 m along the face normal
  while blocked at a street corner (-108.66,2.386,36.65 on a wall n 0,0,1). M21dg-r1: the travel is measured in the face
  plane only.
- Evidence (OBSERVED-CORRELATION, Claude, external read-only ReadProcessMemory of the mover X = gravity block - 0x5F4
  while the game ran, keyboard A pushed into that corner):
  - idle: no unit vector at X+0x16C;
  - pushing into the corner: X+0x160 point -108.200,2.387,37.948, X+0x16C normal -1,0,0 (a vertical wall 0.46 m to the
    right of the hero), copies at +0x3E8/+0x3F4 and +0x46C/+0x478; an earlier push read n -0.565,0.825,0.025;
  - after the release the normal is gone.
- Change (one): while pinned, LB held, stick > 0.5 and < 0.05 m in-plane travel for 200 ms, a contact normal at X+0x16C
  steeper than 50 deg to the face, with its point within 1.2 m, requests the face transfer onto it (n.y >= 0.7 -> world
  up with the wrap hold, as the re-pin). Not within 1 s of a transfer or a hold start. Without LB: log only
  (`WS_FACE_BLOCKED_WRAP event=lb_not_held`), the hero stands against it (owner spec).
- Open: the contact layout is a correlation from two pushes; the in-game wrap is to be checked next.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dg/M21dh PASS.

# M21dg diagnostic - mover normals while the hero is blocked on a face

- M21df runtime (20261209-143053, 20261209-143446): the street-level stuck case did not recur (the route went another
  way); M21df stays runtime-unverified. Standard route: no false hang cancel, no stuck release.
- 20261209-143053 05:33:26.376 (VERIFIED-RUNTIME): a walk re-pin onto the post chamfer (n -0.707,0,0.707) at its upper end
  ended with the M21cn no-wall cancel (ground_h 2.51, flag 2); the hero had moved 2.3 m up past the request point
  (vy 4.07) during the 328 ms blend. The rule was right (no wall there); no change.
- M21cu concave check (20261209-143446 05:37:33-05:39:29, VERIFIED-RUNTIME, screenshot): walking down the big glass wall
  (n 0,0,1, z 116.2) the hero stopped against a stone band (y 33.4). Without LB it stood there and could walk back (spec).
  With LB, and with LB+Shift, nothing happened: the game made no wall-run request at the band (no WS_FACE_STATE_REQUEST
  of the WR state, no WS_FACE_WR_SAME_FACE), and the concave transfer starts only from that request (and only for
  |n.y| < 0.3). So a concave corner with a world-horizontal surface (band top, ledge, floor) cannot be wrapped yet.
  Vertical concave corners did use the request before (log 20261209-033227: concave_lb_not_held angle 90.2).
- Diagnostic (read-only): while pinned with stick > 0.5 and < 0.05 m travel for 400 ms, the unit 3-vectors of the mover X
  (+0x000..+0x7FF) are logged once per blocked episode (`WS_FACE_BLOCKED_SCAN`, cap 10). Decision: a normal of the
  blocking surface there -> LB concave wrap from it; none -> another contact source is needed.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dg PASS.

# M21df - let the landing fall through when its refusal keeps the hero stuck

- M21de runtime check (20261209-141918 05:21:11-16, Claude keyboard jump + air zip, VERIFIED-RUNTIME):
  `WS_FACE_ZIP_LAND_FACING event=hold_start fwd=-0.632,-0.450,-0.632`. The landing facing was kept for 4.5 s through the
  landing and the face idle; one sample deviated (max_fwd_dev 14.9 deg, brief). The hold ended at the D key
  (`zip_hold_stick`); the hero walked and stayed on its new facing, with no turn to the side. M21de: PASS (keyboard).
- New finding (runtime 20261209-141448 05:17:13-47, VERIFIED-RUNTIME): in the standard route the hero walked down the
  post face (n 0,0,1) to its lower end at street level, the walk-off released, and the contact landing (3.57 m) left it in
  the landing 0xB459DD0. For 30 s the game asked for its fall 0xB44E0B0 and M21by refused it (> 1000 refusals,
  plane_d -0.04..-0.30, ground_h 0.47-0.74, air flag 2). x stayed exactly -172.174 and the D/W keys did nothing.
- Change (one): after >= 1.5 s of refusals (no gap > 0.5 s) with < 0.3 m of travel, the fall is let through for the rest of
  that refusal episode (`WS_FACE_STATE_REFUSED event=stuck_release`). The M21dd-r1 hang cancel and the fall handling then
  apply.
- Open: the geometry at that lower end (HYPOTHESIS: the concave corner with the street) is not changed; the M21cu concave
  LB-only check is still to do.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21df PASS.

# M21de - hold the landing facing after a zip landing

- Owner report 2026-12-09 (R3/R4): "whatever way the hero faces, after the landing it always faces left or right of the
  face's ground". Video 13-29-24 (16.4 s, every 0.5 s inspected) and log 20261209-132518 (VERIFIED-RUNTIME):
  - the landings that turned sideways all had the air zip (04:26:12.7, 18.5, 20.7, 25.7): e.g. 25.7 landed facing up
    (forward -0.076,0.976,-0.204), 0.55 s later forward -0.349,0,-0.937 (pure face side, no up part);
  - normal jump landings kept their facing (04:26:37.9 landed facing down and stayed down).
  - Reproduced by Claude twice (runtime 20261209-134805 04:52:04, 20261209-140157 05:04:46): zip landing facing
    -0.447 up / 0.894 side -> -0.707,0,-0.707 (side) and kept for 11 s.
  - HYPOTHESIS: the game's zip air action keeps a world-horizontal heading; on a wall that can only be +-side.
- Change (one): when the face landing follows an air with the zip, the air facing is not ended; the stop-rotation hold
  keeps the landing forward with no blend to the game (`WS_FACE_ZIP_LAND_FACING event=hold_start`). It ends at stick
  input (> 0.25), a face change (normal dot < 0.985) or when the hero is no longer pinned (`WS_STOP_TRACE event=rotation
  reason=zip_hold_*`).
- Open: whether the game turns the hero sideways again when the hold ends at stick input (walk direction then rules).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21de PASS.

# M21dd-r1 - the hang cancel needs >= 1.5 s of swapping

- Runtime 20261209-134805 (Claude, keyboard jump + air zip on the post face n -0.707,0,0.707, VERIFIED-RUNTIME):
  - the zip landing re-pinned onto a slope (n -0.612,0.5,0.612); the hero then left that plane (plane_d 0.43 -> 0.68)
    and the game swapped fall/landing once per frame;
  - M21dd counted 8 swaps in 125 ms and cancelled like B at once (04:52:05.245).
  - The owner's hang lasted 6 s with a swap every ~0.14 s.
- Change: the swapping must last >= 1.5 s (a gap > 0.5 s or >= 1.5 m of travel restarts the window) before the cancel.
- Also seen in this run (open, R3/R4): after the zip landing the hero turned to face sideways along the face
  (forward -0.447 up / 0.894 side at landing -> -0.707,0,-0.707 within 0.7 s). Normal jumps kept their facing in
  log 132518 (e.g. landing facing down at 04:26:37.9 stayed down).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dd PASS (assertion updated).

# M21dd - cancel like B when the hero hangs in a fall/landing swap (pinned too)

- Owner report 2026-12-09 "sometimes falls suddenly where there is nothing", video 13-24-38 (6.3 s, every 0.5 s
  inspected), log 20261209-132147 04:22:55-23:06 (VERIFIED-RUNTIME):
  - 04:22:56.41 walking on the glass face (0.937,0,-0.349) 6.5 m before its corner (no edge, no LB): the game left ground
    (no near ground, so no M21da wait) and the walk-off released; `probe_clean no_pushback`, contact 1.85 m behind the
    hold plane, then (game ground 13.3 m) a second release and a 12.7 m face-gravity fall into the building line, landing
    on a surface 90 deg off (n 0,0,-1, `steep_lb_not_held`). HYPOTHESIS: the game's collision has a gap/recess there
    (the video shows the hero passing the glass at 1.0-1.5 s).
  - 04:22:58.1-23:04.1: pinned there, the game swapped fall 0xB44E0B0 <-> landing move 0xB44FD00 every ~0.14 s and the
    hero hung in a fall pose (video 3.0-4.5 s, identical frames). M21cc did not fire (needs unpinned, 20 swaps/s, landing
    0xB459DD0 only).
  - The `WS_SET_GRAVITY input=0,1,0` at 04:22:56.105 targeted new blocks (0x...c5074/c57f4), not the hero block
    (0x...c1474): unrelated spawns.
- Change (one): any fall <-> landing (0xB459DD0 / 0xB44FD00) swap, pinned or not, outside the face air / walk-off / re-pin
  blend: >= 8 swaps within 2 s with < 1.5 m travel -> cancel like B (`WS_FACE_LAND_STUCK event=hang_cancel_like_b`).
- Open: the mid-face drop itself (collision gap HYPOTHESIS) is not changed.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dd PASS.

# Owner check M21dc: OK

- Owner 2026-12-09: "tested, no problem" (corner wraps with the right mouse, via Parsec). Log 20261209-131127 (owner part
  after Claude's run): 5 wraps with `pivot_end` (4 by the owner), 0 `transfer_no_wall`; every hold start plane_d -0.03..0.16,
  game ground 0.00-0.21 m. 3 walk re-pins, 3 near-ground waits.

# Runtime M21dc

- Log 20261209-131127 04:15:34-48 (VERIFIED-RUNTIME, injected test input, save at the owner's building): right mouse held,
  diagonal walk along face (0.937,0,-0.349) to the vertical corner where the owner's first wrap failed (video 0-1.5 s):
  `pivot_start` -> `pivot_end edits=69 blend_ms=328` -> hold start plane_d 0.000, game ground 0.135 m, air flag 0 ->
  WALL_LANDED standoff 0.00; then a walk re-pin to (0,0,1) (20.5 deg) and 7 s more walking with no fall.
  Before (same corner, owner): plane_d 1.136, ground 1.762 m, cancelled.
- Not verified here: the owner's second case (re-wrap from a fall request after a far-off wrap); with the hero now on the
  face after the pivot the game has no reason for that fall request, to be confirmed in owner play.

# M21dc - the edge-wrap pivot runs again (statements were inside a comment since M21be-r1)

- Owner report 2026-12-09 + video `Marvel's Spider-Man 2 - 2026-12-09 12-56-56.mp4` (30.6 s, every 0.5 s inspected) +
  log 20261209-124740 (video 0 s ~ 03:52:39.3 UTC; owner via Parsec, right mouse seen `src=ll|both`). VERIFIED-RUNTIME:
  - 0-1.5 s / 03:52:40.45: LB wrap round a vertical corner -> hold start plane_d 1.136, game ground 1.762 m (air flag 2)
    -> `transfer_no_wall` -> cancel like B -> world fall to the street.
  - 11.5-13.5 s / 03:52:51.18: wrap OK (ground 1.433 m < 1.5, pulled in), but the game kept requesting its fall for 1 s
    (settle refused) and at 52.37 a second wrap started from that fall request on open face (grounded_age 0, overshoot 0)
    -> ground 5.199 m -> `transfer_no_wall` -> cancel -> fall.
  - 23-28 s / 03:53:02.11: wrap OK (ground 1.294 m); at 03:53:07.67 a walk-off without LB at the mesh edge (expected
    behaviour, the hero keeps the face gravity in the air).
  - Every corner wrap in logs 20261209-114155 / -124740: `pivot_start` but never `pivot_end`; hold start plane_d
    1.02-1.27 m, game ground 1.29-1.54 m; 4 of 9 were cancelled by the 1.5 m no-wall rule.
- Cause (VERIFIED-STATIC): since M21be-r1 (165f6cb, 2026-12-08) `gePivot.qpc0.store(0); gePivot.edits.store(0);
  gePivot.on.store(true)` sat after the `//` comment on the same line, so the pivot (swing round the corner, end 0.1 m off
  the new face) never ran; the wrap only rotated the gravity and left the hero ~1 m out.
- Change (one): the statements are on their own line again. No other comment-swallowed statements found by a scan.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21dc PASS.

# Runtime M21da/M21db

- Log 20261209-114155 02:44:04-35 (VERIFIED-RUNTIME, injected test input, standard route): every face step is now a walk
  re-pin with no fall: face -> chamfer (28.6, `near_ground_wait 0.554`), chamfer -> face (45.0, wait at ground 0.139,
  request in the same frame), and walking back face -> chamfer (45.0). No walk-off, no landing re-pin, fall/landing swaps
  0 (before: 1 plus a 3.5-4.4 m drop at the chamfer -> face step). `near_skip` never logged.
- Small: a second `request` line is logged ~25 ms after the first; the second does not start a transfer (geTransfer is
  already set), only the log is duplicated.
- Not verified: the owner's physical right button (needs `injected=0` with `src=ll|both` in an owner run) and the owner's
  places with near-ground drops.

# M21db - near-ground walk re-pin needs one stable frame (+ skip diagnostic)

- Log 20261209-113037 (VERIFIED-RUNTIME, test input): M21da worked at the first step (`near_ground_wait ground_h=0.684`,
  then walk re-pin to the chamfer). At the chamfer -> face step the wait began at ground 0.143 m but ended after 0.31 s
  (ground no longer near) without a re-pin, and the hero fell 4.4 m (landing re-pin 47.6 deg).
- Change (one): in walk mode with air flag 2 and ground < 0.75 m the stable-probe wait is one frame instead of 150 ms.
  Diagnostic: `WS_FACE_REPIN event=near_skip why=mixed_normals|same_surface|probe_far` (near-ground frames, every
  100 ms, cap 60).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21db PASS.

# M21da - walk-off waits while the game's ground is near

- Log 20261209-111818 (VERIFIED-RUNTIME, test input): no `probe_far`; at the chamfer -> face step the game left ground
  (air flag 2, ground 0.23 m along the face gravity) at 02:20:36.450 and the walk-off fired at 36.623, before the walk
  re-pin's 150 ms stable-probe wait. Earlier walk re-pins there won this race by chance. The owner's short "floor" drops
  (ground 0.39 m / 1.17 m, log 20261209-100555) start the same way. `WS_KEYBOARD_LB down=1 src=ll`: in this run
  GetAsyncKeyState missed the injected right button and only the M21cy hook saw it.
- Change (one): while pinned with air flag 2 and ground < 0.75 m, the walk-off detector waits up to 1 s
  (`WS_FACE_FALL event=near_ground_wait ground_h`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21da PASS.

# M21cz-r2 - re-pin distance check uses the target plane distance

- Log 20261209-110713 (VERIFIED-RUNTIME, test input): with the 3 m hit-point limit the walk re-pin at the chamfer -> face
  step still did not fire (walk-off without LB, then landing re-pin at 47.7 deg). The hit-point check logged only once per
  stable period, so the distance there is not known.
- Change: the check is now the capsule low centre's distance to the target plane (what the transfer uses as standoff),
  < 1.5 m; `probe_far plane_dist` is logged at most once per second.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS.

# Runtime M21cy/M21cz + M21cz-r1

- Log 20261209-105517 (VERIFIED-RUNTIME, injected test input): `WS_MOUSE_LL event=install ok=1`; the injected right button
  came through both sources (`WS_MOUSE_LL msg=0x204 injected=1`, `WS_KEYBOARD_LB down=1 src=both`). Whether the owner's
  physical button is seen still needs an owner run (look for `injected=0` and `src=ll|both`).
- M21cz blocked the walk re-pin at the chamfer -> face step (`probe_far dist=1.51`); the hero walked off and re-pinned by
  landing instead. M21cz-r1: limit 3 m (the 33 m case stays refused).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS.

# M21cy / M21cz - owner report: falls off faces, right mouse held but no wrap

- Owner report 2026-12-09: "many falls through the floor while walking in WS"; "with the right mouse held, leaving a face
  edge just fell". Log 20261209-100555 01:09:30-01:43:21 (owner play, keyboard/mouse; VERIFIED-RUNTIME):
  - `WS_KEYBOARD_LB down=1` never appeared in the owner part (every edge: `lb=0`, `EDGE_WRAP skipped lb_not_held`); in all
    earlier runs it appeared only for the injected test input. The game's mouse path is not GetRawInputData (count frozen
    at 102 during play).
  - 11 walk-off releases. 6 were at real edges (ground along gravity 26-9999999 m) and fell 12-123 m because LB was
    not seen; 2 had ground 0.35-1.17 m away (short 0.1-1.65 m drops); the rest started in the air.
  - 01:42:48.61: after a 123 m fall the landing re-pin used a probe hit 33 m away (`standoff=33.053`) -> transfer_no_wall
    -> WS cancelled.
- M21cy (one change, input): a low-level mouse hook (WH_MOUSE_LL thread) tracks the right button as a second source next
  to GetAsyncKeyState; `WS_KEYBOARD_LB down=%u src=async|ll|both`, first 40 button events logged as `WS_MOUSE_LL` with the
  injected flag. HYPOTHESIS: the hook sees the owner's physical button; it needs an owner run.
- M21cz (one change, re-pin): the probe hit must be within 1.5 m of the capsule low centre (X+0x190), else
  `WS_FACE_REPIN event=probe_far`.
- Open: the near-ground short drops (ground 0.35-1.17 m) are not changed yet.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cy/M21cz PASS.

# Runtime M21cx + log fix M21cx-r1

- Log 20261209-095352 00:56:02-33 (VERIFIED-RUNTIME, keyboard, same route): three re-pins (chamfer 28.6, face 47.7, slope
  23.0) with no fall/landing(-move) swap during any blend (landing-move -> fall swaps 0; before 3-5 per blend). The only
  fall -> landing changes were the two real landings (contact_abort 0.09 m, walk-off fall 4.1 m). Actor Up ends at the
  slope normal (0,-0.391,0.920).
- The refusal log line came for every request (3 per frame) and used up its cap of 40 in the first blend.
- Change M21cx-r1 (log only): `blend_fall_refused` is logged once per re-pin window.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py PASS.

# M21cx - refuse the game's fall during a re-pin transfer blend

- Evidence (logs 20261209-075607 / -094210, VERIFIED-RUNTIME): each re-pin transfer blend was followed by 3-5 fall /
  landing(-move) swaps within 0.15-0.3 s (`face_state=other`). The wrap settle refusal (M21au) only opens at an edge-wrap
  pivot end; during the blend the entry callback is active and calls `wrapSettleRefuse`.
- Change (one): a re-pin request opens a 600 ms window in which `wrapSettleRefuse` refuses the fall 0xB44E0B0
  (`WS_FACE_REPIN event=blend_fall_refused left_ms`).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cx PASS.

# Runtime M21cw (no code change)

- Log 20261209-094210 00:44:21-59 (VERIFIED-RUNTIME, keyboard, same route): wrap -> walk re-pin onto the chamfer (28.6)
  -> walk re-pin onto (0,0,1) (47.3) -> walk-off without LB, 4.0 m fall, `same_surface` -> walking onto the surface
  tilted 23 deg: `REPIN event=request mode=walk kind=slope n=0,-0.391,0.920` -> transfer (standoff 0.51) -> walking on it
  (locomotion), face idle; Actor Up (0,-0.391,0.920); two small `contact_abort` landings, no 1.9 s loop (before: loop).
  Fall/landing swaps in the whole run: 2 (M21cv run: 5 plus the loop).
- Open: during each transfer blend the game swaps fall/landing-move 3-5 times in ~0.15-0.3 s (`face_state=other`).

# M21cw - shallow re-pin follows any surface normal

- Runtime M21cv (log 20261209-092918 00:31:35-32:19, VERIFIED-RUNTIME, keyboard): the chamfer -> face step now re-pins
  while walking (`REPIN mode=walk n=0,0,1 angle_deg=47.6`, no walk-off fall; before M21cv it needed a 3.4 m fall). Later
  the hero reached a surface tilted 23 deg down from the face (n 0,-0.391,0.920): `slope_kept` every ~170 ms (20 log
  lines) and a 1.9 s fall/landing loop there (`PINNED_FALL ground_h 0.22 air_flag 2`).
- Change (one): a shallow target is no longer limited to walls / world up. n.y >= 0.7 (within ~45 deg of world up) is
  ordinary ground: target world up with the wrap hold flag, so the hold ends after the blend (M21an); any other normal is
  followed as it is (`kind=slope` in the log when |n.y| >= 0.3).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cw PASS.

# M21cv - walk re-pin also with a near ground in the game's air flag

- Runtime M21cu build (log 20261209-091702 00:19:31-20:05, VERIFIED-RUNTIME, keyboard): regression route unchanged
  (wrap -> walk re-pin onto the chamfer 28.6 deg -> landing re-pin onto (0,0,1) 47.1 deg). No concave corner was met,
  so M21cu itself is still unchecked. New: walking D back along (0,0,1) to the shallow convex edge with the chamfer, the
  hero stopped there in a 1.9 s fall/landing loop (`PINNED_FALL ground_h 0.33-0.57 air_flag 2`, plane_d -0.06..-0.30,
  `fall_from_face_landing` refusals); the M21cs walk check needs air flag 0/1 and did not run.
- Change (one): the walk check also accepts air flag 2 when the game ground (X+0x440) is 0-0.75 m away.
- Also seen this session: the Steam Cloud sync failed once and Steam waited for a user answer (owner answered); the
  scripted menu keys then reached a new-game difficulty screen (owner loaded the save by hand).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cv PASS.

# M21cu - concave corners steeper than 50 deg wrap only with LB (owner spec 2026-12-09, step 3)

- Change (one): in `wrSameFaceCallback` the M21c no-hop concave transfer onto another horizontal-normal face now needs LB
  when the new face is > 50 deg from the hold normal; without LB the game's WR request is refused (gravity and camera
  stay, the hero stands against that face like a wall). Log `WS_FACE_REPIN event=concave_lb_not_held angle_deg n`.
  Shallower concave faces keep the automatic transfer.
- Spec coverage now: fall landing (M21cr/ct), walking onto shallow surfaces (M21cs), steep convex edges (edge wrap needs
  LB, unchanged), steep concave corners (this). Runtime check pending (a concave corner near the spawn is needed).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cu PASS.

# Runtime M21ct (no code change)

- Log 20261209-075607 22:58:17-37 (VERIFIED-RUNTIME, keyboard, same route as M21cs): walk re-pin onto the chamfer
  (-0.707,0,0.707) 0.75 s after the wrap; walking off its edge without LB, a 3.3 m fall, contact landing on the face
  (0,0,1): `REPIN event=request mode=landing kind=wall angle_deg=47.1` 156 ms later -> face transfer (standoff 0.015) ->
  A walked on that face (pinned) -> face idle; Actor Up (0,0,1). Before (M21cs) the same landing kept the 45 deg gravity
  with a slow slide.
- Open: during the 0.13 s transfer blend the game swapped fall/landing 5 times (`face_state=other`), then settled.

# M21ct - shallow threshold 50 deg (45 deg chamfers count as shallow)

- Runtime M21cs (log 20261209-074422 22:46:31-47, VERIFIED-RUNTIME, keyboard): 0.82 s after the LB ground wrap onto the
  spawn face (guessed n -0.283,0,0.959) the walk check re-pinned to the probe surface (-0.707,0,0.707) (28.6 deg,
  `mode=walk kind=wall`), face idle, no swaps. Walking on, the hero left that narrow 45 deg chamfer (`EDGE_WRAP skipped
  lb_not_held`) and landed on the face (0,0,1) after 7.0 m and 5.1 m falls: `steep_lb_not_held` (45.0 deg, c just below
  cos 45), the old 45 deg gravity stayed on that face: 10 fall/landing swaps and a slow slide (z 119.5 -> 119.4).
- Change (one): shallow = up to 50 deg (cos 0.6428), so a 45 deg chamfer -> face step is followed automatically; a right
  angle still needs LB.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ct PASS.

# M21cs - re-pin while walking onto a shallow surface (owner spec 2026-12-09, step 2)

- Change (one): the M21cr probe check also runs outside a landing window while the hero is pinned and grounded (air flag
  0/1), not blending, not in a walk-off, and >= 1 s after any hold start or face transfer. A probe normal consistent over
  its 9 entries and unchanged for 150 ms that is 10-45 deg from the hold normal re-pins automatically (walls |n.y| < 0.3,
  world up n.y > 0.99; other slopes `slope_kept`). Steeper surfaces while walking are left to the edge wrap (LB) and the
  concave transfer. Logs `WS_FACE_REPIN ... mode=walk|landing`.
- Risk to check at runtime: on the spawn face the probe read (-0.707,0,0.707), 28.7 deg from the MOD plane (M21cq-r1);
  if that persists while walking there, the hold re-pins onto it (spec-conform if the feet really stand on it).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cs PASS (M21cr assertions updated).

# Runtime M21cr (no code change)

- Log 20261209-073157 22:34:12-44 (VERIFIED-RUNTIME, keyboard, no LB): spawn face, D+Shift over the top edge ->
  `EDGE_LEAP allowed` -> face-gravity fall 19.5 m -> `WS_FACE_FALL event=land reason=contact` -> 172 ms later
  `WS_FACE_REPIN event=request kind=wall n=0,0,1 angle_deg=16.4` -> `face_transfer` start (standoff -0.05) ->
  `hold_no_hop ground_h 0.000 air_flag 0` -> face idle 0xB4595E0 0.36 s later; Actor Up (0,0,1), position z 96.200
  constant, no fall/landing swaps.
- W then walked 0.8 s on the new surface (z constant) to its edge (`PINNED_FALL ground_h 1.065`), walked off without LB
  (`EDGE_WRAP skipped lb_not_held`) and fell 68 m along the new gravity onto a parallel surface at z 28.2:
  `REPIN event=same_surface n=0,0,1` (no change), A walked on it, face idle. Behaviour matches the spec for this case;
  whether that edge was shallow is not known (shallow convex edges are the next step).

# M21cr - re-pin to the surface reached by a face-gravity fall (owner spec 2026-12-09)

- Owner spec 2026-12-09 (supersedes the LB-only wrap rule for shallow angles): WS keeps the surface the hero stands on
  level for the camera and the player. A shallow change of surface is followed automatically; near a right angle the
  wrap happens only while LB is held, and without LB gravity and camera stay unchanged (no B-like cancel).
  Claude default: shallow = less than 45 deg between the hold normal and the new surface normal (tunable).
- Change (one, this step covers the contact landing after a face-gravity fall only): every such landing arms a 1.5 s
  window. In it the mover's ground probe (X+0x1C0 point, X+0x1CC.. 9 normals, M21cq-r1) is read each frame while pinned;
  a normal consistent over the 9 entries (5 deg) and unchanged for 150 ms decides:
  < 10 deg `same_surface`; >= 45 deg without LB `steep_lb_not_held` (gravity kept); a wall (|n.y| < 0.3) -> the existing
  no-hop face transfer onto it (plane through the probe point); world up (n.y > 0.99) -> the same transfer with the wrap
  hold flag, so the hold ends after the blend (M21an); other slopes `slope_kept` (next step).
  Log `WS_FACE_REPIN event=request|same_surface|steep_lb_not_held|slope_kept|expired|disabled`.
- Next steps of the spec (not in this build): shallow convex edges and concave corners while walking (the edge wrap and
  the M21c concave transfer still follow the old rules: edge wrap needs LB, concave transfer is automatic at any angle).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cr PASS (M21af-r8 landing assertion updated).

# Runtime M21cq-r1: the mover's ground probe hit point and normal (no code change)

- Log 20261209-071159 22:14:04-21 (VERIFIED-RUNTIME, one run, 3 landing ends) - mover X layout (floats unless noted):
  | X+ | roof landing (no hold) | spawn face jump landing (MOD n -0.283,0,0.959) | after 19 m face-gravity fall |
  |---|---|---|---|
  | 0x190 A | -182.875,33.860,116.687 | -183.537,27.924,118.801 | -191.167,45.263,97.039 |
  | 0x19C B | A + 0.44 world up | A + 0.44 * MOD n | A + 0.44 * MOD n |
  | 0x1B4 / 0x1C0 C=D | -182.875,33.000,116.687 | -183.294,27.924,117.977 | -190.924,45.113,96.214 |
  | 0x1CC.. (9 x vec3) | (0,1,0) | (-0.707,0,0.707) | (0,0,1) |
  | 0x1F0 (int) | 9 | 25 | 26 |
  A - D is 0.86 m along the current gravity up in the roof and spawn-face cases (A = capsule low centre, D = feet point).
  OBSERVED-CORRELATION: D = the hit point of the game's ground probe along the current gravity, X+0x1CC.. = the hit
  surface normal(s): world up on the roof (known), (0,0,1) for the surface reached by the fall. On the spawn face the
  probe surface is at 45 deg to the MOD plane (HYPOTHESIS: a chamfered building corner under the feet; the MOD plane
  comes from the walk direction). X+0x2E0.. rows hold the current gravity up, X+0x480.. mirrors X+0x180.. .
- Earlier run 20261209-070102 landed further along the same fall and read (-0.940,0,0.341) with some (-1,0,0) entries.
- Use (proposal, owner design): at a contact landing after a face-gravity fall, angle(X+0x1CC, MOD n) < ~45 deg = a
  walkable slope in the current gravity (keep gravity, like vanilla slopes); > 45 deg = landed on a wall in the current
  gravity: re-pin to X+0x1CC with LB held, or cancel like B without LB (the owner's no-wall decision).

# M21cq-r1 - raw layout around the contact-normal arrays

- M21cq runtime (log 20261209-070102 22:03:07-27, VERIFIED-RUNTIME, one run): `WS_GROUND_NORMAL_SCAN` shows arrays of
  repeated unit vectors starting at X+0x1CC (also X+0x310 and X+0x4D8, stride 12 bytes):
  roof landing (no hold) (0,1,0); face jump landing on the spawn face (MOD plane n (-0.282,0,0.959)) (-0.707,0,0.707);
  after a 19 m face-gravity fall onto another surface (-0.940,0,0.341) with some entries (-1,0,0).
  X+0x104 and the 3x3 rows at X+0x2E0 hold the current hero gravity up (the MOD face normal).
  HYPOTHESIS: X+0x1CC.. are the game's per-contact ground normals; the spawn face may really be at 45 deg to the MOD plane.
- Change (diagnostic only): the same event also logs raw X+0x180..0x23F, 0x2C0..0x37F, 0x480..0x53F (floats; small or
  denormal words as integers) to find the contact count and contact points. Decision: points that lie at the hero feet
  along these normals -> use X+0x1CC as the re-pin normal; otherwise a probe is needed.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cq-r1 PASS.

# M21cq - diagnostic: where does the game keep the ground normal (re-pin to a new surface)

- Runtime (log 20261209-064804 21:50:22-24, VERIFIED-RUNTIME, spawn face, keyboard D+Shift 3.5 s, no LB): at the top edge
  M21cj let the game leap (`EDGE_LEAP event=allowed ground_h=2.578`); the hero then fell 20 m along the face gravity
  (`WS_FACE_FALL event=land reason=contact original_plane_d=-20.02`) onto another surface, landing move 0xB44FD00, no
  fall/landing swaps, steady position afterwards. Actor Up stayed the old face normal (-0.282,0,0.959): the hero stands on
  the new surface with the old gravity (open item "re-pin to the newly reached surface's normal"). The M21ce parapet
  route (landing past the top edge) is no longer reached since M21cj, so M21ce cannot be exercised on that route.
- Change (diagnostic only, read-only): when a landing state (0xB459DD0 / 0xB44FD00) ends, every unit 3-vector in the
  mover X+0x000..+0x7FF (X = gravity block - 0x5F4) is logged: `WS_GROUND_NORMAL_SCAN from to hold units= off:x,y,z ...`
  (cap 12). Decision: an offset that reads (0,1,0) after street landings and the real wall normal after face landings is
  the ground normal to re-pin to; none -> the normal has to come from a probe (contact point series) instead.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cq PASS.

# Engine reference update M21ao-M21cp (docs only)

- `analysis/ENGINE_INTERNALS_REFERENCE.md` gains the dodge/charge class states, the mover ground height X+0x440 and
  airborne flag X+0x45C, keyboard jump heights and the camera follow-point writer/mode findings, each with its evidence
  class. Wisdoms sync: prepared on a separate Wisdoms branch (see the result line in the next report).

# Runtime check: M21bk crash guard still not exercised (no code change)

- No `WS_GROUND_ENTRY event=fast_fall` line in any local log since M21bk (VERIFIED-RUNTIME, grep of all logs).
- Log 20261209-063339 21:45:09.9-15 (VERIFIED-RUNTIME): on the spawn face at y 28.1 (hold 563 s), Left Alt (dodge) ->
  `WS_DODGE_CANCEL event=b_tap` -> `cancel_by_B` -> `cancel_done` 1.09 s later; the hero moved ~3 m off the face and fell in
  world gravity to the street (y 1.0) and stood there; no WR request during the fall, no crash. The owner's crash route
  (fall along the face with WR requests during the B block) was not reproduced, so the M21bk decision line is still
  UNKNOWN at runtime.

# Runtime M21cp (no code change)

- Log 20261209-063339 21:35:56-36:01 (VERIFIED-RUNTIME), spawn face after the wrap, Shift+Space held 1.2 s:
  `CHARGE_JUMP event=allowed press_age_ms=1219` -> `event=launch hold_ms=1219 height_m=39.0 v_n=50.73`; peak_delta_n 39.000
  at 1.533 s (positions along the normal 0.8 / 23.2 / 36.1 / 38.8 / 31.5 / 14.3 m), landing back on the same face at
  3.074 s (delta_up -0.70 m, delta_side 0), one fall->landing change, face idle 0xB4595E0 1.9 s later.
- R5 "charge jump on the face reaches the vanilla charge heights along the face normal and lands back on the face":
  met for a 1.2 s hold (39 m vs 40.3 m on the street).
- 0.656 s hold (21:36:38, VERIFIED-RUNTIME): height_m 21.2, v_n 37.44, peak_delta_n 21.240 at 1.136 s, landing on the face at
  2.263 s (delta_up -0.54). Vanilla street value for that hold not measured on the keyboard (pad curve ~15-25 m).

# M21cp - R5: the face charge jump uses the vanilla charge height

- Runtime M21co (log 20261209-062214 21:24:31.9-33.8, VERIFIED-RUNTIME): Shift+Space 1.2 s on the face: 0xB4596D0 ->
  `WS_FACE_CHARGE_JUMP event=allowed press_age_ms=1204` -> jump 0xB44F0A0 -> MOD face jump with the fixed arc
  (takeoff_v_n 10.900, max plane_d 1.75 m, back on the face at 0.65 s). The charge passes; the height does not.
- Change: the charge release stores its hold; a face jump launch within 200 ms of it uses h = 1.8 * chargeK(hold)^2
  (the existing vanilla ground curve: 15 m at 0.5 s to 39 m at >= 1.1 s; < 0.5 s stays 1.8 m) for v = sqrt(2 g h);
  `WS_FACE_CHARGE_JUMP event=launch hold_ms height_m v_n`.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cp PASS.

# M21co - R5: the charge-jump release passes the auto-jump refusal

- Keyboard reference (log 20261209-060210, street, VERIFIED-RUNTIME): Space held 0.15/0.6/1.2 s standing = plain jumps
  (max y ~1.5 m above the street); Shift held + Space held 1.2 s standing = charge jump, max y 40.3 (vanilla pad ~39 m).
- Face (log 20261209-060932 21:11:44.5-46.2, VERIFIED-RUNTIME): the same Shift+Space hold put the game in 0xB4596D0; at the
  release its jump 0xB44F0A0 requests (press age 1.4-1.7 s) were refused by M21bw/M21bx as auto jumps (101 refusals); no
  jump, the hero stayed within 0.15 m of the face.
- Change: a jump request while the hero-class state is 0xB4596D0 passes (`WS_FACE_CHARGE_JUMP event=allowed`, <= 20).
- HYPOTHESIS: 0xB4596D0 is the charge crouch state (seen only for this input here).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21co PASS.

# Runtime M21cn (no code change)

- Log 20261209-060210 21:04:27-33 (VERIFIED-RUNTIME), LB+S route (this run reached the corner at x -178.7, not -180.5):
  wrap 1 hold h 0.000 flag 1 (wall, kept); wrap 2 at 29.787 (standoff 0.600) hold h 9999999 flag 2 ->
  `transfer_no_wall ... since_transfer_ms=328 action=cancel_like_b`, `cancel_by_B` 110 ms later, WS off; the hero then fell
  in world gravity to the street (y 24.6 -> 1.0). A later hold (h 0.509 -> 5.346) was cancelled by the M21bd settle.
- No chained wrap onto a no-wall face and no hang on it (was 1.2 s hang + 5.2 m drop inside a transfer blend).
- Owner decision (2026-12-09): with no wall after a wrap, keep the B-like cancel (WS off, normal fall); do not keep the hero
  on the face it came from.

# M21cn - no-wall cancel after a face-transfer wrap

- Runtime M21cm (log 20261209-054959 20:52:16-20, VERIFIED-RUNTIME), same LB+S route: four chained wraps round a thin
  sign. Ground at each hold after the transfer: 0.000 flag 1, -0.015 flag 0 (walls), 9.582 flag 2 (no wall; the hero hung
  1.2 s, then the game fell), 0.799 flag 2 (transfer started inside that fall; 3.8 m world drop, WS re-held).
- Cause (VERIFIED-STATIC): chained wraps go through the face transfer -> ground entry; the M21bd no-wall settle is armed
  only at the pivot-blend end (`pivot_end`), which this path never logs or reaches.
- Change: at the ground-entry hold within 1 s of a face transfer, the M21bd rule (wall = flag 0 or 0 <= h < 1.5 m); no wall
  -> cancel like B, `WS_FACE_EDGE_WRAP event=transfer_no_wall`.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cn PASS.

# M21cm - diagnostic: game ground at each ground-entry hold

- For the chained-wrap finding (log 20261209-053727): `WS_GROUND_ENTRY event=hold_no_hop` adds the game ground X+0x440
  (along the new face gravity), airborne flag X+0x45C and hero-class state at the hold after each face transfer.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cm PASS (old adjacency assertion updated).

# Runtime finding: WS dropped after chained vertical-edge wraps (no code change)

- Log 20261209-053727 20:39:41.6-47.4 (VERIFIED-RUNTIME): spawn face, RMB (LB) + S held 7 s. Four pivots in 3.6 s round a
  thin body: n (-0.34,0,0.94) -> (0.94,0,0.34) at 41.6 -> (0.34,0,-0.94) at 42.8 (hold plane_d -3.872) -> (-0.94,0,-0.34)
  at 44.0 -> (0.34,0,-0.94) again at 45.2. Corners k: x -179.8/-179.7 and -184.7/-184.1, i.e. a ~5 m wide, ~0.4 m thick body.
- Each face transfer leaves gf off for the 328 ms ground-entry blend (GRAVITY_FORCE_END -> GROUND_ENTRY hold). The 4th pivot
  started while the game was already in its fall (WS_FACE_PINNED_FALL ground_h 11.0, stick 0,-1), so during the blend the
  game's world fall moved the hero 5.2 m down (y 28.1 -> 22.9); WS re-held at 45.6 and the hero stood still after 47.4.
- HYPOTHESES (one to test at a time): (a) the 2nd-4th pivots guessed edges of a thin sign/pilaster with no wall check;
  (b) the 328 ms blend after a transfer should keep the hero's world-down motion out while the game is in its fall.
- Open: decide (a)/(b) with a log of the game ground (X+0x440) along the NEW face normal right after each pivot.

# Runtime M21cl (no code change)

- Log 20261209-051245 20:14:55-20:15:50 (VERIFIED-RUNTIME), same input sequence as the M21cl defect run (hop, wrap, one
  D sprint jump, 5x A/D sprint jumps): 40 `skipped_far_ground` (ground_h 11.4-11.6 m during a face jump), landing-move/fall
  cycles 2 (was a 2.5 s lock at ~130 ms per cycle), walk-off falls of 1.6-28.5 m along the face gravity all ended in
  contact landings; the hero crossed several faces (z 117 -> 15) and stood on a surface at the end (screenshot).
  The route differed from the defect run (gf_on 0 at the first sprint jump), so the exact hover spot was not revisited.

# M21cl - no landing hand-off with the game's ground far away

- Stick drop item (log 20261209-044744 20:02:13-20:03:07, VERIFIED-RUNTIME): 11 Shift sprint jumps with A or D held: the
  keyboard stick stayed at +-1.00 for the whole hold every time (src=wgi) and went to 0 only at the key release. Not
  reproduced; M21bt logging kept.
- Defect found (same log 20:03:21.4-24.0, VERIFIED-RUNTIME): after those jumps the hero was held on the face plane where
  the game's ground was 6.8-7.1 m away (X+0x440). Each fall request was returned by the M21bq hand-off to the landing move
  within 13 ms (cycle ~130 ms) and a 2.5 s D hold moved the hero 0 m; the following A hold then moved 10.4 m diagonally
  down-left on a rolled, steep camera (diagonal-walk item, camera-relative, HYPOTHESIS).
- Change: no hand-off when the game's ground is more than 1 m away (face landings have <= 0.31 m, M21ch runtime);
  `WS_LAND_HANDOFF event=skipped_far_ground` (<= 40).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cl PASS.

# M21ck - remove the M21bm hardware write watch

- Open item: remove unused diagnostics. M21bm (one-shot 1 s DR0 write watch on the camera follow point, vectored handler,
  debug registers set in every game thread) did its job: the writer RVA 0x106620E (M21bn). Removed with its call in tick().
- Kept for open items: M21bt (keyboard stick source, stick drop item), M21bv (face state requests, used by M21bw-M21cj),
  M21bl (functional follow-point lag write with its trace), M21cb/M21cg/M21ci (ground height, still used for decisions).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py full run OK (M21bm assertion now checks the removal).
- Runtime (log 20261209-044744, VERIFIED-RUNTIME): DLL 33,092,273 bytes without WS_CAM_WATCH; hop (MOD air) and RMB wrap onto
  the face as before (hero at y 28.1 on the face), follow trace present, no exception/crash lines, game still running.

# Runtime M21cj (no code change)

- Log 20261209-043140 19:34:02-07 (VERIFIED-RUNTIME): hop, wrap, D+Shift to the top edge, LB up. At 19:34:03.830 the game
  requested 0xB44F4C0 with ground_h 2.620: `WS_FACE_EDGE_LEAP event=allowed`, the game entered its leap (camera mode 3),
  the walk-off released 0.42 s later (v_plane 8.6), the fall 0xB44E0B0 followed and the hero landed by contact on a parallel
  face 20.2 m along the face gravity at +1.57 s (landing 0xB459DD0, face idle 0xB4595E0 at +3.5 s). No auto-jump refusals
  in this run. Screenshot: hero standing on the next facade.
- LB regression (log 20261209-043458 19:37:42-46, VERIFIED-RUNTIME): same route with RMB (LB) held: 0xB44F4C0 refused at
  ground_h 2.756 (episode start), `WS_FACE_EDGE_WRAP event=ledge_request` onto n=(0,1,0) 66 ms later, world-up blend 328 ms,
  hero on the roof (y 38.36). LB keeps the wrap.

# M21cj - the game's edge leap passes at a real drop

- Runtime M21ci (log 20261209-033227, VERIFIED-RUNTIME): game ground X+0x440 at the first auto-jump refusal: 0.52 m at a
  mid-face step (S+Shift down the face; the hero then went 5.8 m on in 0.6 s and landed on the face), ~0.77 m at a step on
  the upper face, 3.04 m at the top edge (D+Shift; walk-off release, 3.1 m fall, contact landing).
- Change: in faceAutoJumpRefuse, with ground_h >= 1.5 m and LB up the request passes (the roof's own sprint leap off a
  ledge); LB held keeps the edge wrap. `WS_FACE_EDGE_LEAP event=allowed` (<= 40).
- Note: WSL hung while the game ran with 0.4 GB free RAM; the owner restarted WSLService.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cj PASS.

# M21ci - diagnostic: game ground at auto-jump refusals

- Open item: mid-face false auto jumps vs real edge leaps. Log 20261209-031953 (VERIFIED-RUNTIME): 18 refusals of 0xB44F4C0
  at the top edge (18:22:10.4, followed by a fall with ground_h 1.648) and 300+ refusals of 0xB44F0A0 in 1.3 s during an
  S+Shift sprint on the upper face that ended at a real 4.5 m drop.
- Change (diagnostic only): the refusal line adds episode start (> 500 ms since the last refusal), hero-class state,
  plane_d, game ground height X+0x440 and airborne flag X+0x45C; logged for n < 40, every 25th and every episode start.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ci PASS.

# Runtime M21ch (no code change)

- Log 20261209-031953 18:22:22-27 (VERIFIED-RUNTIME), same route (hop, wrap, D+Shift over the top edge, S+Shift on the
  upper face): ground_h 0.776 step -> game landed again at once; ground_h 4.512 drop -> walk-off release, 6.75 m fall along
  the face gravity, contact landing at 0.649 s. Fall/landing swaps during the fall: 2 (was 26; the remaining pair comes from
  one hand-off 16 ms before the release frame). After the landing the hero did not slide (< 0.1 m in 1.9 s) and the game
  reached its face idle 0xB4595E0 at +1.9 s (its own landing length).

# M21ch - no landing hand-off during an active walk-off fall

- Runtime M21cg (log 20261209-030638, VERIFIED-RUNTIME): `ground_h` (X+0x440) follows the face gravity: at face landings
  ground_h ~= -plane_d (0.15-0.31 at plane_d -0.17..-0.29, 0 with air_flag 1 at plane_d +0.2). On the upper set-back face
  an S+Shift sprint entered the fall twice: ground_h 0.767 (game landed again after 13 ms, fine) and ground_h 4.580 (a real
  drop): the walk-off released, the hero fell 7.0 m along the face gravity and landed by contact (correct). During that
  0.66 s fall the game swapped fall/landing 26 times; each swap followed `WS_LAND_HANDOFF event=override` with air start
  29.7 s and face landing 12.4 s old.
- Cause (VERIFIED-STATIC): the M21bq hand-off only checks `ffLandMs >= airMs`; both stamps were stale, so a new fall that
  the game entered from locomotion got the landing every frame.
- Change: no hand-off while `gfWalkoffActive` (the MOD has not landed this fall).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ch PASS (old M21bq assertion updated).

# M21cg - diagnostic: game ground at every pinned fall entry

- Open item (log 20261209-022615 17:29:13.895, VERIFIED-RUNTIME): on the parapet past the top edge S+Shift went
  0xB4519A0 -> 0xB44E0B0 after 90 ms and a 1.9 s landing/fall loop followed (0.1 m moved) without any M21by refusal.
- Change (diagnostic only): `WS_FACE_PINNED_FALL` (<= 80) at each hero-class entry into 0xB44E0B0 while pinned and not in
  the face air: source state, plane_d, game ground height X+0x440 and airborne flag X+0x45C, stick, walk-off flag.
  Decision: near ground (h < 0.6) -> lower the hero onto it during the walk (no fall); no ground -> real edge (fall).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cg PASS.

# M21cf - ground entry re-expresses the camera forward like an edge wrap

- Runtime (log 20261209 17:39:29-54, VERIFIED-RUNTIME, spawn face, keyboard; screenshot): after the roof -> face ground
  entry (`WS_GROUND_ENTRY event=start ... from=0,1,0`) the camera looked down the face (street at the screen top), W moved
  the hero 1.0 m sideways (dy -0.2) and A 1.8 m down the face: the key map was 90 deg off. No `WS_CAMERA_WRAP_FWD`
  event: static, `camFwdArm` and `camWrapTurnUntilMs` are only set at the face edge wrap pivot (M21bf/M21bc).
- Change (one): a ground entry that is not a face transfer arms the same forward re-expression and the 2 s camera turn.
- Runtime M21cf (log 20261209-024919 17:51:30-52:16, keyboard, screenshots): `WS_CAMERA_WRAP_FWD event=arm` at the
  ground entry, then `writing` (new_fwd follows the turned camera up). After the wrap the camera showed the hero upright
  on the face; D walked him up the face (1.6 m) toward screen right, then W ran him away from the camera (screen depth)
  up and over the top edge onto the parapet. VERIFIED-RUNTIME: the forward re-expression runs at the ground entry.
  HYPOTHESIS (screenshots only): the key map now follows the camera; owner visual check still needed.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cf PASS.

# Runtime M21ce (no code change)

- LB-only wrap (owner item, log 20261209 17:36, VERIFIED-RUNTIME, keyboard): the same hop + walk off the spawn roof edge
  toward the face with the right mouse (LB) up: 0xB4519A0 -> fall 0xB44E0B0 -> landing on the street (y=0.85) under
  world gravity; no wrap, no WS, lb=0 throughout. With the right mouse held the same input wraps onto the face (every
  test setup above). Without LB at the face top/side edges the hero leaves the face along the face gravity (M21ca runs).

- Install note (2026-12-09 02:07): a second Overstrike started with the Overstrike folder as working directory read the
  stale `Overstrike\Mods Library` copy (October) and installed WS v0.1c38 (13.7 MB DLL, log name v0.1c38). Closing both
  instances and starting Overstrike with WorkingDirectory=<game> installed v0.1c48 (33 MB) again. The stale copy is not
  WS tooling output and was left untouched.
- Log 20261209-022615 (VERIFIED-RUNTIME, spawn face, keyboard): D+Shift to the top edge, 0xB44F0A0 refused, carried past
  the edge (M21ca), landed on the parapet (`contact`, original plane_d -2.12) and reached the face idle 1.9 s later with no
  fall request and a still position (5 s, plane_d -0.01). No `WS_FACE_LAND_SETTLE` event: M21ce not exercised.
  S+Shift on that parapet: 0xB44E0B0 90 ms after the start and a 1.9 s landing/fall loop again with no
  `fall_from_face_landing` refusal (the landing ends into the fall without the hold/veto callbacks); the hero moved 0.1 m.
  Open: parapet locomotion (the game finds no ground there).
- Log 20261209-023006: face jump + zip down, then D+Shift off the side edge without LB: 84 m fall along the face gravity
  (3.3 s), a few frames of fall/landing swap in `released`, then `contact` landing on a vertical surface at roof height,
  face idle 1.9 s later, W walked 1.7 m on it. M21cc did not fire (fewer than 20 swaps).

# M21ce - walk-off contact landings open the face landing settle window

- M21cd runtime (log 20261209 16:44:59-45:05, VERIFIED-RUNTIME, spawn face, keyboard): same parapet landing past the top
  edge (`contact`, original plane_d -2.53); no `WS_FACE_LAND_SETTLE` event, the 1.9 s landing/fall loop and the plane_d
  swing -0.11 <-> -0.25 (ground_h 0.37 <-> 0.23, flag 2) stayed. Static: `faceFallContact` (walk-off landing) never set
  `gfFaceLandingTime`; only face-jump landings do, so the settle window (1.5 s after a face landing) never opened.
- Change (one): `faceFallContact` sets `gfFaceLandingTime` at its landing.
- Expected: `WS_FACE_LAND_SETTLE event=start`, the hero lowered <= 0.6 m onto the game's ground, then grounded flag and
  the face idle. Runtime check pending.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ce PASS.

# M21cd - face landing settle also in the game's landing state

- M21cb diagnostic runtime (log 20261209 16:32:55-33:06, VERIFIED-RUNTIME, spawn face, keyboard): D+Shift carried the
  hero past the top edge (M21ca), it landed (`contact`, original plane_d -2.55) on the parapet. In the following
  landing/fall loop the game reported air_flag 2 and ground_h 0.37 -> 0.16-0.30 while plane_d swung -0.13 <-> -0.27
  (plane_d + ground_h ~ -0.43: the game's ground lies 0.43 m inside the MOD plane). Decision: near ground -> extend the
  M21ba settle.
- Change (one): `landFallSettle` (M21ba: lower the hero and the plane along the normal onto the game's ground, <= 0.6 m,
  1.5 s after a face landing) also runs while the game is in its landing 0xB459DD0 (M21by keeps it there).
- Expected: flag 0 within the window, then the game's face idle; no shake. Runtime check pending.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cd PASS.

# M21cc - cancel WS like B when a landing off the face gets stuck in a fall/landing swap

- M21cb runtime (log 20261209 16:20:30-50, VERIFIED-RUNTIME, spawn face, keyboard): a face jump + zip down the face
  (18 m/s) landed (0xB459DD0) and reached the face idle 1.9 s later with no fall request (no flicker after a zip on the
  face plane). Then D+Shift moved the hero sideways (the key map had turned after the zip), off the side edge without LB;
  the hero fell 72 m along the face gravity in 2.9 s (owner spec) and landed (`contact`) on a curved billboard of another
  building. There, not pinned (`face_state=released`), the game swapped 0xB44E0B0/0xB459DD0 every frame: stuck.
  The M21cb diagnostic did not fire (not pinned).
- Change (one): in the hero-class state tracker, >= 20 fall/landing swaps within 1 s while WS is on, the hero is not
  pinned, not in the face air and not in a walk-off cancel WS like B (`WS_FACE_LAND_STUCK event=cancel_like_b`).
- Open (owner design): standing on a new surface reached by the face-gravity fall (re-pin to its normal) is not done.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cc PASS.

# M21cb - diagnostic: game ground height/flag at the face landing fall refusal

- M21ca runtime (log 20261209 16:07:56-16:08:35, VERIFIED-RUNTIME, spawn face, keyboard): D+Shift up the face, 39
  `auto_jump_no_press` refusals; at the top edge the fall released (v_plane 9.5 m/s) and was no longer landed at once:
  0.40 s later it landed (`contact`, original plane_d -2.30) on the parapet past the top edge (y=38.4), along the face
  gravity as the M21al spec asks. There the game kept its 1.8 s landing/fall loop (24 M21by refusals) and the idle
  position shook 0.5 m along the normal (z 115.2-115.7); W moved the hero 1.7 m, then the loop again.
  `contact_carried` was not logged in this run (no push in the first 0.35 s).
- Change (diagnostic only): the `fall_from_face_landing` log adds plane_d, the game's height above its ground (X+0x440)
  and its airborne flag (X+0x45C). Decision: a near ground (h < 0.6, flag 2) -> extend the M21ba settle to this loop; no
  ground under the plane -> a different fix.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21cb PASS.

# M21ca - walk past the top edge without LB (no contact landing while the walk carries)

- M21bz runtime (log 20261208-235703 15:14:24-31, VERIFIED-RUNTIME, spawn face, keyboard): D+Shift up the face, 33
  `auto_jump_no_press` refusals; at the top edge (y=35.1) the game fell, the MOD landed the hero 31 ms later
  (`contact_abort`, game push 0.019 m) and the game then cycled landing (1.8 s) -> fall -> landing (25 M21by refusals,
  no more per-frame flicker). A (down the face) did not move the hero: stuck at the edge.
- Owner spec (M21al): without LB the hero walks past the edge and falls along the face gravity. Before M21bw the game's
  own edge jump carried the hero over (M21ak runtime).
- Change (one): `faceFallContact` does not land on a `contact_abort`/contact push while LB is up, the fall is < 0.35 s old
  and the in-plane fall speed is > 2 m/s (`WS_FACE_FALL event=contact_carried`).
- Expected: the sprint carries the hero past the top edge, then the face-gravity fall. Runtime check pending.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21ca PASS.

# M21bz - face landing fall refusal only on the face plane

- M21by runtime (log 20261208-235703, VERIFIED-RUNTIME, spawn face, keyboard): a standing Space jump on the face landed
  (15:00:13.668 0xB459DD0) and reached the face idle 1.9 s later with no fall request (no flicker; M21by not involved).
  D+Shift up the face: 36 `auto_jump_no_press` refusals, then the game's fall 0xB44E0B0 at the top edge (y=34.7,
  plane_d -0.84) and landing 0xB459DD0; M21by refused the fall 3601 times in 16 s, the game stayed in its landing and A
  (down the face) had no effect: worse than the old flicker.
- Change (one): the per-frame plane distance of the applied position (`plane_d` of WS_GRAVITY_FORCE_SAMPLE) is published
  as `gfPlaneDNow`; `faceLandFallRefuse` only refuses while |plane_d| <= 0.3 m.
- Expected: the top-edge case returns to the pre-M21by behaviour (open: edge flicker); landings on the face plane (zip
  landings) keep the refusal. Runtime check pending.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21bz PASS.

# M21by - no fall/landing flicker after a face landing

- M21bx runtime (log 20261208-231031 14:12:58-13:03, VERIFIED-RUNTIME, spawn face, keyboard): D+Shift up the face from
  y=28.0: 33 requests of 0xB44F4C0 were refused (`auto_jump_no_press`), no 0xB44F0A0 request, no take-off; the hero ran
  to the top edge (y=35.1, LB up: no wrap) and stopped. A later Space press jumped (over the top edge, kept the face
  gravity, landed 40 m away). Open: after the refusals the game went to its fall 0xB44E0B0 (y~32), the MOD contact landing
  followed, and then the per-frame 0xB44E0B0/0xB459DD0 flicker started while the hero stood still.
- Static: after a wrap, `wrapSettleRefuse` (M21au) refuses the fall until the game reaches its face idle, and the idle is
  then stable (14:12:52-58: plane_d 0.16, no flicker).
- Change (one): `faceLandFallRefuse` refuses 0xB44E0B0 on the hold and veto paths while the game is in its landing
  0xB459DD0, the hero is held on the face (pinned, not face air, no walk-off, no stop hop). Log `WS_FACE_STATE_REFUSED
  reason=fall_from_face_landing`. F8 stops it.
- HYPOTHESIS: the game then leaves its landing for its face idle / locomotion, like after a wrap.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21by PASS.

# M21bx - sprint on the face: also refuse the alternate auto jump 0xB44F4C0

- M21bw runtime (13:59:06-08, VERIFIED-RUNTIME, spawn face, D+Shift up the face from y=28.2): 24 requests of 0xB44F0A0
  were refused (`auto_jump_no_press`, last Space 14.8 s earlier) at y=29.9-33.4; 110 ms later the game requested
  0xB44F4C0 (vt 0x12E2480, j24c=24, j25c=6), took off and landed at 07.837, then requested 0xB44F4C0 again 13 ms after
  the landing. The M21bv auto jump was at y=19.3, mid-face, so this is not a face-top edge leap.
- Change (one): `faceAutoJumpRefuse` also covers 0xB44F4C0 under the same no-press gate; the log now prints the rva.
- HYPOTHESIS: with both refused, the game keeps its sprint (0xB4519A0) like on flat ground.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21bx PASS (M21bw assertion fixed in b5c31c2).

# M21bw - sprint on the face: no auto jump without a press

- M21bv runtime (13:45:13-30, VERIFIED-RUNTIME, spawn face, keyboard): A+Shift (down the face) 1.6 s: no jump request.
  D+Shift (up the face): the game requested 0xB44F0A0 on the `veto` request path 0.74 s after the sprint start (allow=1,
  last Space 30 s earlier), took off at 7.1 m/s, and after the landing (0xB44FD00) requested 0xB44F0A0 again within 15 ms
  (repeated auto jumps up the face).
- Change (one): `faceAutoJumpRefuse` refuses a 0xB44F0A0 request on the hold and veto paths while the face hold is pinned
  and not in the face air, unless a keyboard Space / pad A press is <= 300 ms old. Log `WS_FACE_STATE_REFUSED
  reason=auto_jump_no_press`. F8 stops it.
- HYPOTHESIS: the game then keeps its sprint (0xB4519A0) like on flat ground.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21bw PASS.

# M21bv - sprint on the face: state request diagnostic

- Correction to M21bt (log 20261208-220104 13:03:52.9-53.9, VERIFIED-RUNTIME): Shift does sprint on the face. The first
  jump of that run took off at 9.37 m/s (`WS_FACE_JUMP_INPUT speed=9.372`), and it was not a Space press: ~1 s after
  D+Shift the game went 0xB4519A0 -> 0xB44F0A0 by itself. The second jump (Space) took off at 5 m/s after the landing.
  On flat ground a sprint does not jump by itself, so this auto jump is the ground-equivalence gap.
- Key mapping check (13:31, spawn face, VERIFIED-RUNTIME): W/S walked horizontally along the face, A/D down/up, matching
  the screen (street at screen left, sky at screen right, hero head toward screen top).
- Change (diagnostic only): every state request seen by the four request callbacks while the face hold is on is logged
  (`WS_FACE_STATE_REQUEST rva allow pinned face_air stick kb_jump_age_ms path`, changes only, <= 200 lines).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21bv PASS.

# M21bu - air input steers a standing face jump

- Runtime (13:19:30-32, VERIFIED-RUNTIME, build 722c5d5): standing face jump (source none -> airNoSteer), A pressed only
  in the air for 0.5 s (`WS_KEYBOARD_STICK x=-1` at t=0.16 s): in-plane travel 0 (delta_up -0.15, side 0).
  `wgi_kb_off` at the key release = no key (the label also covers "not in front").
- Change (one): `airNoSteer` (M21ab, stick held from the takeoff) is lifted once the stick has been neutral (< 0.2) in that
  air; a new input then steers like a walking jump. Log `WS_FACE_AIR_STEER event=unlocked`.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21bu PASS.
- Runtime (13:31:17, VERIFIED-RUNTIME, build 775d669, same test): `unlocked` at t=0.031 s, A in the air from t=0.16 s
  for 0.5 s: delta_up -2.67 m, side -0.44 m (A walks down on this face, same direction), landed on the face.

# M21bt - sprint jump check and keyboard stick source diagnostic

- Runtime (13:03:52-57, VERIFIED-RUNTIME, D+Shift held, then Space): on the face Shift does not sprint (y 19.3 -> 30.8 in
  2.3 s = 5 m/s, same as walking), so the takeoff was 5 m/s (up 3.34, side 3.72: the game walked diagonally for D,
  facing up 0.67 / side 0.74). The MOD keyboard stick dropped to 0 at the Space release (`WS_KEYBOARD_STICK x=0 y=0`,
  0.12 s after takeoff) although a GetAsyncKeyState watcher in a repeat run showed D and Shift held throughout; after the
  landing the hero stood still with the keys held (no carry). In the repeat run the MOD stick stayed 1 (intermittent).
- Change (diagnostic only): the stick log names the source when the keyboard stick is not used (`wgi_pad` = pad stick
  > 0.2, `wgi_kb_off` = game window not in front or no key) and logs the pad values (`WS_KEYBOARD_STICK_PAD`, <= 20).
- Open: sprint on the face (ground-equivalent controls), diagonal D walk (key mapping item).
- Stuck case (13:04:40-13:07:12, VERIFIED-RUNTIME): D held at the side edge of the spawn face walked off (release
  `world_down_window_acceleration`, v_plane 8.9), the face-gravity fall went 35 m along -n and landed by contact on another
  building (hero (-191.4, 43.9, 80.7), 34 m behind the spawn plane). Afterwards the actor Up / mover m600 stayed at the old
  normal (-0.28, 0, 0.96) while the substituted hero gravity read (-1, 0, 0); the game stayed in its fall/landing loop
  (0xB44E0B0 / 0xB459DD0, slot 26 forced true, since_air 193 s) and Space did not jump (charge rise 0.00-0.43 m).
  HYPOTHESIS: the contact landing keeps the old face plane on a surface with a different normal, so the game never finds
  ground. Open; needs the contact surface normal at a fall-contact landing.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21bt PASS.

# M21bs - R3: landing carry survives the held fall/landing states

- Runtime (log 20261208-214254 12:51:09-11, VERIFIED-RUNTIME, W-held walking jump down a face, 5.0 m/s in the air):
  the carry started at the landing and ended after 0.13 s with `reason=state` (game 0xB44E0B0, accepted only in the first
  0.1 s). With M21bq the held hero alternates 0xB44E0B0 / 0xB459DD0 and 0xB44FD00 after the landing. Speed after the
  landing: 3.1, 4.2, 4.6, 5.2, 5.4 m/s in 0.14 s steps (the landing lag).
- Change (one): the carry also accepts 0xB44E0B0 and 0xB459DD0 while the hero is held on the face (gfL.pinned).
- Earlier sample in the same log: an A-held walk next to the side edge of the spawn face walked off the edge (walk-off
  fall, 35 m along the next face, landed by contact) - expected walk-off behaviour, not a jump.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21bs PASS.
- Runtime (log of build 7b1192b, 13:03:21, VERIFIED-RUNTIME, A-held walking jump down the spawn face, 4.9 m/s in the
  air): carry `caught_up` after 0.136 s (game 4.67 m/s, state 0xB44FD00); speed after the landing 5.4, 5.0, 4.4, 4.9,
  4.8, 4.8 m/s per ~0.14 s (before: 3.1 rising to 5 over 0.6 s). No fall release.

# M21br - zip pose at the press (experiment)

- R4 measurement (log 20261208-204417, VERIFIED-RUNTIME): MOD face zips cover the same distance in every measured
  direction: up 11.1 m, down 11.3 m (10.7 down + 3.7 side), A 11.1 m (6.0 up, 9.4 side), D 11.3 m, each in 0.95 s.
  A W press at the top of the face walked over the top edge (gravity back to world up) and started a game zip off the
  roof: not a face zip, not measured.
- Change (one): `faceAirActionRefuse` lets the first air-action request (0xB45E2B0) of a face-air jump press through,
  so the game can play its zip pose; the press still requests the MOD zip. Face falls and later requests in the same air
  stay refused. Log `WS_FACE_AIR_ACTION event=allowed_zip_pose`.
- HYPOTHESIS to test: the MOD keeps the position along the face during the face air, and the M21bq hand-off ends the
  game's air at the MOD landing, so the earlier off-face motion (M21ai) does not return. Revert if the hero leaves the face.
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21br PASS.
- Runtime (log 20261208-214254, VERIFIED-RUNTIME, three face zips: up 11.2 m, down 11.6 m, side 11.4 m): each press
  logged `allowed_zip_pose`, the game went 0xB44F0A0 -> 0xB45E2B0 -> 0xB45D6B0 (its zip states) while the MOD zip moved
  the hero along the face; every zip landed on the face, no `WS_FACE_FALL event=release` after the face landings.
  Screen captures (16 frames, ~157 ms apart) show the web line from the hand and the zip pose, the hero in view and the
  landing on the face. M21ai off-face motion did not return.
- Open: while held after a landing the game state alternates 0xB44E0B0 / 0xB459DD0 every frame (~15 ms) with M21bq.

# M21bq - landing hand-off also in the game's fall state (zip landing lag / false falls)

- Evidence (log 20261208-202727, VERIFIED-RUNTIME): after a face zip the game is in its fall state 0xB44E0B0 at the MOD's
  face landing (jump state 0xB44F0A0 until the zip air, then fall). The M21af-r8 hand-off was limited to 0xB44F0A0 and
  fired 0 times in the session. Slot 26 (0x12EC130) kept returning false in 0xB44E0B0 and state+0x25C fell to -55 m/s for
  up to 9.5 s while the hero was held. 0.7 s after a neutral-stick zip landing (outside the 0.5 s fall-ignore window) the
  walk-off detector saw the game's world-down acceleration and released the held hero: `world_down_window_acceleration`,
  a 15 m false fall along the face (original_plane_d=-15.05). Same release four times in a row after the down zip.
- Change (one): the hand-off override (slot 26 false -> true after the MOD's face landing of this air, during gbHoldA)
  also applies in 0xB44E0B0. `WS_LAND_HANDOFF` logs the state. No memory write; F8 stops it.
- Expected: the game lands with the MOD (no landing lag), no false walk-off falls after zip landings, and the camera mode
  stops flipping 3/0 while held (HYPOTHESIS until tested).
- Checks: syntax check (-Werror) OK; tools/test_face_wr_start.py M21bq PASS (M21af-r8 assertion updated).
- Runtime (log 20261208-204417, VERIFIED-RUNTIME, hop+wrap+face jump+zip, neutral stick at landing): zip 11.1 m up;
  the game's landing method (slot 28, caller 0x12EBA3B) ran 16 ms after the MOD face landing (`WS_LAND_HANDOFF` in
  0xB44F0A0); afterwards the override holds slot 26 true in 0xB44E0B0 and state+0x25C stays at -0.4 m/s instead of
  falling to -55 m/s. `WS_FACE_FALL event=release`: 0 in the session (previous build: 15 m false fall 0.7 s after the
  same landing, repeated releases after the down zip).
- Still open (VERIFIED-RUNTIME): while held on the face the game keeps alternating 0xB44E0B0 / 0xB459DD0 every
  0.1-0.5 s and the camera mode flips 3/1 with it (pre-existing in the hold, also before the jump).

# M21bp - R6: camera follow mode forced from air (3) to ground (0) during MOD air

- Evidence: M21bo `WS_CAM_MODE` (VERIFIED-RUNTIME) shows mode 0 on the ground and the pinned face hold, mode 3 in MOD face
  air; static analysis of 0x1065E50/0x105F4D0 (VERIFIED-STATIC) shows mode 3 keeps the follow point at a held world height,
  so the M21bl clamp is recomputed away every frame.
- Change (one): in `camFollowClamp` (per SetPosition frame, MOD face air or released fall only, F8 stops), when
  `[manager+0x80] == 3` it is written to 0. `WS_CAM_FOLLOW event=air_end` now reports `mode_forces`.
- Runtime (log 20261208-202727, VERIFIED-RUNTIME, one hop+wrap+face jump+zip): `mode_forces=3` for the zip air (the game did
  not set mode 3 again afterwards); the game's own follow point now tracks the hero height (p.y 28.49 -> 39.23 while the hero
  went 28.61 -> 39.44; in M21bn the height stayed fixed). Remaining lag is about 1 m along the face normal. Screenshots during a
  later face jump keep the hero in view. The zip itself was reproduced once; a second attempt gave only a short fall.
- OBSERVED (not changed here): while pinned on the face the game alternates states 0xb44e0b0/0xb459dd0 about every 0.1-0.2 s
  and the mode flips 3/0 with them (outside MOD air, so not forced). Candidate cause for the wall camera item.
- Checks: syntax check (-Werror) OK, tools/test_face_wr_start.py M21bp PASS.

# M21bo - follow mode transitions (2026-12-08)
- M21bn runtime (log 20261208-195855, VERIFIED-RUNTIME): the 0x105F4D0 source matrix is the hero Transform itself (src == Transform,
  src_pos == hero). In MOD air the mode [manager+0x80] is 3 and the game value keeps a fixed world height (y 39.16 for the
  whole air while the hero went 37.7 -> 36.1) with x/z following: mode 3 holds the world-vertical follow in air. On a face
  "vertical" is along the face, so face zips and face falls along the wall are not followed (R6 cause, HYPOTHESIS: the
  held height lives in the mode-3 state, not in the five copies).
- Diagnostic added: `WS_CAM_MODE` logs each change of [manager+0x80] (+0xD0/+0xD1 flags, MOD air/hold/WS state and
  hero class state) to learn the ground/WS modes. Next: during MOD air use the mode the camera has on the face hold.

# M21bn - follow point writer and its source (2026-12-08)
- M21bm runtime (log 20261208-194503, VERIFIED-RUNTIME): 1 s watch on manager +0x88 in 165 threads (0 skipped, all restored): one
  writer, 68 writes, return address RVA 0x1066213 (= the 8-byte store at 0x106620E).
- VERIFIED-STATIC: 0x106620E is the direct path (no blend timer at [rdi+0x48]) of the function at 0x1065E50 (rcx =
  manager, rdx = manager+0x80, xmm2 = dt); it copies a local filled by 0x105F4D0(manager, out, mode = [manager+0x80],
  ..., state = manager+0x94). 0x105F4D0 first sets out = translation (+0x30) of the matrix at [[manager+0x10]], then
  adjusts it per mode (jump table, uses [[manager+0x78]+0xF8]+0x6A0).
- Diagnostic added: the follow trace now logs that source pointer/position, the mode and the hero Transform pointer.
  Decision: source == hero Transform -> the lag comes from the mode adjustment; source != Transform (lagging) -> that
  object is the follower to move during MOD air.

# M21bm - one-shot hardware write watch on the camera follow point (2026-12-08)
- M21bl-r3 runtime (log 20261208-193001, VERIFIED-RUNTIME): with all five copies clamped, the 50 ms scan sees <= 1.0 m (A_max 1.000)
  but each frame the game value before our write still lags up to 6.4 m and moves ~0.16 m/frame (~8-10 m/s) toward the
  hero: its state is not in the manager / depth-1 / camera object. HYPOTHESIS: a speed-capped follower; whether the
  view uses our copy is unknown.
- Static scan of the image (legacy + VEX stores with disp32 0x88/0x94/0xDC/0xE8/0x1F0 within 0x400 bytes) found no
  matching writer function (only unrelated integer copies / stack locals).
- Diagnostic added: at the first MOD air, DR0 write watch (4 bytes) on manager +0x88 in all other threads with a free
  DR7 for 1 s, vectored handler counts return addresses; threads restored. Log `WS_CAM_WATCH arm/disarm/hit rip
  image_rva count`. Next: disassemble the writer to find its source state and clamp/write that.

# M21bl-r3 - clamp also +0x94 / +0xE8 (2026-12-08)
- M21bl-r2 runtime (log 20261208-191738, VERIFIED-RUNTIME): each time +0x88 lost our write, the game's value stood at manager +0x88,
  +0x94, +0xDC, +0xE8 and +0x1F0 (obj hits were the manager itself through a self pointer); nothing in the camera object.
  During the zip rise the game value was 1.4-1.9 m below the hero and was rewritten on consecutive frames.
- Change (one): +0x94 and +0xE8 join the clamped copies (HYPOTHESIS: they are the previous-frame state the smoothing
  starts from). Decision: WS_CAM_FOLLOW max_lag_m and the scan A_max drop to ~1 m -> camera follows; unchanged -> the
  state is elsewhere (depth 2 / hero-side source).

# M21bl-r2 - search for the game's internal follow state (2026-12-08)
- M21bl-r1 runtime (log 20261208-190428, VERIFIED-RUNTIME): in MOD air most frames read our last write back at +0x88 (p == last_w),
  but every ~12-16 frames the game puts its own value there, ~3 m above the hero and moving slowly (y 39.44 -> 38.63
  while the hero went 36.4 -> 33.5): the point is a copy of an internal follow state kept elsewhere. gmHero (mover
  obj) was stale (mv_cur far away): unusable here.
- Diagnostic added: when +0x88 no longer equals our last write, the manager (0x2000), its depth-1 objects (64 x 0x400)
  and the setter camera object (0x1000) are searched for that vector (<= 16 searches): `WS_CAM_SRC where off v`.
  Decision: a hit outside +0x88/+0xDC/+0x1F0 is the state to clamp next; no hit -> widen (depth 2).

# M21bl-r1 - follow point trace (2026-12-08)
- M21bl runtime (log 20261208-185056, VERIFIED-RUNTIME): the clamp wrote (zip air: 302 / 222 writes) but the point read
  before the write still lagged 9.7 m and the 50 ms scan saw A_max 9.5 m: the game rewrites it every frame from its own
  state, our write does not persist; during the zip the point moved only ~2 m of the ~11.5 m hero travel.
- Diagnostic added (write kept): every 4th MOD-air SetPosition frame, `WS_CAM_FOLLOW_TRACE hero p(before write) last_w
  mv_cur mv_des` (hero mover obj+0x110/+0x11C). Decision: p == last_w -> the point keeps our write (then a later frame
  overwrites it); p following mv_cur -> the mover's current position is the chase source (write it in MOD air).

# M21bl - R6 camera follow: the follow point is kept within 1 m of the hero during MOD air (2026-12-08)
- M21bj runtime (log 20261208-183531, 4 reports, VERIFIED-RUNTIME): only one point qualified, stored three times in the camera
  manager (+0x88, +0xDC, +0x1F0, identical values). Ground: within 0.12-0.17 m of the hero (714/719 samples). Face jump
  (3-5 m travel): A_mean 0.55-0.86 m, max 0.9-1.15 m. Face zip (10.9 m at 18 m/s): A_mean 2.76 m, max 7.92 m. The point
  stays behind with the air travel -> per the M21bj table it is the follow source; the lag grows with speed (smoothed
  follower, HYPOTHESIS), so the zip leaves the hero behind / out of view.
- Change (one): after gfStep in the hero SetPosition hook, during MOD air (face air or released fall) each of the three
  copies farther than 1.0 m from the final hero position (and < 30 m) is moved onto the 1.0 m sphere toward it. The
  face-jump lag (<= 1 m) is untouched. F8 stops it. Log per air: `WS_CAM_FOLLOW event=air_end frames writes max_lag_m`.
- Expected: the camera keeps up with the face zip and fast face falls (owner items: no camera follow in the zip, hero
  leaves the view on a downward face jump). UNKNOWN: whether the game reads the point after our write in the same frame
  (if it overwrites first, max_lag_m stays high and the view does not change); whether the camera then jerks.
- Checks: mingw syntax, tests PASS (M21bl).

# M21bk - fast-fall entry keeps the vanilla WR when the street is inside the slide (crash guard, 2026-12-08)
- Owner report: the game crashed at a landing on the ground. No Spider-Man2.exe WER event or dump exists (Windows only
  lists the separate crs-video.exe / WINMM.dll launch crash). Evidence is the WS log 20261208-170051 (VERIFIED-RUNTIME):
  B cancelled a 25-min hold at y=22.7 beside face n=(0,0,1); the hero fell along the face, the game requested WR 45 times
  during the B block, and right after it the request was converted into an entry at vy=-24.66 (08:28:39.804). The hold
  started at y=6.44 after the 0.33 s blend, the hero slid on to y=2.27 where the street stopped him at the wall base under
  the face gravity; the log stops 0.5 s later (one late Actor sample at +0.86 s), i.e. the game froze and closed.
- All six fast entries on record (vy -9.4 .. -29.9) slid 14-18 m after the request; the five others ended in the air on
  the face without a crash. HYPOTHESIS: the crash needs the world ground inside that slide. Not reproduced by Claude
  (three runs: the LB wrap and the fall along the face could not be repeated reliably with scripted input).
- Change (one): in `wrEntryCallback`, when the worker's last vy < -8 m/s, read X+0x440 (height above ground) and X+0x45C
  (airborne flag) while the gravity is still the world one (M21aa). If the flag is 2 and 0.05 < h < 0.75*|vy| + 6 m the
  WR request is returned to the game (vanilla WR) instead of becoming an entry. Unreadable/zero height or another flag
  keeps the entry (old behavior). Log `WS_GROUND_ENTRY event=fast_fall decision=entry|vanilla_wr vy ground_h flag need_m`.
- UNKNOWN: whether X+0x440 is valid 10-30 m above the street (M21aa saw it only near a landing); the log line decides it.
- Other paths to the same state (walking down the face in WS onto the street) are not covered and untested.

# M21bj - R6 read-only scan for the camera follow source (2026-12-08)
- Task order (owner 2026-12-08): back to the zip / jump items; every owner item stays open until fixed. First R6, because
  "no camera follow during the face zip" and "the hero leaves the view on a downward face jump" share it.
- Known (M11/M16/M17, VERIFIED-RUNTIME): during MOD-driven face air and released falls the camera stays where the game
  last moved the hero and jumps to him when the game regains control; the only hero-position copy in the hero object and
  its depth-1 objects is Transform+0x30 (M17), so the camera's source is elsewhere.
- Change (diagnostic only, no write): every 50 ms the camera manager (0x2000 bytes) and up to 64 depth-1 objects
  (0x400 bytes each) are scanned for float vectors within 2.5 m of the hero while the game moves him; candidates with
  >= 90 % of >= 40 samples get their hero distance measured during face air / released fall, reported after each air
  (`WS_CAM_TARGET_SCAN`, `WS_CAM_TARGET cand off ptr G_near G_mean A_n A_mean A_max`, at most 12 reports x 24 lines).
- Decision table: a candidate whose A_mean grows with the air travel (stays behind) is the follow source -> next step
  writes the hero position there during MOD air; candidates that stay near the hero in air are not; none at all -> widen
  the scan (depth 2 / camera object rcx of the setter).
- Checks: mingw syntax, test PASS. Runtime: pending.

# M21bi reverted - changing the forward input does not change the wall key mapping (2026-12-08)
- M21bi-r1 runtime (log 20261208-170051 08:03:09-31, VERIFIED-RUNTIME): ground wrap onto n=(-0.282,0,0.959) from the
  usual roof spot; arm 0,0,1 in projection mode. View again looking down the wall. W walked sideways (-t ~1.2 m), A down
  (27.3 -> 23.0), D up (23.1 -> 27.4): identical to M21bi and to no override. Neither the rotation (M21bi) nor the
  projection (r1) of rdx+0x00 changed the walk frame or the view after a ground wrap (REJECTED as the fix there).
- Reading of the three runs (HYPOTHESIS): the walk frame equals the pre-wrap camera frame turned with the gravity (the
  camera looked along the roof edge; the walk-off was A = left, and after the wrap A continues that way = down, W keeps
  looking along the edge); it is the VIEW that ends up turned 90 deg to look down the wall. Next: find what turns the
  view (camera follow / exit blend / setter frame) or turn the walk to the view; needs camera-yaw evidence.
- Code: M21bi and M21bi-r1 removed (camera_ref.cpp and the test back to the M21bh state); M21bf for face pivots is kept.
- Checks: mingw syntax, test PASS.

# M21bi-r1 - ground wrap: the forward input is world Z projected onto the wall, not rotated (2026-12-08)
- M21bi runtime (log 20261208-164622 07:49:17-56, VERIFIED-RUNTIME): ground wrap onto n=(-0.532,0,0.847); arm at the
  camera re-engage with base fwd=(0,0,1). The rotated forward equalled the game's own (world Z turned down the wall,
  0.451,-0.847,0.283; ~5 deg apart), and the mapping was unchanged: view looking down the wall, but W walked sideways
  (-t 0.83 m), A down (4.7 m), D up (5.4 m); map candidates 1/2 at 0 deg as before. M21bi had no effect.
- Test note: earlier sequences left the right mouse held (no `up:RMB`), so the save-start hop ran with LB held; that
  explains the parapet/pillar landings in the M21bi first runtime. The quit dialog of the title menu was cancelled once.
- Change: a ground wrap arms the forward override in projection mode: the base forward (world Z on flat ground) is kept
  and only projected onto the plane of the current camera up (sideways along the wall at the end). Face pivots keep
  the M21bf rotation. HYPOTHESIS: view and walk agree afterwards. A wall facing +-Z gets no override (projection < 0.2).
- Checks: mingw syntax, test PASS. Runtime: pending.

# M21bi - the ground wrap also turns the camera forward input (M21bf) (2026-12-08)
- Evidence (logs 20261208-160933 07:11:42-45 and 20261208-161447 07:16:15-07:17:15, VERIFIED-RUNTIME): after a ground
  wrap the screen showed the wall as the floor, looking down it toward the street, with the roof edge running across
  the screen. A (screen left) turned the hero to face down the wall and walked him 28 m down to the street; W walked
  down in earlier runs and D up. `WS_CAMERA_MAP_CHECK` matched A to row2 x up of the setter block (0-10 deg, candidates
  1/2), so the game's stick frame was ~90 deg off the visible view, like at face pivots before M21bf (walk -row0 before,
  -row2 after). Ground wraps never armed M21bf (no `WS_CAMERA_WRAP_FWD`).
- Change: the ground wrap arms the M21bf forward rotation too. The arm is used only once the WS camera manager is
  engaged (it re-engages ~0.15 s after the ground wrap); face pivots are unchanged (camera already engaged).
  HYPOTHESIS: this aligns the stick with the view after ground wraps.
- Checks: mingw syntax, test PASS.
- First runtime (logs 20261208-162845 / 163133 / 163727 / 163959, VERIFIED-RUNTIME): the arm now fires 3 ms after
  `WS_CAMERA_REF reengage` (`WS_CAMERA_WRAP_FWD event=arm base=block fwd=0,0,1 block_up=0,1,0`), but the block at that
  moment is a default (forward exactly 0,0,1, right not orthogonal to it), so the base may not be the real camera
  forward; 0.4 s later the override differed from the game's own forward by only ~2 deg. NOT JUDGED: the hop from the
  save start landed on the street parapet (y 33.6) in all 5 later sessions instead of the roof (y 33.0), and the walk-off
  from there went onto a pillar top (y 36.7) and its side, not the street wall. The key mapping after a ground wrap was
  therefore not checked; a stable start (or the owner's test) is needed.

# M21bh - grounded step out from the wall: the plane follows instead of REAPPROACH (2026-12-08)
- M21bg-r1 runtime (logs 20261208-154630 / 155052 / 155355, VERIFIED-RUNTIME): three ground wraps (n -0.533/-0.474/-0.282)
  had no `WS_FACE_MOTION_LEVEL` in the settle second (r1 works). After each wrap W walked straight down the wall (x,z
  constant), so no sideways walk was measured; the 06:18 sideways walk was from a different roof spot (z 115.7 vs 118.3).
  The wall camera maps keys oddly there (W and A down, D up, with or without a mouse turn): open wall-camera item.
- New problem (log 20261208-155646 06:58:47.5-50.6, VERIFIED-RUNTIME): walking down after the wrap the hero reached a part
  of the wall 0.64 m further out (x,z constant, plane_d 0.64 for 2 s) and `REAPPROACH` fired 4 times, then the hold ended
  by face_transfer. The M13 follow works only at rest (2 mm for 5 frames, 5 cm per frame); REAPPROACH (0.3 m, 0.2 s)
  unpins first.
- Change: while pinned, not in the face air and not blending, a hero 0.3-1.5 m outside the plane with the gravity block
  flag 0 (grounded, VERIFIED-RUNTIME meaning) moves the plane out to him and REAPPROACH is not stepped for that frame.
  HYPOTHESIS: the flag is 0 on such a step. Log `WS_FACE_PLANE_STEP event=out d flag`.
- Checks: mingw syntax, test PASS.
- Runtime (log 20261208-160933 07:11:40-46, VERIFIED-RUNTIME): same route; `WS_FACE_PLANE_STEP event=out d=0.301 flag=0`
  and `d=0.324 flag=0` at the step out (hypothesis confirmed: flag 0 there), no REAPPROACH, the hero walked on down to
  y=12.8 at a steady plane_d 0.17 (before: d 0.64 and 4 REAPPROACH). Walking back up with LB, the game's fall request at
  the top of the outward part became a ledge wrap onto its top (n=0,1,0, `world_up_end`): the hold ended there by the
  M21an rule. Open design question: whether a small ledge step on a wall should be stepped over instead.

# M21bg-r1 - no wall-direction measurement during the 1 s settle (2026-12-08)
- M21bg runtime (log 20261208-153208 06:34:37-38.9, VERIFIED-RUNTIME): ground wrap n=(-0.534,0,0.846); 1.16 s later
  `WS_FACE_MOTION_LEVEL tilt_deg=8.42 drift=0.118 along=0.801` and the relevel turned the face to (-0.594,0,0.804). The
  horizontal motion in that window was the M21bd settle pull-in (settle_plane_in 0.08-0.29 m, flag 2 -> 0), not a walk
  along the wall: a false measurement. Afterwards W walked straight down the wall (x,z constant), so no direction info.
  The camera there was rolled ~90 deg (D = up, A = down), so no sideways walk could be checked in that session.
- Change: the measurement starts 1 s after the pivot end (the M21bd follow window) and needs 1.0 m of horizontal walk.
- Checks: mingw syntax, test PASS. Runtime: pending.

# M21bg - after a wrap the real wall direction is measured from the grounded walk (2026-12-08)
- M21bf runtime (log 20261208-151502 06:18:20-33, VERIFIED-RUNTIME): right mouse held, roof walk-off -> ground wrap onto
  n=(-0.281,0,0.960), then W -> face wrap at 06:18:23.6 (back=0.127, `WS_CAMERA_WRAP_FWD arm/writing`). The held W kept
  walking ROUND the corner (z 114.6 -> 105 along the new face; no walk back), so M21bf fixes the stick continuation there.
- New problem (same log, VERIFIED-RUNTIME): on the new face the grounded hero stayed at x=-184.478 (real wall x=const)
  while the followed plane had n=(-0.960,0,-0.281); plane_d grew with distance (1.0 / 1.5 / 2.4 m) and
  `WS_GRAVITY_FORCE_REAPPROACH` fired every 1 s for 8 s (hero rocked, set_pos pulled him into the wall at up to 19 m/s).
  8.7 m x sin(16.3 deg) = 2.45 m matches plane_d 2.44 (derived). Cause: the ground-wrap normal is the last walk direction
  at the roof edge (M21aq, HYPOTHESIS that the wall is square to it), here ~16 deg off; the face pivot turns that guess.
- Change: for 10 s after a wrap's pivot end, while pinned and grounded (gravity block flag 0, VERIFIED-RUNTIME), every
  0.8 m of horizontal walk the drift off the plane gives the tilt atan(drift/along); 1.5-20 deg publishes the corrected
  horizontal normal and the grounded point to the existing face relevel (worker turns half-way per 0.5 s). Only walls
  (|n.y| < 0.2); a grounded gap > 0.3 s or a normal change restarts the measurement. Log `WS_FACE_MOTION_LEVEL`.
- Checks: mingw syntax, test PASS. Runtime: pending.

# M21bf-r1 - right mouse (LB) works before the first WS of a session (2026-12-08)
- Runtime (log 20261208-150107, VERIFIED-RUNTIME): Windows saw the injected right button down, but no `WS_KEYBOARD_LB`
  appeared and the roof walk-off with the right mouse held had `lb=0`: the keyboard thread started only with the face
  thread (first WS hold). It now starts once on the first game input read as well.
- M21bf first runtime (log 20261208-145659 06:00:02, VERIFIED-RUNTIME): `WS_CAMERA_WRAP_FWD event=arm base=block
  fwd=0.362,0.010,0.932 (= +t, the travel was -t) block_right=-0.054,0.989,-0.139`; 0.44 s later the game's own block
  forward was 0.947,0.010,-0.321 (~ the old normal): the forward input is NOT constant across the face transfer (M6r
  constant only within one WS session). The corner was a door recess with steps (hero went up 0.7 m and onto the step top),
  so the stick continuation was not judged. Also: Overstrike opened from the Start menu used `<game>\Overstrike\Mods Library`
  (old c38 WS installed once); relaunched with WorkingDirectory=<game> and reinstalled c48.
- Checks: mingw syntax, test PASS.

# M21bf - R2/R6: the camera turns rigidly round the edge so the held stick continues round it (2026-12-08)
- Evidence (log 20261208-143048 05:34:24-28, VERIFIED-RUNTIME): after the wrap the held W walked the hero back over the
  edge (+old normal ~1 m/s) and he wrapped back 1.2 s later. Camera map check: before the wrap the walk matched -row0 of
  the setter block (~15 deg), after it -row2 (~20 deg); the up row turned to the new normal.
- M6v (VERIFIED-STATIC): the setter builds the camera reference from the up input (r8) and the WS forward input at rdx+0x00,
  which stays constant during WS (M6r). HYPOTHESIS: at a wrap the up turned 90 deg but that forward did not, so the frame
  flipped and the camera-relative stick mapped backwards.
- Change: at a wrap the forward input is captured and from then on replaced by it rotated with the minimal rotation from
  the camera up at the wrap to the current camera up (150 deg/s, M6z), projected onto the up plane. Chained wraps start
  from the current override. Ends when the WS camera disengages or is back at world up after the exit.
  Logs `WS_CAMERA_WRAP_FWD event=arm|writing|end` with the block vectors.
- Checks: mingw syntax, test PASS. Runtime: pending.

# M21be-r2 - pull-back threshold 0.3 -> 0.05 m (2026-12-08)
- Runtime (log 20261208-143048 05:34:25, VERIFIED-RUNTIME): facade end corner, `overshoot=0.250 back=0.000` (below the
  0.3 m threshold, so the old +0.3/0.4 offsets were used). The grounded point matched the real corner within ~0.1 m at
  05:19:08, so any overshoot > 0.05 m is now pulled back.
- Open (VERIFIED-RUNTIME, same corner): holding the same direction key after the wrap walked the hero back toward the
  edge (+old normal, ~1 m/s) and 1.2 s later he wrapped back onto the old face. The stick-to-direction mapping after the
  camera turn does not continue round the corner like the vanilla crawl. Cause UNKNOWN (camera view vs hero facing).
- Checks: mingw syntax, test PASS. Runtime: pending.

# M21be-r1 - R2: the wrap ends on the real face without the 0.8 m drop and without a snap (2026-12-08)
- Evidence (log 20261208-141441 05:19:08, VERIFIED-RUNTIME): the last grounded point was ~0.1 m outside the real new face
  (fall request 0.476 m past it, tracker 0.374 m), yet the M21ar +0.3 m and the 0.4 m end standoff left the hero 0.8 m out:
  the plane then dropped 0.83 m in 0.13 s after the pivot. Also the swing starts at k + so0*from, so pulling k back
  snapped the hero back by `back` on the first pivot frame.
- Change: with a grounded point (back > 0) the pivot uses it as the corner (no +0.3) and ends 0.1 m off the new face;
  the pull-back is blended in over the 0.25 s swing ((1-sm)*back along the new normal), so the swing starts where the
  hero is. Without a grounded point the M21ar values stay.
- Checks: mingw syntax, test PASS. Runtime: pending (expect settle_plane_in total <= ~0.3 m on such a corner).

# M21bd-r1 + M21be - R2: no cancel once a wall was seen; the wrap pivots round the real corner (2026-12-08)
- M21bd runtime (log 20261208-133641 04:56:53, VERIFIED-RUNTIME): slow LB walk round the facade's bottom corner
  (n 0.932,0,-0.362 -> 0.362,0,0.932). After the pivot the plane followed 1.68 m inward while the gravity block height
  fell 1.22 -> 0.18 -> 0 and the flag went 2 -> 0 (grounded): the real side face lay ~1.5 m behind the guessed plane.
  M21bd kept WS (the old 0.8 m cap would have cancelled it). But at 2.0 m the next real edge (3.3 m on, a narrow face)
  was still cancelled like B. A second wrap there had h rising 0.57 -> 1.69 with flag 2 = no wall: cancel is right.
- M21bd-r1: with a wall seen, reaching the cap ends the settle (`settle_end reason=cap_wall_seen`) instead of cancelling.
- M21be: the fall request came ~1.5 m past the real corner, so the pivot swung round a point in the air and the hero then
  dropped 1.5 m to the wall (a cause of the jerky wrap). During a pinned hold the MOD now remembers the last position where
  the gravity block flag was 0 (grounded); at the pivot, if that is 0.3-3 m behind along the travel and < 1 s old, the
  pivot point is pulled back by that distance. `pivot_start ... grounded_age_s overshoot back`.
- Runtime (log 20261208-141418, keyboard + right mouse, VERIFIED-RUNTIME):
  - 05:19:08 street-level corner, face (0,0,-1) -> (-1,0,0): `grounded_age_s=0.073 overshoot=0.374 back=0.374`; settle
    h 0.697 flag 2 = wall seen, plane followed 0.827 m (the old 0.8 m cap would have cancelled), WS kept, the hero walked
    17 m on along the new face, `settle_end reason=edge` 3.5 s later at the next edge.
  - 05:18:10 / 05:19:12: corners with no near wall (h 6.8 / 6.7 m, falling as the hero moved in = a wall ~6.8 m behind,
    e.g. a recessed entrance): `wall_seen=0`, cancelled like B as intended.
  - The flag is 0 during a pinned WS walk and the tracker age at the fall request was 0.001-0.09 s.
- Still open: 0.4-0.8 m inward settle after the pivot even with the pull-back; smoothness not eye-checked.

# M21bd - R2: WS kept after an edge wrap when the game sees a wall (Claude Code on the owner PC, 2026-12-08)
- M21bc runtime (log 20261208-133641 04:40:08, VERIFIED-RUNTIME): slow walk with LB held round a vertical edge,
  `pivot_end blend_ms=328 camera_turn_calls=25` (the camera turn ran). Then the game's walk moved the hero ~1 m inward
  (z 146.28 -> 145.32) and 0.8 m up in 0.35 s, `settle_plane_in` reached the 0.8 m cap and `settle_no_wall` cancelled WS
  like B - the owner's "WS is released after a wrap" reproduced. Whether a wall was there is UNKNOWN from the step.
- Change: in the first 1 s after the pivot the settle reads the game gravity block (M21aa: X+0x440 height above ground along
  the face gravity, X+0x45C airborne flag). Grounded flag or height < 1.5 m = wall seen: the plane may follow up to 2.0 m and
  WS stays. No wall seen keeps the 0.8 m cap and the B-like cancel. `settle_plane_in` / `settle_no_wall` log h, flag, wall_seen.
- HYPOTHESIS: the gravity block height is valid right after the wrap (it was verified for face landings, not wraps).
- Checks: mingw syntax, test PASS. Runtime: pending.

# M21bc - R2/R6: the camera turns round the corner at an edge wrap (Claude Code on the owner PC, 2026-12-08)
- Owner log 20261208-112636 02:28:12-18 (VERIFIED-RUNTIME): during the face hold every camera setter call carried the
  preserve flags (`flag_writes` == `calls`), which keep the world view when the reference changes. At the edge wrap the
  reference turned 90 deg but the view did not: the camera kept looking along the old travel = the new face normal
  (`WS_CAMERA_FRAMING` off-centre 79 deg mean / 161 max, view vs travel 117 deg). The vanilla crawl turns its camera round
  the corner with the hero (owner video 11-41-49, 7 s, 0.5 s frames).
- Change: from the wrap start, for 2 s, the setter gets the game's own flags (no preserve), so the view stays relative to
  the reference while the rate-limited camera up (150 deg/s, M6z) turns it. `pivot_start ... camera_turn_ms=2000`,
  `pivot_end ... camera_turn_calls=N`.
- Checks: mingw syntax, test PASS. Runtime: pending (camera eye check needed).

# M21bb - R4: one face zip per air, no late game zip pose (Claude Code on the owner PC, 2026-12-08)
- Owner log 20261208-112636 (VERIFIED-RUNTIME): each "jump in the jump" had two Space presses 160 ms apart; both became
  MOD zips (`refused_zip` press_age 78 and 0 ms, two `WS_FACE_ZIP` 18 m/s), so the jump covered 12.7-13.2 m in ~1 s.
  02:27:56.77 -> 57.55: after the refused request the game asked for its air action 0xB45E2B0 again 860 ms later (> 600 ms,
  allowed) and its zip pose started 0.13 s before our landing (owner: zip animation just before the landing).
- Vanilla reference (log 20261208-130328 04:07:09-11, street, W + Space + Space 0.35 s later): one air action
  0xB45E2B0 -> 0xB45D6B0 (0.76 s) -> fall 0xB44E0B0 -> 0xB44FD00; ~14 m/s during the zip, ~17 m from takeoff to landing
  (positions every 0.55 s, coarse).
- Change: one MOD zip per face air (`WS_FACE_ZIP event=ignored reason=one_per_air`); after a press became the MOD zip,
  every later game air-action request in that air is refused (`refused_late`). Reset at face takeoff and landing.
- Open (R4/R6): the zip pose still does not play at the press (the game's air action stays refused because its world
  motion walked the hero off the face, M21ai); camera follow during the zip.
- Checks: mingw syntax, test PASS.
- Runtime (log 20261208-131914, x~-221 facade, keyboard W-held jump + Space twice 250/410 ms after takeoff): one
  `WS_FACE_ZIP` (18 m/s), the second press `event=ignored reason=one_per_air`, no `refused_late` needed and no game air
  action in that air; landing settle 0.041 s, carry `caught_up` 0.205 s. Jump + zip covered 12.0 m in 0.98 s (vanilla
  jump + zip ~17 m in ~1.6 s). VERIFIED-RUNTIME from the log only.
- R2 finding (owner log 20261208-112636 02:28:16.8 and 02:28:53.8, VERIFIED-RUNTIME): both owner wraps (LB held, running)
  ended in `settle_no_wall ... action=cancel_like_b` 0.3 s after the pivot end = the owner's "WS released after the wrap".
  The game moved the hero 0.04-0.2 m per frame into the guessed side face while in locomotion 0xB4519A0 with the stick
  forward; the true no-wall roof edge (01:50:15) looked the same (0.157 m, 0xB4519A0). HYPOTHESIS: after the pivot the
  camera still looks along the old travel direction = the new face normal, so the stick-forward direction maps into the
  face; the real fix is the camera turning round the corner with the hero (vanilla crawl, owner video 11-41-49).

# M21ba - R3 slide: a face landing that falls is lowered onto the game's ground (Claude Code on the owner PC, 2026-12-08)
- M21az-r3 runtime (log 20261208-124726, x~-217 facade, keyboard): up-face jump carry `caught_up` after 0.557 s (1.48 m
  added, game 4.6 m/s), side jump `caught_up` after 0.607 s (1.57 m, game 4.9 m/s): the run continues at ~5 m/s through
  the landing (VERIFIED-RUNTIME, log only; no video).
- Slide reproduced (same log 03:49:43, D-held down-diagonal jump, VERIFIED-RUNTIME): at our landing the game's ground
  height X+0x440 was 0.40 with airborne flag 2; the game went 0xB44F0A0 -> 0xB459DD0 -> 0xB44E0B0 in one tick and its
  fall moved the hero world-down along the face 1.6 -> 15 m/s (normal distance kept by the plane clamp) until the fall
  detector released it. HYPOTHESIS: the real surface there lies 0.4 m behind our takeoff plane (recess).
- Change: for 1.5 s after a face landing, while the game is in 0xB44E0B0, flag 2 and height 0.02-0.6 m, the MOD moves the
  hero and the plane along -n toward that ground (2 m/s + 9.8 m/s^2, cap 10 m/s, at most 0.6 m per landing) and removes
  the world-down in-plane part of the game's own step. Log `WS_FACE_LAND_SETTLE event=start|end`.
- Checks: mingw syntax, test PASS.
- Runtime (log 20261208-130328, same facade, keyboard, VERIFIED-RUNTIME from the log): down-diagonal jump: settle h 0.321
  -> game grounded flag after 0.096 s (moved in 0.234 m, 0.273 m world-down undone) -> 0xB44FD00 -> run; straight-down
  jump: settle h 0.181 -> grounded after 0.028 s -> 0xB44FD00 with the game's own step ~5 m/s from the first frame (its fall
  speed carried into the landing move). Up jump: carry `caught_up` 0.591 s / 1.50 m. No fall release, no slide in 3/3.
  Not checked: video/eye check of the landing pose, the pad, sprint jumps.

# M21az - R3: the face-jump landing keeps the air speed (Claude Code on the owner PC, 2026-12-08)
- Owner log 20261208-112636 (keyboard, down-face running jumps, VERIFIED-RUNTIME): in the air the in-plane motion is the
  MOD's airVel (~5 m/s down the face); after the landing (game 0xB44E0B0 -> 0xB44FD00 within 10 ms) the game's own step
  restarted at ~1.3 m/s and needed ~0.6 s to reach ~5 m/s (4/4 down-face jumps with the key held) = the landing lag.
- Separate finding (02:28:00, up-face jump with a ledge air action 0xB45E2B0): after the MOD landing the game stayed in its
  fall 0xB44E0B0 for 0.76 s and moved the hero world-down in the plane at 13-19 m/s until the fall detector released it
  (the "slide"). Not changed yet.
- Change: at a non-hop face-jump landing with the stick held, the in-plane air velocity (1-12 m/s) is carried: each frame
  the hero gets the missing distance along it until the game's own step reaches 90 % (`caught_up`); ends on stick release
  / turn > 60 deg, a state other than 0xB44FD00 / 0xB4519A0 (0xB44E0B0 only in the first 0.1 s), the landing hold, a new
  jump or 0.8 s. Log `WS_FACE_LAND_CARRY event=start|end`.
- Checks: mingw syntax, test PASS (M21az asserts).
- r1 (log 20261208-120242, keyboard D-held down-face jump): the landing came while the game was still in 0xB44F0A0, so the
  M21t landing hold started; the game left its air state after 19 ms but the hold stays on for 0.5 s more, and the carry
  ended at once (`reason=land_hold`, 0 frames). The carry now stops only while the hold waits for the game's air end.
- r2 (log 20261208-121816, S-held jump on a street facade): the carry was still checked in the landing frame while the
  hold waited 25 ms for the game's air end and ended (`land_hold`). It now waits (no motion added) while the hold waits,
  then starts; `land_hold` only as the 0.8 s end reason.
- r3 (log 20261208-123208, D-held side jump on the x~-217 facade): the carry ran 63 frames / 4.0 m and ended by timeout
  with `game_speed=0`, while the move samples show the game's own step ramping 0.007 -> 0.066 m per frame (~5 m/s): the
  step was read as p - pLast on the call where the game had not moved yet, so the carry was added on top of the game's
  run (too far). It now uses the walk-frame game step (corrections excluded), adds nothing on calls without it, and its
  target speed fades to 0 over the last 0.25 s.

# R3 check - running face jump landing with the key held (Claude Code on the owner PC, 2026-12-08, no code change)
- Log 20261208-110707, keyboard, build M21ay. 4 face jumps with D or A held (walk ~5 m/s): every landing went
  MOD landing -> game 0xB44FD00 (landing move) within 10-23 ms -> 0xB4519A0 after 0.86 s; the hero kept moving
  ~4-4.7 m/s during the landing move, no position jump at the landing (set_pos == game_pos, plane_d <= 0.08).
- Vanilla reference in the same log (street, W/S held, 3 running jumps): 0xB44F0A0 -> 0xB44FD00 for 0.87 s while moving
  ~5 m/s -> 0xB4519A0. The face landing timing equals vanilla (VERIFIED-RUNTIME).
- Not reproduced: the owner's intermittent "landing lag + slide". Untested: sprint (Shift) running jumps on the face,
  the pad, jumps across the face (side/diagonal) on a large face (the spawn glass face is only ~17 m tall / 6 m wide;
  the top edge walk-off ended one run).
# M21ay runtime (Claude Code on the owner PC, 2026-12-08)
- Log 20261208-110333 (right mouse held; W onto the side face, then S up it without stopping): `settle_end reason=edge`
  at the real top edge, then the chained `ledge_request` n=0,1,0 -> `world_up_end` (no B-like cancel). Above that top
  edge there was no roof, so the hero fell 19 m to the roof below and stood up (vanilla fall). VERIFIED-RUNTIME: chain
  works; what lies beyond a top edge is not checked (no raycast).
# M21ay - R2: no-wall check only right after the wrap (Claude Code on the owner PC, 2026-12-08)
- M21ax runtime (log 20261208-104743): ground wrap at the roof edge with no wall below -> `settle_no_wall` 0.3 s after the
  pivot end -> cancel like B -> the hero fell and stood on the street (VERIFIED-RUNTIME, as intended). Face -> side wrap
  again fine (`settle_end reason=idle`).
- Chain test (log 20261208-105107, right mouse held, W then S without stopping): wrap onto the side face, then walking up
  it to its real top edge 4.3 s later the hero moved 0.15 m inward over the edge; `settle_no_wall` fired and its B-like
  cancel beat the chained `ledge_request` (n=0,1,0, world up): the hero fell to the street.
- Change: follow and no-wall only in the first 1.0 s after the pivot end; later an inward step > 0.15 m ends the refusal
  (`settle_end reason=edge`) so the fall request reaches the edge wrap. Checks: mingw syntax, test PASS. Runtime: pending.
# M21ax - R2: ground wrap with no wall below is cancelled like B (Claude Code on the owner PC, 2026-12-08)
- M21aw runtime (log 20261208-103400, same roof edge at x~-186): the plane followed the game inward 2.3 m within 0.6 s;
  the game kept moving the hero inward at ~0.85 m per frame (no wall to land on below that edge: setback or no collision,
  VERIFIED-RUNTIME that no collision stopped it within 1.8 m); the MOD's fall detector (`world_down_window_acceleration`)
  released the hold and the hero hung in the game's fall state 0xB44E0B0 on the facade with the camera inside a wall.
- Conclusion: following the game inward is only valid within the guess error. Change: follow capped at 0.8 m; if the
  game still moves the hero > 0.15 m inward in a frame after that, `settle_no_wall` cancels the wrap like B (gravity
  back to world up over 1 s, the game falls with its own collision). Checks: mingw syntax, test_face_wr_start.py PASS.
  Runtime: pending (expected at this edge: wrap starts, then a normal vanilla fall).
# M21aw - R2: inward plane cap 2.5 m (Claude Code on the owner PC, 2026-12-08)
- M21av runtime (log 20261208-102121): face -> side wrap again fine (`settle_plane_in` 0.23 m, idle). Ground wrap: the
  plane moved in 1.0 m within 0.3 s (cap) and the game then snapped the hero another 0.85-0.9 m inward every frame (stable
  game_pos x=-184.72: the real wall under the roof overhang, 1.65 m inside the guessed plane); still no face idle and a
  slow slide.
- Change: the cap is 2.5 m per wrap. Checks: mingw syntax, test_face_wr_start.py PASS. Runtime: pending.
# M21av - R2: plane follows the game inward after a wrap (Claude Code on the owner PC, 2026-12-08)
- M21au runtime (logs 20261208-100420 / -100754):
  - face -> side wrap: `settle_end reason=idle refusals=513` when the hero stopped; walking 4 s more on the side face
    (no LB) had no fall; at the real top edge of the side face the walk-off kept the face gravity in the air and the hero
    landed on the building opposite (by design). Face -> face wrap: VERIFIED-RUNTIME OK (2 runs).
  - ground wrap: `ground_request`, pivot 329 ms, hold on the wall below; but the hero then slid slowly with x jumping
    between -185.9 and -186.7 and never reached face idle (fall refused to the 20 s cap). Force samples: the guessed plane
    lay ~0.7 m outside the real wall; every frame the game moved the hero 0.1-0.6 m inward (its own fall toward the face
    gravity, speed growing) and the clamp put it back on the plane.
- Change: while the post-wrap refusal runs, a pinned hero moved inward by the game takes the plane with it (at most
  1.0 m per wrap, `settle_plane_in`). Checks: mingw syntax, test_face_wr_start.py PASS. Runtime: pending.
# M21au - R2: post-wrap fall refusal lasts until the face idle (Claude Code on the owner PC, 2026-12-08)
- M21at runtime (log 20261208-094930):
  - face -> side wrap (right mouse + W on the glass face): one wrap, `pivot_end` 328 ms, then 2.8 s of walking on the
    side face with the game's fall request refused (`settle_hold_refused` n=511) and NO fall / landing state; the hero
    went to face idle and stood at x=-184.46. Walking on the side face 50 s later (no LB) did not fall either. The
    face -> face hiccup is fixed (VERIFIED-RUNTIME, 1 try). The requests stopped near the face idle (OBSERVED-CORRELATION).
  - ground wrap M21aq (dodge to the roof, then right mouse + W off a roof edge): `ground_request` (walk age 0.09 s,
    n=-0.994,0,-0.107), pivot 328 ms, hold on the wall below; the hero walked 6.5 m down the wall (VERIFIED-RUNTIME:
    the ground wrap works). But the game asked for its fall the whole 3 s; at the window end it fell and then hung in
    its fall pose on the wall (no landing state).
- Change: the refusal lasts until the game reaches face idle 0xB4595E0 (`settle_end reason=idle`), the hold ends, or
  20 s. Checks: mingw syntax, test_face_wr_start.py PASS. Runtime: pending.
# M21at - R2: fall request refused while pinned after a pivot wrap (Claude Code on the owner PC, 2026-12-08)
- M21as runtime (log 20261208-093159, right mouse + W on the glass face): one wrap onto the side face, `pivot_end`
  edits=71 blend 328 ms, hold plane at the pivot end point, no `REAPPROACH` any more (M21as fixed that cause). But from
  0.5 s after the pivot end the game itself kept requesting its fall 0xB44E0B0 while the hero walked pinned on the side
  face (`settle_refused` 18.38-18.60); when the 1.2 s guard ran out it played a 46 ms fall and a 0.87 s landing move
  0xB44FD00. The same fall came 0.77 s after the pivot end in log -091949. HYPOTHESIS: the game's ground contact still
  belongs to the old face until it lands once.
- Change: for 3 s after a pivot end the fall request is refused while the face hold is pinned (not air, not walk-off,
  no stop hop), with or without LB (`WS_FACE_EDGE_WRAP event=settle_hold_refused n=.. left_ms=..`, first and every
  30th). Checks: mingw syntax, test_face_wr_start.py PASS. Runtime: pending (does the game stop asking within 3 s?).
# M21as - R2: hold plane at the pivot end point (Claude Code on the owner PC, 2026-12-08)
- M21ar runtime (log 20261208-091949, right mouse + W on the glass face): one wrap onto the side face (no second wrap to
  the back), the hero walked ~10 m on the side face and stood still at x=-184.46 (the real face); the camera showed the
  side face as ground. But 0.4 s after the wrap the face force's re-approach rule (> 0.3 m off the followed plane for
  0.2 s, d=0.363) unpinned the walking hero; the game requested its fall for ~0.25 s (40 `settle_refused`), then a 47 ms
  fall and a 0.86 s landing move: a visible hiccup.
- Change: after a pivot wrap the hold plane is the hero's end point of the pivot (face + 0.4 along the normal), so the
  rest distance is ~0; the same for the ground wrap. Checks: mingw syntax, test_face_wr_start.py PASS. Runtime: pending.
# M21ar - R2: wrap plane offset and settle guard (Claude Code on the owner PC, 2026-12-08)
- M21ap runtime (log 20261208-090715, right mouse + W on the glass face): `pivot_start` at the side edge, the game stayed in
  its walk state through the turn (no fall pose), and the hold started at plane_d 0.25 (before M21ap: 0.86-1.44, float
  fixed). But 0.5 s later the game requested its fall on the side face; it became a second wrap round to the back
  (n=0,0,-1) and the hero ended inside the corner with the camera against the body. The side face is long (10 m walked
  in the M21an run), so that edge was false: the guessed plane lay 0.31 m inside the real face (0.28 m in log -025027)
  and the pivot standoff was the clamped 0.25.
- Change: the pivot plane is moved 0.3 m out along the new normal and the pivot ends at the 0.4 standoff; for 1.2 s after
  a wrap request a fall request is refused (`WS_FACE_EDGE_WRAP event=settle_refused`). Checks: mingw syntax,
  test_face_wr_start.py PASS. Runtime: pending.
# M21aq - R2 step 2: LB wrap from the vanilla ground; M21ao runtime confirmed (Claude Code on the owner PC, 2026-12-08)
- M21ao runtime (log 20261208-085339, keyboard): standing on the glass face, Left Alt (the game's dodge) -> class state
  0xB451430 -> `WS_DODGE_CANCEL event=b_tap` in the same ms -> `cancel_by_B` -> `cancel_done` 1.1 s later; the hero fell,
  landed (JumpLandIdle) and stood upright on the street with the normal camera. R1 fixed (VERIFIED-RUNTIME, 1 try).
  0xB451430 = the dodge state (VERIFIED-RUNTIME by key; class name HeroStateRoll still HYPOTHESIS).
- Change M21aq: on the vanilla ground (no hold) with LB / right mouse held, the game's ledge take-off or fall request at a
  roof edge starts an entry onto the wall below: normal = last horizontal walk direction (< 0.5 s old), plane through the
  feet at the edge, pivot from world up with standoff 0 -> 0.4 (`WS_FACE_EDGE_WRAP event=ground_request|ground_skipped`).
  The pivot standoff now blends (so0 -> so). INI `WALLSPRINT_WS_WRAP_GROUND` (code default 0, shipped 1).
  Checks: mingw syntax, test_face_wr_start.py PASS. Runtime: pending (M21ap face -> face pivot also pending).
# M21ap - R2 step 1: the LB wrap pivots the hero round the edge (Claude Code on the owner PC, 2026-12-08)
- Owner log 20261208-072039: (a) during the 0.25 s gravity turn of a wrap nothing controlled the position; the game walked
  the hero on past the edge and the new hold started 0.86-1.44 m off the new face (`hold_no_hop plane_d`), the float the
  owner saw. (b) "Wrap to the back of the wall" with the right mouse held: on a ~4 m wide pillar the hero kept walking and
  each next edge wrapped again (+Z -> +X -> -Z -> +X -> -Z, 0.85 s apart). With the owner's new spec (auto wrap at every
  edge while LB is held) this chaining is expected; the float on each wrap made it look wrong.
- Change: for a wrap between two vertical faces the new plane goes through the edge at foot level (K = edge position -
  standoff * old normal) and, until the new hold starts, each hero SetPosition keeps only the game's motion along the edge
  line and puts the hero at the old standoff above K along the blended up (`WS_FACE_EDGE_WRAP event=pivot_start|pivot_end`).
  Wraps onto a roof (world up) are unchanged. INI `WALLSPRINT_WS_WRAP_PIVOT` (code default 0, shipped 1), F8 stops it.
- Checks: mingw syntax, test_face_wr_start.py PASS. Runtime: pending. Still open in R2: the wrap from the vanilla ground
  (roof edge -> wall) and the camera on the new face.
# M21ao - R1: the game's dodge cancels the face (Claude Code on the owner PC, 2026-12-08)
- Owner log 20261208-072039 (keyboard play, WGI pad reads only, 0 pad presses): no `WS_B_CANCEL` at all; while pinned
  (hold=1) the hero class machine entered 0xB451430 (1.0-1.4 s each) and 0xB458550 repeatedly with the stick neutral.
  Static: 0xB451430's descriptor function 0x12FD330 sits among the `HeroStateRoll` methods (HYPOTHESIS: roll = dodge);
  0xB458550 (0x135AFF0) among `HeroStateAlertedIdle`/AimMode methods. The MOD cancel only read pad B, so a keyboard dodge
  could never cancel the face (R1).
- Change: during a face hold the class-state edge into 0xB451430 counts as a short B tap (`WS_DODGE_CANCEL event=b_tap`).
  INI `WALLSPRINT_WS_DODGE_CANCEL` (code default 0, shipped 1), F8 stops it. Checks: mingw syntax, test_face_wr_start.py
  PASS. Runtime: pending (dodge key on the face -> gravity and body return to world up).
# Roadmap update and knowledge sync (Claude Code, 2026-12-08, docs only, no code change)
- `docs/FEATURE_ROADMAP.md`: phase table brought to 2026-12-08; owner-reported issues R1-R6 recorded (dodge stuck on the
  wall, edge wrap float/repeat/new-face behaviour, running jump landing lag/slide, zip distance by direction, charge jump
  height, camera follow) with proposed order. Not implemented; no log of those runs inspected yet.
- `analysis/ENGINE_INTERNALS_REFERENCE.md`: hero state machine / jump landing / input findings M20-M21an.
- Wisdoms: same findings on branch `claude/ws-m20-m21an-findings`, PR deluxxxe-dev/MSM2-Wisdoms#1 (merge pending).
# M21an no-LB and air-reversal checks (Claude Code on the owner PC, 2026-12-08, no code change)
- Runtime (log 20261208-025440): W off the side edge without the right mouse: `skipped reason=lb_not_held`, the hero
  fell along the face gravity (z 116 -> 96.5 -> 28.2, lower faces) as before (spec kept).
- Two keyboard jumps (D + Space, then A in the air): JumpLandIdle lasted 12-13 ms and walking resumed; the earlier
  0.5 s stall after an air reversal did not reproduce (0/2).
# M21an side-edge check (Claude Code on the owner PC, 2026-12-08, no code change)
- Runtime (log 20261208-025027, right mouse + W to the side edge of the glass face): the game's fall request at the
  edge started `ledge_request p=-183.81,43.38,116.27 n=-1,0,0` at once (M21am source); 328 ms blend, then the hero
  walked ~10 m on the side face (y 43 -> 33.4, z 115 -> 106.8) and stood still at x=-184.46 for 10 s without drift.
- The hero rested 0.65 m from the guessed plane (normal standoff 0.35-0.40), so the real side face is probably ~0.3 m
  outside the guess (HYPOTHESIS: the game's collision stopped him first). The game sent no WR context on the side face
  (no real normal/point to correct the guess). Screenshot: hero crouched (face idle) on a gravel-like surface.
# M21an result - LB wrap onto a roof ends WS (Claude Code on the owner PC, 2026-12-08)
- Runtime (log 20261208-023139, right mouse + D up the face): M21am worked: at the top edge the game's fall request
  started `ledge_request ... n=0,1,0` at once (no 1.4 s stall) and the hero was rotated upright onto the roof (0.33 s).
  But the WS hold stayed on the roof: a second wrap request 1.3 s later and, standing still, the game flickered fall
  0xB44E0B0 <-> JumpLandIdle 0xB459DD0 every ~0.2 s for 5+ s.
- Change: a wrap whose target is world up ends the hold after the up blend (`WS_FACE_EDGE_WRAP event=world_up_end`,
  restore reason `wrap_world_up`); the game's own ground movement takes over. Checks: mingw syntax,
  test_face_wr_start.py PASS.
- Runtime (log 20261208-024559, right mouse + D up the face): `ledge_request` at the top edge (y 53.8), upright blend
  328 ms, `world_up_end` and restore `wrap_world_up`; the hero walked onto the roof (y 53.25) and then stood still 3 s
  with no state flicker; W afterwards walked normally (vanilla). Top-edge wrap: confirmed.
# M21am result - LB wrap at the edge where the game starts its fall (Claude Code on the owner PC, 2026-12-08)
- Runtime (log 20261208-021527): right mouse is seen (`WS_KEYBOARD_LB down=1`). Walking off the top edge with it held
  stalled ~1.4 s (fall/landing flicker) and ended in `skipped downward`: at release the wrap direction came from the
  carry (already pointing down the face) and the game's edge request was the fall 0xB44E0B0, which the wrap did not take.
- Change: the LB wrap uses the last walk direction/speed on the face (<1.5 s old) and also takes the game's fall request
  0xB44E0B0 at the edge. Without LB nothing changes. Checks: mingw syntax, test_face_wr_start.py PASS. Runtime: pending.
# M21al result - LB edge wrap reachable with keyboard/mouse (Claude Code on the owner PC, 2026-12-08)
- Runtime (log 20261208-020214): M21ak confirmed (a game jump right after a sprint landing became a face jump, no slide).
- Change: right mouse button (= the game's ability modifier, the pad LB action) counts as LB; `WALLSPRINT_WS_EDGE_WRAP=1`.
  Without LB/right mouse nothing changes. Checks: mingw syntax, test_face_wr_start.py PASS. Runtime: pending.
# M21ak result - jump entry right after a face landing (Claude Code on the owner PC, 2026-12-08)
- Runtime (log 20261208-014653): M21ai-r2 zip (1.04 s air, 6.06 m along the facing, stays on the face) and M21aj (down
  landing keeps walking at ~3.7 m/s) confirmed with the keyboard; Shift sprint runs ~10 m/s and jumps at that speed.
  A game jump 14 ms after a sprint landing at the top edge was not taken (landing hold) and slid the hero 7.4 m.
- Change: the jump edge no longer waits for the landing hold; the takeoff ends it. Checks: mingw syntax,
  test_face_wr_start.py PASS. Runtime: pending.
# M21aj result - keyboard landing move down the face (Claude Code on the owner PC, 2026-12-08)
- Runtime (log 20261208-013121): after a keyboard running jump down the face the hero stood 0.85 s in the landing move with
  A held (fall guard undid the down steps; the pad stick was 0). gfMoveMag() now also counts the MOD-side stick
  (W/A/S/D). Checks: mingw syntax, test_face_wr_start.py PASS. Runtime: pending.
# M21ai result - web zip on the face (Claude Code on the owner PC, 2026-12-08)
- Runtime (log 20261208-011237): a second jump press in the face-jump air made the game enter 0xB45E2B0, which then moved
  the hero 5-12 m in the world frame and off the face; the keyboard press never reached the MOD zip and the pad zip had
  no direction with a neutral stick.
- Change (camera_ref.cpp): during the face air / face fall a recent jump press refuses 0xB45E2B0 and becomes the MOD zip
  (keyboard Space included); a neutral-stick zip goes where the hero faces. Checks: mingw syntax, test_face_wr_start.py
  PASS.
- Runtime (log 20261208-013121): keyboard air Space refused + MOD zip `source=facing`, hero stayed on the face, but the
  arc landed 80 ms later (1.4 m zip). M21ah-r2 running jump and keyboard air steering confirmed.
- r2: the face-air zip also lifts 0.8 m along the normal. Checks: mingw syntax, test_face_wr_start.py PASS. Runtime: pending.
# M21ah result - keyboard movement on the face (Claude Code on the owner PC, 2026-12-07)
- Runtime (log 20261207-234112): with the keyboard the hero could not walk down the face (A: 0.17 m in 1.5 s; other keys
  4.5-5 m/s) and a running jump took off without its run speed. The face logic only read the pad stick.
- Change: gfMoveMag() (game locomotion state 0xB4519A0 counts as stick held) for the fall guard / down-walk / walk-off
  cache, plus W/A/S/D as the MOD-side stick when the pad stick is neutral (INI WALLSPRINT_WS_KEYBOARD_STICK=1).
- Runtime (log 20261208-000246): A walks down the face at ~4.5 m/s (fixed). A keyboard running jump down the face took
  off up the face: the game's first jump step was the newest walk sample.
- r2: a keyboard takeoff restores the walk model to the tick before the jump entry. Checks: mingw syntax,
  test_face_wr_start.py PASS. Runtime: pending.
# M21ag result - keyboard face jump slide and pad arc landing lag (Claude Code on the owner PC, 2026-12-07)
- Runtime (log 20261207-225543): keyboard jumps on the face bypassed the MOD face jump (pad A only) and the game's own
  jump slid the hero 1.95 m along the face with no input; pad A jumps (MOD arc) still landed 294 ms late because the arc
  landing did not set the r8 hand-off time. JumpLandIdle length (~1.9 s) is the same on roofs.
- Change (camera_ref.cpp): the game's own jump start on the face (class state -> 0xB44F0A0) also starts the MOD face
  jump (`WS_FACE_JUMP_START`); the arc landing sets the hand-off time. Checks: mingw syntax, test_face_wr_start.py PASS.
- Runtime (log 20261207-231325, 3 keyboard jumps): MOD arc used, game lands in the same ms as the arc landing; but world y
  still rose 0.145-0.152 m per jump (the game's first jump step before the state edge was seen).
- r2: a keyboard takeoff starts the arc from the last face-standing position written before the game's jump entry.
  Checks: mingw syntax, test_face_wr_start.py PASS.
- r2 runtime (log 20261207-232745): 3 keyboard + 2 pad standing jumps, world position unchanged (slide fixed); game
  landing 0-20 ms after the arc landing in all 5. A running pad jump with the stick held walked on 114 ms after the
  landing (the M21v ~1.9 s stall did not reproduce). Real controller / owner visual check not done.
# M21af-r8 result - face landing hand-off (Claude Code on the owner PC, 2026-12-07)
- r7 runtime (log 20261207-224131): on the face the mover reports support from 15 ms (M+0x6DC > 0) but the jump's landing
  predicate (slot 26) stays false until 1.09-1.23 s; the MOD's own face landing comes 0.58-0.74 s after take-off, so the
  game lands 0.46-0.66 s late.
- r8 change: slot-26 hook returns true instead of false only during the face hold, in HeroStateJump, after the MOD's face
  landing of this air; the game's own landing method then runs. No memory write, F8 stops it, `WS_LAND_HANDOFF` logs.
  Checks: mingw syntax, test_face_wr_start.py PASS.
- r8 runtime (log 20261207-225543, Claude keyboard test): 4 standing face jumps, air 594/750/531/578 ms (before 1.09-1.23 s);
  hand-off 0-16 ms after the MOD contact, JumpLandIdle in the same frame. Landing lag on the face: fixed in this test.
  Remaining: after a running (B) jump the hero may not walk on with the stick held (M21v); checked next.

# M21af-r7 result - the face delay is in the jump's landing predicate (Claude Code on the owner PC, 2026-12-07)
- r6 runtime (log 20261207-222734): slot 28 runs once per jump at the landing, called from the jump update after slot 26
  returns true; roof 718 ms, face 938-1234 ms. Static: slot 26 (0x12EC130) compares the jump's vertical-speed sign with the
  mover M+0x604 sign and returns M+0x6DC >= 0 on the accepted paths.
- r7: log-only hook on slot 26 (`WS_LAND_PRED`, inputs + result, exact-build guarded, original always called, <= 1500).
  Checks: mingw syntax, test_face_wr_start.py PASS. Runtime pending.

# M21af-r6 result - log-only hook on the jump state's landing method (Claude Code on the owner PC, 2026-12-07)
- `jlInstall`/`jlDetour` in camera_ref.cpp hook `HeroStateJumpLocal` slot 28 (RVA 0x12EC470, pdata begin + SHA-256 of the
  first 64 bytes 934c8324...). The original always runs; the hook only logs `WS_JUMP_LAND_CALL` (caller RVA, hero state
  before/after, hold, state+0x278, TM+0x7C0), first 6 calls per air plus state changes, <= 600 lines; `WS_JUMP_LAND_HOOK`
  reports the install. Checks: mingw syntax, test_face_wr_start.py PASS. Runtime: pending (roof vs face jumps).

# M21af-r5 result - all TM landing routes rejected; jump state slot 28 found (Claude Code on the owner PC, 2026-12-07)
- r4 runtime (log 20261207-221315): the slot-148 target record (G = [[TM+0x658]+0x258]) stayed invalid in roof jumps that
  landed in 734 ms, like FRT and TM+0x7D4 before. None of the TM landing routes ends an ordinary jump.
- Static: `HeroStateJumpLocal` slot 28 (0x12EC470) references `HeroStateJumpLandIdle` and gates on a query result,
  TM+0x7C0, state+0x278 and the mover vector X+0x2BC (world-down during the face hold, M21ae). Its caller is UNKNOWN.
- No code change in this step (docs only). Proposed next: log-only hook on 0x12EC470, street vs face.

# M21af-r4 result - TM+0x7D4 rejected; next candidate is TM slot 148's target (Claude Code on the owner PC, 2026-12-07)
- r3 runtime (log 20261207-215936): standing roof jumps landed in 718/750 ms with TM+0x7D4 = 0, FRT invalid and the mover
  fields unchanged, the same values as face jumps (1047-1282 ms). TM+0x7D4 is not what holds the face jump.
- Static: TM slot 148 (+0x4A0, called by the jump update) uses another target G = [[TM+0x658]+0x258], record G+0x14458
  valid when G+0x1446D != 0. r4 logs that record every air tick (read-only). Checks: mingw syntax, test_face_wr_start.py PASS.

# M21af-r3 result - FRT landing record is not what ends jumps; jump state re-taken per tick (Claude Code on the owner PC, 2026-12-07)
- r2 runtime (log 20261207-213651, Claude's keyboard test): TM/FRT found (`frt_via_tm_match=1`). Ground-side jumps ended in
  661-840 ms with FRT `valid=0` throughout; face jumps lasted 518-1310 ms (3 of 5 ~1.3 s) and ended in JumpLandIdle with
  FRT `valid=0`, n=0 and TM+0x7D4 = 0 for the whole air (ground: 0 -> 1.0). The "missing FRT landing record" hypothesis is
  rejected; details in analysis/M21AF_JUMP_LANDING_STATIC_20261207.md.
- r3 change (read-only): jump state re-taken every air tick (hero+0x80 -> +0x378, vtable-checked); the per-tick line adds
  the mover `[[js+0x128]+0xF8]` +0x448/+0x461. Checks: mingw syntax check, test_face_wr_start.py PASS.
- Next: a ground (street/roof, not perch) jump vs face jumps with r3; plus static look at the jump update's +0x4A0/+0x2B0
  transitions and the writer of TM+0x7D4.

# M21af-r2 result - landing-target scan also takes TM from the jump state (Claude Code on the owner PC, 2026-12-07)
- Runtime r1 (Claude's own keyboard test, log 20261207-212239): the scan found the jump state but no TM/FRT, so the
  per-tick landing log stayed empty. One face jump lasted 847 ms (jump -> land idle).
- Change: `afScan` reads `[js+0x110]` and accepts it as TM only if its vtable is `HeroTransitionManager`; FRT lookup unchanged.
  Read-only, no new writes. Checks: mingw syntax check, `test_face_wr_start.py` PASS.
- Testing note: the game ignores very short synthetic key taps; hold keys >= 0.2 s. Keyboard (WASD/Space/Shift) is enough
  for WS tests; the shared-memory test pad is kept but is not needed.
- Next: rerun face jumps and read `WS_LAND_TARGET` against the decision table in analysis/M21AF_JUMP_LANDING_STATIC_20261207.md.

# Test pad result - scripted pad input for automated in-game tests (Claude Code on the owner PC, 2026-12-07)

STATUS: test tooling only. VERIFIED-RUNTIME on the owner PC: the Windows InputInjector gamepad (`XBOX Synthetic Gamepad
Bus`, device `SWD\XBOXGIPSYNTHETIC`) is created, but Windows.Gaming.Input lists 0 gamepads, in our own process and in
the game (`WS_WGI_HOOK waiting gamepads=0`), so the game never sees it. With the real Xbox pad connected, the game read
only that pad (0 A presses counted during injection). New route: `camera_ref.cpp testPadApply` replaces the WGI reading of
the real pad with the state in the shared memory `Local\MSM2WS_TestPad` (magic `TSPD`, active=1), before any MOD logic.
No mapping = no change; read-only view; F8 stops it. `source/tools/windows/virtual-pad.ps1` now defaults to this
`-Backend Shm` and has `-Serve <dir>` (plays `next.seq` when it appears). Checked: mingw -fsyntax-only -Werror PASS,
test_face_wr_start.py PASS, shared-memory write/read between two processes PASS. In-game effect: UNKNOWN until the next run.
Also found: a second Overstrike started with WorkingDirectory=`Overstrike\` uses the stale `Overstrike\Mods Library`
(old WS c38); only the instance with WorkingDirectory=`<game>` installs the current WS.

# M21af result - jump landing target diagnostic (Claude Code on the owner PC, 2026-12-07)

STATUS: read-only diagnostic added on top of M21ae (6d59b19, whose owner run is still pending). Static analysis of the
local `Spider-Man2.exe` (dumpbin) found that the jump state (0xB44F0A0 = `HeroStateJump`) ends through the
HeroTransitionManager landing check, which needs a valid `HeroFreeRunTargeting` landing record (+0x5B71); 0xB44E0B0 is
`HeroStateFall`. Details and decision table: `analysis/M21AF_JUMP_LANDING_STATIC_20261207.md`.
Files: `source/src/NativeHooks/camera_ref.cpp` (afScan thread + `WS_LAND_TARGET` per-tick log + `event=record` dump, no
game write), `source/tools/test_face_wr_start.py`, analysis files. Commits 0acc4c5, de1603c, 14fcd3f, 727333f.
Checks on the owner PC: Update-WS full WSL build/test/package PASS (1025 PASS, 0 FAIL, only the known private-replay
SKIP/UNAVAILABLE), deployed `MSM2-WS-v0.1c48.script` 2026-12-07 16:15 from 727333f, shared Overstrike opened.
Not done: Install mods / Run modded game / in-game test (owner steps). Real-game behaviour UNKNOWN.
Wisdoms: not edited (no cross-repo scope); the state names and the landing-check facts are pending for Wisdoms.
Owner test: Update-WS -> Install mods -> Run modded game; 3 street jumps, then 3 face A jumps (standing) and 3 face B
jumps (running up) on a flat facade; return the newest `logs\MSM2-WS-v0.1c48-<timestamp>.log`.

# M20b result — down sprint jitter, WR-start caller capture (Claude Code, 2026-11-26)

STATUS: implemented and pushed. `analysis/M20_OWNER_RESULT_20261126.md`. build + test.sh (84) + package PASS;
smoke/hooks UNAVAILABLE in this container. Owner test: up/down/side sprints on the face (video for up), return the log
(it now contains WS_WR_CALLER_DUMP/BYTES from game start).

# M20 result — sprint toward the ground is not a fall (implemented by Claude Code, 2026-11-26)

STATUS: implemented and pushed on `codex/v01c20-edi-value-provenance`. Details, checks and limits:
`analysis/M20_LOCOMOTION_DOWN_20261126.md`. build + test.sh (84 PASS) + package PASS; smoke_windows and
test_hooks_windows UNAVAILABLE in this container (wine aborts even for a hello-world exe). Real-game acceptance UNKNOWN.
Owner test: get the hero standing on a face; RT sprint toward the ground 3 s, release, wait 2 s; the same toward the roof
and sideways; walk off the side edge of the face, fall 2 s, B; one short video per direction; return the newest log.

# M19 result — face WR start observation; conditional refusal not evidenced (2026-11-13 JST)

STATUS: step1 implemented/pushed on `codex/v01c20-edi-value-provenance` as
`b6d1138cdad2d0c3060a70c1da0bd04de64331c8`. Baseline8b46e87. Step2 has no
evidenced refusal/skip contract; CODEX_NEXT explicitly says to stop after step1
in that case. Step2 and step3 are NOT implemented. No claim that WR starts are
suppressed or that sprint/stop is fixed. Actual call site remains UNKNOWN until
the next owner log; WS_FACE_WR_START records hook and caller_rva without guessing.

Read WS_GROUND_SPRINT_RESULT and DIRECTION in full, current task and unchanged
repository/CLAUDE rules. No raw attachments/game execution/owner-PC deployment.
Both seamless motion and retained changed gravity remain mandatory. No main
merge, force push or cross-repo edit. Existing M18b stop behavior is untouched.

## Changed
Native Init/Entry queue capture tags the latest admitted native face frame in
reserved slot payload, preserving Slot size/offsets and original tail jumps.
No native diagnostic callback, new game hook or typed signature. Worker dispatch
runs after existing complete-hook/epoch/snapshot checks and before duplicate
lifecycle filtering. It reports<=40 WS_FACE_WR_START with held model time,
planar native game-step speed, movement direction projected up/side, raw stick,
RT (-1 unavailable), init|entry, caller_rva/validity, owner and Hero Transform,
generation, native thread, sample age. Pre-WR eligibility travels with the queue
event, so a subsequent WR/WS transition cannot relabel it using worker-current
state.64 coherent atomic records; <=100ms freshness (+5ms coarse-clock tolerance),
missing/overwritten/invalid evidence refuses. Game-step speed is displacement/time,
not a read of a typed engine velocity. Owner/Hero association stays unproven.
Exact-build/pdata/SHA/INI/default-OFF/F8, hold/pinned/not-air/not-stop gate retained.
No jump, zip, fall, camera, mapping, stop-hop or ground-sprint movement edits.

Files: camera_ref.cpp; existing hook_capture.hpp/.cpp, hook_thunks.S,
wallrun_hooks.cpp; owned hook_abi_smoke.cpp, test_face_wr_start.py and test.sh.
Source tree `0db97ccd30a438acccb53bcb291d93a04e3c42a6`.
Analysis: `analysis/M19_FACE_WR_START_20261113.md`; exact commands/artifact hashes:
`analysis/M19_CLOUD_VALIDATION_20261113.json`.

## Missing evidence / stopping boundary
Init/Entry thunks ALWAYS tail-jump to the authenticated trampoline. The existing
BEFORE_ENABLE log explicitly says no_typed_game_signature1. Update's guarded
wrapper fallback also continues native execution; recording/writer refusal is
not native WR-start refusal. No evidenced early-exit branch, return value/width,
caller rejection semantics or initialization/cleanup obligations was found in
repository ABI/refusal references. Return0/RET or suppressing observation would
invent behavior and cannot establish safe WR suppression. FACE_NO_WR INI and
WS_FACE_WR_REFUSED are intentionally absent rather than claiming a working veto.
Next evidence: actual hook/caller_rva, then exact authenticated caller/callee
refusal contract. The read-only diagnostic does not grant that permission.
This follows CODEX_NEXT's explicit conditional stop; no user approval is needed
to finish the authorized read-only implementation/verification/publication.
Wisdoms WALLSPRINT_INTERNALS3817f5e consulted; no new runtime engine fact produced
in cloud, no shared edit claimed. Runtime WR refusal remains unimplemented.

NEED: installed `MSM2-WS/Update-WS.cmd` -> Overstrike Install mods -> Run modded
game. Stand on a face: WS, stop, A jump if crawling. Hold RT+stick UP the face3s,
release BOTH, wait2s; repeat DOWN and SIDEWAYS. One short video and newest
`logs\MSM2-WS-v0.1c48-<timestamp>.log`. This run collects WR-start call sites;
WR may still start. Do not interpret it as acceptance of a suppression fix.

## Cloud verification on final source tree

`build_windows.sh` PASS; `test.sh` **71 PASS**; `smoke_windows.sh` **7 PASS**;
`test_hooks_windows.sh` **907 PASS**,5 historical private-data SKIP and17
UNAVAILABLE (no owner runtime fixtures); `package.py` **2 PASS**. Final-source
hook attempts: 1. Exact per-attempt exits/log hashes/assertions are in the validation
JSON. No manual skips, fixture deadline extension or assertion relaxation.

Package: `source/output/MSM2-WS-v0.1c48/MSM2-WS-v0.1c48.script.disabled`.
CRC PASS; exactly info.json/WallSprint.ini/WallSprint.dll; packaged DLL equals
the new build and FACE_CAMERA_MAP/AIR_FACING/WALKOFF all1. DLL SHA256
`eac064c4c2b503dd1646c0485ee7bc1a1220d16fec23f65d409833b4c1da1643`;
package SHA256 `b4255cd70587e6248811c7bece8ce9d5e44dca74154efb830a1ab4b847a15d2b`.
Artifact/log hashes identify cloud outputs; they do not replace real-game proof.

---

# M18b result — real stop end, working trace and face-only rotation (2026-11-13 JST)

STATUS: three ordered steps committed/pushed to
`codex/v01c20-edi-value-provenance`. Baseline6c771b7. Read M18 derived owner result
in full and M17 section1. No raw log/video attached to this cloud turn; no claim
of independently inspecting the raw attachments, game execution or owner-PC
deployment. Both seamless motion and retained changed gravity remain mandatory.
New owner acceptance remains UNKNOWN. No main merge, force push or cross-repo edit.

| Step | Commit | Change |
|---|---|---|
| 1 | 1f7a025 | Pending stop must remain WS-inactive0.15s; callback identity detects resumes even between polls. Save end-state velocity/forward before delay. Resumed WS cancels stop rows/force without blend. Confirmed stop bypasses WR-freshness pause so WR callbacks cannot stretch its arc. |
| 2 | ee5e032 | Trace budget resets per hold, first3 stops, every native frame,100 lines/stop for1.5s. Pre-write game rows vs corrected rows and written flag; missing sample reason once/stop. |
| 3 | b172203 | Face normal remains up. Native game up>10deg delays forward-only blend in0.1s increments: hold<=.8s plus.2s blend, total<=1.0s postlanding. Log extended_s. |

Exact source tree `13cca1484309e28aa6ee6a11ae6861ea71df8d93`.
Production changes only `source/src/NativeHooks/camera_ref.cpp`; owned actual-
helper tests in `source/tools/test_stop_transition.py`. Analysis:
`analysis/M18B_STOP_TRANSITION_20261113.md`; exact commands/hashes/artifacts:
`analysis/M18B_CLOUD_VALIDATION_20261113.json`.

M18 release guard, linear in-plane deceleration (owner observed.81-.93m),0.8m
normal apex and.35s model return are retained. Jump-release holds keep their
previous immediate route. No jump/zip/fall algorithm, camera/mapping, new ABI,
engine offset or native hook. Existing exact-build/SHA/pdata/INI/default-OFF/F8,
identity/handedness/XYZ-only and4000 write cap remain. New WS releases stop rows
immediately and disables its old force before the next hold; no delayed blend.

The explicit debounce follows the existing150ms WS-active freshness predicate;
its0.15s is continuous *inactive* time, with100ms telemetry polling granularity.
Cancellation means no hold_start/hop from that pending end. End carry requires a
real fresh native sample at capture, same Transform; missing evidence stays
carry_valid0 rather than fabricated. Frozen end-state removes debounce-induced
sample ageing. Current native rows supply projected forward blend, never up.
Trace clock is independent of model frame-count changes, preventing silent loss.
Trace retains M18's last-WS-callback time origin/1.5s extent, so hold admission
following expiry/debounce has no invented earlier rows. It logs stop_model speed,
raw game-step validity and pre-write vs corrected pose separately. Unavailable
reason is read_failed/invalid_rows/no_native_call/episode_not_started once/stop.
Native hook trace is bounded; no worker pose is presented as native evidence.

Initial nested-marker test extraction was duplicated and corrected. Production
step1 Werror found misleading indentation, fixed in step2. No assertion/deadline
relaxation. Shared Wisdoms3817f5e consulted; supplied M18 facts stay in WS analysis,
no new runtime engine fact established in cloud and no cross-repo publication.

NEED: `MSM2-WS/Update-WS.cmd` -> Install mods -> Run modded game. Three times:
start WS with RT, run2s, release RT AND the stick, wait3s, B. One short video
covering all three stops and newest `logs\MSM2-WS-v0.1c48-<timestamp>.log`.
Acceptance: one hop per real WS end, airtime~.355s, carry_valid1; trace present
for each stop, up_dot_n>=.99 in written frames; owner sees no jerk and still stands.
No20s idle wait or P2-P6 test requested.

## Cloud verification on final source tree

`build_windows.sh` PASS; `test.sh` **70 PASS**; `smoke_windows.sh` **7 PASS**;
`test_hooks_windows.sh` **907 PASS**,5 historical private-data SKIP and17
UNAVAILABLE (no owner runtime fixtures); `package.py` **2 PASS**. Final-source
hook attempts: 1. Exact per-attempt exits/log hashes/assertions are in the validation
JSON. No manual skips, fixture deadline extension or assertion relaxation.

Package: `source/output/MSM2-WS-v0.1c48/MSM2-WS-v0.1c48.script.disabled`.
CRC PASS; exactly info.json/WallSprint.ini/WallSprint.dll; packaged DLL equals
the new build and FACE_CAMERA_MAP/AIR_FACING/WALKOFF all1. DLL SHA256
`10191f811a4d8caeb195eedd00e13e6475185a3da90c170a35c249baaa6bd6fa`;
package SHA256 `bdc996b3cb3e393d349f7ac89dc46ad26f2c65f99a84583e244d28b06d7b7063`.
Artifact/log hashes identify cloud outputs; they do not replace real-game proof.

---

# M18 result — stop transition P1 only (2026-11-12 JST)

STATUS: four ordered steps implemented and pushed on
`codex/v01c20-edi-value-provenance`; real-game acceptance UNKNOWN.
Baseline d5998ce; M17_OWNER_RESULT read fully (derived log, no video attached).
Repository/CLAUDE instructions unchanged, Wisdoms3817f5e consulted; no new engine
fact established or cross-repository edit. Both seamless motion and retained
changed gravity remain mandatory. No owner-PC/game execution or deployment.

| Step | Commit | Change |
|---|---|---|
| 1 | ddd9235 | Disable release from stop until landing+1.5s, then while raw stick<.2 and no A since stop; count/log blocked frames. Existing fall guard continues. |
| 2 | 2354141 | Stop-only native axes writer keeps actual takeoff forward projected on face/up=n through landing+.4s, then normalised forward blend for.2s. Original handedness/XYZ lengths/W/identity/cap preserved. |
| 3 | 4be6410 | Capture last native frame velocity, project tangent, integrate linear deceleration to zero by.35s landing. Log v_plane0/carry_valid and distance. |
| 4 | f90dc35 | First3 stops, every2nd model frame,<=60 lines each through1.5s from last WS callback. Position, corrected pose, raw game-step/validity, model speed, writes/block state. |

Only production `source/src/NativeHooks/camera_ref.cpp`, new
`source/tools/test_stop_transition.py` and test.sh changed. Stop hop apex0.8m and
normal arc timing remain; jumps/zips/fall algorithms/camera/mapping untouched.
Existing exact-build/SHA/pdata/INI/default-OFF/F8/B/new-WS checks remain. Stop
writer extends existing FACE_AIR_FACING admission, no new switch/hook/native ABI.
Stop-only coherent-row handling can correct world-up rows; ordinary air-facing
still rejects those rows. It never writes W.4000-per-hold cap unchanged.

The native tracker is read-only within existing setter hook; it also observes
WS before force starts. Atomic coherent publication avoids worker/native storage
races. Same Transform/fresh<=.1s required, else zero carry with carry_valid0.
Stop trace v_plane is explicitly stop_model, not measured physical velocity.
Initial hold admission follows WS expiry, so the trace does not fabricate the
first~.15-.25s after last WS callback. Missing native feedback/rows stays unknown.
Incoming rotation deviation maxima are before correction; trace shows corrected
pose. Current game rows supply blend target; actual final visual continuity is
not established by synthetic row tests. Partial cancellation can end summaries.

Verification details/hashes: `analysis/M18_CLOUD_VALIDATION_20261112.json`;
implementation reasoning: `analysis/M18_STOP_TRANSITION_20261112.md`.
Package `source/output/MSM2-WS-v0.1c48/MSM2-WS-v0.1c48.script.disabled`.

NEED: installed `MSM2-WS/Update-WS.cmd` -> Overstrike Install mods -> Run modded
game. WS -> stop x3, wait3s each; one short video covering all three stops and
newest `logs\MSM2-WS-v0.1c48-<timestamp>.log`. No20s freeroam wait.
Acceptance: no positional/rotation jerk, still stands, trace up_dot_n>=.99,
no release, smoothly falling planar speed. Decision: start jerk -> b hop shape;
landing jerk -> c rotation; ~.7s late -> d release not blocked. Report which;
do not adjust b or P2-P6 in this task.

## Cloud verification on final source tree

`build_windows.sh` PASS; `test.sh` **68 PASS**; `smoke_windows.sh` **7 PASS**;
`test_hooks_windows.sh` **907 PASS**,5 historical private-data SKIP and17
UNAVAILABLE (no owner runtime fixtures); `package.py` **2 PASS**. Final-source
hook attempts: 1. Exact per-attempt exits/log hashes/assertions are in the validation
JSON. No manual skips, fixture deadline extension or assertion relaxation.

Package: `source/output/MSM2-WS-v0.1c48/MSM2-WS-v0.1c48.script.disabled`.
CRC PASS; exactly info.json/WallSprint.ini/WallSprint.dll; packaged DLL equals
the new build and FACE_CAMERA_MAP/AIR_FACING/WALKOFF all1. DLL SHA256
`fc6e9510380411c761be66a0ce940018e2166b8ea044de9b84b1338f69a3872b`;
package SHA256 `65845dbea7777584e95aae4d061c718a5d0d30d7ad2eacd546b538d9f590b5a2`.
Artifact/log hashes identify cloud outputs; they do not replace real-game proof.

---

# M17 result — safe release, prompt fall, 0.8m stop, live mapping and position mirrors (2026-11-12 JST)

STATUS: implementation pushed to `codex/v01c20-edi-value-provenance`; cloud
verification below. Owner game acceptance UNKNOWN. Baseline b992148; both M16
owner-result parts, M15 result and repository/CLAUDE instructions read. No raw
owner log/video attached, no game/owner-PC execution, main merge or force push.
Both smooth ground-like face movement and retained changed-gravity falling until
B/new WS remain mandatory; cloud helpers cannot establish those game outcomes.

## Ordered implementation

| Task | Commit | Resulting behavior |
|---|---|---|
| 1 | `26f7ed9` | First0.20s release probe caps cumulative -u travel0.10m. +u game push>0.01m below original plane aborts to ORIGINAL plane and suppresses1s; full-fall contact rolls back to pre-step position. Quiet landing requires original_d>-.05. Face/stop landing suppresses release0.5s. |
| 2 | `4c687cf` | Native overlap-weighted0.1s world-down velocity windows; current>3 and increase>1.5 start probe. Log delay from first full window>1. Preserve pre-fall carry, reject invalid/gapped data. |
| 3 | `ca75745` | Stop-only absolute0.8m apex, own solved gravity/launch and0.35s return. Observe native neutral game position for1s: frozen -> crawl_suspect1; missing/input/gap -> unknown. Next0.95m experiment deferred. |
| 4 | `239b4f9` | Eight live setter-m0 hypotheses, steady0.3s walking. Each needs median<10deg,>=40 samples and three row2 directions pairwise>30deg. Shipped FACE_CAMERA_MAP1/code-default0; validated mapping for zips/air steering, fallback with reason. |
| 5 | `4bb43f2` | Read-only50ms hero+bounded64 one-hop position mirrors,>=90% EACH G/W within0.05m. Report<=32 with L/J distances/counts. Retire supplied covered-empty first4KiB ground/air runtime query. |

Each task was committed/pushed in order. QA `79cd0bb` evaluates candidates
independently: a nonorthogonal/degenerate row0 does not reject usable row2
hypotheses; each candidate keeps its own valid sample/pose coverage. Ambiguous
current direction falls back. Missing post-stop native feedback times out as
UNKNOWN rather than inventing a frozen-position result. Source tree:
`db323df9a6433dfc8f7967b1fb2e3bc346f556c1`.

Files: gameplay/diagnostics in `source/src/NativeHooks/camera_ref.cpp`; INI/load
plumbing in `drive_command.hpp`, `telemetry.cpp`, `mod/WallSprint.ini`. The main
worker samples at100ms, so minimal `camera_ref.hpp`/telemetry diagnosticPoll wiring
uses its existing10ms loop to perform guarded diagnostics at50ms; other ticks
unchanged. No new native hook/thread/signature. Actual-helper tests and test.sh
cover contact budget, noisy detection, steady6m/s refusal, stop apex/observation,
candidate medians/direction coverage, mirrors/denominators/identity/read bounds.
Details: `analysis/M17_FACE_CONTROL_20261112.md`; machine-readable validation:
`analysis/M17_CLOUD_VALIDATION_20261112.json`.

## Limits and admission

Exact-build/SHA/pdata/INI/F8, default-OFF code admission and B/new WS endings are
preserved. The accepted face walking/takeoff and bounded native air-facing rows
remain. Stop hop is separate from normal face jump physics. No candidate position
write, mover/velocity search, camera-follow fix, producer traversal or deferred
mechanic is added. Fresh native feedback must complete the probe: worker time is
not a collision certificate. Before-step rollback is a safety hypothesis, not a
verified collision position. First window>1 delay can include prior downward
walking; do not mislabel it as independently measured physical fall onset.
Pre-fall carry with insufficient qualified history is conservatively zero.

Mirror read bounds: hero0..FFF, pointers0..3FF at8-byte alignment, canonical
non-null/deduplicated, at most64 attempted objects, guarded512byte prefix and no
recursion. Missing/invalid G/W data stays in the90% denominator. Address/path
identity changes cannot manufacture L/J lag. Finite distance means report sample
counts; missing observations remain unknown. Empty list is a covered/unknown
bounded result, never proof that no controller position exists. Native-owned
walking samples train camera mapping, never worker corrections/early fall.

Canonical Wisdoms main3817f5e already records M16 false-fall/contact, hop and
Transform/camera observations; consulted without duplicate edit. No new runtime
engine fact was established in cloud. All gameplay acceptance remains UNKNOWN.

## Owner run

Run installed `MSM2-WS/Update-WS.cmd`, then Overstrike **Install mods** ->
**Run modded game**. Idle ~20s in freeroam. WS -> stop x3, wait3s after each;
walking jumps up/down/left/right x2 and watch for falling through the face.
Walk5s while slowly turning the camera through a full circle. Then standing
jump + zip up/down/left/right, turning to a NEW camera angle before each.
Walk off a side edge, fall3s, B. On a building with a protruding ledge/step,
walk off that ledge toward the RECESSED part of the SAME face and land on it.
Without WS, on the street with NO RT: stand3s, move3s, jump twice.
Return newest `logs\MSM2-WS-v0.1c48-<timestamp>.log` and captioned videos.
Decision: no penetration plus probe_clean on genuine walkoff; detect_delay<=.2s
without release during steady down-face walking; stop stands -> keep0.8, crawls
-> next task0.95; live validated candidate works OR check lines explain no
candidate; mirror list (including empty) supplies next read-only conclusion.

## Cloud verification on final source tree

`build_windows.sh` PASS; `test.sh` **64 PASS**; `smoke_windows.sh` **7 PASS**;
`test_hooks_windows.sh` **907 PASS**,5 historical private-data SKIP and17
UNAVAILABLE (no owner runtime fixtures); `package.py` **2 PASS**. Final-source
hook attempts: 1. Exact per-attempt exits/log hashes/assertions are in the validation
JSON. No manual skips, fixture deadline extension or assertion relaxation.

Package: `source/output/MSM2-WS-v0.1c48/MSM2-WS-v0.1c48.script.disabled`.
CRC PASS; exactly info.json/WallSprint.ini/WallSprint.dll; packaged DLL equals
the new build and FACE_CAMERA_MAP/AIR_FACING/WALKOFF all1. DLL SHA256
`a8bb540564dd319c858097153210bcd05f9c287e2931e04f98972cb4ebe8cec7`;
package SHA256 `7c391adeea99d648c89acc41de298880203202fb24e23728a9cde00eec5bd40c`.
Artifact/log hashes identify cloud outputs; they do not replace real-game proof.

---

# M16 result — face fall, small stop hop, bounded air facing and steady mappings (2026-11-12 JST)

STATUS: implementation pushed to `codex/v01c20-edi-value-provenance`; final cloud
verification below. Owner game acceptance UNKNOWN. Task baseline e660a62;
M15/M14 derived results and current repository/CLAUDE instructions read. No raw
owner log/video was attached to this cloud turn. No game/owner-PC execution,
main merge or force push. Both seamless movement and retained face-gravity
falling until B/new WS remain mandatory, not claimed complete from cloud tests.

## Ordered task commits

| Task | Commit | Resulting behavior |
|---|---|---|
| 1 | `fa6a9ec` | Four rising game world-down speed frames>6m/s (rise>=0.25/frame) release the plane. Carry pre-fall walking velocity, ignore game positions, integrate -u once. Three speeds<2 end via game_fall_ended; closing to original plane within0.02m is the other defined landing. |
| 2 | `6190fee` | Solve stop-only launch/gravity for actual d0, apex d0+0.15m and plane return at0.35s. Normal face-jump gravity33 unchanged. Logs d0/v/g_hop. |
| 3 | `b1b2968` | Code-default0/shipped1 WS_FACE_AIR_FACING; coherent handedness-preserving Transform xyz row experiment on native hero calls during face air/fall,4000 writes/hold, W untouched; per-phase overwrite/deviation counts. |
| 4 | `f788712` | Cached walking pairs require continuous0.3s, stick AND walking angle span<10deg and speed>2m/s. Direct walking takeoff preserved without poisoning cache. Log pair_steady_s. |
| 5 | `314b014` | Independent ground{F,W,G} vs A and vs H queries (H minimum5); J reference-only; L released face fall,420 total slots in seven60-snapshot reservoirs. |

Each task was committed/pushed separately in order. QA10026db preserves row
lengths, rechecks current WS inside the store and strengthens hop integration/
steady-cache tests. Identity audit8199385 pins the writer to hold-start AND
phase-start Transform/generation, and the ACTUAL current native-call Transform;
it cannot follow a republished snapshot to a new Hero. Published task commits
remain intact. Native-evidence audit f1845eb requires both frame endpoints to
be native hero calls: worker polls and the first call after them cannot train
pairs or produce a false three-frame landing. Final source tree:
`5ce84df07b883e3a58fcf421ce0b055c095fd042`.

All gameplay/diagnostic logic is in `source/src/NativeHooks/camera_ref.cpp`;
`drive_command.hpp`, `telemetry.cpp`, `mod/WallSprint.ini` only wire the required
new INI switch. Actual-helper tests: `test_face_walkoff.py`,
`test_face_landing.py`, `test_face_physics.py`, `test_face_air_facing.py`,
`test_face_control.py`, `test_state_snapshots.py`, wired into `tools/test.sh`.
Analysis: `analysis/M16_FACE_CONTROL_20261112.md`; exact commits/commands/log/
artifact hashes: `analysis/M16_CLOUD_VALIDATION_20261112.json`.

## Admission, corrections and unresolved acceptance

M15's broad "game air steps are zero" claim is corrected: game-owned airborne
motion under wall up can fall in WORLD down; WS-controlled face jumps were the
observed zero-step case. Wisdoms d79bdcb already records this M15 correction and
was consulted. No new runtime engine fact or cross-repo edit is claimed here.

Face fall does not take the game's world-down speed as launch velocity, does not
undo its own fall, and ignores desired game positions on every hero SetPosition
call (later calls cannot integrate again). General gravity33 along held -u and
the30m/s total velocity/zip cap remain. Original-plane landing requires closing
to it, not moving farther below it. The game-fall-ended landing is exactly the
specified HYPOTHESIS; no contact/collision certificate or extra rule is invented.
WS_FACE_FALL gives release/land/end time, up/planar velocity and plane distance,
plus valid native game y/up/planar steps every fifth model frame,<=300 sample
lines/hold. Fall t is accumulated valid-frame time; gaps are not bridged. If another
surface never ends the fall, inspect that bounded near-contact trace; do not
substitute another guessed rule. No new native hook/signature, mover or search.

Stop arc: r=sqrt(0.3)+sqrt(2*(0.15+d0)); g_hop=r*r/0.35², v=sqrt(0.3*g_hop).
Measured finite d0 in0..0.8m is admitted; other starts refuse this hop. Last-step
integration is truncated to0.35s and landing occurs on the first native frame
at/after it. Actual airtime logs carry frame quantization. No A injection or
normal-jump change. Standing/no-visible-shift remains an owner check; if crawl
returns, report it, with airtime the next variable rather than height tuning.

Air facing verifies the current right/up/forward rows before the first write,
uses their sign, preserves their lengths and every W bit, and stores only nine
xyz floats. Noncoherent/nonfinite/unreadable/nonwritable/identity-changed inputs
refuse. Full readback equality is rechecked inside the guarded callback, along
with F8/hold/phase/native identity/new WS/switch gates. Worker/mover paths have no
native call identity and cannot write. Targets use takeoff planar/known walking
or WS-travel direction, retarget to zip direction; unknown directions refuse.
Per-phase WS_FACE_AIR_FACING writes/overwritten_next_call/max_dev_deg are evidence,
not rendered-body ownership proof. Landing's final correction/readback is before
phase termination; no rotation store or restore is made after landing. B/new WS/
F8 end it. If the game overwrites almost every call and the owner still sees a
turn, report that decision; do not search further in this task.

Stable cached pairs span an actual continuous0.3s window, with circular pairwise
spans<10deg for both angles. Turning/slow/gap samples retain the previous stable
pair. Model/none uses any-age stable cache or regression only if none exists.
Direct walking takeoff remains its accepted single pair, logs steady_s=0 and
cannot update the stable cache. No camera/regression tuning.

Snapshots remain guarded/read-only,50ms, newest60/label F/W/J/H/G/A/L. Two query
coverage/count lines distinguish uncovered empty from covered empty. A requires
its own10, H its own5 and both require10 each F/W/G; J/L do not block or certify
a query. They are printed for information only. At most64 candidates/query;
selected full value sets fit their bounds, and missing selected data refuses.
No offset/semantic/write permission inferred. Existing W-vector correlations,
finite J/W Transform means and B/60s/loss/exit reports remain. No raw buffers in
logs/Git. Actual candidates/coverage are UNKNOWN until owner evidence.

Exact-build/SHA/pdata, INI/default-OFF code, F8 and B/new-WS endings retained.
Only the requested new facing switch is newly shipped1. No camera jerk, lateral
animation lag, zip camera/web-line, charge, velocity search, mover editing,
live camera search or L3 work; their causes are not solved by these changes.

## Final cloud validation and repeat accounting

Final source5ce84df: Windows build PASS; portable59 PASS; smoke7 PASS;
full hooks907 PASS (5 existing private-input SKIP/17 UNAVAILABLE notices);
package2 PASS, every final command exit0. No manually skipped
suite step, weakened assertion, freshness deadline or admission gate. Final-tree
canonical hooks attempt1 hung in unchanged orientation_trace_smoke for3m22s and
was terminated143 after12 PASS. Same isolated binary: attempt1 exit3 at
windows[0].hits>0,line35 (native calls42,captured0); attempt2 PASS/exit0. Full
canonical attempt2 then passed907 on the same tree. Precise cause UNKNOWN; this
fixture does not link camera_ref. The isolated outer120s watchdog changes no
fixture window/assertion and did not expire. Exact failures/retries are in JSON.
CRC/exact three archive members/current built DLL equality/both required shipped
face switch keys passed. Exact hashes/counts/commits are in the validation JSON.
Output: `source/output/MSM2-WS-v0.1c48/MSM2-WS-v0.1c48.script.disabled`;
virtual release active member remains `MSM2-WS-v0.1c48.script`. No archive is
placed inside Mods Library. CLOUD_VERIFIED lists only the final tested tree.

Two earlier trees completed build/59 portable/7 smoke/package, but their hook
runs were each deliberately terminated143 after16 PASS for concrete review
corrections: phase/hold/native-call identity binding, then native frame endpoint
evidence. No assertion failure observed in those partial runs; neither run is a
hook PASS or cloud certificate. All five suites were rerun on final source.
These earlier runs are source-change repeats, separate from the final-tree
orientation failure/retry above; exact log hashes and
statuses for all prior/final runs are retained in JSON. New fixture compile/
sequence issues and their corrections are recorded in M16_FACE_CONTROL.

## Owner test / decision evidence

Run installed `MSM2-WS/Update-WS.cmd` -> Overstrike **Install mods** ->
**Run modded game**. Update-WS fetches/builds/tests/deploys/opens the manager;
desktop Mod-Tools launchers only launch. No old SETPOS0 comparison or identical
M15 capture requested.

1. Freeroam idle~20s.
2. WS -> stop x3; wait3s after each. Verify standing and reduced visible shift;
   return crawl/shift if present. Do not adjust height; next variable is airtime.
3. Walking jumps up/down/left/right x2.
4. Standing with stick pushed, jump and web zip up/down/left/right.
5. Walk off the SIDE edge of a face; fall3s, then B. Verify fall along held face
   gravity, with no world-down/hover or immediate false landing.
6. Again walk off a TOP or BOTTOM edge toward another surface and let the hero
   land. If landing never triggers, capture contact in video and the bounded
   game-step trace; no guessed alternate contact rule is requested.
7. Without WS on the street, **no RT**: stand3s,move3s,jump twice,step off a rooftop.
8. Return newest `logs\MSM2-WS-v0.1c48-<timestamp>.log` and captioned videos.

Assess WS_FACE_FALL release/land/end reason,t,v_u,v_plane,plane_d and game-step
trace; stop d0/v/g_hop and~0.35s actual airtime; WS_FACE_JUMP_FACING landing vs
walking forward; WS_FACE_AIR_FACING writes/overwritten_next_call/max_dev_deg;
zip theta/source/pair_age_s/pair_steady_s; independent A/H comparison coverage
and candidates with J/L information only. If nearly every call is overwritten
and visible turns remain, report that result; do not search elsewhere in M16.

Actual seamless motion, standing/shift, rendered orientation, mappings, other-
surface contact and diagnostic offsets remain UNKNOWN until this owner run.
Camera takeoff jerk, lateral landing-animation lag, zip camera/web line and other
listed later tasks are recorded, not solved or advanced here.

---

# M15 result — single gravity, walking-pair mapping, state coverage and walk-off release (2026-11-12 JST)

STATUS: implementation pushed on `codex/v01c20-edi-value-provenance`; final cloud
verification below. Actual owner-game acceptance UNKNOWN. Starting task ca47cb5;
M14/M13 owner-derived results read. No raw owner log/video or game execution here.
No main merge, force-push, owner-PC deployment or completed collision claim.

## Ordered task commits

| Task | Commit | Resulting behavior |
|---|---|---|
| 1 | `180057e` | General gravity skips face-air frames; face jump/stop hop receive only one normal subtraction. Production integration helpers exercised by numerical tests. |
| 2 | `66f986a` | Cache each qualified walking pair; non-walk jumps use it at any age, with pair_age_s, falling back to regression only without a pair this hold. Walk takeoff mapping retained. |
| 3 | `fae5a01` | Six-rising-frame fall guard requires downward speed>6m/s; >9m/s rule and frame cumulative undo retained. |
| 4 | `bd343d1` | 50ms snapshots, newest60 per label, three-snapshot ascent/descent A, delayed J landing exclusion, B/60s/hero-loss reports and<=16 movement-vector correlations. |
| 5 | `737f419` | Code-default0/shipped1 WALLSPRINT_WS_FACE_WALKOFF;5-of10 walking then8 zero frames release the plane, retain planar velocity and integrate changed gravity;3 game-motion frames return to a current-position plane. |

Each task was committed/pushed separately, in order. QA follow-up `4e6e9be`
uses mean pre/post normal velocity for face-air displacement, keeping the given
peak/time tolerances at5ms/60fps/30fps without changing gravity/launch/hop heights.
It also resets identity after hero loss, prevents cancelled release state from
continuing at new WS, and asserts code-default/shipped switch wiring. Published
task commits remain intact. Final tested source tree:
`57f081b5bfcaf1cac110b641ba0163dac02fce8f`.

Production gameplay/diagnostics are in `source/src/NativeHooks/camera_ref.cpp`;
`drive_command.hpp`, `telemetry.cpp`, `mod/WallSprint.ini` only wire the new INI.
Actual-helper tests: `test_face_physics.py`, `test_face_walkoff.py`,
`test_face_control.py`, `test_state_snapshots.py`, via existing `tools/test.sh`.
Details: `analysis/M15_FACE_CONTROL_20261112.md`; exact full commit/command/log/
artifact hashes: `analysis/M15_CLOUD_VALIDATION_20261112.json`.

## Gravity-state audit and boundaries

Face jump and stop hop had double gravity and now receive one face-air step.
Generic unpinned launch/reapproach receive one general step; a live force/blend
overlap has at most one, and force-off orientation-only blend integrates none. Pinned rest/
walking use game position and discard generic velocity; init/stall and later
calls in a native frame integrate none. Released walk-off receives one general
step with no world-y launch contribution or infinite-plane clamp. Dash/zip are
impulses, not additional gravity. Released total motion including zip is capped
30m/s. Stop hop remains nominal0.5m; no height adjustment to force standing.

Default-OFF code, exact-build/SHA/pdata admission, existing INI and F8/B/new-WS
endings remain. The new switch alone is shipped1 as requested. Body-facing press
mask and direct walking-takeoff mapping are retained. No rotation, camera search,
zip camera/web-line visual, charge, velocity search, mover editing or L3 work.
Both owner must-haves remain binding; this release is the prescribed first
walk-off step, not proof of seamless motion or complete arbitrary-surface falling.

The walk-off trigger is a kinematic proxy, not a game ground flag. A stopped
obstacle after qualified walking can satisfy it; false release must be evaluated
from the requested owner test/log. Three nonzero game frames are likewise a
return proxy, not proved contact/collision. Other-surface landing remains later
scope. No collision is invented by SetPosition integration. H may be insufficient
because an8-frame release can precede its10-frame stuck label; logs report actual
coverage. No candidate or proxy is promoted to engine semantics/writability.

Snapshots are guarded process-local copies with per-label reservoirs; partial
reads refuse dependent fields. A uses three valid50ms samples, abs y speed>1.5,
world gravity/no hold. J begins takeoff+50ms and waits50ms before finalization;
samples too close to the recorded landing are discarded. Reports require>=10
samples of all six labels for separation candidates; uncovered empty and covered
empty are distinguished. W vector candidates require>0.98 cosine in>=90% of at
least10 W snapshots; unknown/zero/nonfinite samples cannot match. Only bounded
scalar candidates/means/counts are logged; no raw buffers or private logs in Git.

Wisdoms references were consulted at f55e42d. The new shared gravity audit/state-
coverage note was prepared as a local Wisdoms commit, but its HTTPS push could
not obtain authentication (not published). Exact commit and portable diff are
preserved in the validation JSON and `analysis/M15_WISDOMS_SYNC_20261112.patch`;
future connected maintenance can apply it. Project-local evidence is retained.

## Final validation

Windows build PASS; portable57 PASS; smoke7 PASS; complete hooks907 PASS with
5 existing private-input SKIP and17 UNAVAILABLE notices; package2 PASS. Every
final command returned0. Full hooks attempt1 returned3 at unchanged writer-entry
fixture line284 after200 PASS; isolated unchanged11 PASS/exit0, then full same-tree
attempt2 PASS. Its100ms freshness gate is a timing hypothesis, not an instrumented
cause. No deadline/assertion/gate changed, no manually skipped step or weakened test.
Per-task production cross-compiles passed. New fixture implementation issues
(one indentation warning, a vector assertion after its reset) were fixed and
recorded. Initial hooks failure and exact unchanged retries are recorded in JSON. CRC, exact three members,
newly built/packaged DLL equality and shipped walk-off key passed.

Exact package/output:
`source/output/MSM2-WS-v0.1c48/MSM2-WS-v0.1c48.script.disabled`.
Virtual active release member is `MSM2-WS-v0.1c48.script`; archives stay outside
Mods Library. CLOUD_VERIFIED records only the final tested source tree57f081b.
JSON records command/log/artifact hashes and unpublished Wisdoms sync details.

## Owner acceptance sequence

Run installed `MSM2-WS/Update-WS.cmd` -> Overstrike **Install mods** ->
**Run modded game**. Update-WS fetches/builds/tests/deploys/opens the manager;
desktop Mod-Tools launchers only launch. No old SETPOS0 comparison or identical
M14 capture is requested.

1. Freeroam idle~20s.
2. Without WS on the street: stand3s,run3s,jump twice, then step off a rooftop
   and fall~2s. This collects world-gravity G/A before later holds.
3. WS -> stop x3, wait3s after each; report if the crawl remains. Keep hop0.5m.
4. Walk on the face5s. Walking jumps up/down/left/right.
5. Standing with the stick pushed, jump and web zip up/down/left/right.
6. Walk into an obstacle on the face3s. Record any false WALKOFF release.
7. Walk off the edge of the face, fall3s, then B. Check direction remains along
   changed gravity rather than world down/hover. Side/top/bottom edges are the
   acceptance targets; no claim of other-surface collision/landing.
8. Return newest `logs\MSM2-WS-v0.1c48-<timestamp>.log` and captioned videos.
   A normal game exit may add the final cached report, but B/60s/hero-loss reports
   no longer depend on shutdown being called.

Read decision evidence: jump peak~1.8m at~0.33s / landing~0.66s, stop hop~0.35s;
non-walk jump/zip mapping_source=walk_pair with age and correct direction;
no3-4m/s accelerating fall undo; snapshot counts>=10 each F/W/J/H/G/A and bounded
candidate/vector lists; WALKOFF release/land/end, game step u/plane samples and
obstacle false positives. Missing coverage and proxy/collision limitations remain
UNKNOWN rather than manufactured PASS. Both seamless movement and face-gravity
falling until B/new WS remain mandatory owner acceptance.

---

# M14 result — frame timing, stop hop, facing/zip and read-only state evidence (2026-11-11 JST)

STATUS: five implementation tasks committed/pushed; final cloud checks below;
actual owner-game acceptance UNKNOWN. Branch `codex/v01c20-edi-value-provenance`.
Both owner must-haves remain mandatory: seamless ground-like wall motion, and
face-gravity falling after jump/step-off until new WS/B. Current CODEX_NEXT
explicitly makes falling the next task after the state evidence; hovering,
other-surface landing/collision and rotation are not claimed solved here.

## Changes and ordered implementation commits

| Task | Commit | Source behavior |
|---|---|---|
| 1 | `10b67d6` | >=5ms previous-native-call gap defines a frame; all dt consumers use elapsed first-call interval; hold summary exposes maximum intra-frame gap/minimum frame dt. Worker fallback remains independent of native call grouping. |
| 2 | `bb16971` | Replace stop push with nominal0.5m,zero-planar face-air hop; no injected A/steering/zip impulse during it; one FACE_JUMP_LANDED path arms retained0.3s outward limit; measured hop airtime logs. |
| 3 | `b8ea2a9` | Mask stick on the physical WGI A-edge read before publishing the jump request; raw stick/A remain available to the mod/game respectively; mask through air and100ms after landing. Guarded forward/press walking direction and sampled normal peak logs, capped40. |
| 4 | `b3d9a29` | Derive zip theta from the actual source=walk takeoff pair, using current>=80% mirror or last trusted one; source=none may reuse a <10s pair, otherwise model fallback. Frozen source/h/theta are logged. |
| 5 | `ee02982` | Read-only250ms,240-slot Hero/Transform snapshots with F/W/J/H/G/A labels, per-report64 separation candidates and16 finite Transform mean rows on B and normal shutdown. No candidate drives gameplay. |

Final QA follow-up `089f9ac` uses actual QPC takeoff age for the diagnostic J
window, so a long integration pause cannot falsely retain the0.1-0.3s label.
Both stop hops and manual jumps publish the timestamp. It changes no movement
parameter. Actual-helper tests cover pause/missing/future/non-finite cases; all
five full suites are repeated on the corrected source tree. Published task
commits remain intact.

First task push was correctly rejected because remote gained the owner's must-
have clarification `62163ef`. It was read/preserved by same-development-branch
merge `880d5ea`, then pushed without force/rebase/main merge. Each later task
was committed/pushed separately in order. No source was replaced by main.

Production changes are only `source/src/NativeHooks/camera_ref.cpp`; portable
actual-helper fixtures are `source/tools/test_face_frame.py`,
`test_face_control.py`, `test_face_landing.py`, `test_state_snapshots.py`, wired
through `source/tools/test.sh`. Details/limits are in
`analysis/M14_FACE_CONTROL_20261111.md`; full commit/command/log/artifact hashes
are in `analysis/M14_CLOUD_VALIDATION_20261111.json`. Final records update this
file, CLOUD_VERIFIED and those analysis files.

## Evidence boundaries

No air-model constants/timing tuning, rotation write, falling/collision rewrite,
new native hook/signature, camera search/swing/web-line/charge/mover/L3 work.
Default-OFF code/INI/F8/exact-build/pdata/SHA and WS-only isolation stay intact.
Normal launch/arc still use the existing model; nominal0.5m hop is a launch
parameter, not a measured peak/standing/game-air-state acceptance claim.

Facing reads existing Transform+0x20, with source/phase/read validity. It is not
independent rendered-body facing proof. Zip maps can still be unavailable; no
neutral-stick pair is invented. The1e-5m zero-step tolerance and snapshot scalar/
pointer-pattern classifications are authored diagnostic choices, not engine facts.

State labels are mod/kinematic phase labels, not discovered engine ground bits.
The gravity-up block is guarded and already identified; unknown vertical state
leaves G/A unlabeled. Native five-ms frame positions, subtracting mod corrections,
provide actual ten-frame G/H histories. Worker polls never substitute for frames;
contention/stale/identity/gap evidence is dropped. Read prefixes stop at first
unreadable256-byte block; raw object buffers remain process-local, never dumped.
Reports require>=4 each F/W/J/G/A before candidates; insufficient coverage is
explicit and differs from a covered empty result. Full retained value sets are
checked for overlap; logs show bounded examples plus distinct counts and H side.
Pointer-like never means dereference/provenance/ownership. Transform J/W means
carry finite counts. Normal shutdown must run to report post-B G/A data.

No raw owner attachments were provided in this cloud task. Committed M13/M12/
M10z derived evidence was read. Owned fixtures do not establish game acceptance
or real candidate offsets. No new runtime fact or cross-repository Wisdoms write
is claimed; previous in-session knowledge was consulted.

## Validation

Final source tree: `821f58802f39a72678edfabe0d99c78a177e77a1`.
Each stage's actual-helper tests/Windows production cross-compile passed before
push. During implementation, the new facing fixture needed <cstdint> and two new
snapshot-code indentation warnings were fixed under Werror; no assertion/gate
was relaxed. Final suites run from source; reattachment details/results follow.

Final corrected-tree results: build PASS; portable54 PASS; Windows smoke7 PASS;
full hooks907 PASS (5 existing SKIP /17 UNAVAILABLE evidence/private-input notices);
package2 PASS. Every command returned0; no step was manually skipped, no final-
tree rerun or assertion relaxation. CRC, exact three archive members and current
built/packaged DLL byte equality passed. Output:
`source/output/MSM2-WS-v0.1c48/MSM2-WS-v0.1c48.script.disabled` (virtual active
member in a release ZIP is `MSM2-WS-v0.1c48.script`; archives stay outside Mods Library).
Detailed SHA256/size/command counts are in the validation JSON.

Earlier validation on task5 tree5c1bccb completed build/portable, then the managed
environment reattached while smoke/hooks/package shells continued. Their logs
completed with PASS markers, but lost exec handles prevent recovering those
three numeric statuses; they remain null in the JSON. Exact unchanged repeats
with durable exit files returned0 (hooks907 PASS). Source QA then corrected J's
elapsed-time predicate; all five suites ran once more on final tree821f588.
These are environment/status-recovery and deliberate source-change repeats,
not hidden timing-failure reruns. No observed final-suite assertion failed.

## Owner test / remaining acceptance

Run installed `MSM2-WS/Update-WS.cmd`, then Overstrike **Install mods** ->
**Run modded game**. Update-WS fetches/builds/tests/deploys/opens the manager;
shared desktop Mod-Tools launchers only launch. No SETPOS0 comparison is needed.

1. Idle in freeroam~20s.
2. WS -> stop three times; wait3s standing after each. Verify standing, one
   landing each, no jerk/reapproach.
3. Walk toward ground5s twice, once with camera180deg; up/left/right5s each.
4. Walking jumps up/down/left/right once each, one standing jump; web zips
   up/down/left/right. Caption videos with the input direction and event.
5. Walk off the wall edge once, wait3s, then B. The current infinite-plane/falling
   issue is recorded, not an M14 solved claim.
6. Without WS on the street, stand3s/run3s/jump twice. **Exit the game normally**
   so the second cached state report includes post-B G/A data.
7. Return newest `logs\MSM2-WS-v0.1c48-<timestamp>.log` and captioned videos.

Decision evidence: frame dt>=5ms and no walking-down FALL_UNDO; max/min gap
summary; stop-hop airtime/one landing/0 REAPPROACH; facing at press/+0.1/landing/
zip vs press walking direction and sampled peak; takeoff theta/h/source vs zip;
state counts>=4 each F/W/J/G/A and bounded candidates (covered empty is valid).
Insufficient coverage must be reported rather than inventing candidates. A
normal exit is necessary for the final report; process kill/crash is not proven.
Ground/air candidate semantics and actual forward/body response remain UNKNOWN.
The next implementation decision is face-gravity falling/landing from the owner
state evidence; no later milestone is started by this handoff.

---

# M13 result — jerk guards, jump speed and frozen zip mapping (2026-11-11 JST)

STATUS: five implementation tasks committed/pushed; cloud validation below;
actual owner-game acceptance UNKNOWN. Branch `codex/v01c20-edi-value-provenance`.
No main merge, force push, local Windows deployment or runtime acceptance claim.
M12 accepted four-direction walking and standing after3/3 stops are the baseline.

## Changes, one commit/push per task in required order

| Task | Commit | Resulting source behavior |
|---|---|---|
| 1 | `16acb35` | Replace6m/s budget with cumulative raw frame fall detector: >9m/s or six consecutive >0.2m/s rises; restore the detected frame's downward parts, neutral unchanged;100 pushed-undo logs. Actual elapsed dt is used for detection. |
| 2 | `2785b5d` | Five quiet game frames permit25% local plane adaptation, at most0.05m/frame;>0.05m cumulative movement logs follow. Reapproach needs actual current rest>0.3m/>0.2s and>=1s between attempts. |
| 3A | `20cace8` | Stop push0.5m/0.12s,4m/s airborne normal approach with shared-frame distance floor, no landing during push, first stop landing's0.3s outward clamp at plane_d<=0.02m. |
| 4 | `bb40fa4` | Mean qualified walking speed over0.3s, minimum5m/s for pushed stick with known direction; constant-speed planar steering, no neutral decay; bounded takeoff/landing relative trace. |
| 5 | `a88602c` | Copy h/theta/validity/time once at takeoff for all air steering/zips; h changes only with>=30 inliers,>=80% agreement and>=60deg span;2s rotation mean uses steady-stick samples. |

Production code is only `source/src/NativeHooks/camera_ref.cpp`.
`source/tools/test_face_control.py` and `test_face_landing.py` compile actual pure
helpers against owned data and remain in the existing portable suite. Analysis:
`analysis/M13_FACE_CONTROL_20261111.md`; exact validation/log/artifact hashes:
`analysis/M13_CLOUD_VALIDATION_20261111.json`. Final documentation changes are
this file, CLOUD_VERIFIED and the M13 analysis/validation record.

Completed-frame game steps subtract WS-applied corrections, including later
SetPosition calls; plane follow uses pre-call actual Hero position, not a desired
outward step that may subsequently be rejected. Rest tolerance2mm, plane low-pass
25%, and mirror agreement residual20deg are authored implementation choices,
not verified engine constants. Mirror evidence/steady rotation use the bounded64
sample/20s walking ring. Untrained/expired source still refuses planar direction.
Zip logs expose frozen_h/frozen_theta_deg/takeoff_time_s and mirror counts.
WS_FACE_JUMP_TRACE cap60 logs capture takeoff-relative up/side/normal displacement,
full takeoff velocity, stick and source. WS_FACE_FALL_UNDO cap100 captures every
pushed-stick undo until the cap; move samples expose speed/rises/blocked state.

Task3A is the only landing experiment implemented. Task3B requires the owner A
result first: if repeated landings or no standing remain, the next task logs the
specified0.6s/240-line WS_STOP_TRACE and stops, instead of guessing another fix.
No Task3B instrumentation or extra gameplay experiment was added now.

Normal jump launch expression/arc integration is retained; actual peak/airtime
and >=2m directional travel remain game measurements. Camera turns while still
or airborne keep the previous walking mapping; air mapping is immutable through
that jump. Body yaw, camera jerk/swing, web-line visual, charge, velocity search,
mover edits and L3 are outside scope. Exact-build/pdata/SHA, F8, INI/default-OFF
code guards and WS-only updater isolation remain. Mover remains0. No new native
hook/signature, live camera search or shared/SF modification.

No raw owner attachment was supplied here: the committed M12/M11/M10z derived
reports were used. Owned cloud fixtures do not prove game improvement. No new
runtime engine fact or Wisdoms edit is claimed; prior in-session Wisdoms context
was consulted and cross-repository writes were not authorized.

## Validation

Final tested source tree: `2a843a94b16fd93f2648ca5a9cd47efe8ab5aa15`.
Each task's camera_ref production Windows cross-compile and focused helper tests
passed before its push. Full final commands run from `source/`:

| Command | Result |
|---|---|
| `bash tools/build_windows.sh` | exit0, production warnings-as-errors |
| `bash tools/test.sh` | exit0,47 PASS lines plus4 selector unittest cases |
| `bash tools/smoke_windows.sh` | exit0,7 PASS lines under Wine |
| `bash tools/test_hooks_windows.sh` | exit0 first attempt,907 PASS /5 SKIP /17 UNAVAILABLE |
| `python3 tools/package.py` | exit0, CRC/member set/exact newly built DLL independently checked |
| `git diff --check` | PASS |

No final-suite failures, timing flakes, reruns, assertion/deadline changes or
skipped steps. Optional historical private captures/native-Windows evidence
remain unavailable and are not game passes. CLOUD_VERIFIED is appended only
after this complete final pipeline passed. Tested source is unchanged by final
docs/analysis recording, so no extra full-suite repetition is required.

Generated package:
`source/output/MSM2-WS-v0.1c48/MSM2-WS-v0.1c48.script.disabled` (package0.1.73;
normal deployment exposes one `MSM2-WS-v0.1c48.script`). Package SHA256:
`d9c04e031ab2ef25d013b188ae992b0401ba1c1d93878a750f69b644c8af0e23`.
DLL SHA256:
`caef8b0f527893714e4db0c45e4b0750111e3b08db407c291a33148359461989`.
These remain generated build outputs; committed source reproduces them through
Update-WS. Historical c48 package-manifest wording is not evidence of current
experimental runtime write behavior. No ZIP download or cloud game-drive edit.

## NEED — one normal owner run after publication

1. Run installed `MSM2-WS/Update-WS.cmd` -> Overstrike Install mods -> Run modded
   game. Keep normal packaged SETPOS=1/mover0. Wait ~20s in freeroam.
2. WS -> stop3 times, waiting3s standing after each. Then stand still on the
   face10s. Capture hero and camera jerks/standing in video. Decision: exactly
   one WALL_LANDED per stop and standing -> accept3A; repeats/no standing ->
   task3B trace-only follow-up, without guessing another movement change.
3. Walk up/down/left/right5s each; then travel>20m along the wall and stand10s
   there. Check down walking has no hitch/guard undo and quiet rest has no
   periodic REAPPROACH. This walking also trains the direction model.
4. Walking jumps and standing-with-stick jumps up/down/left/right twice each;
   web zips up/down/left/right. Caption input direction and walking/standing/zip;
   record visible body facing/camera behavior without assuming it proves travel.
   If camera turns while still/airborne, walk again to update the next takeoff's
   mapping. This jump's mapping remains frozen.
5. Return the newest complete `logs/MSM2-WS-v0.1c48-<timestamp>.log` and captioned
   videos. Directory: `<game>/Mods Library/Mods-Developing/MSM2-WS/logs`.
   No SETPOS=0 comparison or other extra experiment is requested.

All five implementation commits were pushed separately in order. GitHub HEAD
`a88602cd54ce231f64feac5ee8b19c6476665b30` was checked after those pushes. Final
record commit is pushed and checked against local HEAD before the chat handoff;
it changes no tested source/runtime bytes. User Windows/game installation and
acceptance are still pending, not performed by Git publication.

---
Historical results below are retained; M13 above is the current result.

# M12 result — stop plane and learned face-walking directions (2026-11-11 JST)

STATUS: implementation/push complete; cloud validation below; actual owner-game
acceptance UNKNOWN. Branch `codex/v01c20-edi-value-provenance`, no main merge/force.
M11 downward walking is owner-accepted and preserved. M11 SETPOS=0 comparison is
superseded and must not be requested again for this task.

## Changes and implementation commits

Task2 first: `4420744` — `camera_ref.cpp` publishes the on-WS candidate plane once
at hold start, logs point/source on start/landing/>0.05m changes, reapproaches
pinned non-faceAir rest >0.15m sustained >0.1s, and clamps every stop-push output
(first/later/final push frame) to0.9m from that plane. Existing landing rule stays.

Task1 second: `2979f6c` — face directions use a64-sample circular rotation/mirror
fit from the game's per-frame face walking. No camera matrix/position reference
remains in face axes/air direction/zip. Only eligible walking frames with raw
stick>0.5 and planar speed>1m/s train; current frame anchors include later calls,
subtract WS-applied corrections and pair the prior interval's raw stick. Mirror
selection needs>=60deg span and lower circular variance over<=20s samples;
rotation uses<=2s residuals while walking. Existing previous mirror starts+1.

Takeoff keeps <0.3s measured walking velocity exactly on its first frame;
otherwise the <20s model gives5m/s along the stick, otherwise straight normal
jump. Air steering/active-stick zip use the model. Neutral zip uses current
planar velocity, otherwise no added impulse.0 is no longer mistaken for an
uninitialized zip-request counter. One input log per jump/zip includes angles,
mirror, count/age, source, basis-relative direction and speed; no camPos fields.

Known limit: rotating the camera while standing still or airborne keeps the last
walking mapping. Walk again to refresh it; expire after20s. This task does not
find a live camera, alter body yaw/camera swing/web line/charge height, search
velocity, edit mover or restore L3 lock. Code defaults OFF, INI/F8/exact-build/
pdata/SHA guards and WS-only updater isolation remain. Accepted M11 budget
helper is byte-identical and its first/later-call thresholds/tests are preserved.

Files: `source/src/NativeHooks/camera_ref.cpp`, `source/tools/test_face_control.py`,
`source/tools/test_face_landing.py`, `source/tools/test.sh`,
`analysis/M12_FACE_CONTROL_20261111.md`, `analysis/M12_CLOUD_VALIDATION_20261111.json`,
`docs/CLOUD_VERIFIED.txt`, this result. Source details/limits in the M12 analysis.
No raw logs/videos were attached to this cloud task; committed derived reports
were read. Wisdoms was consulted in-session. No new runtime engine fact or
cross-project edit was made; stale face-camera findings may be synchronized into
Wisdoms by the owner/ChatGPT separately (cross-repository writes not authorized).

## Validation

Final tested `HEAD:source`: `85a140729f80c5a4524407050d104eb03758a0b5`.
Production task2-only cross-compile and actual-helper ASan/UBSan tests passed
before its push; full suites below validate both tasks together, unchanged tests.

| Command (cwd source) | Result |
|---|---|
| `bash tools/build_windows.sh` | exit0, production warnings-as-errors |
| `bash tools/test.sh` | exit0,44 PASS lines plus4 selector unittest cases |
| `bash tools/smoke_windows.sh` | exit0,7 PASS lines under Wine |
| `bash tools/test_hooks_windows.sh` attempt1 | exit3, position_orientation_integration.exe assertion at native_source_override_smoke.cpp:154 |
| same canonical hooks attempt2 | exit0,907 PASS /5 SKIP /17 UNAVAILABLE |
| `python3 tools/package.py` | exit0, CRC/member set/exact built DLL independently checked |
| `git diff --check` | PASS |

Initial assertion: `msm2::sample(actual) &&
ws::dot(ws::diag::actorAxes(actual.prefix).up,normal) > .999f` in the
WALLSPRINT_REAL_POSITION_WATCH_TEST variant. The unchanged entire canonical suite
passed on one retry; no assertions, gates, deadlines or steps were modified or
skipped. This historical fixture does not link camera_ref.cpp. Optional private
historical captures/native-Windows evidence remain unavailable; those rows are
not game passes. Early cwd-only invocation mistakes, exact counts/log hashes,
retry and artifact hashes are recorded in M12_CLOUD_VALIDATION_20261111.json.

Final source tree is listed in CLOUD_VERIFIED only after the complete retry
passed. No production source changed between build, portable checks, smoke,
package and hooks attempts; object timestamp confirmed the final log-field edit
preceded camera_ref compilation.

Generated package:
`source/output/MSM2-WS-v0.1c48/MSM2-WS-v0.1c48.script.disabled` (package0.1.73;
deployed active member `MSM2-WS-v0.1c48.script`). SHA256:
`f9327b7aba04cd823b404ed9090265ccaee6b952bacd294f462fae07f9f9a1d5`.
DLL SHA256:
`48a5222a3eff2cdda9570c3b8384bb09d874fe3958bd23572b7d357a113b0b73`.
These are generated outputs; committed source reproduces the package via the
existing updater. Historical c48 packager wording is not evidence of the current
experimental runtime's write behavior; the authorized M12 changes are above.
No ZIP download or cloud access to the owner's game drive is required.

## NEED — owner after publication

1. Run installed `MSM2-WS/Update-WS.cmd`; Overstrike: Install mods -> Run modded
   game. Use normal packaged SETPOS=1, mover0. Wait ~20s in freeroam.
2. WS -> stop3 times. Each should rest within+-0.05m of the logged fixed plane,
   with near-zero pin drop undos and a standing pose (video acceptance pending).
3. Walk on the face up/down/left/right for a few seconds each to train the model.
   Then walking jumps and standing jumps in all4 directions, twice each; web zip
   in all4 directions. Caption videos with direction and walking/standing/zip.
   After rotating the camera while still/airborne, walk again to refresh the
   mapping. A >20s-old model deliberately stops supplying planar launch/steering.
4. Return the newest complete `logs/MSM2-WS-v0.1c48-<timestamp>.log` plus captioned
   videos. Directory is `<game>/Mods Library/Mods-Developing/MSM2-WS/logs`.
   The former SETPOS=0 comparison is no longer needed. No conditional later fix
   or extra experiment was implemented beyond current CODEX_NEXT.

Implementation commits4420744 and2979f6c were pushed in the required order.
Remote HEAD2979f6c was checked after those pushes. The final docs/analysis record
is pushed and checked against local HEAD before the final response; it changes
no tested source/runtime bytes, so the full pipeline is not repeated for it.

---
Historical results below are retained; M12 above is the current result.

# M11 result — face screen axes and downward walking (2026-11-11 JST)

STATUS: implementation and cloud checks complete; actual Windows/game acceptance pending.
Branch: `codex/v01c20-edi-value-provenance`; no main merge or force push.

## Changed

- Task1 commit `690f10cd9a7f3ac9c7c9ac6f317b715adf708f64`: in
  `source/src/NativeHooks/camera_ref.cpp`, screen forward derives from the face
  projection of Hero minus camera position, with last-valid direction for a
  <0.2m projection. Walking determines the right-axis sign at >=20 votes/80%
  majority; fallback remains configured handedness. Jump logs include both
  positions and sign. History resets for a new hold/camera manager.
- Task2 commit `b48c0c3d515432f8070f2089aa4821b11ce3bf54`: all SetPosition calls
  in a frame share6m/s*frame_dt downward allowance, gated on stick>0.25 and
  landing age>0.3s. Consecutive-call gap>=2ms starts a frame; existing50ms dt cap
  remains. No upward replenishment; landings reset budget; neutral input revokes
  remainder. Original desired position is preserved exactly within budget.
  Bounded move samples include first/later calls and remaining allowance.
- `source/tools/test_face_control.py` compiles the actual pure production helpers
  with owned test positions/steps under ASan/UBSan; wired into `tools/test.sh`.
- `analysis/M11_FACE_CONTROL_20261111.md` records evidence limits and Task3's
  two-way decision table. This file and CLOUD_VERIFIED record validation/handoff.

Exact-build/pdata/hash guards, F8 kill, INI switches, default-OFF code defaults,
WS-only updater/isolation and mover editing0 remain. No Task3 landing fix, A
injection, body yaw, camera swing, charge-height or velocity/mover work added.
Wisdoms WALLSPRINT_INTERNALS.md consulted; no new runtime engine facts or shared
infrastructure changes, so no cross-project edit is required.

## Verification

Run from `source/`:

- `python3 tools/test_face_control.py`: PASS, position/camera-turn/degenerate axes,
  positive/negative/mixed handedness threshold and abstention; first/later downward
  calls, aggregate budget, neutral/landing guards, no replenishment and dt cap.
- `bash tools/build_windows.sh`: exit0 (third-party Capstone ignored-MSVC-pragma
  warnings only; production compilation succeeds with warnings-as-errors).
- `bash tools/test.sh`: exit0,38 PASS lines plus4 selector unittest cases.
- `bash tools/smoke_windows.sh`: exit0,7 PASS lines under Wine.
- `bash tools/test_hooks_windows.sh`: exit0,907 PASS /5 SKIP /17 UNAVAILABLE.
  No reruns, skipped steps or timing-test failures. Optional historical private
  captures/native-Windows evidence remain unavailable; these are not game passes.
- `python3 tools/package.py`: exit0; package CRC, exact three-member set and
  byte-for-byte newly built DLL equality independently checked.
- `git diff --check`: PASS. Tested source tree:
  `e19184f640e3f06e69f41add5ebd66a07b86d991`, appended to CLOUD_VERIFIED.

Detailed counts/hashes: `analysis/M11_CLOUD_VALIDATION_20261111.json`.
Generated package: `source/output/MSM2-WS-v0.1c48/MSM2-WS-v0.1c48.script.disabled`
(version/package0.1.73 unchanged as requested; deployment exposes the single
`MSM2-WS-v0.1c48.script`). Package SHA256:
`0d31f1e86fcedb80fdb7bf202a9f953c1bc8e34d137bb4a9b3b2bdc5c6597858`.
DLL SHA256: `be1d69d4f073241d03546b043b5785391e9c30b70c043363a33f4156993312b7`.
Generated artifacts remain build outputs; committed source reproduces them through
Update-WS. No install ZIP download or local game-drive mutation is needed here.

## NEED — owner, after publication

1. Run installed `MSM2-WS/Update-WS.cmd`; Overstrike: Install mods -> Run modded
   game. Normal SETPOS=1 run: wait ~20s in freeroam, WS -> stop3 times; walk the
   face up/down/left/right; face jump in all4 directions twice each, including
   after turning the camera; web zip in all4 directions. Check neutral stick does
   not slide and downward walking is not undone. Calibration requires some
   strong lateral-stick walking (>=20 eligible observations).
2. Task3 StepA is a separate run, required before choosing a landing fix. Exit,
   preserve the exact loaded WallSprint.ini (startup log identifies its path),
   set only `WALLSPRINT_WS_GRAVITY_SETPOS=0`, restart without Install mods again,
   wait ~20s in freeroam, and WS -> stop3 times. Report stands vs still falling.
   Exit and restore the original INI bytes afterward. Do not change mover0.
3. Return both complete `logs/MSM2-WS-v0.1c48-<timestamp>.log` files and videos
   with English titles identifying normal controls vs SETPOS0 stop. Logs live in
   `<game>/Mods Library/Mods-Developing/MSM2-WS/logs`. No raw log/video was supplied
   in this cloud task; only the committed M10z-r19 derived evidence was inspected.

Task3's conditional fixes remain unimplemented until the owner result. No claim
of improved gameplay, grounding, Windows installation or real-game acceptance.

Publication: implementation commits are already on the tracked branch (merge
`15a05b0c28737c0ba64214c6c0d77402828455c0` includes the concurrent documentation-only
`055c882` finish-response clarification). Successful push and ls-remote/local HEAD
match confirmed. The following validation-record commit changes only docs/analysis;
its publication is independently checked before the final response. Tested source
and runtime bytes are unchanged, so no second full pipeline is needed.

---
Historical results below are retained as history; M11 above is the current result.

# Result — V8 consumer thresholds accepted; c48 exact Update-entry discriminator implemented

2026-11-01. Active implementation branch: `codex/v01c20-edi-value-provenance`. No main merge.

## STATUS

**C47 `WallRun.this+0x250` RUNTIME CORRELATION RETAINED / V3-V7 SELECTED OWNER-CALLEE PRODUCER CHAIN EXHAUSTED WITHOUT A DIRECT WRITER / V8 PROVES TWO AUTHENTICATED FLOAT THRESHOLD CONSUMERS (`0.5` AND APPROX `0.71`) / C48 READ-ONLY EXACT UPDATE-ENTRY THRESHOLD COUNTER IMPLEMENTED WITH A DEDICATED NON-WRITER GATE / NO WRITE AUTHORIZED.**

## Accepted runtime evidence

c47 established:

- `WallRun.this+0x250` changes during verified WallRun;
- repeated negative pulses correlate in time with ordinary direction reversals and the later down-hold left/right oscillation;
- direct signed left/right-input semantics are unsupported because both reversal directions produced negative pulses;
- retained samples were mostly `0` to about `-0.208`, with only a tiny positive value near `+0.0057` before zero;
- field name, units, producer and writability remain UNKNOWN.

The c47 worker observer sampled asynchronously at about 100 ms, so short excursions between samples were not excluded.

## V3-V7 producer-path result

The bounded authenticated RCX-owner chain did not reveal a direct `owner+0x250` writer:

- Update: no direct write;
- `0x367DD10` / `0x29BD5F0`: no direct write;
- Path A `0x29C06F0`: no owner-relative access and no next direct call/tail lead;
- Path B `0x29C18B0`: one owner-preserving call `0x29C18D4 -> 0x308A0F0`;
- V7 `0x308A0F0`: 8 reachable instructions, no `owner+0x250` access, no next direct call/tail lead.

This chain is exhausted and must not be reopened without new evidence. This does **not** prove the field has no writer elsewhere.

## V8 consumer result — accepted

Owner returned `MSM2-WS-wallrun250-consumers-20261101-134046.json`.

Schema/result:

- schema `8`;
- `WALLRUN_0X250_AUTHENTICATED_UPDATE_CONSUMER_SLICES`;
- exact EXE and authenticated Update identities passed.

### Consumer A

- `0x142457D`: load file-backed initial `0.5f` from RVA `0x5303DE8` into `xmm11`;
- `0x1424585`: `vcomiss xmm11, dword ptr [rsi+0x250]`;
- `0x1424596`: `setb byte ptr [rbp+0x120]` with comparison flags still live.

For ordinary finite operands this local boolean is true when `this+0x250 > 0.5f`. Unordered/NaN also sets the relevant CF condition. The local boolean's semantic purpose remains UNKNOWN.

### Consumer B

- `0x14245FB`: load file-backed initial approximately `0.71f` (`0.7099999785`) from RVA `0x5337098` into `xmm0`;
- `0x142460E`: `vcomiss xmm0, dword ptr [rsi+0x250]`;
- `0x1424616`: `jae 0x142464F`.

For ordinary finite operands the branch is taken when `this+0x250 <= 0.71f`; the intermediate block is entered only when the field is greater than that threshold. That block has additional gates, calls `0x29BD5F0`, and later computes another boolean using a separate comparison against an initial `2.5f`. No semantic names are assigned.

Therefore both authenticated `+0x250` reads are **VERIFIED-STATIC threshold/control consumers**.

The numeric pair `0.5` / approximately `0.71` is compatible with angle/alignment/dot-product-style cutoffs, but that is only a HYPOTHESIS. V8 does not prove a dot product, angle, units, producer, or safe write semantics.

Detailed analysis: `analysis/WALLRUN250_V8_CONSUMER_RESULT_20261101.md`.

## c48 implementation

Runtime/package:

- `v0.1c48`;
- package `0.1.73`.

c48 retains c47 worker scalar observation and changes no gameplay write gate.

A pre-runtime review found that the old `ws_write_update_pre` callback is reached only through the writer bridge, which is correctly disabled when `ws_write_dispatch_enabled=0`. Enabling that writer gate merely to observe the field would have unnecessarily entered caller-unwind/argument-clone machinery and blurred the read-only boundary. That design was rejected before owner runtime use.

The final c48 design instead adds a separate atomic `ws_update_probe_enabled` gate used **only by the existing WallRun Update thunk**:

1. the Update thunk's initial local-callback gate includes `ws_update_probe_enabled` so CPU state is saved even when all writers are disabled;
2. after the existing source-lifecycle callback, the thunk checks `ws_update_probe_enabled` and directly calls local `ws_update_probe_sample(owner)` while the original native CPU state is preserved;
3. the old `ws_write_dispatch_enabled` check remains separate and OFF, so the writer bridge / `ws_update_prepare` path is not entered by c48;
4. the probe performs one guarded 4-byte `owner+0x250` read and updates atomics only;
5. the worker emits cumulative/final summaries and rechecks the two live threshold globals;
6. `ws_write_update_pre` remains the old no-op returning `0`, `ws_write_update_post` remains empty, and `ws_write_dispatch` remains empty.

Admission reads the two live consumer-threshold globals at RVAs `0x5303DE8` and `0x5337098`, records whether they match V8's file-backed bits `0x3F000000` / `0x3F35C28F`, and enables the dedicated probe only when the complete verified WallRun observation plan is admitted and both reads succeed.

Per exact pre-original Update callback, atomics count:

- total samples;
- read success/failure;
- field NaN vs non-NaN;
- consumer-A true condition (`field > threshold0` or unordered);
- consumer-B fallthrough condition (`field > threshold1` or unordered).

`VCOMISS` unordered handling is mirrored as NaN on either operand; infinities are not incorrectly classified as unordered.

No logging occurs in the native callback. No extra hook, child-pointer dereference, game function call, caller unwind, argument clone, field write, transform write, gravity write, or native-source write was added.

## Files changed for c48

- `source/src/msm2/actor_writer.cpp`
- `source/include/msm2/actor_writer.hpp`
- `source/src/msm2/hook_thunks.S`
- `source/include/version.hpp`
- `source/tests/wallrun250_threshold_probe_static.py`
- `source/tools/test.sh`
- `source/tests/request_presence_static.py`
- retained V7/V8 static tests updated for c48 version/package
- `source/mod/WallSprint.ini`
- `source/mod/presets/request_presence_read_only.ini`
- `source/mod/info.json`
- `source/tools/package.py`
- root/source `README_TEST.md`
- V8 analysis/docs.

## Validation status

Authored static contracts now pin:

- exact field offset `0x250`;
- exact V8 threshold RVAs and expected file bits;
- dedicated Update-only `ws_update_probe_enabled` gate;
- generic Init/Entry/Deinit thunks do not reference the new gate;
- direct probe callback occurs before the separate old write-dispatch check;
- guarded read through `msm2::readMemory`;
- no log call on the native Update callback;
- no `WriteProcessMemory` / remote-thread / context-write API;
- `ws_write_dispatch_enabled` is never set to `1` by c48;
- old `ws_write_update_pre` remains a no-op returning `0`;
- post callback remains empty and direct Actor writer remains inactive;
- c48/0.1.73 package/config/readme alignment.

The normal installed updater must still perform the repository's full Windows/WSL build, portable tests, smoke, hooks and package validation before runtime use. Do not claim a successful c48 build until that updater passes on the owner machine.

### c48 hooks-link fix (2026-11-04, test-only)

Owner updater run failed at `source/tools/test_hooks_windows.sh` line 22 (`actor_writer_smoke.exe` link): `undefined reference to msm2::readMemory(unsigned long long, void*, unsigned long long)`.

Cause: c48 added two guarded `msm2::readMemory` calls to `actor_writer.cpp` (live threshold read and `owner+0x250` probe read). `actor_writer_smoke.cpp` includes `actor_writer.cpp` directly and links without `sdk_bridge.cpp`; it stubbed only `writeLog`. `wallrun_runtime_smoke.cpp`, which links `actor_writer.o`, already supplies its own test `readMemory` and was unaffected.

Fix (test code only):

- `source/src/msm2/actor_writer_smoke.cpp`: adds a test-only `msm2::readMemory` with the same null/zero/overflow guard and same-process `ReadProcessMemory` contract as `sdk_bridge.cpp`. The smoke still never enables `ws_update_probe_enabled` or `ws_write_dispatch_enabled`; its existing hard-disabled-writer assertions are unchanged.
- `source/tests/wallrun250_threshold_probe_static.py`: regression check that this smoke defines the test-only `msm2::readMemory` and does not enable either gate or use `WriteProcessMemory`. Verified that it rejects the previous smoke source.

No production source, runtime behavior, read-only/c48 gate, MOD version (`v0.1c48` / `0.1.73`) or package metadata changed.

Cloud checks (system mingw-w64 g++ posix + clang for `guard.c`, Wine 64-bit):

- previous `actor_writer_smoke.cpp` reproduces the exact undefined-reference link error;
- fixed `actor_writer_smoke.exe` links and prints `PASS: Direct Actor writes hard-disabled ...`;
- `wallrun_runtime_smoke.exe` (links `actor_writer.o`) also links and passes;
- portable `source/tools/test.sh` passes completely.

The full owner toolchain `test_hooks_windows.sh` (later lines, capstone, other smokes) was not run in cloud; the owner updater remains the acceptance gate.

## Next runtime purpose

One ordinary WallRun sequence is sufficient:

right -> reverse left -> reverse right -> hold down until the known left/right oscillation -> end WallRun -> normal game exit.

No video is required unless behavior differs from the already documented sequence.

Acceptance requires:

- `wallrun_0x250_threshold_probe_admission complete_verified=1 admitted=1 update_probe_gate=1 write_dispatch_gate=0`;
- V8 expected threshold bits match at admission;
- live threshold rechecks remain unchanged;
- `read_fail=0`;
- no hook queue drops;
- for a run containing only the requested WallRun, compare `exact_update_pre_original_samples` with verified `Update=` count; a mismatch makes coverage partial;
- inspect both threshold counters.

If both counters are zero with complete coverage, the c47 correlated negative pulses did not activate either authenticated threshold consumer during this sequence. If either is nonzero, analyze that bounded crossing evidence next. Neither result authorizes a write by itself.

## 2026-11-04 — M1 experiment tooling prepared (no runtime change)

- Added `source/tools/dat1_config_fields.py` (read-only DAT1 field-struct walker) and `source/tools/build_wallrun_m1_experiment.py` with
  `source/tools/test_build_wallrun_m1_experiment.py` (synthetic tests, wired into `source/tools/test.sh`).
- Layout of owner speed config decoded: 10 field structs, packed data in entry order, u8 or float per flag; SettleSpeedMax/Min identified by
  alphabetical position (HYPOTHESIS). Verified against real owner file: 20 edits, Max>=Min in every pair.
- Steering builder self-checks against known offsets 0x218/0x219 and values; the owner steering file was not available in cloud, so the real
  steering package is not built yet.
- Docs: `DISTRIBUTION_RISKS.md` (new), `DEV_RULES.md`, `AGENTS.md` owner decisions, `CODEX_NEXT.md` rewritten (old copy archived), `PROJECT_STATE.md` current-position header.
- Not game-tested. Runtime v0.1c48/0.1.73 unchanged.
- 2026-11-04: real steering file (SHA matches vanilla pin) parsed; layout self-check passed (TurnSpeedFast/Slow at 0x218/0x219, values 100/75, TurnMaxDown=12 at 0x213; signed bytes use flag 0x04000010). Package `MSM2-WS-M1-DownLimit.zip` built (steering SHA256 `e12f8153...2d04`), delivered to owner outside Git. Field-order hypothesis now VERIFIED-STATIC for steering; speed names still HYPOTHESIS.
- 2026-11-04 runtime: M1 run accepted (see analysis/C48_M1_RUNTIME_RESULT_20261104.md); M1b package TurnMaxDown 90 only prepared (builder names stage by variant).
- 2026-11-04: M1b accepted (TurnMaxDown 90 only -> straight down). Added ws_assets.py + Update-WS hook (tests: test_ws_assets.py, test-workspace.py PASS). Not Windows-tested.
- 2026-11-04: sideways WR drifts down at TurnMaxDown 90 -> M1c (TurnGain 0) via ws_assets.TURN_GAINS; Update-WS now reloads asset modules after pull (first run after this commit still uses old engine: run twice). Tests PASS, not Windows-tested.
- 2026-11-04: Windows updater hooks stage failed once at watch_retirement_smoke.cpp:150 (`now()>=windows[0].end` after Sleep; same suite passed earlier). Test-only fix: wait loop until the real deadline (max 200 ms). Root cause = timer granularity is the likely explanation, not reproduced in cloud (no Windows/Wine build env); syntax checked only.
- 2026-11-04: second hooks failure was caused by my 3ee8fb8 fix (200 x Sleep(1) cap shorter than the up-to-1.5 s window). Replaced with re-sleep-until-deadline bounded by 5 s wall time. Built and ran watch_retirement_smoke under Wine in cloud (capstone from PyPI sdist): all 10 scenarios PASS/UNAVAILABLE as before; 3ee8fb8 version reproduces the --timeout failure; original version passes in cloud (owner's first failure = early Sleep return, environment-specific).
- 2026-11-04: same early-return deadline wait fixed in continuation_witness / production_witness_review / vch_search_identity smokes. Full build_windows.sh + test_hooks_windows.sh now run in cloud (mingw + Wine, capstone from PyPI sdist, decoder download skipped): rc=0, 907 PASS lines, through c71.
- 2026-11-04: M1c accepted by owner; M1 done. Next M2 (animation) step 1 = owner asset listing.
- 2026-11-04: M2a clip swap (sprint -> WallRun loop clip, Peter+Miles) added to ws_assets as optional inputs. Tests PASS. Not game-tested.
- 2026-11-04: M2a accepted (sprint clip plays, body upright). M2b: default INI re-enables native source override. Tests PASS. Version label unchanged (v0.1c48/0.1.73) to avoid touching version contracts.
- 2026-11-04: package.py policy/manifest aligned with M2b (ENABLE=1/OVERRIDE=1, native_source write true). package.py + release.py run in cloud on full Windows build: PASS.
- 2026-11-05: M3 data analysed; M3a TurnSpeedFast/Slow 255 added to ws_assets (TURN_SPEEDS). Tests PASS. Not game-tested.
- 2026-11-05: M3a rejected/reverted; M3b read-only WallRun.this direction-field scanner added (unit test + full cloud Windows build/hooks/package PASS). Version label unchanged.
- 2026-11-05: M3b found WallRun+0x240/+0x24C direction; M3c bounded tilt write added in pre-original Update callback (cloud full Windows build/hooks/package PASS). Not game-tested.
- 2026-11-05: M3c accepted (diagonal-up travel); M3d stick/WASD drive added (XInput dynamic load, wall-relative mapping, once-per-owner lateral calibration).
- 2026-11-05: XInput now loaded only inside Spider-Man2.exe; loading it in the Wine actor_writer_smoke left the process hanging (cloud hooks run timed out after that smoke).
- 2026-11-05: M3d accepted; drive write cap changed to per WallRun session. M4 acceptance sweep defined (CODEX_NEXT).
- 2026-11-05: cloud hooks run after the cap change failed once in native_source_override_smoke.cpp:238 (c10 real-thread diagonal race timing; smoke does not link actor_writer). Reran test_native_source.sh 3x: PASS 3/3. Known intermittent timing test; if the owner updater hits it, rerun Update-WS.
- 2026-11-05: M4 acceptance sweep all pass; stage 1 accepted. Next M5 camera (config decode first).
- 2026-11-05: M5 step 1 camera config decode: no roll field; next reference/scan.
- 2026-11-05: ActorRelativeCamera strings reviewed (research only); M5a combined owner test defined.
- 2026-11-05: M5a result recorded; offline find_camera_refs.py locator added (self-tested on synthetic PE).
- 2026-11-05: M5b own camera hook (entry record thunk, WS-only +0x304) + camera-forward scan added. Cloud build OK; hooks/package run in progress at commit.
- 2026-11-05: M5b accepted; M5c camera-relative stick mapping with ground handedness calibration added.
- 2026-11-05: M5c calibration relaxed (handedness never completed in first run); build+package PASS.
- 2026-11-05: +0x1E0 rejected as camera forward; combined forward/sideways ground scan with auto-accept added.
- 2026-11-05: camera forward +0xD34 accepted and hardcoded; camera forward latched per stick press. Build PASS; hooks run in progress at commit.
- 2026-11-05: M5c-r4: camera-forward latch dropped for 1 s after WS camera engage and re-taken on >45 deg stick change. Build PASS; hooks run in progress at commit.
- 2026-11-05: M5c-r4 cloud hooks run PASS (exit 0) and package PASS.
- 2026-11-05: M5c-r5: camera-forward latch removed (live +0xD34), singular-view hold, wallrun_m5c_map 2 Hz diagnostic. Build PASS; hooks run in progress at commit.
- 2026-11-05: M5c-r5 cloud hooks run PASS (exit 0) and package PASS.
- 2026-11-05: M5c-r6 diagnostics: vanilla reversal event log and read-only camera axis scan near +0xD34. Build PASS; hooks run in progress at commit.
- 2026-11-05: M5c-r6 cloud hooks run PASS (exit 0) and package PASS.
- 2026-11-05: M5c-r7: camera up (+0xD44) assists wall-plane forward; reversal-frame WallRun state diagnostic. Build PASS; hooks run in progress at commit.
- 2026-11-05: M5c-r7 cloud hooks run PASS (exit 0) and package PASS.
- 2026-11-05: M5c-r8: orientation per-session write cap 4096 -> 262144 (long WS turned upright); camera side axis for screen-forward during camera roll. Build PASS; hooks run in progress at commit.
- 2026-11-05: M5c-r8 cloud hooks run PASS (exit 0) and package PASS.
- 2026-11-05: M5c-r9: short ctx_wallrun_inactive gaps (<=3 s, identical native WallRun identity) hold instead of hard-closing orientation. Build PASS; hooks run in progress at commit.
- 2026-11-05: M5c-r9 cloud hooks run PASS (exit 0) and package PASS.
- 2026-11-05: M5c-r10: WallRun observer resumes a timeout-closed session on same-owner Update (game stall); ctx-gap hold 10 s. Build PASS; unit/hooks run in progress at commit.
- 2026-11-05: M5c-r10 cloud unit tests (tools/test.sh) PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-05: M5c-r11: orientation entry forward falls back to projected actor up/right (head-on swing into wall refused entry). Unit tests updated; build PASS; unit/hooks run in progress at commit.
- 2026-11-05: M5c-r11 cloud unit tests (test.sh, test_reversal_heading.sh) PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-05: M5c-r11 accepted (10/10 sessions verified Deinit exit; no upright after swing entry).
- 2026-11-05: M5d-1 turn-around diagnostics: input stack/PE import scan, game override samples with camera axes. Build PASS; unit/hooks run in progress at commit.
- 2026-11-05: M5d-1 cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-05: M5d-1 analysed (no stick/camera formula fits; game holds a lateral run direction). M5d-2 direction-slot sign counters added. Build PASS; unit/hooks run in progress at commit.
- 2026-11-05: M5d-2 cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-05: M5d deferred (one-sign events only). M5e-1 camera-distance diagnostic at WS entry added. Build PASS; unit/hooks run in progress at commit.
- 2026-11-05: M5e-1 cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-05: M5e-1 analysed (+0xD54 camera position; dive at end of 0.25 s orientation rotation). M5e-2: WS camera engage delayed 1000 ms. Build PASS; unit/hooks run in progress at commit.
- 2026-11-05: M5e-2 cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-05: M5e-2 rejected (dive independent of rotation; pitch carry-over hypothesis). M5e-3: delay reverted, read-only camera pitch-slot scan. Build PASS; unit/hooks run in progress at commit.
- 2026-11-05: M5e-3 cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-05: M5e-3 run produced no camera diagnostics; M5e-3b status line added. Build PASS; unit/hooks run in progress at commit.
- 2026-11-05: M5e-3b cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-05: M5e-3b found the recorded camera manager was a non-live instance (+0xD34 zero). M5e-3c: thunk caller ring + worker live-camera selection. Build PASS; unit/hooks run in progress at commit.
- 2026-11-05: M5e-3c cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-05: M5e-3c camera selection accepted; M5e-3d pitch scan uses camera->hero view line and reports row/view-line dots. Build PASS; unit/hooks run in progress at commit.
- 2026-11-05: M5e-3d cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-05: M5e deferred (+0xD24..+0xD54 likely the actor-relative reference frame, not the rendered camera). M6a natural turning: 600 deg/s in-plane turn rate. Build PASS; unit/hooks run in progress at commit.
- 2026-11-05: M6a cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-05: M6b facing follows commanded travel; M6c ground sprint turn-rate histogram (read-only). Build PASS; unit/hooks run in progress at commit.
- 2026-11-05: M6b/M6c cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-05: M6d WS camera framing config patch (ground traversal offsets) in ws_assets; test_ws_assets PASS (synthetic + real vanilla file patch verified: 14 bytes). Python-only change.
- 2026-11-06: M6e: WS turn rate 400 deg/s (ground measured); read-only camera framing comparison (ground vs WS). +0xD44 = camera forward. Build PASS; unit/hooks run in progress at commit.
- 2026-11-06: M6e cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-06: M6e framing measured (WS camera closer/lower, not following travel). M6f: WS camera config uses standard Offset* values. test_ws_assets PASS; real-file patch verified. Python-only.
- 2026-11-06: M6g: uniform WS camera offset (4.5 m any pitch); bounded camera yaw-follow experiment (rows rotate toward travel, 90 deg/s). Build PASS; unit/hooks run in progress at commit.
- 2026-11-06: M6g cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-06: M6h: WS speed parity MoveSpeedFast 16->9 (measured WS 16 m/s vs ground 9-10) and camera height Y=1 m, pivot 1.55. Python tests PASS. Config-only.
- 2026-11-06: M6i steady straight-line speed diagnostic (ground vs WS). Build PASS; unit/hooks run in progress at commit.
- 2026-11-06: M6h/M6i cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-06: M6i: MoveSpeedFast rejected as WR speed (WS faster at 9). M6j: WS camera distance Z -3.0 (measured WS 6 m vs ground 4 m). test_ws_assets PASS. Config-only.
- 2026-11-06: M6k WS camera Z -2.5 (measured WS ~4.5 m vs ground ~4.0 m). test_ws_assets PASS. Config-only.
- 2026-11-06: owner requirement recorded: per-player ModSettings presets for distance/speed etc.; M6 searches defaults (FEATURE_ROADMAP).
- 2026-11-06: M6l: camera framing split by travel direction (up/side/down) to separate speed lag from pitch-dependent camera behavior. Build PASS; unit/hooks run in progress at commit.
- 2026-11-06: M6l cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-06: M6l: off-center 36-44 deg only when running down (speed similar) -> M6m camera aim correction toward hero pivot (90 deg/s, 5 deg deadband). Build PASS; unit/hooks run in progress at commit.
- 2026-11-06: M6m cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-06: M6n: WS camera PivotHeight 0 (world-up pivot made distance depend on travel direction), Z -3.5. test_ws_assets PASS. Config-only.
- 2026-11-06: M6o: WS camera auto-centering (follow+aim) default OFF via WALLSPRINT_CAMERA_AUTOCENTER=0. Build PASS; unit/hooks run in progress at commit.
- 2026-11-06: M6o cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-06: M6p: vanilla follow-camera centering experiment (herofollowcamconfig VelocityFollowData.Enabled=false); follow camera configs decoded. test_ws_assets PASS. Config-only.
- 2026-11-06: M6p rejected/disabled; M6q WS camera yaw hold when auto-centering is off. Build PASS; unit/hooks run in progress at commit.
- 2026-11-06: M6q cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-06: M6q rejected (camera rows are recomputed output; M6g/M6m effect reinterpreted as vanilla). M6r read-only reference-setter capture hook (0x3350220). Build PASS; unit/hooks run in progress at commit.
- 2026-11-06: M6r cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-06: M6r: setter block = [start right, wall normal, current hero right]; M6s yaw lock replaces current right with the session-start right (pinned SHA). Build PASS; unit/hooks run in progress at commit.
- 2026-11-06: M6s cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-06: M6s rejected; M6t setter preserve flags (R9|=3) for auto-centering off. Build PASS; unit/hooks run in progress at commit.
- 2026-11-06: M6t cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-06: M6t rejected; M6u climb follow camera velocity-follow off (config experiment); offline dump_camera_code.py added. test_ws_assets PASS.
- 2026-11-06: setter disassembled (rdx fwd, r8 up, r9 flags; view angles mover+0x2CC/+0x2D0). M6v angle hold for auto-centering off. Build PASS; unit/hooks run in progress at commit.
- 2026-11-06: M6v cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-06: M6v installed but mostly bypassed (GetLastInputInfo manual 85%); M6w right-stick-only manual detection. Build PASS; unit/hooks run in progress at commit.
- 2026-11-06: M6w cloud unit tests PASS, hooks run PASS (exit 0), package PASS.
- 2026-11-06: M6w accepted by owner (WS auto-centering off works).
- 2026-11-06: cloud full suites incl. smoke_windows.sh PASS on source tree 261c554503a9aa11c256b23fa21ca4cd0db1cd0d (cloud env needed a UTF-8 locale and wine path links; no repo change). Listed in docs/CLOUD_VERIFIED.txt.
- 2026-11-06: M7a mouse look detection (WH_MOUSE_LL, physical moves) for the camera angle hold; M7 prep: ws_settings.hpp + WallSprint.ini [WallSprintSettings] + docs/SETTINGS.md (turn rate, mouse/stick manual thresholds). Build in progress.
- 2026-11-06: M7a/M7-prep cloud full suites PASS (test.sh, smoke, hooks, package) on source tree dfd7e04ec6f653e46deb364fac18273c96b63477; listed in CLOUD_VERIFIED.
- 2026-11-06: M7a accepted (mouse look). M6x WS-exit camera diagnostic added.
- 2026-11-06: M6x cloud full suites PASS on tree 8dc46c192ffc404b328109897c8e0bce035668b8 (listed). Wisdoms updated: MSM2-Wisdoms main 97cb80d (camera/config/input engine facts, WS milestone).
- 2026-11-06: M6x analysed (camera follows the hero's fast upright return); M6y 700 ms exit blend of the camera reference up.
- 2026-11-06: M6y cloud full suites PASS on tree 5b7aa310078a69be3e8c51b00ff45769392cf978 (listed).
- 2026-11-06: M6y rejected (blend rarely triggered); M6z rate-limited camera up (150 deg/s) for entry and exit.
- 2026-11-06: M6z cloud full suites PASS on tree a98075fe490354e09e9fff64f70e2d6f7355e596 (listed).
- 2026-11-06: M8a WS jump clip swap (ground sprint jump -> 7 sideways WR jump clips), tooling only, no native change. Plan/decision table: analysis/M8_JUMP_PLAN_20261106.md. Charge jump clip names pending (owner search).
- 2026-11-06: M8a cloud full suites PASS on tree 17a3e13322b8e252f4a1b288069a6e5bb2b2c50c (listed).
- 2026-11-06: M8a accepted (sprint jump clip plays for Peter/Miles). M8b: WR jump config YBoost 0 + read-only WS_JUMP_TRACE (analysis/M8_JUMP_PLAN_20261106.md, risk D21).
- 2026-11-06: M8b cloud full suites PASS on tree 2d004a93f4f24554563c4e511ba3612bb1d018ba (listed).
- 2026-11-06: M8b A/B: YBoost = world-up boost at WR jump-off (VERIFIED-RUNTIME). M8c: WS-only in-memory YBoost 0 (scan + restore), file patch disabled (D21 closed, D22).
- 2026-11-06: M8c cloud full suites PASS on tree 152a3c6512f6c3f3d6d2673d0962c809fd73f72f (listed).
- 2026-11-06: M8c scan timed out (no write). M8c-r2 faster scan; cloud full suites PASS on tree ae64bb50177898f6e121f6c0c0f2d0c563c5c378 (listed).
- 2026-11-06: M8c-r2 scan timed out again; M8c-r3 linear resident-only scan, cloud full suites PASS on tree 7e9c56f2170927140ab7f9ef46b98cef54661fa9 (listed).
- 2026-11-06: M8c-r3 scan finished, no raw block. M8c-r4 mapped/readonly + float-pair dump; cloud full suites PASS on tree a98077cd1719e503356d479aa62ac3d331f6dc74 (listed).
- 2026-11-06: M8c-r4 found the runtime float layout. M8c-r5 WS-only YBoost write on it; cloud full suites PASS on tree cbe9176e8733abfd3d951d699754767b1adbd8d4 (listed).
- 2026-11-06: M8c-r5 WS-only YBoost write VERIFIED (scan accepted, WS jumps no upward boost). M8d read-only jump press/release timing (WS_JUMP_INPUT).
- 2026-11-06: M8d cloud full suites PASS on tree e7810c3e1afee67d15e61d06e9b9e5822be7e8c0 (hooks suite re-run: first run hung in orientation_trace_smoke, which links no changed file).
- 2026-11-06: M8d: WS jump fires on press (VERIFIED). M8e read-only: XInput pass-through hooks (calls/rumble) + ground charge hold-vs-rise measure.
- 2026-11-06: M8e cloud full suites PASS on tree 9648d16db9f5471ad2b5310fce83279a6d12e927 (listed).
- 2026-11-06: M8e: vanilla charge curve measured (threshold ~0.5-0.8 s, ~28-39 m); xinput9_1_0 not the pad path. M8f: hooks on all XInput DLLs + module list.
- 2026-11-06: M8f cloud full suites PASS on tree 698066c1d22e6b63aa614ab08fa0a855af68ab9f (listed).
- 2026-11-06: M8f: XInput polled ~16/s, no XInput rumble; charge curve refined. M8g: hide A from XInput during WS (route test).
- 2026-11-06: M8g cloud full suites PASS on tree 681ba54acabf8720552979b1985acd03d24f338d (listed).
- 2026-11-07: M8g: XInput is not the gameplay pad path (VERIFIED). M8h: WGI Gamepad reading/vibration hooks + A hold-back test.
- 2026-11-07: M8h cloud full suites PASS on tree eb4ac4e1ec3fa17bd68e7a4d3b4666909ae2e7b6 (listed).
- 2026-11-07: M8h: WGI hook not installed (no gamepad visible to our query); jump still fires without XInput A. M8i: Raw Input / hid.dll call counting.
- 2026-11-07: M8i cloud full suites PASS on tree fff9e62801385868a68da52e3476ed2d3a093ff1 (listed).
- 2026-11-07: M8i: gameplay pad = WGI GetCurrentReading, rumble = WGI put_Vibration (VERIFIED). M8j: WS charge jump v1 (hold-back + Speed scaling).
- 2026-11-07: M8j cloud full suites PASS on tree c91f417c46a76e0e27dcedbac0324602301e7ba6 (listed).
- 2026-11-07: M8j hold-back did not engage; M8j-r2 signed WS check + per-press diagnostics; cloud full suites PASS on tree 5e16a623b9087f972a7fb875c5add88ce59bf8b6 (listed).
- 2026-11-07: M8j-r2 found the edge-detection bug; M8j-r3 fix; cloud full suites PASS on tree 0bb089ace31c160bfe0f740252ef2ad4ed3de37e (listed).
- 2026-11-07: M8j-r3 charge hold-back VERIFIED; Speed* scaling does not set the launch (capped ~22 m/s). M9a read-only hero velocity field search.
- 2026-11-07: M9a cloud full suites PASS on tree 943fc4010241dd1390c458f977ff7d6b6a1802a0 (listed).
- 2026-11-07: M9a velocity candidates [hero+0xBA0]+0x7FC / [hero+0xAE8]+0x1E0 (0.92/0.90). M9b bounded velocity write on WS charge release.
- 2026-11-07: M9b cloud full suites PASS on tree b63f07b3cbffe0593270d7982ed258393cae74f0 (listed).
- 2026-11-07: M9b: slot 1 is not the velocity source; slot 0 untested (check too strict). M9c: slot 0 test + RT held during charge (vanilla-like release).
- 2026-11-07: M9c cloud full suites PASS on tree 115f6783fb1077b1138567603107121758c93ba2 (listed).
- 2026-11-07: M9c: RT+A release VERIFIED; both velocity candidates rejected. M9d: charge scales Speed/GenBoost/InSpeedMax.
- 2026-11-07: M9d cloud full suites PASS on tree e750dd98d8bbade16aa653c915e4ff66d657f204 (listed).
- 2026-11-07: M9d: charge jump ~2x speed, mostly along the wall. M9e: per-charge field attribution (InSpeedMax/Speed/GenBoost).
- 2026-11-07: M9e cloud full suites PASS on tree 7b0cfe8cbdb365256c24d38828f6504d4fa7cbcb (listed).
- 2026-11-07: M9e: no single config field aims the charge along the normal. M9f: two-level velocity search + bounded +4 m/s fall probe.
- 2026-11-07: M9f cloud full suites PASS on tree af795a64f06b830ab021a49816abdadda20fa981 (listed).
- 2026-11-07: M9f: 3 probes, field 0x4e4 object rejected. M9g: alias skipping, faster probes, 2-sample effect.
- 2026-11-07: M9g cloud full suites PASS on tree c6be2e8764770fdf83b1772a15de55756aeccfd3 (listed).
- 2026-11-07: M9g probes inconclusive (+-3 noise). M9h: +15 m/s probe, landings discarded.
- 2026-11-07: M9h cloud full suites PASS on tree 639b5c52397001acddd91dd28fc780e06fedae98 (listed).
- 2026-11-07: M9h: velocity search within two pointer levels closed (no writable source). Probe off (INI 0).
- 2026-11-07: probe-off tree cloud full suites PASS (0382e89fb0d1a411e47de850abb16d8234b821dd, listed).
- 2026-11-07: owner requirements recorded (FEATURE_ROADMAP). M10a: gravity chain discovery (read-only) + sprint-charge clip identification.
- 2026-11-07: M10a cloud full suites PASS on tree 6eded085af2d833d87de5fcd9d5a33c191695b92 (listed).
- 2026-11-07: M10a: no gravity-like chain; sprint charge ~7-10 m (separate jump). M10b: log all chains, test stand_chargejump_fwd.
- 2026-11-07: M10b cloud full suites PASS on tree 3b37c482fa47b53d1a43a6b8416ebf12cdd435a7 (listed).
- 2026-11-07: M10b: stand_chargejump_fwd = sprint charge launch clip (VERIFIED); gravity-orientation block seen. M10c: bounded gravity-toward-wall test after WS jumps.
- 2026-11-07: M10c cloud full suites PASS on tree e2b8bbedbe22466724624560f968caeac1c1a613 (listed).
- 2026-11-07: M10c broke WS (worker stall from the gravity search; zero-normal write). M10c-r2: search on its own thread, normal check.
- 2026-11-07: M10c-r2 cloud full suites PASS on tree 5124508807b6d13a55076ed897b1ae257e730a53 (listed).
- 2026-11-07: M10c-r2: WS fixed; gravity block not found. M10d: orientation re-aims on moderate wall-normal changes instead of closing.
- 2026-11-07: M10e: SetGravityVector pass-through observer (identity-checked) feeding the gravity test.
- 2026-11-07: M10d+M10e cloud full suites PASS on tree c185298937b5a6b5fbb8c903c3d0c6f9ac3f9ad5 (listed).
- 2026-11-07: M10d accepted (WS follows uneven walls). M10e: gravity block = hero gravity orientation (up), zeroes motion along it, no pull. M10f: block during the whole WS, vanilla YBoost.
- 2026-11-07: M10f cloud full suites PASS on tree c4e1c7807d5896c5dc00d41c4de37be5136e4921 (listed).
- 2026-11-07: M10f: gravity block = orientation/up only (jump and force use world up); still-stand in WS pose observed. M10g: scan for (0,-g,0) gravity force vectors.
- 2026-11-07: M10g cloud full suites PASS on tree 8e5d983fa47ff0a1660bebdde5a735fd0b16cbee (listed).
- 2026-11-07: M10g gravity-vector scan inconclusive (too many (0,-g,0) triples). M10h: SetGravityVector MinHook status diagnostics.
- 2026-11-07: M10h cloud full suites PASS on tree ba230c696460c84a264856ac7cef01613aa2bf1a (listed).
- 2026-11-07: M10h: MinHook cannot hook SetGravityVector (VEX prefix). M10i: exact-prefix manual hook (Wine-tested).
- 2026-11-07: M10i cloud full suites PASS on tree bfb672581cf1771b11d860d18e7548ee06aa3372 (listed).
- 2026-11-07: M10i: SetGravityVector hook works (340 calls/s, 13 blocks, input = up). M10j: per-block counts + setter input substitution for the hero block.
- 2026-11-07: M10j cloud full suites PASS on tree 2f89e382375d70007da28162329238764c94379e (listed).
- 2026-11-07: M10j: hero block dropped (non-vanilla), no test. M10k: sticky hero block, log the game's hero up inputs.
- 2026-11-07: M10k cloud full suites PASS on tree 7a5ca3286f2be6e50a1cae546513a7fd91cf4a77 (listed).
- 2026-11-07: M10k: chain block was not a setter block. M10l: identify the hero block by the first non-vertical setter up (wall crawl).
- 2026-11-07: M10l cloud full suites PASS on tree 4cd2f27bf4cb3e6b6c44994c661d0f48587a9fdc (listed).
- 2026-11-07: M10l: WALL GRAVITY ACHIEVED (pull + orientation, wall-to-wall). M10m: normal freshness = current WS session.
- 2026-11-07: M10m cloud full suites PASS on tree 5a5d1cffe06e356d5a66164f9106589fda569b1b (listed).
- 2026-11-07: M10m accepted (no vanilla WS jumps, hero id by WS). M10n: hold wall gravity until wall/ground/stop or 3 s.
- 2026-11-07: M10n cloud full suites PASS on tree f5fe48543a148cebf8726dbf2b0049abcf8de203 (listed).
- 2026-11-07: M10n videos: slow ground reset, mid-air drops, camera reset, direction flip. M10o: hold armed during WS, WallRun normal, landing by vertical-speed stop, WS camera kept.
- 2026-11-07: M10o cloud full suites PASS on tree a22e5a2964dd650d1a4eb607fc67107bdbae865b (listed).
- 2026-11-07: M10p: ground contact via game setter, 8 s hold + 2 s blend back, swing keeps hold, L3 gravity lock, camera re-centering in air.
- 2026-11-07: M10p cloud full suites PASS on tree d603245b56845a8cafbac67c0eb3074bceeb919c (listed; first push had a build error, fixed).
- 2026-11-08: M10q: wall gravity by per-frame Transform::SetPosition correction (WALLSPRINT_WS_GRAVITY_FORCE=1), per-frame smooth gravity return, landing/contact/stall ends, L3 stand (stick neutral until re-pressed). Cloud suites PASS on tree 3b36c6ac7e6033bd9bd076277e4f2b5b76dd5bbb (hook suite rerun after one orientation_trace_smoke timeout).
- 2026-11-08: M10r: SetPosition leaf admission + guarded readback, direct-store fallback; force only when the game treats the hero as airborne; lock not ended by RT release; stalled only with force; wall stand/walk clip mapping (7 vanilla ground clips -> 109 crawl paths). Cloud suites PASS on tree 3c7c5441729bdf1c7aa4e5e2e309e22c1601d958.
- 2026-11-08: M10s: force on its own ~500 Hz thread (setter calls are bursts), direct Transform+0x30 route; no force while locked; lock ends off-wall (>1.5 m); stalled only after force ticks; crawl stand clip mapping off. Cloud suites PASS on tree df9fd3c53392528dfd759315f44aa16be8663703.
- 2026-11-08: M10t: wall-normal launch from the released jump height (normal 1.8 m, charge 15-39 m), force paused during WallRun updates, wall contact ends hold after 150 ms. Cloud suites PASS on tree 415bf1df49553b53e20e4e85fb6681d806358b92.
- 2026-11-08: M10u: charge along normal 4-12 m, 1.5 s wall landing hold, landed_velocity off under force, hero vertical velocity search + per-hold candidate write test. Cloud suites PASS on tree 36e6f0f45132f244f2a9dad9b74a4af23a3e28b3.
- 2026-11-08: M10u-r2: velocity search checks continue across holds (phase 1 kept), wider tolerances + change-consistency check. full suites PASS on tree fe6369fbe780bef30a14d77163ef9bc5e0cc283d (hook suite passed on the 4th run; earlier runs failed only the native_source_override_smoke timing assertion, unrelated file, flaky after container restart).
- 2026-11-08: M10v: launch-model fallback removed (fast-flight bug), velocity search by fall-rate rule (no estimate). Tree 7b39e95289e766f6595d60f1135ca453cd871c43: build, test.sh, smoke, package PASS; hook suite PASS except native_source_override_smoke timing assertion (fails 3/3 in this container, does not link the changed file; rest PASS with that step skipped).
- 2026-11-08: M10w: landing plane from the last on-wall WS position; velocity sweep resumes across holds over the whole address space. Tree 4a5dc3ea3c8aed0d3efe2d2fa799e1955d821db2: build, test.sh, smoke, package PASS; hook suite PASS with only the native_source step skipped (that timing test fails in this container, does not link the changed file); one full hook run hung in orientation_trace_smoke (known intermittent).
- 2026-11-08: M10x: landing plane = WallRun wall point (owner+0x338), velocity sweep off by default; Smooth-video analysis corrected per owner. Tree 8bfd9f41ec912072d2b28d0a117a98e3fadb323c: build, test.sh, smoke, package PASS; hook suite PASS except the native_source_override_smoke timing test (fails in this container, links no changed file).
- 2026-11-08: M10y: restore hold-start resets swallowed by a comment (jump 9 cause), contact flag per hold, wall hold until new WS / A / 30 s, jump_no in log. Cloud suites PASS on tree e1551285ad38bd16b3fd5d6c7877e67803242b7f (full hook suite).
- 2026-11-08: M10z: L3 lock cancelled; WS face stays the ground until a new face or B (Xbox B, 1 s smooth return; owner corrected A -> B); stalled/8 s/30 s ends removed. Cloud suites PASS on tree 5ec94c3107d77418d90e05d096ab1259d7896012 (full hook suite).
- 2026-11-09: M10z-r3: wall pin uses the game's own position, undoes only >0.1 m world-y drops, keeps -0.05..0.6 m from the wall. Cloud suites PASS on tree f337454abe5c90ac34337b76fecd9b13d7e7b00c (full hook suite).
- 2026-11-09: M10z-r4: A jumps off the face (pin cap released, 1.8 m normal launch); drop undo skipped while walking + face-move diagnostic; WS stop gives a small hop into the face-as-ground mode. Cloud suites PASS on tree ff5bdc6305b26fabeaced0a1f953fff3a67bfff8 (full hook suite).
- 2026-11-09: M10z-r5: WS stop pushes 0.9 m off the face for 0.25 s then lands (replaces the A injection); per-hold samples + face-jump samples. Walking snag found to be game-side (no store corrections while walking). Cloud suites PASS on tree 97830dc38dbc6835a3459bd2a5dbe82c15d0b719 (full hook suite).
- 2026-11-09: M10z-r6: stop push at every non-jump hold near the face; downward steps undone for 1.5 s after a landing (no slide while the stick is held). Cloud suites PASS on tree e9087b13f8ff5292c46c2c1ad8ce735142f6597d (full hook suite).
- 2026-11-09: M10z-r7: WS camera re-engaged on the current camera manager during a gravity hold (camera_manager_changed returned it to vanilla). Cloud suites PASS on tree b50d8d69e40551cfd38ab30e3978337b194729e3 (full hook suite).
- 2026-11-09: M10z-r8: camera manager kept during a gravity hold (30 m live check dropped it); one-time code capture of the position writer and callers for the jitter trace. Cloud suites PASS on tree 0bcc828de8c5bedf4c640b1fd67d21ee02b52ac4 (full hook suite).
- 2026-11-09: M10z-r9: wall gravity driven through the hero mover (RVA 0x3519E10 desired position; collision kept), velocity-offset diagnostic; code trace: 0x2CFC900 = Transform::SetPosition. Cloud suites PASS on tree be7d97ef92b19abe18438d9853d94b5c17d917c9 (full hook suite).
- 2026-11-09: M10z-r10: mover editing off (hero mover not per-frame in holds; it idled the thread), diagnostic call intervals; the air A action no longer ends the kept gravity. Cloud suites PASS on tree 2bf42332421026f0dd1a2709789297173d42cfca (full hook suite).
- 2026-11-09: M10z-r11: fallback plane at the estimated wall, B stops position stores at once (no fall-through), air A replaced by a face-plane dash along the camera forward. Cloud suites PASS on tree 56dc59af1ef07a185c971b42189d4b0aab43a602 (full hook suite).
- 2026-11-09: M10z-r12: no store without a correction (the race that caused the face snag; owner irregular smooth run), air dash only on a new A press while airborne. Cloud suites PASS on tree 1fd537d35c08c83a2335337bde50bbd8a3559685 (full hook suite).
- 2026-11-09: M10z-r13: face jumps game-native (no unpin/launch/dash; 0.6 m cap removed), WS-jump air dash uses the hero facing. Cloud suites PASS on tree 497caa9290bdfb4d74bdea74def013b6f0785a3b (full hook suite).
- 2026-11-09: M10z-r14: face jump uses the game's arc rotated into the face frame (no roof ratchet), dash along the face walking / WS travel direction (also in face jumps). Cloud suites PASS on tree 1cf166ea5fae471bcdbb7d67c19a1e8752c05383 (full hook suite).
- 2026-11-09: M10z-r15: hero position computed inside Transform::SetPosition (game thread, no race/flicker), face jump only from the face, stick hidden during face jumps with the takeoff walking velocity kept. Cloud suites PASS on tree 189d70b3826c29c68e664822973f0f81cf5f50cb (full hook suite).
- 2026-11-09: M10z-r16: every SetPosition call processed (same-frame calls reuse the correction), face jump rotates the full game step incl. its air control and A action, takeoff walk velocity unrotated, own dash disabled. Cloud suites PASS on tree 883e103a7e8ef1b910f498eb0537739f6ca01761 (full hook suite).
- 2026-11-09: M10z-r17: per-call drop undo on the face (slips), face jump = game arc along the normal + own stick/camera air control, face-jump step diagnostic; r17b web-zip redirect onto the face. Cloud suites PASS on tree d5c93d768e11e831c3470402f29af8644fbeff9d (full hook suite).
- 2026-11-09: M10z-r18: face jump fully modelled with the verified WS camera mapping, web zip impulse on A, downward motion on the face limited to walking speed. Cloud suites PASS on tree 77befdbff4f07e00c2ddc92acff66f5a6fbd58dd (full hook suite).
- 2026-11-11: M10z-r19: no false landing 0.87 m off the face after the stop (mover-only rule), face jump direction from the stick via the verified camera mapping, face-jump input log. Cloud suites PASS on tree bfdadbae6971325cc8ae2ac5f7b932326de96bb1 (full hook suite).
- 2026-11-11: M10z-r19 owner result analysed (analysis/M10Z_R19_RESULT_20261111.md): screen axes 90 deg off in the face state, downward walking always undone, stop keeps the game's fall state. No code change; next task M11 written to docs/CODEX_NEXT.md for Codex (old CODEX_NEXT archived).
- 2026-11-11: M11 owner result analysed (analysis/M11_OWNER_RESULT_20261111.md): task 2 accepted; camera manager position stale in the face state (direction source invalid); stop failures rest 0.56 m off the wall. No code change; M12 written to docs/CODEX_NEXT.md for Codex.
- 2026-11-11: M12 owner result analysed (analysis/M12_OWNER_RESULT_20261111.md): stop succeeds 3/3 with triple landing, re-approach loop every 0.4 s away from the hold start, walking-down steps clipped by the 6 m/s budget, jump direction consistent with walking but slow, zip mapping unstable. Owner: stop stable, remove its jerks, other items in parallel. No code change; M13 written to docs/CODEX_NEXT.md for Codex.
- 2026-11-11: M13 owner result analysed (analysis/M13_OWNER_RESULT_20261111.md): stop lands once but ends in the crawl (no air phase for the game), walking-down hitch caused by a 2 ms frame boundary (fall guard dt ~2 ms), zip uses a wrong frozen theta, hovering past the wall edge from the infinite plane clamp. No code change; M14 written to docs/CODEX_NEXT.md for Codex.
- 2026-11-12: M14 owner result analysed (analysis/M14_OWNER_RESULT_20261112.md): facing and walking-down lag solved; gravity applied twice in face air (jump 0.9 m/0.33 s, stop hop 0.2 s -> crawl), standing-jump zips used the wrong 2 s mapping, snapshot coverage insufficient. No code change; M15 written to docs/CODEX_NEXT.md for Codex.
- 2026-11-12: M15 owner result analysed (analysis/M15_OWNER_RESULT_20261112.md): stop stands (hop 0.42 s) but shifts ~1 m, jump arc correct, body still turns in later jumps/zips, unsteady walking pairs give wrong standing-jump/zip directions, walk-off: the game falls in world down and the guard/proxy kept the hero hovering. No code change; M16 written to docs/CODEX_NEXT.md for Codex.
- 2026-11-12: M16 owner result part 1 analysed (analysis/M16_OWNER_RESULT_PART1_20261112.md): walk-off release fired on the face after a face-jump landing (game kept its fall state) and moved the hero through the face; stop hop apex 0.29-0.55 m -> crawl; snapshot full coverage, 0 candidates. No code change; waiting for part 2 log before M17.
- 2026-11-12: M16 owner result part 2 analysed (analysis/M16_OWNER_RESULT_PART2_20261112.md): genuine walk-offs fall along the face gravity but start ~0.7 s late and the camera stays behind; zips use stale walking pairs. M17 written to docs/CODEX_NEXT.md for Codex (contact probe, faster detection, 0.8 m stop hop, live camera mapping check, camera-followed position search).
- 2026-11-12: M17 owner result analysed and split into P1-P6 (analysis/M17_OWNER_RESULT_20261112.md); M18 = P1 stop jerk only, written to docs/CODEX_NEXT.md.
- 2026-11-13: M18 owner result analysed (analysis/M18_OWNER_RESULT_20261113.md): clean stops keep speed/standing but the rotation hold fights a 90 deg game pose; session 1 WS-end flicker started overlapping hops; per-frame stop trace never logged. M18b written to docs/CODEX_NEXT.md.
- 2026-11-13: M18b owner result analysed (analysis/M18B_OWNER_RESULT_20261113.md): 2 of 4 stops launched no hop because StopHopArc::solve rejects plane_d < 0 after the debounce; working stops are smooth in the trace. M18c written to docs/CODEX_NEXT.md.
- 2026-11-13: Owner: hop-to-stand cannot be smooth. Direction check written (analysis/WS_GROUND_SPRINT_DIRECTION_20261113.md): test whether the game's ground sprint works in the face-as-ground state; M18c on hold.
- 2026-11-13: Ground sprint on the face verified (analysis/WS_GROUND_SPRINT_RESULT_20261113.md): game sprint sideways ~10 m/s with natural stop in face-as-ground; sprint up the face starts WR. M18c superseded; M19 (no WR start while standing on the face) written.
- 2026-11-26: M19 owner result analysed (analysis/M19_OWNER_RESULT_20261126.md): game sprint/stop on the face works up and sideways; sprint toward the ground is broken by the 9 m/s fall guard and the walk-off release, after which a WR starts. M20 written to docs/CODEX_NEXT.md.
- 2026-11-26: M20b owner result (analysis/M20B_OWNER_RESULT_20261126.md): up/side/down face sprint and stop OK; face and ground sprint both ~10.0 m/s; WR caller 0x367E5B0 is a generic state-transition helper (decision is one level up).
- 2026-11-26: M20c (Claude Code): read-only scan of direct callers of the WR state-transition helper 0x367E5B0; roadmap updated with owner decisions (entry from air and ground without hop, corner wrap, phases A-F).
- 2026-11-26: M20c result (analysis/M20C_WR_TRANSITION_20261126.md): the WR transition is requested by generic state-machine routine 0x36825E0 (two call sites; a per-machine callback at +0xE30 can veto path 1). Next: read-only detour on 0x36825E0 to identify the WR state and path.
- 2026-11-26: M20d (Claude Code): read-only detour on state-request routine 0x36825E0 logs WS_WR_REQUEST for each WR Init it causes (machine, states, +0xE30 callback). Owner test: sprint toward the roof on a face until a WR starts; return the log.
- 2026-11-26: M20e (Claude Code, analysis/M20D_OWNER_RESULT_20261126.md): WR start on the face identified (hero machine, state RVA 0xB467FD0); temporary [machine+0xE30] veto callback while standing on the face. Owner test: up-sprint starts on the face; return the log.
- 2026-11-26: M20f (Claude Code, analysis/M20E_OWNER_RESULT_20261126.md): WR veto works on the face; per-hold cap fix; WR request context capture for the ground->wall entry.
- 2026-11-26: M21 (Claude Code, analysis/M21_GROUND_ENTRY_20261126.md): B return no longer cut by landed_game; WR request context gives the wall point/normal; WR requests become a 0.25 s gravity rotation into the face hold without hop.
- 2026-11-26: M21b (Claude Code, analysis/M21B_OWNER_RESULT_20261126.md): B refuses WR/WS for 1.5 s (no instant re-attach); same-face WR refused while the hold is not pinned; 0.5 s fall-detector grace after the no-hop entry. Shallow-angle entry still has no WR request (open).
- 2026-11-26: M21c (Claude Code, analysis/M21C_OWNER_RESULT_20261126.md): other-face WR refused for 1 s after a hold starts, then converted into a no-hop face-to-face gravity transfer (corner flip-flop fix). Camera distance blend and landing animation remain open.
- 2026-11-26: M21d (Claude Code, analysis/M21D_OWNER_RESULT_20261126.md): B tap-only cancel, B-held outer-edge wrap, Update-WS closes the shared Overstrike.
- 2026-11-26: M21e (Claude Code, analysis/M21E_OWNER_RESULT_20261126.md): LB is the edge-wrap button; carry stops at the edge; snapped wrap normal corrected by the real WR face; no transfer ping-pong.
- 2026-11-26: M21f (Claude Code, analysis/M21F_OWNER_RESULT_20261126.md): lost entries after a hero change fixed (stale arming), LB hidden from the game during a face hold (freeze at LB).
- 2026-11-26: M21g (Claude Code, analysis/M21G_OWNER_RESULT_20261126.md): wrap requests fire but only after the game's ledge vault; reset on hero change/teleport; read-only state-change diagnostic for the vault and vanilla crawl corners.
- 2026-11-26: M21h (Claude Code, analysis/M21H_STATES_20261126.md): hero state map (ledge 0xB45E2B0, crawl corner 0xB4633E0); LB + ledge state = immediate wrap; no entry from a running vanilla wall state (stuck fix).
- 2026-11-26: M21i (Claude Code, analysis/M21I_OWNER_RESULT_20261126.md): refuse game jump/air during wraps and crawl during WS holds; re-level the face from the game's wall normal.
- 2026-11-26: M21j (Claude Code, analysis/M21J_OWNER_RESULT_20261126.md): edge-state wrap with LB (sprint jump), LB refuses the sprint jump, WR exit forces the hold with a bounded crawl refusal, earlier LB walk-off wrap.
- 2026-11-26: M21k (Claude Code, analysis/M21K_BASELINE_RESTORE_20261126.md): owner reported regressions; every post-M21c experiment is now behind an INI switch shipped OFF, restoring the M21c behaviour plus bug fixes; version/verdict table recorded.
- 2026-11-26: M21l (Claude Code, analysis/M21L_OWNER_RESULT_20261126.md): crawl-state WR allowed in holds (freeze fix), game-only A in crawl idle (stand), no game sprint jump during the ground entry (float fix); B drop state identified.
- 2026-11-28: M21m (Claude Code, analysis/M21M_OWNER_RESULT_20261128.md): floating causes found (old WR-based WS from the crawl; entry during the game's sprint jump); A instead of WR in the crawl, entry deferred during the jump, hero-only state tracking; Update-WS closes Overstrike before starting and prints its steps.
- 2026-11-28: M21n (Claude Code, analysis/M21N_OWNER_RESULT_20261128.md): floating dash = old WR WS caused by the M21h entry block on the standing idle 0xB4519A0 (removed); 0xB454950 is the swing: deferral removed, swing ended by a short RT release; crawl auto-A off.
- 2026-11-28: M21o (Claude Code, analysis/M21O_OWNER_RESULT_20261128.md): first-WS-after-load float = hero gravity block unknown until the first WR exit; read-only WS_GRAVITY_CHAIN scan logged at block identification to find a fixed chain; owner corner-wrap reference recorded.
- 2026-11-28: M21p (Claude Code, analysis/M21P_FIRST_ENTRY_20261128.md): reload float = slow block scan (> 10 s); hero+0x80 -> +0x378 -> gbChain path (23/23 matches with the setter identification) now tried first on every tick.
- 2026-11-28: M21q (Claude Code, analysis/M21Q_OWNER_RESULT_20261128.md): M21p fast path works after load/fast travel but not after a reload; second agreeing direct path (0x80/0x328 = 0x68/0x298) and fast_miss diagnostic; WS camera selects the single caller during a hold (first-entry camera roll missing).
- 2026-11-28: M21r (Claude Code, analysis/M21R_OWNER_RESULT_20261128.md): no float after load/reload (M21p fast path); WS camera now uses the latest camera caller during a hold when none passes the live check (no camera roll after load/reload).
- 2026-11-28: M21s (Claude Code, analysis/M21S_OWNER_RESULT_20261128.md): owner OK (no float, smooth camera on every entry); a new hero drops the previous camera manager so a pre-reload object is never written.
- 2026-11-28: M21t (Claude Code, analysis/M21T_FACE_JUMP_20261128.md): face-jump lag = game air state 0.3 s after our landing with world-down motion (slide); landing hold until the game leaves its air state + 0.5 s world-down guard (INI, shipped 1); parallel compile in build_windows.sh.
- 2026-11-28: M21u (Claude Code, analysis/M21T_FACE_JUMP_20261128.md): M21t hold never started (state source); hold now keyed to the hero-class machine state; standing face jump keeps its facing.
- 2026-11-28: M21v (Claude Code, analysis/M21T_FACE_JUMP_20261128.md): hold works (no slide) but the game lands 0.6-0.74 s after us (once 0.09 s); takeoff speed cap 15 m/s; read-only gravity log around the face-jump landing.
- 2026-11-28: M21w (Claude Code, analysis/M21T_FACE_JUMP_20261128.md): gravity hypothesis rejected; fast game landing needs its own fall onto the surface -> arc ends 8 cm above the rest height and the game's own step is accepted; no model takeoff direction.
- 2026-11-28: M21x (Claude Code, analysis/M21T_FACE_JUMP_20261128.md): small-fall landing hypothesis rejected; fixed the mapping fallback that undid the straight standing jump; next test compares sheer facade vs ledge for the landing lag.
- 2026-11-28: M21y (Claude Code, analysis/M21T_FACE_JUMP_20261128.md): lag depends on the site (stepped facade fast, flat slow); experiment: arc ends 0.25 m above the rest height so the game's own fall finishes the landing.
- 2026-11-29: M21z (Claude Code, analysis/M21T_FACE_JUMP_20261128.md): 0.25 m experiment rejected (game never moves the hero on a flat face); arc back to plane; read-only landing-check diff diagnostic (street vs face).
- 2026-11-29: M21z-r2 (Claude Code): landing-check diff now uses the snapshot just before the game's air end (conditions, not effects).
- 2026-11-29: M21z-r3 (Claude Code): face air ends ~1.1 s after its start (street ~0.73 s), h+0x970 flips before landing on the street but is already set early on the face; logging h+0x960..0x97f changes with timing.
- 2026-11-29: M21z-r4 (Claude Code): h+0x970 rejected (fixed-time air phase); one-time capture of the air state vtable code for offline landing-check analysis.
- 2026-11-29: M21z-r8 (Claude Code): air-state vtable analysed; contact fields in the gravity component X (X+0x460, +0x440/+0x444); logging X+0x420..0x47F street vs face.
- 2026-11-29: M21aa (Claude Code, analysis/M21T_FACE_JUMP_20261128.md): gravity component contact fields identified (height X+0x440, airborne flag X+0x45C, blocking X+0x438 on the face); bounded landing assist writes X+0x438=0 during the hold (INI, shipped 1).
- 2026-11-29: M21aa-r2 (Claude Code): landing assist fixes the standing face jump lag (77-92 ms); running-up jump still lags; per-hold assist summary added.
- 2026-11-29: M21ab (Claude Code): straight face jumps no longer steered by the wrong learned mapping; X+0x300..0x43F captured during the hold to find the source of X+0x438 in running jumps.
- 2026-11-29: M21ac (Claude Code): running-up face jumps stay airborne ~0.7 s even with X+0x438 = 0; read-only snapshot of the whole gravity component (X+0x000..0x5EF) at landing-hold +60 ms and +400 ms to find the other blocker. Package unchanged name (v0.1c48).
- 2026-11-29: M21ad (Claude Code): face air end is spot-dependent (77-741 ms after our landing, same spot +-10 ms); X+0x420..0x47F ruled out; per-tick change log of the whole gravity component during the air state. Package v0.1c48.
- 2026-11-29: M21ad result: face air end = game's own world-down fall (X+0x2BC displacement grows ~26 m/s^2, resets at air end) finding ground below or a ~1.3 s timeout; X+0x438 rejected. M21ae dumps hero/machine at air +450/650/990 ms to find the game's air velocity. Package v0.1c48.
