# OPEN ITEMS (complete list, 2026-12-14, M21ki-r6; handover: handover/HANDOVER_ASTRA.md)

A. Changed, in-game check pending:
- M21hm next edge right after an inner corner; M21hn short step over a ridge; M21hq step back from a rim; M21hs push out of an underside; M21ht no top try at an inner corner; M21hi ground wrap off a lip.
- M21hh faster landing re-pin; M21hb-r1 graze on a roof edge; M21he-r1 no way back over a ridge.
- M21ig (anchor end, edge_known, camera check), M21ih (step camera target), M21ij (camera at a pivot start), M21iq-r2 (wings velocity into the face), LB step over the billboard with M21io.

B. Changed earlier, the original situation has not come up again:
- M21gr, M21gi, M21fe, M21gb, M21fw, M21dh, M21gu, M21gz-r1, M21ez, M21fa, M21fk, M21fm, M21fh (total cap), M21hc (35 deg billboard).

C. Known problems without a fix:
- Post corner (n -0.63,-0.46,0.63): the hero is pushed out by 0.2-0.4 m two or three times; single camera frames up to 4.2 deg.
- Recess beside the post: the game pulls the camera to 0.85 m; single frames up to 4.8 deg.
- Height jumps of about 0.3 m over a rim on an underside.
- Inner corner at the top: 2.5-2.8 deg in single frames.
- Fall / landing pose swaps during transfers.
- Web zip: late pose, sideways facing after the landing, about 1 m camera lag.
- Air entry at a shallow angle; ground to flush wall wrap.
- Polish: natural sprint turning, feet floating off the wall.
- Check idle position variation after a long downward swing (20261213-031537, x=-192.000 to -192.284 at y=27.726, z=-12.070). Visual impact unknown.

D. Needs the owner: real pad (LB, on/off button) and Parsec check, key map, merge of MSM2-Wisdoms pull request 2, stale c38 copy, save slots 4 and 6 (made by tests, left as is), zip past a side edge without LB.

E. Later features, movement first:
- M21kk (`9f11c57`): face swing forward follows the planar velocity (verified -080719/-081104/-081422). Face swings are slower than roof swings because the drop is limited by the distance from the face (measured, not camera); chained swings speed up. Swings that reach the game release angle are released by the game; low-energy swings are released at the apex by M21kk (verified -082313). The 6 s face-jump timeout is practically unreachable (0 of 503 logs). Owner to judge the swing look and the release feel.
- M21kl: face swing jump keeps the game's SwingJump rise; a face swing that ends more than 2 m off its face (into a corner) is a release flight, not a mid-air landing; a pad A with RT on a face lets the game charge; the stick reaches the game for air tricks (X held / AirTrick2). All need the owner's pad test. Open: whether an air landing on a steep other face should attach without LB.
- M21km (owner spec 2026-12-14): a WS air hit on a face more than 50 deg off transfers without LB (face fall: landing re-pin, also on a >= 5/9 steep probe majority; face jump: game ray along the velocity, confirmed hit, shallow faces too). Run-off exception (0.5 s / 2 m) and roof landings unchanged. VERIFIED-RUNTIME on the keyboard: fall into the lamp building side (`land`, 70.5 deg), jump up into the cornice underside (`land`, 90 deg). Sprint branch (RT) and the corner swing case need the owner's pad test.
- M21kh verified in -175316: `no_ground_continue` at t=3.00 (wall, ny=0), flight continued to contact at t=5.49 about 130 m from the wall. The contact was an edge with mixed normals: 176 Fall/Land swaps, hang_cancel_like_b, then a 105 m world fall. M21ki-r6 verified in -053635: refly, four side slides, past the edge, flight on until the 150 m far_cancel, then a world fall. Owner decided (2026-12-14): no distance/time end in the air; M21kj removes far_cancel/no_ground_cancel and the 6 s face jump stop. Verified in -060657 with M21ki-r7: past the edge, 222 m flight, landing and idle on another building. B during a long flight verified in -061203. M21ki-r7..r10 (edge refly, remembered side on a probe miss, drift with no input) verified in -065245/-065554: past the edge, 220 m, landing on the next building. Not yet checked: 6 s face jump handover, the inside corner (not reproduced). Recheck the inside corner (-181737, -041855) with the restored swing release (M21ki-r3).
- M21kg: check a SwingJump chain with same-position 0-1 tick retries before and after swing_takeover. In -103140 at 01:35:24.079 UTC entry went from 21.78 m/s to zero. Street comparison interrupted by vaults and wall entry. On a +x wall the +z chain ended facing -z after two contacts. A separate Fall to swing at t=0.373 started at zero despite 9.65 m/s in-plane speed.
- M21kf: clean upward chain in -103140, lateral -0.11 m. No ordinary jump retry in this run. Another no_ground_cancel at t=3.00, plane_d=-55.1.
- M21kf: test jump_retry for the same-position 0-1 tick Swing restarts in -100206.
- M21ke verified in -101401. Zero FALL_UNDO in three glides and four swings. Downward glides reached Land still moving at 10.46 and 10.94 m/s along world -y. Both continued on the wall. A 260 ms Shift break gave a second downward swing at 8.38917 m/s, then contact and idle. With Shift held, two downward swings reversed after 14.5 m. Compare to ground and investigate differences between upward and downward auto-release.
- M21kd verified near-zero lateral speed at two releases in -100206. Second sustained swing 41.95 m forward, -0.31 sideways. First entry speed lost across three 0-1 tick Swing retries at the same point. Check that separately. Final release hit no_ground_cancel after 3.01 s, plane_d=-55.8.
- M21kc verified ordinary jump entry to wings in -094728, 10.1 m/s in both directions. Downward glides stalled in world y despite continued downward steps. SwingJump to glide lost speed at 00:52:53.365 UTC (0.5 m/s). Check this case while preserving existing fast entries. Close wings with F on extended flights. The glide past the top edge flew over 1 km before test shutdown.
- M21kb verified first swing speeds 10.46, 6.74 and 10.46 m/s in -093132. Retest lateral travel (11.16 m sideways vs 5.32 forward at 00:35:44 UTC), little progress toward the next wall despite high speed at 00:34:54 and contact_abort during takeover at 00:35:41.646. A separate late Fall restart in -091617 at t=1.088 also started at zero.
- M21ka: two glides and a downward chain in -091617 had no walk re-pin or no_hold. Contact and normal re-pins still work. Retest near (-269.8,101,102.3). A separate edge fall in -091212 hit M21gx no_ground_cancel after 3 s. Review normal airborne gravity and the original runaway case.
- Owner requirement (2026-12-13): every WS action including swing, wings, zip and parkour should move and behave as on ordinary ground in the local frame. Compare direction, steering, carried speed, transitions and landing control with matching inputs. A successful state transition alone is insufficient.
- M21jz restart_speed verified in -085349, initial 0.00686, prepared and actual 6.68745 m/s. Check direction on slow restarts (about 75 degrees of facing change with forward held, -080458) and opposite lateral drift of about 12 m on fast restarts. A walk re-pin cut off a downward swing, then SprintMount froze. In -084913 a different steep hit led to 44 swaps in 3.19 s.
- M21jy: check corner_support after a mixed landing near (-288.6,75.1,143.1). M21jx saw seven steep side hits, two near-aligned hits and a hang cancel. Check for stable idle and no steep wrap without LB.
- M21jx: normal big wall landing passed in 20261213-080458. Retest side_slide on the original steep contact route. Downward chains drifted toward opposite sides from different walls.
- M21jw big wall retest passed twice in 20261213-043414 and -044444. Swing 2 reached 21.90 and 21.85 m/s at tick 100 and moved 43.79 and 43.50 m. Check the initial 6.5 m anchor shift and downward drift. A separate steep contact without LB led to repeated Fall/JumpLandIdle and hang_cancel_like_b at 19:42:50.612 UTC.
- M21js: check entry speed after swing -> 0xB455050 -> Fall -> swing. M21jr lost 3.75 m/s of planar velocity on this route. A separate near-edge restart stalled for 402 ticks.
- M21jr verified in 20261213-035439 at 19:03:44 UTC. Downward ParkourPivot deferred until the window expired, then a 20 degree re-pin and continued motion without the freeze. No second swing. Inspect the mixed contact at the corner and game_fall_ended at t=0.371.
- Web swing: M21jn restored chaining and M21jp restored entry speed. M21jq (log 20261213-023456) kept the wall plane through five takeovers, with six swings and final contact. Open: short swings, sideways drift, late stall seen in M21jp, release cause (path check vs input, 0x133BCA0 mh=8), and synthetic anchors 25 m out.
- M21js: five swings and contact on the same big wall, second start 10.50 m/s. Downward chain drifted over 100 m in z. Only Fall restart at +0.940 s, outside the new window.
- Web wings: both directions reached Land and locomotion in M21jq. M21js reproduced Fall/Land swaps and a stuck landing after a zero-tick glide from an edge leap. M21jt targets the false landing at glide entry.
- M21jt: wings_takeover verified both on reopening mid-fall and directly from a swing. A normal glide still ended in contact_abort and Fall/Land swaps in 20261213-033428.
- M21ju verified in 20261213-035439: no cuts in four sampled no-ground frames, one cut at 0.21 m followed by Land. New issue: from pinned idle at (-386.76,61.42,115.00), mixed wall and roof probes, then a release without input and no_ground_cancel. Inspect the loss of support after landing.
- M21jv verified in 20261213-043414: zero planar speed on three idle releases with walk ages 4.88-6.71 s. Test fresh stick release at a ledge. The sample age limit does not prevent support loss.
- Parkour: climb works (M21ik-M21io). Edge leap reached another wall in M21jq. A downward swing on that wall went through Land into ParkourPivot while still in flight and froze until the M21em watchdog cancelled WS. Ledge catches, other vaults and wall-run-like moves need tests.
- Then combat, settings menu, distribution.

