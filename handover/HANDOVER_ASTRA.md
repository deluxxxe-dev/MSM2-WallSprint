# WallSprint (MSM2-WS) handover to Astra6.3

Written 2026-12-12 by Claude (Opus 5.5). Work was stopped by the owner at this point; this file is the complete entry point for an agent that starts with no context.

- Repository: `https://github.com/deluxxxe-dev/MSM2-WallSprint.git` (private, owner `deluxxxe-dev`)
- Branch: `codex/v01c20-edi-value-provenance` (the only development branch; never merge `main` into it, never force-push)
- Latest test: M21kf (`f83d3c5`), log 20261213-103140. Clean upward swing chain. Check SwingJump retries after wall entry. Use manual 5 for the big wall. See CODEX_RESULT and OPEN ITEMS for outstanding cases.

---

## 1. What WallSprint is

A native script mod for Marvel's Spider-Man 2 (PC, Steam app id 2651280). It lets Spider-Man stand, walk, sprint and jump on any face (walls, slopes, undersides) with gravity turned to the face's normal ("face hold"), wrap over edges (LB / right mouse button), and use the game's own moves on faces: parkour, web swing, web wings. Terms used everywhere: **WS** = this mod's Wall Sprint, **WR** = the vanilla Wall Run.

The mod is a DLL (`WallSprint.dll`) plus `WallSprint.ini`, packed into a `.script` package that the mod manager **Overstrike** installs into the game's `scripts\` folder. It hooks game functions with MinHook (vendored) after checking a SHA-256 of each function's first 64 bytes (exact-build guard, fail-closed).

## 2. Owner rules (keep them)