# CURRENT POSITION (read this first) — 2026-12-10 (M21ew-r2, commit c6940bd and later docs)

Details per step: `docs/CODEX_RESULT.md` (newest first). Branch `codex/v01c20-edi-value-provenance`, no main merge.

Runtime-verified today (keyboard, Claude):
- Standing entries:
  - M21eq ground/ledge standing entry (no crawl); the crawl requests are refused while on the face.
  - M21eo blocked wrap from a standstill (LB).
  - M21em stuck-state watchdog (0xB450DC0).
- Vanilla WR paths:
  - M21bk fast-fall vanilla_wr branch (X+0x440 valid 16 m up).
  - M21er-r1 WR top-vault end (default ini and ground entry off).
- Settle and camera: M21ce landing settle and M21bg camera wrap forward seen working.
- Cleanup: M21eu/M21ev removed the M21cq/M21dg dumps.
- M21ew/-r1/-r2: the hero can stand and walk on downward-facing faces such as the cornice underside.
  - The game's fall there is refused, the plane steps out at flag 1, and the walk-off waits.
  - 50 s stable; before this, 16 of 16 entries hung or fell.

Later on 2026-12-10 (M21fb-M21fe, commits c3961e4..14a187e):
- M21fb removed the M21eb `WS_ZIP_VIEW view=` diagnostic (smoke PASS).
- M21fc: the walk re-pin after a wrap waits 300 ms after the hold start instead of 1 s. LB wrap at the lamp wall's 66 deg edge reaches the real side face 0.49 s after the hold (was 1.2 s). PASS.
- M21fd: walk re-pin and concave transfers also arm the M21bf forward re-expression. The forward stays constant through repeated transfers. Built and running; the level side walk across the cornice slope was seen.
- M21fe: a side ledge wrap with no wall retries the half turn once before the B cancel (45 deg post-chamfer edge; the square guess had dropped the hero inside the post). Built, not triggered yet.
- Runtime PASS: directional jumps and air input (matches the vanilla street jump within ~10 %), LB wrap over the lamp wall top onto the roof, LB walk down into the street (blocked wrap world_up), Shift sprint in four directions.
- Analysis: the face walk direction follows the camera yaw about the face normal (4.5-15 deg seen with the keyboard). Camera-relative, not a bug.

Later on 2026-12-10 (M21ff-M21fh, commits 0224fb4..9a552fd):
- M21ff/-r1: the WALLSPRINT_CAMERA_AUTOCENTER=0 angle hold now runs on faces. Before, gbAirCam kept it off for the whole face hold (angle_hold_writes 0). It now stays off only during a MOD zip in the face air.
  - Runtime PASS: the S zip goes down the wall (the camera turned 12 deg instead of 80-100), walk directions stay constant, the LB wrap camera turn still works, and the mouse releases the hold.
- M21fg was reverted in M21fg-r2. Its probe check dropped the cornice slope stand, because the probe saw no slope normal while the hero stood on the slope.
- M21fg-r1: a pinned hold whose game stays in its fall for 3 s, with the hero moving < 0.3 m, is cancelled like B. Safety net; seen firing once.
- M21fh: flag-1 plane step-outs are capped at 0.8 m per hold. They had moved the plane 1.43 m out under the cornice underside, and the landing then hung for 20 s. Slope walking and the stand were runtime-checked; the cap itself has not triggered yet.

- M21fi: a face jump/zip landing with no wall under it (game flag 2, ground > 2 m) skips the 0.5 s fall-ignore wait. Runtime: release 0.40-0.42 s after the landing (was 0.71).
- M21fj: the walk-off quiet landing needs 0.2 s of walk-off. This removed the false `game_fall_ended` land right after a no-wall release (runtime PASS). The unit test test_face_walkoff.py was updated.
- M21fk: the third contact_abort at one spot within 5 s ends the hold like B. Built; not triggered yet (the low side-edge zip did not reproduce).
- M21fl: on a downward-facing face (up.y < -0.2) the game's world-down push is not a face-fall contact. With LB the fall goes on to the ledge wrap; without LB the hold ends like B. Before, the hero rose ~25 m in 1.7 m contact steps off the cornice underside edge. Built; runtime pending.
- M21fm: the walk re-pin uses the majority probe normal (>= 4 of 9, larger than any other group) for the post 45 deg chamfer corner stop. Runtime pending.

Later on 2026-12-11 (M21fo-M21ft-r4, owner: with LB a turn may exceed 90 deg; after it gravity under the feet, camera level):
- M21fo/fp: with LB the walk re-pin takes any stable probe surface (no angle cap); transfers arm the camera turn. VERIFIED-RUNTIME (slope -> underside 67-69.5 deg).
- M21fq/fr: LB edge wrap direction from the recent pinned positions / only from the current face; on non-vertical faces the wrap direction is put in the face plane. VERIFIED-RUNTIME.
- M21fs/ft/-r1..r4: walk-off pivot from non-vertical faces (corner at the pulled-back edge, end lifted 0.5 m), hold plane on the game's ground, no carried takeoff speed, in-plane anchor 0.8 s. VERIFIED-RUNTIME: underside -> billboard front face held 20+ s, camera level to the face (screenshot), W walks forward.
- Chamfer side walk (RMB+A on the post face at y 6.6): sideways at constant height through the chamfer (45 deg re-pin) and the next faces. VERIFIED-RUNTIME 20261211-035626.
- M21fu: CAMERA_MAP_CHECK 90 deg errors explained. The setter m0 rows on faces are degenerate (row 0 = -row 2). The map now refuses such a matrix (it never steered: validMask 0). VERIFIED-STATIC/tests.
- RMB+A not moving: explained. The game was not in front (`WS_KEYBOARD_LB down=0 src=both`); kbseq.ps1 now re-fronts it and centres the cursor.
- M21fw: from a non-vertical face, up-travel at an edge no longer guesses world up (it fell 7 m from the cornice bevel); it takes a probe normal or does not wrap. Not runtime-verified yet.
- M21fy: a top wrap with no top (game ground > 1.5 m after the world-up blend) goes back to the old face and holds that edge for 3 s (cornice wall top at the chamfer fell 13 m before). Not runtime-verified yet.
- M21fy-r1/r2, M21ga, M21gb: top wraps check the game ground after the world-up blend (> 5 m = no top). With no top the hero goes onto a parallel set-back face from the top probe, else back to the face walked on, and holds that edge. A side face in the probe at a diagonal top edge makes it a side wrap. M21ga VERIFIED-RUNTIME; billboard top unchanged (VERIFIED-RUNTIME); M21gb not yet.
- M21fv diagnostic for the wrong-facing re-pin n=0.672,-0.018,0.740 at the post chamfer corner (y 7.74). Groups not captured yet.
- Test helper: relaunch.sh hovers save slot 1 before Enter (an empty slot had started a new game in slot 6, slot6-autosave.save 2026-12-11 01:06; slot 1 untouched; slot 6 left as is).

Open (code):
- Post corner under the cornice (M21fm targets it): LB+A along the post face stops at x -182.2 when the hero is at y 7.75-9.1. The probe there mixes the cornice, chamfer and bevel normals, so no re-pin runs, and the contact is empty. Reproduction depends on the camera yaw.
- Added later on 2026-12-10, built but not runtime-triggered yet:
  - M21ex: the way back needs the hero within 2.5 m of the transfer point.
  - M21ez: total 2 m cap on the landing settle over a fall/landing swap chain.
  - M21fa: slow-burst hang window.
  - M21ey (zip direction from the camera yaw) is VERIFIED-RUNTIME (W/D zips follow the walk).
- Zip landing just past a side edge (lamp wall x -159):
  - The game swaps fall/landing and a plane follow still creeps 0.05 m steps toward the side-face contact.
  - It now ends by the hang path (M21fa) instead of 14 s.
  - The creeping follow path is not identified yet.
- M21en/M21es way-back paths: built, not yet triggered in game.
- M21ep -0.06 foot case: not reproduced.
- Fall pose during corner transfer blends: the game is already in its fall; the MOD can only refuse requests.
- Why the game asks for its crawl start every frame on a face: harmless.
- Lead (VERIFIED-STATIC): air-flag writes at RVA 0xBFAACC-0xC02DD4, if the ceiling classification needs reading.

Open (owner decisions / play feel):
- No-LB walk past a convex edge:
  - onto a plane whose face gravity points partly up (cornice): pinned on the virtual plane, then a safety cancel;
  - over a top edge: face-gravity flight with a 40 m rise, or a 47 m flight over a roof;
  - off the lamp ledge: a 20 m fall across the street onto a 70 deg wall.
  - All of these follow M21cr (gravity unchanged without LB).
- R6 residual 1 m zip camera lag.
- Parsec/pad input check, Wisdoms merge, key map, stale c38 copy.

Kept diagnostics (capped, still used by open items): M21bt/bv/cb/cg/ci/cm, M21db near_skip, M21dt WS_ZIP_CAM (M21eb removed in M21fb).

# CURRENT POSITION (read this first) — 2026-11-04

Working: WS orientation substitution on WallRun (body Up = wall normal), r4 lifetime (no 5 s cap), heading follows travel (r5; ~0.3 s reversal lag).
Working (2026-11-04, M1): straight-down WallRun and no automatic down-drift via auto-deployed steering stage (TurnMaxDown 90, TurnGain 0).
Working (2026-11-05): sprint clip on the wall (M2) and stick-driven 360-degree direction (M3, writes WallRun+0x240/+0x24C).
Open: natural turning (sliding feel), stage-1 acceptance items (stop/detach/other walls/corners/reload), camera.
Runtime v0.1c48/0.1.73 builds and deploys (hooks link fix pushed). Owner decisions and plan: `docs/CODEX_NEXT.md` (M1 asset-only experiment) and `AGENTS.md` (2026-11-04 section).
Everything below this line is history; older "Current ..." entries are superseded by this section and by `docs/CODEX_NEXT.md`.

# Current valid caller CORRECTION — revision3 — 2026-10-31

Supplied Windows v2 proves genuine CALL-return55/55 PASS; invalid entry sentinel
fails55 with returned frame PC=expected-1 and correct SP. Captured context/RBP
changes alone do not fix it. Corrected primary now uses SAME genuine return setup
for both StackWalk and VirtualUnwind, with exact PC/SP/nonvolatile conditions.
No ±1 tolerance, OR alternatives or removed assertions. Four new prerequisites
validate real CALL bytes/target/end, containing runtime-function metadata,
40byte allocation and actual CALL/return execution. Invalid entry case remains
separate diagnostic; no more context permutations.205 Wine PASS; corrected legacy
still rejects exact32 restore checks (16 per API), diagnostic4/runner6 tests PASS.
Supplied native55/55 certifies equivalent v2 path, not newly built v3 full binary.
ONE corrected native acceptance invocation in CODEX_RESULT; no game/Update-WS.
Production remains false/unintegrated, r7/package0.1.63 unchanged. No shared/SF/C52/
slot/gameplay change. See analysis/PRESENCE_VALID_CALLER_CORRECTION_20261031.md.
Prior investigation/instrumentation entries below are historical.

# Current native StackWalk investigation — 2026-10-31 — FAIL CLOSED

Owner native predecessor146 PASS/55 FAIL is accepted. All55 StackWalk caller
checks fail even at unhooked original controls; VirtualUnwind/ABI/transfers/races
pass. Native cause remains UNKNOWN; older native-pending notes below superseded.
Revision2 OWNED executable now logs initial/expected/returned frames, BOOL/error,
backing/thread stack bounds, lookup/module callback events and DbgHelp file/API
version. Original controls execute BEFORE any MinHook initialization. All55 strict
primary checks stay unchanged; captured-context/RBP/genuine-CALL-return comparisons
are diagnostics only and never substitute PASS. Legacy32 failures preserved.
Wine201 PASS, diagnostic4 tests and runner6 tests PASS; v2 native/PS5.1 unavailable.
One new instrumented standalone owner operation in CODEX_RESULT, no game/build/
deploy/Update-WS. Source/manifest/EXE published together; no repeat file acquisition.
Runtime observer remains NOT implemented/admitted; r7/package0.1.63 unchanged.
See analysis/PRESENCE_STACKWALK_DIAGNOSTICS_20261031.md. Review real unhooked
frame/callback results first, then fix only demonstrated cause before integration.

# Current presence fixture handoff — 2026-10-31 — partial, native Windows pending

Owner audit161445 resolves original prefix/unwind inputs; older missing-metadata
notes below are superseded. Actual OWNED MinHook trampolines and a proposed
preserving observer now execute in a standalone EXE:201 Wine assertions PASS.
Original prologue/home-slot/delayed saves, generated transfers, GPR/flags/YMM,
return/stack, observer unwind at every push/restore boundary and bounded/racing
forwarding tested. Legacy single-range restore unwind fails32 assertions; retained
counterexample and materially safer split residual-stack unwind fixture added.
Native Windows APIs against the same owned contexts remain UNAVAILABLE in cloud;
not a game/production certificate. ONE standalone owner operation in CODEX_RESULT,
using fetched EXE with verified hash, no game/Update-WS/build/config change.
Runtime observer still NOT IMPLEMENTED/admitted; v0.1c38r7/package0.1.63 unchanged.
Next: review owned Windows JSON, then Request-only runtime integration if admitted;
optional Gravity must not block Request. No C52/restore/ownership/slot/gameplay
change. See analysis/PRESENCE_OWNED_NATIVE_FIXTURE.md and native-probes/presence/.
Historical entries below describe earlier states, not current missing inputs.

# Current presence-hook audit — 2026-10-31 JST — BLOCKED

Owner155119 native contract accepted; no more generic MAY/identity acquisition.
Runtime ground/WR presence observer NOT IMPLEMENTED/admitted. Audited concrete
Request/GravityOwner entry MOV-prefix shapes (HDE fixture7/5bytes), existing
MinHook/WR thunk/stop gates. C52 is VCH/DR-specific, not a blanket inline ban;
no bypass. First unresolved guarantee: actual new-site unwind/trampoline/native
continuation/forwarding compatibility. Native UNWIND_INFO absent in cloud; no
new-window/buffer/F8/zerohit/cleanup success claim. Setter never hooked.
New tightly scoped offline TWO-entry hook audit obtains unwind codes/prefix
metadata under accepted hashes, always hook_admitted=false; not another contract
or target search. ONE command -> logs/MSM2-WS-presence-hook-audit-*.json.
No runtime/version/package/config/game changes or game test/Update-WS requested.
See analysis/PRESENCE_HOOK_ADMISSION_AUDIT.md and CODEX_RESULT. Later owned native
fixture proof required before implementing/releasing runtime observation.

# Current native-contract handoff — 2026-10-31 JST

Owner152832 resolution accepted:4 unique roles,2 reachable calls,7 markers;
previous pending-resolution notes below superseded. Setter remains PARTIAL
no-.pdata leaf, not a full method/ownership certificate. No discovery/canonical/
relocation/name rerun. Current native bodies absent in cloud; new exact-function-
hash offline report analyzes all4 argument/memory/call origins locally in one
operation, with bounded MAY flow/width/offset/unknown-callee summaries, no raw
body export. Partial writes/SIMD/unknown aliases/callees remain conservative;
allocation/lifetime/frame/units/call safety unproved. A future ordinary ground
Sprint vs WR observation discriminator is designed only, no new hook/read/version.
ONE owner operation -> logs/MSM2-WS-motion-gravity-contract-*.json; no Update-WS/
Install/game/EXE upload. Runtime/config/packages/C52/shared/SF unchanged.
See analysis/MOTION_GRAVITY_CURRENT_CONTRACT_REPORT.md and CODEX_RESULT.

# Current relocation handoff — 2026-10-31 JST

Owner zero-shift canonical mismatch accepted:7/7 markers and2/2 CALLs failed;
no repeat. Exact private ScriptedFlight used to finish entry/alternative masked
patterns, exact .pdata containment and unique >=3 delta-mode consensus trace.
New bounded offline resolver selects current targets by signatures/CFG, uses
missing-role shift fallback only from3 distinct proved roles, rejects ambiguity,
and preserves all7 marker/2 CALL checks with decoded boundary validation.
Partial setter leaf bounds remain explicit; no ABI/lifetime/contact certificate.
ONE new operation -> logs/MSM2-WS-motion-gravity-resolution-*.json, no Update-WS/
Install/game/EXE upload. If concrete relocation fails, stop this reference route;
no adjacent-byte/speculative patch cycle. Runtime/config/packages/C52/shared
loader/SF untouched; ground-name route STOPPED, grounded Sprint still UNKNOWN.
See analysis/MOTION_GRAVITY_RELOCATION_REVIEW.md and CODEX_RESULT.

# Current direct-reference review — 2026-10-31 JST

Owner Scripted Flight ZIP opened here; exact archive/DLL SHA matches accepted
reference. Absent-input/locator status below superseded; no more reference scan.
Direct resolver/verifier/use/restore trace completed: unique AOB or bounded
three-anchor shift fallback; decoded owner+67 CALL->gravity setter and motion+4E6
CALL->request equality, semantic markers, stored target slots and real indirect
uses.16920 is diagnostic formatter. Motion hook preserves original second
argument and substitutes cached third/facing argument; gravity wrapper calls
setter and save/restore records are explicit. These are reference DLL facts,
not current-game ABI/contact/ground-Sprint or lifetime proof. Ground-name route
remains STOPPED; runtime/config/packages/C52 unchanged.
New fixed four-anchor read-only current-EXE verifier checks reference canonical
zero-shift relationships/marker hashes only, no scan/raw code upload. ONE owner
command -> logs/MSM2-WS-motion-gravity-verification-*.json; no Update-WS/Install/
game/reference locator. See analysis/SCRIPTED_FLIGHT_RESOLVER_MOTION_GRAVITY_REVIEW.md.
Current EXE relation verification pending; no live write/call authorization.

# Current route stop / alternate evidence handoff — 2026-10-31 JST