- Talk to the owner in Japanese, short and plain. Everything in the repository (code, comments, log strings, docs, commit messages) is English.
- The owner wants autonomous work: build, install, run the game and test yourself, then go to the next open item. Do not stop on your own; stop only when the owner says so, when only the owner can unblock, or when all of part E is done. Give a short progress line every 1-2 minutes during long waits.
- Never drop or silently postpone an open item. Every report lists what is still open.
- Label facts: VERIFIED-RUNTIME (seen in a log or on screen), VERIFIED-STATIC (read in the exe), HYPOTHESIS. One uncertain change at a time; one hypothesis -> one change -> one game run.
- Owner must-haves (CLAUDE.md): (1) on a face the hero moves exactly like on the ground, no shaking or jerks; (2) the turned gravity stays in the air too (after a jump or step-off he falls along the face's gravity until a new WS or B).
- Part E order: movement first (web swing and web wings under turned gravity, parkour on faces as on the ground), then combat, the settings menu, distribution. No one-off step hops.
- LB wraps may turn any angle; after a wrap gravity is the new face normal and the camera is level. WS on/off: repeated press of a rarely used button (default ON). The step camera must not turn twice on a step.
- Saves: you may create saves in empty slots; never overwrite or delete one. In the load list `R` deletes and `F` starts New Game+: send only `S` and `ENTER` there.
- Esc (pause menu, load a checkpoint) may be used.
- No force push, no history rewrite, no large deletions, never touch other mods (`Mods-Developing\MSM2-SF`, `MSM2-IDLE`, ordinary mods). Commit only derived facts from the exe (RVAs, offsets, constants, hashes), never function bodies. No raw logs in the repo.
- No Steam sign-in or password entry by the agent. Never start Overstrike by any way other than Update-WS or with the game folder as working directory.
- The owner plays through Parsec; SendInput tests may not match their input (RMB was missed once by GetAsyncKeyState).
- Collect reusable engine findings in the Wisdoms guide (repo `deluxxxe-dev/MSM2-Wisdoms`, `docs/MOVEMENT_CAMERA_MODDING_GUIDE.md`, open PR https://github.com/deluxxxe-dev/MSM2-Wisdoms/pull/2 on branch `claude/movement-camera-modding-guide`; merging is the owner's step).
- `AGENTS.md` names `docs/CODEX_NEXT.md` as the task boundary, but that file still describes M20 (done 2026-11-26). The current work comes from the owner's standing order above (part E first, then the OPEN ITEMS list). Do not fall back to M20.

## 3. The owner's PC: every location

Windows 11, PowerShell 5.1, Git for Windows (Git Bash), Python 3.10 (the `py` launcher and `python` on PATH), WSL2 with the distribution `Ubuntu-24.04`, Steam, Overstrike.

| What | Where |
|---|---|
| Game root (`<game>`) | `C:\SteamLibrary\steamapps\common\Marvel's Spider-Man 2` (contains `Spider-Man2.exe`, image base 0x140000000) |
| Installed mod files | `<game>\scripts\WallSprint.dll`, `<game>\scripts\WallSprint.ini` (player settings, re-read within 1 s of a save, see `docs/SETTINGS.md`), plus other mods' files there (`ArachnidFramework.dll`, `modsettings.dll`) |
| Shared Overstrike | `<game>\Overstrike\Overstrike.exe`, working directory must be `<game>`. Its profiles are in `<game>\Overstrike\Profiles` |
| Mods Library (all mods Overstrike sees) | `<game>\Mods Library\` (ordinary mods, `ModSettings.script`, ...). Do not change anything here except the WS workspace |
| WS workspace | `<game>\Mods Library\Mods-Developing\MSM2-WS\` |
| - active package | `MSM2-WS\MSM2-WS-v0.1c48.script` (exactly one active `.script` under `MSM2-WS`, only at its root) |
| - updater | `MSM2-WS\Update-WS.cmd` (and `Migrate-WS.cmd`, one-time, not used now) |
| - git clone | `MSM2-WS\_source\` (this repository; sparse checkout that hides archive files from Overstrike) |
| - runtime logs | `MSM2-WS\logs\MSM2-WS-v0.1c48-YYYYMMDD-HHMMSS.log` (one per game start; time is local, line times are UTC) |
| - old builds | `MSM2-WS\_archive\` (`*.script.disabled`, `*.zip.disabled`; no visible zip/rar/7z anywhere under MSM2-WS) |
| - inputs | `MSM2-WS\_inputs\` (owner-supplied files) |
| Other dev mods (do not touch) | `Mods-Developing\MSM2-SF`, `MSM2-IDLE`, `MSM2-WS-Assets` |
| WSL toolchains | `/workspace/toolchains/windows` (mingw-w64 g++/gcc posix, clang 19), `/workspace/toolchains/analysis-python` (Python with capstone), `/workspace/toolchains/wine`, `wine-prefix` |
| Test kit | `MSM2-WS\_source\handover\kit\` (section 6) |

Main code: `source/src/NativeHooks/camera_ref.cpp` (almost everything: face hold, camera, swing, wings, parkour), `source/include/msm2/swing_frame.hpp` (swing frame math), `source/include/msm2/*.hpp` (other pure helpers, unit-tested), `source/src/msm2/telemetry.cpp` (INI keys, log setup). Source asserts for every change: `source/tools/test_face_wr_start.py` (prints `M21xx PASS`; when a change alters a line that an older assert names, update that assert). Docs: `docs/PROJECT_STATE.md` (OPEN ITEMS on top), `docs/CODEX_RESULT.md` (every step, newest first), `docs/FEATURE_ROADMAP.md`, `docs/SETTINGS.md`, `docs/DEVELOPMENT_MANUAL.md` (Japanese; workspace, git, backup), `docs/LOCAL_WORKSPACE.md`, `docs/LOGGING_CONVENTION.md`, `source/BUILD.md` (toolchain setup).

## 4. Setting up a new machine (only if the toolchain is missing)

On the owner's PC everything already exists. If you must rebuild it (from `source/BUILD.md`):

1. Install WSL2 and `Ubuntu-24.04`; make `/workspace` writable by the WSL user.
2. From a checkout of this branch in WSL, in `source/`: `WALLSPRINT_WITH_WINE=1 bash tools/setup_cloud.sh` then `bash tools/setup_analysis.sh`. This creates `/workspace/toolchains/{windows,analysis-python,wine,wine-prefix}` with pinned versions.
3. On Windows: Git for Windows, Python 3 (`py`), Steam with the game, Overstrike in `<game>\Overstrike`.
4. Create the workspace layout of section 3 by cloning the repository into `MSM2-WS\_source` with the branch above (the updater's `migrate`/`update` checks the layout and refuses anything unexpected; read `docs/LOCAL_WORKSPACE.md` first).
5. Git push needs the owner's GitHub credentials (already stored on the owner's PC; the agent never enters passwords).

## 5. The update / build / install loop (do it exactly like this)

Use Git Bash. Set once per shell:

```bash
export MSM2_GAME="/c/SteamLibrary/steamapps/common/Marvel's Spider-Man 2"
WS="$MSM2_GAME/Mods Library/Mods-Developing/MSM2-WS"
K="$WS/_source/handover/kit";  KW="$(cygpath -m "$K")"      # Windows Python needs C:/... paths
LOGS="$WS/logs";               LD="$(cygpath -m "$LOGS")"
KL="/mnt/c/SteamLibrary/steamapps/common/Marvel's Spider-Man 2/Mods Library/Mods-Developing/MSM2-WS/_source/handover/kit"   # same folder seen from WSL
```

1. **Edit** the source in `_source`.
2. **Quick check** (about 80 s): `MSYS_NO_PATHCONV=1 wsl -d Ubuntu-24.04 -- bash "$KL/chk.sh"` -> must print `COMPILE OK` and your new `M21xx PASS`. It compiles the main files with mingw `-Werror` and runs the source asserts. GCC's `-Werror=misleading-indentation` fails on `if (x) a; b;` or `for(...) a; b;` on one line: split such lines. Unit tests that `chk.sh` does not run (for example `source/tools/test_face_walkoff.py`) run in WSL with `python3 tools/<name>.py` from `_source/source` (use a script file; inline `bash -c` quoting breaks on the apostrophe). Delete `_source/source/build/` afterwards (git-ignored test output).
3. **Commit and push** to `origin codex/v01c20-edi-value-provenance`. Update-WS builds what is on GitHub (it fast-forwards `_source`), so an unpushed commit is not built. It refuses tracked changes in `_source` and untracked files that are not git-ignored.
4. **Close the game**: `powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$K/killgame.ps1")"` (also kills the PSPC_SDK helpers and crashpad; leftovers make the next Steam launch hang at "launching"; if Steam still sticks, restart Steam).
5. **Start the update** in the background and watch it:
   ```bash
   rm -f "$K/update.log" "$K/keys.lock"
   cmd.exe //c "$(cygpath -w "$K/runupdate.cmd")"      # background; writes $K/update.log
   bash "$K/watch.sh"                                    # background; ends on exit= or 180 s without growth
   ```
   `runupdate.cmd` calls `MSM2-WS\Update-WS.cmd` with `MSM2_WS_NO_PAUSE=1`. Update-WS: closes Overstrike, checks `_source`, `git pull --ff-only`, builds in WSL (`source/tools/windows/workspace-build.sh` -> `source/tools/build_windows.sh`), runs the test suites (native and under wine), packages, deploys exactly one `MSM2-WS-v0.1c48.script`, archives old ones, and opens the shared Overstrike. It takes 8-12 minutes. **Make no edits in `_source` while it runs.**
6. **Hang check**: quiet stretches of 1-2 minutes are normal, and lines like `winedevice.exe c0000135` or `UNAVAILABLE: c50 ...` are noise. If `update.log` does not grow for more than ~4 minutes and `wsl -d Ubuntu-24.04 -- ps -eo pid,etime,pcpu,args --sort=-pcpu` shows `orientation_trace_smoke.exe` idle under wine, kill it (`pkill -f orientation_trace_smoke; wineserver -k`) and start the update again. An interrupted update can simply be rerun (its lock checks whether the holder process is alive).
7. **Success** = `update.log` ends with `WS update complete: MSM2-WS-v0.1c48.script ...` and `exit=0`. Overstrike is then open.
8. **Install**: `powershell ... -File "$(cygpath -w "$K/mvos.ps1")"` (moves Overstrike to 0,0, 1000x1000, brings it forward), `... "$K/fg.ps1"` (prints the foreground window; must be Overstrike). Then click **Install mods** at screen (465,554) (needs a GUI-control tool; the selection of mods is already saved in the profile: ordinary mods + SF + WS). If the click lands on another window (desktop shell, Parsec), run mvos/fg again and click again.
9. **Verify the install**: `$MSM2_GAME/scripts/WallSprint.dll` must be less than ~90 s old (`echo $(( $(date +%s) - $(stat -c %Y "$MSM2_GAME/scripts/WallSprint.dll") ))`). Otherwise the install did not happen and any test would run the old DLL.
10. **Start the game**: `cd "$LOGS"; bash "$K/start4.sh" 5` opens the load list and stops. Check the highlighted row on screen every time. The initial selection varies. Use S if needed and check again. Only after confirming Save 1 manual 5 (2026-12-13 08:48, 79%, Spectacular), use `bash "$K/kb.sh" down:ENTER wait:150 up:ENTER`. Wait for position (-194.565,7.442,117.654) to settle. For the old route use argument 4, verify manual 4 (2026-12-11 23:09) and position (-151.761,5.981,136.815). Loading a different save can change the automatic save.

Never run Overstrike from another place; a second instance with the wrong working directory once installed a stale v0.1c38. The desktop shortcuts `MSM2 - Overstrike` / `MSM2 - Play Modded` only launch; they do not update.

## 6. Test kit (`handover/kit/`)

Paths come from each script's own folder and from `MSM2_GAME`; the exe tools need `MSM2_EXE` (WSL path of `Spider-Man2.exe`). The repo path has an apostrophe and spaces: always quote it; pass Windows Python `C:/` paths (`$KW`, `$LD`); never put the path inside a single-quoted PowerShell/cmd string.

| Script | Use |
|---|---|
| `chk.sh` (WSL) | compile check + source asserts (5.2) |
| `runupdate.cmd`, `watch.sh` | Update-WS without the pause, log to `update.log`; the watcher |
| `killgame.ps1`, `mvos.ps1`, `fg.ps1`, `wins.ps1` | close the game and helpers; place Overstrike; show / find windows |
| `start4.sh 5` | launch to the load list for the big wall. Check the highlight before Enter (5.10) |
| `bigwall5.sh` | after loading manual 5, descend and run to the big wall, checking each position |
| `near4.sh here` | from the start point to the street near the old test wall (about -165,121) |
| `kb.sh 'down:W' 'wait:300' 'up:W' 'move:dx,dy,n' ...` | SendInput keys/mouse to the game (`kbseq.ps1`). Keys: W A S D SPACE SHIFT CTRL ALT ESC ENTER TAB C Q E F R X Z V, RMB. Brings the game forward, checks before every key that the game is in front, aborts (releasing held keys) if not. One key script at a time (`keys.lock` via `one.sh`). |
| `goto2.py LOGDIR x,z [x,z ...] tol=M` | closed-loop street walk using the log's `position=`; prints `reached N`; delete `walk.out` first |
| `face.py LOGDIR deg` | turn the hero to a heading (atan2(z,x) degrees) on the ground |
| `faceon.py LOGDIR x y z` | on a face: turn the hero's forward to a direction in the face plane |
| `cap.sh dsfn.py RVA [END]` (WSL) | disassemble one exe function (capstone), float constants and strings shown |
| `cap.sh sha64.py RVA ...` (WSL) | SHA-256 of the first 64 bytes at an RVA, for a HookSpec |

Example: `MSYS_NO_PATHCONV=1 wsl -d Ubuntu-24.04 -- env "MSM2_EXE=/mnt/c/SteamLibrary/steamapps/common/Marvel's Spider-Man 2/Spider-Man2.exe" bash "$KL/cap.sh" dsfn.py 13323E0`. Visual Studio's `dumpbin /disasm` also works on the exe.

Keyboard in the game (VERIFIED-RUNTIME): sprint = Shift; swing = Shift held in the air (sprint, tap Space, keep Shift; the swing starts ~0.65 s later); Space held in the air = web zip; F in the air = web wings; LB = right mouse button; ALT = dodge. Hold keys at least 0.2 s. 100 mouse units turn about 11 degrees.

### Big wall test (all swing and wings tests; face n = (0.93, 0, -0.36))

```bash
# After 5.10, with manual 5 loaded and its position verified:
cd "$LOGS"; bash "$K/bigwall5.sh" || exit 1
# now on the wall at y ~17-20 (log: WS_FACE_STATE_CHANGE ... hold=1 face_state=pinned)
python "$KW/faceon.py" "$LD" 0 1 0          # face up the wall
# chained swing (keeps swinging while Shift is held):
bash "$K/kb.sh" 'down:SHIFT' 'down:W' 'wait:900' 'down:SPACE' 'wait:150' 'up:SPACE' 'wait:6000' 'up:W' 'up:SHIFT' 'wait:2500'
# web wings:
bash "$K/kb.sh" 'down:SHIFT' 'down:W' 'wait:900' 'down:SPACE' 'wait:150' 'up:SPACE' 'up:SHIFT' 'wait:350' 'down:F' 'wait:200' 'up:F' 'wait:3500' 'up:W' 'wait:1500'
```

Then read the newest log: `grep -a "WS_FACE_SWING event=\(prep\|begin\|end\|release_flags\|track\)" <log>`.

## 7. Reading the logs

- `WS_FACE_STATE_CHANGE from= to= hold= face_state=`: hero state changes. States: Jump 0xB44F0A0, edge Jump 0xB44F4C0, Fall 0xB44E0B0, Land 0xB44FD00, Swing 0xB454950, SwingJump 0xB45D6B0, Wings 0xB4691D0, idle on a face 0xB4595E0.
- `WS_FACE_SWING event=prep|begin|start|end|sample|tick|track|release_flags|swing_jump|hunt|check`: swing on a face. `dist` = metres off the face, `rope` = distance to the real anchor, `cuts` = ticks held off the face, `extra_n` = movement along n not made by the swing step, `v_game` = the swing's velocity in its own (turned) frame.
- `WS_FACE_WINGS event=start|sample|height|end`, `WS_FACE_NATIVE_MOVE event=start|sample|end kind=parkour|swing|wings`.
- `WS_FACE_FALL event=release|land reason=...`, `WS_GRAVITY_FORCE_REAPPROACH`, `WS_FACE_PLANE_STEP`, `WS_FACE_REPIN`: the hold's own corrections.
- `<TAG> event=hook_bad ... mh=N`: a hook group refused (MinHook status; 8 = unsupported function). Hook groups are all-or-nothing.
- `position=(x,y,z)`, `transform=0x...` (hero transform: +0x10 up, +0x20 forward, +0x30 position).

## 8. What works now (VERIFIED-RUNTIME)

- Standing, walking, sprinting and jumping on walls, slopes and undersides; LB wraps over edges and corners; landing on faces (many M21* steps, see CODEX_RESULT).
- Parkour on a face: the game's own climb over an obstacle (M21ik-M21io), facing up the wall during the climb, camera follows.
- Web swing on a wall: starts (gate bit 31 of TM+0x7C0 cleared for the start and release checks), runs in a frame turned to the face with a made-up anchor 25 m out from the hero, stays off the wall (M21jg), about 6.5 m per swing, then SwingJump; chains while Shift is held (M21jh-M21jj).
- Web wings on a wall: glide and land on the wall (M21jb).

## 9. Swing chaining and landing history

- M21jl (`ec81dcd`, installed, tested, log `MSM2-WS-v0.1c48-20261212-103005.log`): log-only. At both swing releases `+0x719` was 0 and `+0x4F4` about 1500, so the release came from the swing path check 0x133BCA0 (result 1/2) or the input flag `sil` (transition manager 0x113AF20/0x113AF10), not from the other two flags. Swing 1: 70 ticks, speed rose to 9-10 m/s, rope shortened 25.9 -> 23.6 m.
- Cause of the hanging second swing (VERIFIED-RUNTIME, same log 01:35:54.409-.611): after the swing jump the hero flew 8.25 m/s up the face 3.3 m off it; 0.2 s later the hold's walk-off "quiet landing" (`WS_FACE_FALL event=land reason=game_fall_ended`) fired because there was no world-down speed, pinned him in the air and zeroed his speed. Swing 2 then started at rest; while it ran, something outside the swing step moved him ~0.03 m per tick back along the wall (`extra` in the tick lines, HYPOTHESIS: the pinned hold), the game's swing speed collapsed at tick ~22-44 and the swing dangled for 4 s.
- **M21jm (`d9b64d6`, pushed, NOT built, NOT tested)**: a flight released from a swing or glide (`FaceWalkoff::flight`) no longer ends through the quiet landing for 3 s; it ends by touching the face (probe contact). Unit test `test_face_walkoff.py` and source asserts pass. **Next step**: run the update (section 5), the big wall chained swing test, and check that no `land reason=game_fall_ended` appears ~0.2 s after the swing jump, that swing 2 starts with speed, and that the hero still lands on the wall afterwards (or falls along the face gravity). If the hold's pin during swing 2 still pulls him back, look at what the pinned hold does during `nmKind == 2` (`gfStep`, around the `nativeMove` block in `camera_ref.cpp`).
- Release flags (VERIFIED-STATIC, 0x13323E0): A = time in state (0x367DD60 = now - [st+0xE0]) > 0.25 and byte [st+0x719] != 0; B = 0x146A850(st+0x140) (true when [st+0x38C] > 0.05 or [st+0x1D8] > 0.1) and not A and [st+0x4F4] < 0.1; C = path check result; plus `sil` from [st+0x718] and the transition manager. 0x133BCA0 cannot be hooked with MinHook (mh=8, M21jk); that refused hook is still in the code and only logs `hook_bad`.

### M21jm runtime follow-up (2026-12-12)

Update-WS completed (exit 0, M21jm PASS) from a3510e9, including d9b64d6. Overstrike installed MSM2-WS-v0.1c48.script and the DLL was 3.6 s old at verification. Big wall keyboard test (log 20261212-115607, VERIFIED-RUNTIME, two attempts): the sustained swings lasted 82 and 73 ticks and entered SwingJump at 03:03:20.489 and 03:04:35.803 UTC. Neither produced game_fall_ended at about +0.2 s. Both entered face fall via world_down_window_acceleration, ended that fall at face_transfer and reached Land with hold=1 and face_state=pinned at +0.944 and +0.919 s. No post-SwingJump swing began while Shift was held, so entry speed remains unverified. The second attempt also logged several 0-1 tick starts before its sustained swing.

### M21jn runtime follow-up (2026-12-13)

Log 20261213-014639: three swings then face contact. Swing 2 began at zero speed 12 ms before the native move logged game_fall_ended. The native move takeover also emits this reason. M21jo tests passing the flight velocity into the next swing.

### M21jq runtime follow-up (2026-12-13)

The big wall chain reached six swings. Five swing_takeover events preserved the plane and speed, then contact on the same wall. An edge leap reached another wall. Wings landed there in both directions. A separate downward swing entered ParkourPivot during flight and the watchdog cancelled the hold.

### M21jw runtime follow-up (2026-12-13)

The big wall second swing sustained speed after correcting a repeated frame rotation. In logs 20261213-043414 and -044444 it moved 43.79 and 43.50 m. To approach the steep side contact in -043414, do the upward chain from y=19, wait for idle around (-273,103,96), then try two downward chains. M21jx tests a side slide on that route.

### M21jx runtime follow-up (2026-12-13)

From (-270,99.66,85.98), n=(0.985,0,-0.174), face down and use the same chain input. In 20261213-080458 this led to the corner at (-288.6,75.1,143.1). Watch for M21jy corner_support and stable idle there. The side_slide route in -043414 went in the opposite z direction and remains open.

### M21jy runtime follow-up (2026-12-13)

Big wall swing 2 at 23:30:49.839 UTC was a zero-speed restart with no early landing. M21jz checks the initializer residual. The owner explicitly includes zip in movement parity. Compare all actions to the same input on ordinary ground, expressed in the local frame.

### M21jz runtime follow-up (2026-12-13)

Manual 5 reduces the approach from about four minutes to 38 seconds after verifying the spawn. Swing 2 carried 6.68745 m/s over a 0.00686 m/s initializer residual. Check for a walk re-pin during flight and opposite sideways drift with the same forward input.

### M21ka runtime follow-up (2026-12-13)

Use manual 5. Test wings in both directions from the big wall, then sprint up to y=71 and try the downward swing. Log -091617 saw two short glides and a three-swing chain, but the jump's planar speed was lost on entry each time.

### M21kb runtime follow-up (2026-12-13)

All three chains carried speed. Compare forward and lateral travel at the second start. M21kc tests the same jump speed loss with wings. Check the two glide velocities, travel, landing and a separate glide after swing release.

### M21kc runtime follow-up (2026-12-13)

Close long glides with a second F after about two seconds. A glide from a swing past the top of the wall continued with no keys held until test shutdown. Check manual 5 and the automatic entry before loading. M21kd tests the swing exit velocity estimate.

### M21kd runtime follow-up (2026-12-13)

Check downward travel in wings and swing with M21ke. Count WS_FACE_FALL_UNDO during each move. The log is capped at 100. Retest first swing speed if several 0-1 tick exits occur.

### M21ke runtime follow-up (2026-12-13)

For the downward swing chain, start near y=71 and aim down the wall. Hold Shift and W for 900 ms, tap Space for 150 ms, wait 1450 ms, release Shift for 260 ms, re-hold Shift for 1600 ms and release both keys. Check restart_speed, swing_takeover, contact and same_surface. Compare the held Shift case separately.

### M21kf runtime follow-up (2026-12-13)

A ground swing from (-294.22,0.85,130.45) toward (-0.93,0,0.36) entered the wall at (-346.80,19.08,154.05). The next swing lost its speed across immediate retries. Check jump_retry, from_jump and actual velocity on every restart.

## 10. Open items (do not lose any)

The complete list is `docs/PROJECT_STATE.md` OPEN ITEMS (A: changed, in-game check pending; B: changed, situation not seen again; C: known problems without a fix; D: needs the owner; E: features). In short:
- E swing: short swings, lateral drift, late stall, downward swing into ParkourPivot, swing release cause (path check vs `sil`), synthetic anchors.
- E wings: fall/land pose flapping after a landing.
- E parkour: climb and one edge leap seen. Check ledge catches, other vaults and wall-run-like moves.
- C: post corner push-outs and single camera frames up to 4-5 degrees; height jumps over an underside rim; inner top corner camera jerks; fall/land pose swaps in transfers; web zip late pose, facing and camera lag; shallow air entry; ground-to-flush-wall wrap; polish (sprint turning, feet off the wall).
- A: camera changes M21ig/ih/ij and others listed there need an in-game check.
- D (owner): real pad (LB, on/off button) and Parsec check, key map, Wisdoms PR merge, save slots 4 and 6 made by tests, zip past a side edge without LB.
- Then combat, settings menu, distribution (Nexus).

## 11. How to add work (conventions used so far)

- **Step names**: every change is one step `M21<letters>` in order (last: M21jm; next: M21jn). A redo of a step is `-r1`, `-r2`. One hypothesis per step.
- **Code comment**: put a comment right above the change with the step name, the log and time it is based on and the label, then what changes and why, e.g.
  `// M21jm (log 20261212-103005 01:35:54.409-.611, VERIFIED-RUNTIME): <what was seen>. <what this step changes>.`
  Leave older step comments in place; they are the history of why the code is as it is.
- **Logs**: new diagnostics use the existing tags (`WS_FACE_SWING event=<name> key=value ...`), with a hard line cap (`std::atomic<unsigned>` counter, e.g. `< 300`) and a time throttle for per-frame data. Log-only steps change no behaviour.
- **Hooks**: add a `HookSpec {rva, sha256 of the first 64 bytes (cap.sh sha64.py), detour, &orig}` and install it with `frameHooks(image, specs, n, "WS_<TAG>")`. Pass-through detours use the 8-argument `SjFn` signature so stack arguments survive. Never write game memory except through the existing guarded helpers (`swingPut`, `msm2::readMemory` for reads), and keep every write bounded and restored.
- **Source assert**: append to `source/tools/test_face_wr_start.py` a line that checks the new code text and `print('M21xx PASS')`. If you change a line that an older assert quotes, update that assert. Pure logic gets a unit test in the matching `source/tools/test_*.py`.
- **Docs after each step** (same commit or the next one):
  - `docs/CODEX_RESULT.md`: one bullet per step in the newest section at the top: `- M21xx (`<commit>`): what changed. Result (log <name>): what was seen (VERIFIED-RUNTIME / not tested yet).` Start a new `## <date> <steps>: <topic>` section for a new topic.
  - `docs/PROJECT_STATE.md` OPEN ITEMS: update the header (`complete list, <date>, M21xx`), move items between A-E, never delete one without a fix that was seen working.
  - This file, sections 8-10, when the state changes. Reusable engine facts also go to the Wisdoms guide (section 2).
- **Commits**: one step per commit, message `M21xx <what it does>` with the log result in the body, ending with the co-author line; push before running Update-WS.

## 12. Known traps

- Testing the wrong DLL: always check the DLL age after Install mods.
- A reused output file (`walk.out`) makes a walk look finished: delete it before each run.
- Keys sent while another window is in front go to that window (once into Windows search). Two key scripts at once once mixed keys into the title menu and started a new game (autosave in slot 4). The kit's foreground check and lock prevent both; keep them in any new sender.
- Paths with the apostrophe: Git Bash turns `/c/...'...` arguments for Windows programs into broken paths; use `cygpath -m` paths for Windows Python and `cygpath -w` for PowerShell `-File`; use script files instead of inline `bash -c '...'` / `cmd /c "..."`.
- `goto2.py` can stray or stop early: repeat the last point, restart with `start4.sh`, or load a checkpoint through Esc.
- MinHook refuses functions that start with a VEX instruction or that its decoder cannot copy (`mh=8`); hook a caller instead or read the values from an existing hook.