Run owner name/code acquisition accepted (GROUND_CODE_OWNER_RESULT_20261031).
Existing WR resolver uses independent AOB/prefix/function/runtime proof, not
state-name registration resolution. No transferable Run registry/lifecycle
mechanism found. GROUND_NAME_REGISTRATION_ROUTE_STOPPED_NO_DEFENSIBLE_MECHANISM;
no more Run name/CALL0x3081DB0/adjacent-byte exploration. Ground Sprint unproven,
not impossible. Native support/gravity/ownership remain UNKNOWN.
Concrete alternate: SHA-pinned ScriptedFlight dependency-verification evidence
for motion request/gravity, with new offline reference_motion_evidence helper and
Inspect-Reference-Motion Windows bootstrap. Reference DLL RVAs are NOT game RVAs;
no native ABI inferred. Local bounded reference search returned unavailable.
ONE owner operation scans named packages in Downloads/Mods Library read-only,
returns logs/MSM2-WS-reference-motion-refs-*.json (unavailable result also useful).
No Update-WS/Install/game/EXE upload. Runtime/config/packages/C52 unchanged.
See analysis/RUN_LIFECYCLE_STOP_AND_MOVER_REFERENCE.md and CODEX_RESULT.

# Current code-reference acquisition handoff — 2026-10-31 JST

Owner metadata107names/243data refs accepted; previous acquisition pending claim
below superseded. Mount/Vault labels do not identify ordinary ground Sprint.
New ground_support_code_refs.py + Discover-Ground-Code.ps1 implement bounded
Run/Move/Locomotion/ground/Sprint family -> decoded RIP LEA/MOV -> containing PE
runtime identity and minimal local follow-up evidence. Proven straight-line
instruction boundaries separate from decoder candidates; no registry/controller/
ABI/ownership/gravity certificate. Code/target/function/output caps fail closed.
Prior intent design preserved; no WR scalar revival or runtime/config/package
changes. New owner command uses powershell.exe -NoProfile -ExecutionPolicy Bypass
-File, stages both dependencies and checks existing WSL Capstone5.0.6. Return
logs/MSM2-WS-ground-code-refs-*.json only; no Update-WS/Install/game/full EXE upload.
See analysis/GROUND_SUPPORT_CODE_REFERENCE_ACQUISITION.md. Actual native consumer
still UNKNOWN pending this owner-local code-reference acquisition.

# Current acquisition handoff — 2026-10-31 JST

Ground-Sprint support/gravity consumer investigation executed to available-input
boundary. No current EXE/reference DLL or authenticated ground-controller entry
identified in cloud. Native first support-Up/gravity consumer remains UNKNOWN;
not evidence that ground Sprint is world-up-bound or impossible. New read-only
OFFLINE metadata helper/Windows bootstrap obtains exact-image bounded type/state
name and aligned metadata-reference candidates only; no code bytes/consumer/
ownership certificate. See `analysis/GROUND_SPRINT_SUPPORT_ANCHOR_INVESTIGATION.md`
for one-shot owner command and JSON. Native Windows acquisition pending; no game
launch, Update-WS or EXE upload. Runtime r7, C52 and source/lifecycle unchanged.
Python synthetic18 and PowerShell mock2 focused checks PASS; neither is game proof.
Previous design's “proposed not initiated” discriminator status is superseded by
this concrete acquisition-ready step, not a completed native consumer analysis.

# Current design handoff — 2026-10-31 JST

Downward-intent source/static research completed; see
`analysis/DOWNWARD_INTENT_IMPLEMENTATION_DESIGN.md`. Accepted r7 ON/OFF comparison
supersedes historical pending/UNAVAILABLE comparison entries below. OFF has zero
source publications/A-B commits yet owner-reported descent still fails. Current
heading follows displacement and cannot independently request missing down
motion. Standard TurnMaxDown12 vs retained -12degree slopes is correlation only;
active selection/units/consumer and mapped-intent producer remain UNKNOWN.
Latest53655ba task expansion incorporated: original wall-as-ground ground Sprint
was not tested by historical posture-only builds. A ground Sprint / B native
surface-relative request / C WR constraints compared; A is the preferred
evidence-gated research route, arbitrary-up feasibility UNKNOWN. First proposed
discriminator is native ground support/up/gravity consumption. Completed mapped-
intent design retained across all routes, current heading/native gates preserved. Behavior
implementation BLOCKED on provenance; no runtime/version/package/config changes.
Available bounded archive inventory did not identify WSU binaries; no fresh WSU
disassembly claimed. ONE proposed ground support-frame consumer verification is
recorded, not initiated/owner-requested. No Update-WS/game/OFF-video/scalar test
needed for this docs-only task. CODEX_NEXT intent preserved; no later work authorized.

# Current owner evidence — 2026-10-31 JST

R7 ON/OFF comparison accepted; supersedes historical owner-comparison-UNAVAILABLE/pending entries below. OFF startup and121 retained packets confirm zero active publications/A-B commits; ON89 packets confirm enabled effects. Desired down motion fails in both per owner. Repeated -12degree slopes correlate with native downward-limit hypothesis, not proof of config consumption. No repeat ON/OFF/video/scalar request. Next task is focused downward-intent/native-limit source research and implementation design; runtime unchanged. See analysis/V01C38R7_OWNER_COMPARISON_20261031.md and current CODEX_NEXT.

# WallSprint project state

## Current handoff — r7 diagnostic-only ON/OFF comparison prepared

Scalar successor accepted, no more byte/callee capture. R7/package0.1.63 reuses
one bounded Window for validated snapshots/native lifecycle in ON AND OFF without
source permission in OFF. OFF target unavailable, Actor Up remains observed;
active basis publications/A-B commits0. F8 stops observations, not comparison.
Select existing installed INI key via select_wallrun_comparison.py ON/OFF/RESTORE,
with game/manager closed after Install mods, then fresh restart/Run only. No
archive/profile/source edits; validated DLL match, exact original config backup.
Heading math/entry/stale/native/ownership/4096/C52 gates preserved, no motion fix.
See analysis/V01C38R7_SOURCE_COMPARISON.md for config/path/caps/compact Chat spec.
Owner r7 Windows/game acceptance unknown; Chat supplies numbered comparison after
publication. Exact validation/publication in CODEX_RESULT.


## Current decision — successor received; stop scalar traversal

20byte owner successor verified: saveR13/loadscalar/TEST DL/JNE, no motion API/descending cause. See analysis/WALLRUN_SUCCESSOR_OWNER_RESULT_20261031.md. No more byte requests on this scalar route. CODEX_NEXT prepares controlled source override ON/OFF comparison with equivalent safe read-only OFF observation; current r6 active-only windows insufficient. This is diagnostic, not descending behavior fix. Preserve heading/native safety and0writes in OFF.


## Current handoff — shared successor mode ready, complete77 accepted

Local AL relation !P||(C&&R) and reachable R9B definition verified against authentic
prefix. Gate preserves EDX but alternate prefix only clears DL; no bool return/API/
field meaning.77 is complete scalar gating, do not recapture/research motion there.
No successor bytes locally: existing helper's --shared-successor fixes0x14246d6/
max128 with prefix/runtime/unwind/file identity, coherent first-control window,
no recursive following. New successor JSON name preserves old outputs/source/KIT.
Focused17+PS mock2+static verification pass; actual owner acquisition UNAVAILABLE.
ONE exact fresh-bootstrap in CODEX_RESULT; no game/update/build/version change.
After this local consumer task stop scalar traversal; separately authorized A/B
source-override comparison is the supported alternative, not a current game test.
See analysis/WALLRUN_SHARED_SUCCESSOR_REVIEW.md. Native cause remains UNKNOWN.


## Current owner result — complete77 captured, scalar gate established

Owner fragment77 capture verified77bytes/17instructions/SHA and prior41 consistency. See analysis/WALLRUN_FRAGMENT77_OWNER_RESULT_20261031.md. Tail sets AL predicate and clears stack byte, preserves EDX; shared next0x14246d6 still missing. No movement/input API or descending cause proven. Current CODEX_NEXT verifies predicate/provenance and local successor consumer, using existing capture first or one bounded offline window if necessary. Do not repeat77, rebuild r6 or request unchanged game test.


## Current handoff — fixed77 completion ready, gate interpretation only

See analysis/WALLRUN_FIXED_FRAGMENT_REVIEW.md. Rechecked authentic old prefix;
CL flag bit/RSI owner/AL predicate/EDX byte and branch-to-XOR relation established
only on known static routes, no input/movement semantics or down fix.41-byte owner
capture accepted; CHAININFO now proves split metadata association. Missing36 bytes
still necessary for local predicate/control continuation. Existing helper's fixed77
mode verifies exact runtime+parent chain+accepted first41 SHA and never follows
edges; new fragment77 JSON preserves old output. Focused12 + PS mock2 pass; actual
owner complete fragment UNAVAILABLE. ONE exact fresh-bootstrap action in result,
no old41 repeat/unchanged game test/runtime rebuild. R6 bytes/gates unchanged.


## Latest owner offline result —41byte continuation captured

Pinned original0x14248f9..0x1424922 captured/hash verified. Covering77byte fragment ends0x1424946 and CHAININFO links prior Update prefix0x1424530..0x14246d6. Seven operations end JE0x14246d4; no motion/input semantics or down fix proven. See analysis/WALLRUN_CONTINUATION_OWNER_RESULT_20261031.md. Current CODEX_NEXT reviews this with prefix and, only if necessary, completes fixed36byte remainder in one offline acquisition; no unchanged game test/rebuild.


## Current handoff — exact offline acquisition ready, no r6 rebuild

New capture_wallrun_continuation.py + Capture-WallRun-Continuation.ps1 prepare
original on-disk RVA0x14248f9/max128 read with pinned EXE SHA, PE executable/raw/
runtime/unwind provenance and first-control stop. No scan/live read/API/write
certificate. Focused8 + PowerShell mock2 pass; actual owner Windows/EXE unavailable.
Fresh bootstrap in CODEX_RESULT is ONE copy/paste action, does not update source
worktree/KIT/runtime, preserves local changes and old outputs. Return the small
MSM2-WS-wallrun-continuation timestamped JSON in WS logs, not full EXE/raw log.
Chat supplies instructions; no unchanged r6 game test/build/package. Runtime r6
and every C52/movement/owner gate remain unchanged. See analysis acquisition note.


## Current next action — r6 owner diagnostic accepted; exact offline continuation

Owner r6 left/right/up passes, down/down-diagonal remains broken. R6 only added logs; no behavior improvement expected. See analysis/R6_OWNER_DOWNWARD_RESULT_20261031.md. Session2 still accepts alternating purely horizontal displacement; some negative vertical window samples held within12deg, not complete movement cause. No stale/timeout closure in cited14s session. Later31.5s compressed12-04-10(2).mp4 inspected: visible repeated facing/horizontal-body issue persists; camera/input/log alignment limits remain. See runtime analysis follow-up.
Current CODEX_NEXT prepares bounded original EXE continuation0x14248f9/max128 offline acquisition with provenance. Do not add more generic motion diagnostics or request unchanged game test; no runtime change this task. Native steering/frame-feedback cause remains UNKNOWN.


## Current handoff — r6 downward-motion diagnostics, not a movement fix

Owner r5 numbered run supersedes old tooling diagnostic/deployment-unknown next
steps below. No pure-math defect established: session4 horizontal accepted deltas
are substantial actual travel; some negative vertical travel also exists. Native
steering/contact versus WS frame feedback remains UNKNOWN. See
analysis/V01C38R6_DOWNWARD_INTERACTION.md. R6/package0.1.62 adds bounded value-only
late motion/actor windows (16 samples/window,16 windows, explicit drop/suppression)
and original B axes from existing captured copy; no heading math/constants/write
permission change. Incoming A/B may contain prior WS output, not input intent.
Native original consumer proof still lacks ONE128-byte continuation0x14248f9
(same bounded offline action as FLAT_WALL_LATERAL_ROUTE_REVIEW). No broad scan.
Chat supplies numbered comparison after implementation; do not repeat unchanged
r5 test/old WSL diagnostic or claim descent fixed. Vertical entry/upper diagonal
lateral response/RT-neutral stationary stance/earlier START remain backlog.
Validation/publication in CODEX_RESULT. Actual r6 game acceptance pending.


## Active task — r5 numbered game result / downward motion interaction

Owner supplied numbered video+log confirms r5 loaded, horizontal/upward facing works partially; down/lower diagonals retain horizontal flipping, upper diagonal lateral response weak, RT-held neutral returns cling. See analysis/R5_NUMBERED_OWNER_RUNTIME_20261031.md. Session4 accepted flips include actual horizontal deltas with zero vertical; some other sample has negative vertical, so neither global no-down-motion nor tiny-noise/low-speed-only cause proven. Next CODEX_NEXT isolates original steering versus orientation interaction; no arbitrary movement/input patch. Upper diagonal response/vertical entry/stationary WS/earlier input START remain backlog. Older tooling/deployment-unknown tasks superseded for this actual successful r5 run, not universal tooling acceptance.


## Current handoff — preserve primary exit / scoped child drain / role observation

New transport/Linux exit and bound stage receipt precede completion checking;
nonzero or active children never validate/deploy. Zero without fresh completed
stage_payload receipt cannot reuse old artifact. Token-bearing child PIDFDs wait
natural exit at most5s/query; remaining/reused/unknown children keep pending.
Cloud c48 passes yet6 token-associated Wine service helpers briefly survive and
naturally drain; this does NOT establish owner PID roles or main termination cause.
Owner original exit was not recorded; new schema2 readonly inspection gives current
PID/PPID/start/state/names plus saved/bound status, no guessed historical exit.
ONE next action is fresh role diagnostic, not repeated repair/rebuild; source/KIT
on owner are NOT updated by diagnosis. R5 semantics/checked-in bytes unchanged.
See analysis/WSL_BUILD_EXIT_AND_CHILD_DRAIN.md and CODEX_RESULT for exact outcomes.

## Latest blocker — ACTIVE descendants after partial owner test output

Owner745fcbf root repair succeeded TOKEN_ABSENT and TOOLING_REPAIR_COMPLETE. Next update ends mid c48 fixture output without pipeline completion marker; error lists6 token-matching processes plus2 environ EACCES. Roles and primary runner return cause UNKNOWN. WindowsSystem.build quiet check precedes p.returncode check and can mask original build failure. Current CODEX_NEXT targets original-exit reporting and responsible owned-child cleanup/diagnosis, not repeated EACCES-only recovery. No r5 owner deployment or game test acceptance.


## Current handoff — bounded root token inspection / tooling recovery

Confirmed user environ EACCES no longer forces broad same-user-env readability:
selected-distro root inspects exact token across ALL UIDs, even after user QUIET.
Root role/identity and bounded stable inventory required; denied/remaining token/
reuse/malformed/unknown still refuse. No new process framework, root build,
security settings, process termination or gameplay/runtime/artifact change.
Legacy UIDnull remains unknown; all-UID token absence is separate recovery scope.
ONE owner action: fresh normal Repair-Mod-Tools.ps1 bootstrap (no DiagnoseWSL),
from common manual; old records preserved before clean/ff KIT repair. Owner root
availability and r5 deployment remain unverified. Normal later retry rebuilds.
Implementation b24348f published and independently verified (13 changed blobs).
Root focused21, prior probe21, lock14+1SKIP, workspace20, environment28, repair6,
launcher1, PowerShell mock16/syntax1 pass; actual owner root/repair unverified.
See analysis/WSL_TOKEN_ROOT_RECOVERY.md and current CODEX_RESULT.

## Latest owner cause evidence — confirmed environ permission denial

Fresh23525e8 read-only DiagnoseWSL returns exit2/UNKNOWN: Ubuntu-24.04 matches; uid_observed1000/uid_expectednull; PIDs346,347 environ read EACCES(errno13). This supersedes unknown error-stage wording below, not process relevance/identity. No deploy/repair performed by diagnostic. Current CODEX_NEXT targets permission-independent owned-build proof plus safe legacy recovery, not identical diagnostic repetition. r5 game testing still waits for deployment.


## Active owner blocker — r5 post-build WSL check

Owner terminal confirms r5 WSL build/test/package completed, then fails: WSL build not proved inactive: Cannot verify same-user Linux process339. Actual process cause/installed deployment state UNKNOWN; no final owner r5 update success. Synthetic v0.1c20 success lines within suite are not deployment evidence. Current CODEX_NEXT prioritizes minimum ownership-check repair/diagnostics, preserves r5 runtime bytes. No owner game test until update outcome verified.


## WSL checker correction / owner cause pending

Tooling-only structured process evidence now separates confirmed exit/absence,
permission/identity/read errors, active token, PID reuse, self, distro and UID.
Token check no longer reads unrelated cmdline/cwd. New builds pin Linux UID;
old metadata exposes uid_expected=null. Fresh bootstrap DiagnoseWSL is read-only
(no claim/refresh/deploy/build), usable before old failing check. ONE owner next
action is its common-manual block; actual PID339 cause still UNKNOWN.
Implementation5ccdd9e published; independent15-file remote readback PASS.
Focused21/lock14+1SKIP/workspace20/environment28/repair4/launcher1 and
PowerShell mock16+syntax1 checks pass; actual Windows/WSL owner check unavailable.
R5 runtime/artifacts unchanged. Existing staging is not source/session/inactivity
bound enough for reuse; normal retry rebuilds. See analysis/WSL_POST_BUILD_VERIFICATION_REVIEW.md.

## Current task — r5 wall-plane facing implementation

Owner baseline confirms up/down/diagonal translation already exists; do not treat lateral motion as absent. Sideways body/animation persists, descent slower/alternating facing, stick release returns vanilla cling. See analysis/R4_DIRECTIONAL_BASELINE_20261031.md. Compressed follow-up シーケンス 01.mp4 (36.416667s) successfully inspected: visible wall-travel/sideways-facing mismatch and later cling posture. Camera roll prevents screen-space direction inference; exact input/log alignment and quantitative descent speed remain unverified. Current heading targets only+/-entry Forward; next CODEX_NEXT authorizes minimum full-wall-plane displacement-facing orientation proof only. Speed/animation/idle and earlier INPUT START deferred, not solved. Owner bootstrap succeeded; later game run confirms basic launch recovery, not every tooling case.


## r5 implementation / acceptance pending

v0.1c38r5/package0.1.61 replaces binary +/-entry targets with authenticated
world-space wall-tangent displacement facing. Experimental12deg heading deadband,
8deg first-candidate stability; existing33ms/two samples/speed>=2/gap250ms,
entry0.25s and turn120ms retained. Proper A/B basis, stale/native/identity/4096
budgets unchanged. WALL_PLANE_HEADING schema2 vectors/angles replaces binary
sign logs;64 total events and at most8 hold events/session. See
analysis/V01C38R5_WALL_PLANE_HEADING.md; exact validation/publication CODEX_RESULT.
Implementation/artifacts ee0308512f627371bb715a49d8f8bbd27e192bff pushed;
independent21-file GitHub readback passed. Focused17/portable30/smoke7/native12
and canonical904 PASS /5 SKIP /17 UNAVAILABLE; detailed commands/reasons in result.
No translation/input/animation/idle/corner change; visual body acceptance pending.
Owner test procedure supplied by Chat, not invented from camera screen axes.

## Previous handoff — update ownership / Mod-Tools 1.2.0

Implemented tooling-only OS-held shared ownership, commit-before-checked-launch,
and a fresh Git-authenticated bootstrap that repairs installed KIT before old
checkers can reject it. Audit records persist intentionally; do not delete them.
Unknown/active/malformed/reparse locks refuse; empty legacy recovery requires
Windows process and all running WSL distributions to be proved inactive.
See analysis/UPDATE_LOCK_TOOLKIT_RECOVERY.md and docs/CODEX_RESULT.md.
Cloud regressions passed; supplied owner repair marker and subsequent game run
now confirm basic launch usability, not all Windows/CIM/WSL/concurrency cases.
Tooling-only handoff kept r4 bytes unchanged; current r5 task above supersedes
its movement pause/repair-next-action wording. Publication was independently verified.

## Active handoff — lateral movement route investigation

Owner r4 test accepted for fixed5s-expiry removal: session3 eleven completed reversals,27.031s override until verified native Deinit, no hard kill. One40ms stale episode recovered. See analysis/V01C38R4_OWNER_RUNTIME_20261031.md; this is bounded acceptance, not unlimited lifetime proof.
Owner explicitly allows earlier facing START to be deferred. It remains unresolved, not accepted as fixed. Current CODEX_NEXT supersedes old lifetime/input queue and authorizes only one-flat-wall lateral movement route investigation per AFTER_TURN_PLAN. No movement writes yet. Existing4096 budgets and all native/stale/identity gates remain.


## Lateral-route review completed — one missing original continuation

See analysis/FLAT_WALL_LATERAL_ROUTE_REVIEW.md. Existing authenticated Update
capture (0x1424530..0x14246d6,422 bytes, SHA matches static plan) was privately
verified and decoded89/89 instructions. It is NOT a complete logical function:
four conditional edges go to uncaptured0x14248f9 and terminal fallthrough is absent.
ONE selected original route is Update -> shared0x14248f9 continuation; helper CALLs
are untyped, not certified input/motion APIs. Next bounded acquisition is only
up to128 original bytes at0x14248f9 with current-build/section/runtime metadata,
using existing offline PE range primitives; no new runtime capture command exists.
No motion-write experiment admitted, no repeated input inventory/duration tuning.
Runtime/artifacts remain r4/package0.1.60. Earlier START is deferred backlog.

## Current handoff — repeated reversal lifetime

See analysis/V01C38R3_REPEATED_REVERSAL_RUNTIME.md. Supplied023446 r3 log session2 completes3 reversals and session4 completes2, then both hit5second override expiry. Video unavailable; precise visible-release alignment UNKNOWN. START remains displacement-based and unmodified.
Current CODEX_NEXT now authorizes replacing only mandatory normal5second expiry with authenticated session-bound continuation. This supersedes older preserve-five-second task constraints for that expiry alone; all freshness/emergency/build/identity/native safety gates remain. Earlier START timing work remains blocked separately. r4 lifetime change implemented; validation/publication status below.


## r4 lifetime implementation — validation complete

v0.1c38r4/package0.1.60 removes ONLY normal5s expiry in tick. Existing per-update/
per-write100ms freshness, native identity/current-code/normal and Deinit/disable
close/recovery gates remain; reversal never resets entry or generations. No
5s-only certificate dependency found in current revalidated A/B consumers.
Independent4096-per-path write/attempt budgets still apply (not unlimited writes).
Heading64/actor256/counter64 diagnostics remain independent of source permission.
Actual31s synthetic/Wine A/B run passes straight beyond5s and >=20 completed
reversals beyond30s with original session/generation/entry, plus close/reset gates.
Build/focused12/portable25/smoke7/native11 pass; canonical 901 PASS/5 SKIP/17 UNAVAILABLE.
Owner r4 persistence acceptance is now bounded VERIFIED-RUNTIME per latest owner evidence; prior synthetic validation remains distinct. INPUT inventory completed separately.
See analysis/V01C38R4_SESSION_LIFETIME.md.

## INPUT START follow-on — inventory completed after lifetime publication

Lifetime implementation e63afec169132aaeae36e3b5ec6b68c55dd6ba75 / record head
6af7b784505f06961dc8691341c080a10ca2179b pushed and independently verified before
this separate inventory. See analysis/INPUT_START_ADAPTER_INVENTORY.md.
Best existing directional definition is planar::Input.inputForward/inputRight,
but only test fixtures supply it; disabled Actor adapter is not a runtime producer.
Runtime hotkeys, SDK snapshots and lifecycle tokens do not supply game-accepted
move intent; msm2::input is orientation-source capture, not directional input.
No statically safe input address/API/type found, so no input probe/trigger added.
ONE next discovery target: action-mapped requested move vector consumed by the
original authenticated WallRun_Update before steering, with identity/type/frame/
focus/menu/freshness and pre-displacement ordering proof. No broad scan or API guess.
Runtime remains r4/package0.1.60; earlier START gain still unproven. Independent
4096 write quotas still limit long sessions; no unlimited-store claim.

## Current owner correction — 2026-10-31 JST

Supersedes duration-only acceptance/task wording below: owner requests earlier reversal START, not faster turn/animation. Approx1.1s is requested adjustment, not measured latency. r3 video/log supplied; visible lag remains owner-reported. No further duration tuning is authorized. Current CODEX_NEXT requests bounded source review and only necessary existing-value diagnostics; no behavior/timer change.
Supplied r3 log session1 exits override at17:10:57.972Z with bounded_test_window_5seconds, native Deinit at17:11:00.241Z. Source override and native WallRun persistence differ; matching video release to those events remains UNKNOWN. Preserve5s bound until separately reviewed.


## Reversal START review completed — documentation only

See analysis/REVERSAL_START_TIMING_REVIEW.md. Current trigger observes displacement,
then waits two eligible33ms samples. Acceptance sets logical turnStart; first
positive angular sample/publication/actual source commit are later distinct
boundaries. No existing authenticated pre-displacement intent is available;
1.1s cannot be subtracted from an existing reversal delay. No behavior patch or
new diagnostic justified without that missing directional-intent/time identity.
Existing bounded events distinguish candidate/acceptance/completion and source
exit/native Deinit; silent rejection/full frame timing remain unknown.

Five-second source budget starts at Transition.enter(), not reversal; reversal
never resets it. Supplied timeout/Deinit excerpts prove source/native lifetime
can differ, not that reversal causes release or straight WS override is unlimited.
Runtime remains v0.1c38r3/package0.1.59, unchanged and not accepted as the START
solution. No new owner update/game run required by this documentation review.

## Roadmap / current handoff — 2026-10-31 JST

Overall scope and order are reconciled in `docs/FEATURE_ROADMAP.md`.
Steering Probe tooling retirement is completed/published; see analysis/STEERING_PROBE_RETIREMENT.md.
Historical r3 duration experiment is implemented/tested but is not the requested START solution. Current START review is complete; do not re-execute CODEX_TURN_SPEED.md.
R2 supplied runtime now confirms reversals with remaining visible lag; six completed logged candidate-to-completion intervals approximately302–322ms. This supersedes earlier r2-runtime-UNKNOWN notes below; it is not input/animation latency.
After facing acceptance: flat-wall sideways movement proof, then four-way/diagonal movement and stop/contact/lifecycle foundation; camera only afterward. See `docs/AFTER_TURN_PLAN.md` for the staged handoff and proof boundaries. This is planning, not movement-write authorization.
Current five-second bound, C52 and every existing native safety gate remain.


## Current stage — START review complete; earlier directional-intent evidence missing

Branch: `codex/v01c20-edi-value-provenance`.
Do not merge `main` into this development line.

## v0.1c38r3 / package0.1.59 — duration-only experiment

See analysis/V01C38R3_TURN_DURATION.md. Supplied r2 six completed turns confirm
reversal with candidate-to-completion302–322ms; logged acceptance41–54ms and
turn248–270ms are not input latency. Qualitative visible lag remains; no exact
animation/video-clock alignment. Session3 had one25ms stale episode. Expected
five-second stops/verified Deinit/Up retention/Position writes0 remain.

Only post-entry reversal duration is now120ms through one named constant. Two
33ms observations, speed2/dot0.8/max gap250/equal-time WAIT, entry0.25s and all
native A/B/lifecycle/write gates stay unchanged. No new movement/animation/input
API. Canonical hooks 900 PASS /5 SKIP /17 UNAVAILABLE; build/focused/portable/smoke/native/release pass. Actual r3 response UNKNOWN. This experimental120ms is not animation sync or
total input latency. No owner deployment/game-test prose; future roadmap stays
unauthorized pending the separate acceptance/task handoff.

## Steering Probe retirement completed (tooling only)

Known WS Fast10/Slow5 probe stages/ZIPs are identity-checked and reversibly
archived outside Mods Library. Managed sparse policy excludes stages; source
builders/history retained. Unknown/foreign files refuse, unrelated library and
profile choices/order untouched. See analysis/STEERING_PROBE_RETIREMENT.md and
LOCAL_WORKSPACE. Workspace18 groups/environment28 tests/preflight/distribution
checks passed. r2 runtime bytes unchanged. Owner duplicate paths/UI acceptance
remain unverified. Publication recorded in CODEX_RESULT before queued r3 begins.

## v0.1c38r2 / package0.1.58 — correctness and tuning separated

Canonical evidence: `analysis/V01C38R1_REVERSAL_RUNTIME_RESULT_20261031.md`.
Implementation: `analysis/V01C38R2_REVERSAL_LATENCY.md`.
Owner confirms r1 reverses but perceives delay. Logged candidate-to-completion
474/358/366/353ms is not input latency. Update160->161 at the SAME timestamp
reset pending evidence unnecessarily; no lifecycle stale episode explains it.

A: equal-time different updates WAIT, preserving observation and candidate
baseline; no extra votes, events, turn progress or freshness. Genuine backward
wall/native order and >250ms gaps still reset. Correctness passed separately
with original100ms parameters before tuning, then rechecked on final code.
B: one named interval33ms for observation/confirmation; two samples remain
necessary (synthetic acceptance at66ms after baseline0). Speed2, dot0.8,
max250ms gap and fixed250ms turn, entry/A-B/Position-W/metadata/scales/five-second
contracts and diagnostic sampler100ms are unchanged. Actual r2 response: reversal confirmed with residual lag (supplied evidence above).

No source/input/velocity/Position writes or animation/input ownership claim.
Exact automated outcomes/publication in CODEX_RESULT; no cloud deployment.

## Shared checker correction — 2026-10-31

`Overstrike/scripts_proxy.dll` is permitted as a regular non-reparse installer
source; it is distinct from forbidden misplaced `Overstrike/winmm.dll`. Existing
root files remain intact/required. No automatic DLL relocation, new equality
requirement or profile change. Current source contract and owner-evidence limits:
`analysis/SCRIPTS_PROXY_INSTALLER_DEPENDENCY_20261031.md`.

Owner's later supplied log loaded v0.1c38, not proof of r1/Update-WS success.
The old updater checker executes before fetch, so a guarded one-time Git
fast-forward is required to obtain this correction (exact block in CODEX_RESULT).
That checker-only patch preserved v0.1c38r1/package0.1.57 bytes. Real-PC updater
and game acceptance remain unverified.

## Historical r1 orientation-only proof — v0.1c38r1 / package0.1.57

Canonical implementation: `analysis/V01C38R1_REVERSAL_HEADING.md`.
Accepted evidence: `analysis/WALLRUN_REVERSAL_RUNTIME_RESULT_20261030.md`.
The source-active reversal numerically retained Transform Forward while
position-difference motion reversed; later source-inactive comparison changed
Forward. No independent animation/input ownership follows.

The unchanged initial orientation transition is followed by a bounded
forward/back-only displacement observer: >=100ms/dt<=250ms, tangent speed>=2,
dot(entry Forward)>=0.8 or <=-0.8, two consecutive new-sign observations >=100ms
apart. The accepted turn rotates positively about the same wall normal through
180 degrees over0.25 active seconds, without mid-turn retarget or cumulative
heading drift. Invalid/gap/stale/session history does not bridge confirmation.
The thresholds are experimental, not engine constants.

Only the existing coherent A/B orientation basis is published differently;
Position/W/metadata/scales, all admission and stale/cleanup/timeout guards and
five-second budget remain. No movement/input/velocity/animation writes, c73,
new hooks/watches, steering assets or shared infrastructure changes.

Focused math (10 groups), portable (23), Windows build/smoke and owned A/B
fixture checks passed under Wine for the unchanged r1 runtime. The c67 wrapper
now resolves its child script beside its resolved __file__, preserving all
assertions and run_name. Root/source/unrelated-cwd verification all pass14 groups.
The unchanged canonical hooks command now completes successfully; exact counts
are recorded in CODEX_RESULT. No cwd workaround, skipped test or updater bypass.

Runtime/source/version/DLL bytes are unchanged by this runner repair. Actual
owner Windows Update-WS execution and r1 game response remain unverified; existing
Update-WS.cmd remains the deployment path. No local deployment performed.

## Accepted c72 outcome

Corrected c72 owner OFFLINE result remains **VERIFIED-STATIC**:

```text
repository_result = POST_C71_RUNTIME_BEGIN_STITCH_SCANNER_READY
c71 records = 102/102
all-successor-exact = 95/95
exact edges = 99/99/99
post_c71_uncertified_boundary_refusals = 54
reader/writer/rmw/address-only candidates = 0/0/0/0
live_qword_reads = 0
```

Direct-CFG continuation is paused. Do not automatically open c73.

Canonical detail:

- `analysis/V01C72_OWNER_OFFLINE_RESULT.md`
- `analysis/VANILLA_WALLRUN_STEERING_CONFIG_20261029.md`
- `analysis/WALLRUN_STEERING_PROBE_AB_RESULT_20261029.md`
- `analysis/WALLRUN_MOVEMENT_FACING_SOURCE_REVIEW_20261030.md`

## Current-build vanilla steering evidence

Authenticated MSM2 v2.810.0.0 vanilla assets:

```text
configs/hero/hero_WallRunSteeringSetup_Standard.config
asset id 948FA063808F7E18
size 544
SHA256 32418c218d2feb62fb9227caec321c00278e4500bc75db6c4015888359537b7b

configs/hero/hero_WallRunSteeringSetup_Indoor.config
asset id 83DF4507531061B1
size 428
SHA256 921a3b95b522f7bbebadf53c003d5569a0ae9f6cc740d1935d682fb9e3fe9c05
```

Both decode as `WallRunSteeringSetupConfig`.

Relevant Standard values include:

```text
MoveSpeedFast = 16
TurnDampFast = -40
TurnDampSlow = -20
TurnGainFast = -3.5
TurnGainSlow = -2.25
TurnMaxDown = 12
TurnSpeedDecelScaleMax = 2.5
TurnSpeedFast = 100
TurnSpeedSlow = 75
TurnSpeedSpeedScaleMax = 0.72
```

## Completed TurnSpeedFast runtime A/B

Probe:

```text
Standard.TurnSpeedFast: 100 -> 10
file offset 0x218: 0x64 -> 0x0A
```

Owner runtime result:

```text
probe ON ordinary WallRun: no visible heading-response change
probe OFF ordinary WallRun: no visible heading-response change
WS reversal with probe ON: moonwalk-like visible facing mismatch YES
WS reversal with probe OFF: moonwalk-like visible facing mismatch YES
WS disabled + probe ON ordinary WallRun: no visible heading-response change
```

**VERIFIED-RUNTIME, narrowly scoped:** the WS moonwalk symptom is baseline WS behavior, not caused by this probe. No visible ordinary-WallRun steering response was observed from `TurnSpeedFast 100 -> 10` in the tested maneuvers. This does not prove the field is unused.

Current Overstrike source confirms the probe package shape is valid for MSM2 format-version-2 stage installation, so invalid stage layout is not the leading no-effect explanation.

## Completed Slow5 probe and later extraction evidence

Owner observed no visible change from Standard `TurnSpeedSlow: 75 -> 5`.
This is a narrow owner-observed runtime result; actual Standard/Slow selection
and consumption remain **UNKNOWN**, and the isolation steps were not all
independently verified.

ChatGPT directly inspected the later supplied export (2026-10-30 JST):

```text
hero_wallrunsteeringsetup_standard(1).config
544 bytes
SHA256 d83095b5e68cc6fa20c95bc044345f7f46fd6c0a35a682df25374b140dfcec2d
exactly one byte differs from authenticated vanilla:
file offset 0x219: 75 -> 5
TurnSpeedFast at 0x218 remains 100
```

**VERIFIED-STATIC (supplied export):** the intended Slow5 payload is present.
Owner-workflow evidence supports installed replacement at the later extraction
time; source/copy hashes and a full GUI trace were not supplied. It does not
retroactively certify the earlier game session's installed state. The earlier
vanilla export does not establish installation failure. Extraction investigation
is sufficiently resolved; do not repeat it by default.

The Fast/Slow serial-probe stopping rule now applies. No further steering values,
c73, reinstall or repeated game test is requested.

## Historical c38 movement/facing source review — 2026-10-30

Canonical source locations and evidence limits:
`analysis/WALLRUN_MOVEMENT_FACING_SOURCE_REVIEW_20261030.md`.

**VERIFIED-STATIC (c38 source at 28c5fa6, before r1):**

- The reachable orientation path is telemetry `run` -> native-source `tick` ->
  `source_math::Transition`, then existing A/B caller-local source replacements.
- The entry Transform Forward is projected onto the wall to construct a saved
  target. Up becomes the wall normal; Forward/Right remain entry-derived after
  interpolation. Both source paths replace all orientation axes, not just Up.
- This runtime path does not select movement/input direction or rebuild that
  target when displacement reverses. The direction-aware `ws::Controller` and
  `ws::planar::Controller` helpers have test instantiations, not runtime callers;
  the legacy Actor writer is disabled. Movement sampling here is read-only.
- Existing diagnostics can log displacement and sampled Transform Forward with
  bounded/conditional coverage. Source Forward logs are not final Actor readback;
  retention diagnostics check Up. There is no independent visible-animation
  facing measurement or numeric three-way reversal comparison in those paths.

**HYPOTHESIS, not runtime causality:** entry-derived orientation-source retention
may separate from displacement handled elsewhere. It does not prove the final
Transform stayed fixed or explain the visible body/animation.

The subsequent `WALLRUN_REVERSAL_RUNTIME_RESULT_20261030.md` resolves the
numerical Transform-vs-displacement question for the supplied source-active
reversal. It does not certify animation ownership. The fixed r1 task now
supersedes this historical no-change handoff; runtime outcome for r1 remains
pending, with no serial steering changes or c73 authorized.

## Historical shared Overstrike mitigation — superseded

The previous launcher moved manager-side winmm, cleared ReadOnly attributes and
removed PID-only locks. Mod-Tools 1.2.0 removes these automatic mutations. It
permits a regular installer Overstrike/scripts_proxy.dll, refuses misplaced
Overstrike/winmm.dll unchanged, and uses process-lifetime OS ownership. Legacy
artifacts are preserved only after verified inactivity; no automatic process kill.

## Safety

Runtime script is `v0.1c38r2` (package0.1.58); only the authorized post-entry
orientation-source reversal behavior changes. C52 remains binding:

`PRODUCTION_VCH_WITNESS_INTEGRATION_REVIEW_FAIL`

All native publication/allocation/base/range/lifetime/ownership/destination/CFG/EH/production/watch gates remain closed.

## Publication verified

Implementation commit `a194f0f5e0a4f902b8b7855cd717fca69635eb8a` pushed to
`codex/v01c20-edi-value-provenance`. Independent checkout fetched GitHub HEAD;
local HEAD, independent FETCH_HEAD and ls-remote agree. All21 changed file blobs
match local bytes. Verified with `python3 /tmp/ws-lifecycle-publication.py`.
This follow-up records publication only; executable/tested bytes unchanged, so the
completed full pipeline is not repeated for this documentation-only record.
Owner source worktree/KIT/r5 deployment are NOT updated by this publication.
Five preexisting untracked files remain unstaged. No main merge/force/reset/cleanup.


## r6 validation completed — 2026-10-31 JST

Final cross-build, focused5 + existing heading17, portable35, smoke7 and canonical
hooks906 PASS/5 SKIP/17 UNAVAILABLE complete; release/package/CRC/final source-byte
audit pass. Five optional historical captures/replays absent; native VCH evidence
unavailable remains closed. Actual r6 owner game and offline native continuation
remain UNAVAILABLE, not native causal proof. Diagnostic-only partial success;
Chat supplies numbered comparison. No old WSL diagnostic or unchanged r5 repeat.
Exact commands/expectations/results and artifact hashes in CODEX_RESULT/analysis.

## Publication verified — r6

Implementation/artifacts commit `d7a0f53f54d602f992813a0039f6043aefda4e1c` pushed to
`codex/v01c20-edi-value-provenance`. Independent GitHub fetch/FETCH_HEAD, local HEAD
and ls-remote match; all24 changed file blobs (including three artifacts) match
local bytes: `python3 /tmp/ws-r6-publication.py` PASS. This final record-only commit
changes no runtime/tested source/artifact bytes; no rebuild/test repeat needed.
Owner installed runtime is NOT updated by Git publication. The installed Update-WS
is the later r6 update path; numbered owner comparison comes from Chat separately.
No unchanged r5 game run or old WSL inspection requested. Five preexisting untracked
files remain unstaged/preserved; no main merge, force/reset/clean or process kill.

## Publication verified — offline helper

Implementation commit `2ae748985cabe49f0ca614662904d7f1a84884e3` pushed to
`codex/v01c20-edi-value-provenance`. Independent GitHub fetch, FETCH_HEAD, local
HEAD and ls-remote agree; all7 changed blobs match checkout bytes using
`python3 /tmp/ws-offline-publication.py`. Runtime/artifacts remain r6 unchanged.
This follow-up records publication only; focused tests are not repeated because
no executable/tested bytes changed. Five original untracked files preserved,
no main merge/reset/force/clean. Owner actual extraction still UNAVAILABLE.
Chat's ONE fresh-bootstrap block in CODEX_RESULT obtains only small private JSON;
no Update-WS/full rebuild or unchanged game test required by this task.

## Publication verified — fixed77

Implementation `4d277d83a676b364da7a4d90feb643f244341ae6` pushed to
`codex/v01c20-edi-value-provenance`. Independent GitHub fetch/FETCH_HEAD/local
HEAD/ls-remote agree; all7 changed blobs match local bytes with
`python3 /tmp/ws-fixed77-publication.py`. Subsequent record-only change does not
alter tested code/runtime/artifacts, so no test/rebuild repeat needed.
Owner complete77 acquisition remains UNAVAILABLE, not synthetic PASS. ONE new
fragment77 bootstrap action is in CODEX_RESULT; no old41-only repeat/game test.
Five original untracked artifacts preserved; no main merge/reset/force/clean.

## Publication verified — shared successor

Implementation `d55d58d96853244d15ed48481b3987ed4b0fb319` pushed to
`codex/v01c20-edi-value-provenance`. Independent GitHub fetch/FETCH_HEAD/local
HEAD/ls-remote agree; all7 changed blobs match via
`python3 /tmp/ws-successor-publication.py`. Follow-up changes records only, so
focused tests/build are not repeated for unchanged executable/runtime bytes.
Actual successor and owner Windows remain UNAVAILABLE; one new successor JSON
bootstrap only, no repeated77 or game/update/full build. Five original untracked
files preserved. No main merge/reset/force/clean or unrelated process mutations.


## R7 validation completed

Final build, portable36 emitted groups+selector4 unittest cases, smoke7,
canonical907 PASS/5 SKIP/17 UNAVAILABLE, package/release/source/CRC audit passed.
First unchanged reset fixture assertion failed once; unchanged isolated12 PASS/
1 SKIP and full retry+final canonical pass, no reset/restore/test deadline change.
Final idle-budget refinement tested by80 native idle polls before OFF attempt.
Owner Windows selector/loader/actual ON-OFF down comparison remains UNAVAILABLE.
No descending fix claim; Chat supplies numbered comparison after publication.

## Publication verified — r7

Implementation/artifacts commit `0cd1ed7e94e4633d3ba4817e02f548a780c85490`.
Initial push correctly rejected because remote gained documentation-only262e95b
(WSU_REFERENCE_REVIEW_20261031.md) during validation. Read/retained that parallel
reference research, which explicitly leaves current task unchanged. Merged ONLY
same development branch, not main; merge `f82d42a14574f479d60011acf2eb8417572c1a3e`
pushed successfully. No rebase/force/reset or source/artifact change from merge.
`git diff --exit-code 0cd1ed7 HEAD -- source BUILD_MANIFEST.json 'MSM2-WS-v0.1c38r7*'`
exit0. No rebuild needed for this documentation-only merge/record.
Independent GitHub fetch/FETCH_HEAD/local HEAD/ls-remote agree; all26 changed blobs
including three new runtime/source artifacts and parallel note match checkout
bytes: `python3 /tmp/ws-r7-publication.py` PASS. Subsequent record commit changes
only this result/state, not tested bytes. Five old untracked artifacts preserved.
Owner runtime is not deployed by publication; normal Update-WS -> Install mods
is the later owner installation step. Chat supplies numbered ON/OFF comparison;
selection uses installed WS INI through the dedicated tool, full restart, Run
only after selection; RESTORE exact original bytes. No improvement claim.

## Open (owner decision 2026-12-11, not started)

- Face-gravity fall altitude release: while falling along a face gravity (no LB edge fall, possibly upward), above a set altitude (higher than any building, out of vanilla reach) WS ends like B and world gravity returns. On/off by a WallSprint.ini key (later switchable from Mod Settings). Altitude value open: decide after finding the map's tallest building.
- Test location: almost all runtime tests so far were at the cornice / billboard / post spot. After M21gi and the no-LB edge spec are checked there, tests move to owner-chosen locations (owner makes saves); the no-LB vertical edge fall test runs there.

## No-LB edge spec status (2026-12-11)

- M21gj (no-LB edge of a downward face keeps the face-gravity fall): VERIFIED-RUNTIME. Underside outer edge without LB, upward fall y 8.3 -> 470 (run 20261211-103015) and y 8.6 -> 33.5 (run 20261211-104959); no cancel.
- No-LB top edge of a vertical face: VERIFIED-RUNTIME (run 20261211-102253 01:28:27). The hero fell 3.1 m along the face gravity onto the building wall behind (contact landing), and WS went on.
- M21gk (air dodge 0xB44BC00 counts as B): VERIFIED-RUNTIME. ALT during the upward fall gave cancel_by_B and world gravity (run 20261211-104959 01:55:39).
- Not verified at runtime:
  - No-LB fall onto a face at a different angle.
  - A convex slope edge without LB: the cornice slope's top is an inside corner, and no convex slope edge was found here.
  - No-LB vertical (building corner) edge.
  - M21gi.
- Open:
  - The LB walk-off top path bypasses the M21gd hold (run 20261211-105621 02:05:01).
  - stuck_cancel at the slope/underside inside corner (run 20261211-112837 02:35:13).
