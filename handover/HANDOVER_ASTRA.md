# WallSprint (MSM2-WS) handover to Astra6.3

Written 2026-12-12 by Claude (Opus 5.5) at the end of the M21j* swing work. Branch `codex/v01c20-edi-value-provenance`, last code commit `a835fcd` (M21jk). This file is the entry point; everything it points to is in this repository.

## 1. Read first, in this order

1. `AGENTS.md` and `CLAUDE.md` (repo rules; they win over this file where they are stricter).
2. `docs/PROJECT_STATE.md`, top section `OPEN ITEMS` (the complete list of open work, A-E).
3. `docs/CODEX_RESULT.md`, newest sections first (every M21* step with commit, log name and result).
4. `docs/FEATURE_ROADMAP.md` (owner requirements, including the 2026-12-11 night requirements), `docs/SETTINGS.md` (INI keys).
5. `docs/DEVELOPMENT_MANUAL.md` and `docs/LOCAL_WORKSPACE.md` (workspace layout, Overstrike, git policy).
6. MSM2-Wisdoms guide (separate private repo `deluxxxe-dev/MSM2-Wisdoms`, `docs/MOVEMENT_CAMERA_MODDING_GUIDE.md`; open PR https://github.com/deluxxxe-dev/MSM2-Wisdoms/pull/2, branch `claude/movement-camera-modding-guide`, merge is the owner's step).

### Task boundary (important)

`AGENTS.md` names `docs/CODEX_NEXT.md` as the task boundary, but that file still describes M20 (done 2026-11-26) and was not kept up to date during the later M21* work. Since then the owner has worked directly with Claude Code and given a standing order (2026-12-11/12): keep working through the open items without stopping, part E first (web swing, web wings and parkour on faces like on the ground), then the rest of `docs/PROJECT_STATE.md` OPEN ITEMS; stop only when all of part E is done. Bounded gameplay writes for these items are authorized (owner decisions 2026-11-04 in `AGENTS.md`). If you are unsure whether this order still holds, ask the owner once; do not fall back to M20.

## 2. What WallSprint is, in one paragraph

A native script mod (DLL `scripts/WallSprint.dll`, packaged as `MSM2-WS-v0.1c48.script`, installed with the shared Overstrike) that lets Spider-Man stand, walk, sprint and jump on any face (walls, undersides) with gravity turned to the face normal ("face hold"), wrap over edges (LB), and use the game's own moves on faces. Almost all code is in `source/src/NativeHooks/camera_ref.cpp`; swing frame math is in `source/include/msm2/swing_frame.hpp`. `source/tools/test_face_wr_start.py` asserts exact code strings for every M21* change (when you change a line that an older assert names, update that assert).

## 3. Owner rules (from the owner, keep them)

- Chat with the owner in Japanese, plain and short. Everything that goes into the repository (code, comments, log strings, docs, commits) is English.
- Do not end the work on your own. After a fix, go on to the next open item. Stop only when the owner says so, when only the owner can unblock you, or when every open item (including part E) is done. During long waits give a short progress line every 1-2 minutes.
- Never drop or silently postpone an open item; every report lists what is still open. The order may change, the list may not shrink without a fix.
- Label facts: VERIFIED-RUNTIME (seen in a log or on screen), VERIFIED-STATIC (read in the exe), HYPOTHESIS. Change one uncertain thing at a time.
- Part E order: movement first (web swing and web wings under turned gravity, parkour on faces as on the ground), then combat, the settings menu, distribution. Parkour on faces must work like on the ground before the final build; no one-off step hops.
- With LB held a wrap may turn any angle; after it gravity is the new face normal and the camera is level.
- WS on/off: a repeated press of a rarely used button toggles WS (default ON, OFF = vanilla). The step camera (two surface changes close together) must not turn twice; the solution is ours to choose.
- Saves: you may create saves in empty slots; never overwrite or delete one (in the load list R deletes and F starts New Game+: send only S and ENTER there).
- Esc may be used in the game (pause menu, load a checkpoint), through a key action with the game in front.
- No force push, no history rewrite, no large deletions, never touch other mods (`Mods-Developing\MSM2-SF`, ordinary mods). Commit only derived facts from the exe (RVAs, offsets, constants, hashes), never function bodies.
- The owner plays through Parsec: an input that works with SendInput may not work for them (the right mouse button was missed by GetAsyncKeyState once).
- Collect reusable MSM2 findings in the Wisdoms guide at good stopping points (one PR branch, the owner merges).

## 4. The build / update / install loop

All helper scripts are in `handover/kit/` (section 5). Set once per shell:

```bash
export MSM2_GAME="/c/.../<game folder>"          # Git-Bash path of the folder with Spider-Man2.exe
K="$MSM2_GAME/Mods Library/Mods-Developing/MSM2-WS/_source/handover/kit"
LOGS="$MSM2_GAME/Mods Library/Mods-Developing/MSM2-WS/logs"
KW="$(cygpath -m "$K")"   # Windows Python needs C:/... paths: Git Bash mangles /c/... paths that contain the apostrophe
```

1. Edit the source. Quick check (about 80 s, mingw compile of the four main files with `-Werror` plus the source asserts):
   `MSYS_NO_PATHCONV=1 wsl -d Ubuntu-24.04 -- bash "/mnt/c/.../_source/handover/kit/chk.sh"` -> wants `COMPILE OK` and your new `M21xx PASS`.
   GCC's `-Werror=misleading-indentation` fires on `if (x) a; b;` on one line: split such lines.
2. Commit (end the message with your co-author line) and push to `origin codex/v01c20-edi-value-provenance`. Update-WS fast-forwards `_source` from GitHub, so an unpushed commit is not built. Untracked files in `_source` stop the update unless they are git-ignored.
3. Close the game: `powershell -File "$(cygpath -w "$K/killgame.ps1")"` (also kills the PSPC_SDK helpers and crashpad, which otherwise make the next Steam launch hang at "launching").
4. `rm -f "$K/update.log" "$K/keys.lock"`, then start `cmd.exe //c "$(cygpath -w "$K/runupdate.cmd")"` in the background and `bash "$K/watch.sh"` as a second background watcher. The build runs about 12 minutes in WSL (Ubuntu-24.04, toolchains under `/workspace/toolchains`). Make no source or doc edits in `_source` while it runs.
5. Hang check: if `update.log` does not grow for more than about 4 minutes and `wsl -d Ubuntu-24.04 -- ps -eo pid,etime,pcpu,args --sort=-pcpu` shows `orientation_trace_smoke.exe` idle under wine, stop the build, `pkill -f orientation_trace_smoke; wineserver -k`, and run it again. Quiet stretches of 1-2 minutes are normal; `winedevice.exe c0000135` lines are noise.
6. When `update.log` ends with `exit=0`, Overstrike is open. Run `mvos.ps1` (moves the Overstrike window to 0,0, 1000x1000 and brings it forward) and `fg.ps1` (prints the foreground window). Then click Install mods, which is at screen (465,554) with that window placement (computer use; the click is refused when the desktop shell or Parsec is in front: kill the game, run mvos/fg again, click again).
7. Check that `$MSM2_GAME/scripts/WallSprint.dll` is less than about 90 s old. If not, the install did not happen.
8. Never start Overstrike any other way than through Update-WS or with the game folder as working directory (a second instance with the wrong cwd once installed a stale v0.1c38).
9. Start the game with `bash "$K/start4.sh"` from the logs folder (it kills old processes, launches via Steam, presses through the title menu with the keyboard and loads the test save; it prints `start position=(...)` when the hero is in the world, about 90 s). The test save is the 6th entry of the load list, near the old test wall; the hero starts at about (-151.8, 6.0, 136.8). Check the first time with a screenshot that it is the right save.

## 5. Test kit (`handover/kit/`)

Paths come from each script's own folder; the game folder from `MSM2_GAME` (Git-Bash form). The exe tools need `MSM2_EXE` (WSL path of `Spider-Man2.exe`). The repo path contains an apostrophe and spaces: always quote it, and never put it inside a single-quoted PowerShell/cmd string.

| Script | Use |
|---|---|
| `chk.sh` (WSL) | compile check + source asserts, see 4.1 |
| `runupdate.cmd`, `watch.sh` | Update-WS without the pause, log to `update.log`; watcher ends on `exit=` or 180 s without growth |
| `killgame.ps1`, `mvos.ps1`, `fg.ps1` | close the game and helpers; place Overstrike; show the foreground window |
| `start4.sh` | launch and load the test save (see 4.9) |
| `near4.sh [here]` | from the start point to the street at the old test wall (about -165,121); `here` skips the launch |
| `kb.sh 'down:W' 'wait:300' 'up:W' 'move:dx,dy,n' ...` | SendInput keys and mouse moves to the game. Keys: W A S D SPACE SHIFT CTRL ALT ESC ENTER TAB C Q E F R X Z V, RMB. It brings the game to the front first, checks before every key press that the game is in front and aborts (releasing held keys) if not. Only one key script may run at a time (`keys.lock` via `one.sh`). |
| `goto2.py LOGDIR x,z [x,z ...] tol=M` | closed-loop walk on the street using the log's `position=`; prints `reached N`; stops when the log goes quiet. Delete any old output file before a run. |
| `face.py LOGDIR deg` | turn the hero's facing to a heading (atan2(z,x) in degrees) on the ground |
| `faceon.py LOGDIR x y z` | on a face: turn the hero's forward to a direction within the face plane (reads the hero transform from the game process) |
| `cap.sh dsfn.py RVA [END]` (WSL) | disassemble one function of the exe (capstone in `/workspace/toolchains/analysis-python`), with float constants and strings shown |
| `cap.sh sha64.py RVA ...` (WSL) | SHA-256 of the first 64 bytes at an RVA, for a HookSpec |

Keyboard facts (VERIFIED-RUNTIME): sprint = Shift; vanilla wall run needs Shift held toward the wall; swing = Shift held in the air (sprint, tap Space, keep Shift; the swing starts about 0.65 s later); Space held in the air = web zip; F in the air = web wings; LB on the pad = right mouse button; ALT = dodge. Hold keys at least 0.2 s (short synthetic taps are dropped). Mouse: 100 mickeys turn the facing by about 11 degrees.

Big wall route (the face used for all swing and wings tests, n = (0.93, 0, -0.36)):

```bash
cd "$LOGS"; bash "$K/start4.sh"; bash "$K/near4.sh" here
rm -f "$K/walk.out"; python -u "$KW/goto2.py" "$(cygpath -m "$LOGS")" -175,130 -190,130 -204,130 tol=2   # wait for "reached 2"
python "$KW/face.py" "$(cygpath -m "$LOGS")" -90;  bash "$K/kb.sh" 'down:SHIFT' 'down:W' 'wait:1600' 'up:W' 'up:SHIFT' 'wait:700'
python "$KW/face.py" "$(cygpath -m "$LOGS")" 180;  bash "$K/kb.sh" 'down:SHIFT' 'down:W' 'wait:3400' 'up:W' 'up:SHIFT' 'wait:700'
# now on the wall at y ~17-19 with hold=1
python "$KW/faceon.py" "$(cygpath -m "$LOGS")" 0 1 0      # face up the wall
# swing (chained while Shift is held):
bash "$K/kb.sh" 'down:SHIFT' 'down:W' 'wait:900' 'down:SPACE' 'wait:150' 'up:SPACE' 'wait:6000' 'up:W' 'up:SHIFT' 'wait:2500'
# web wings:
bash "$K/kb.sh" 'down:SHIFT' 'down:W' 'wait:900' 'down:SPACE' 'wait:150' 'up:SPACE' 'up:SHIFT' 'wait:350' 'down:F' 'wait:200' 'up:F' 'wait:3500' 'up:W' 'wait:1500'
```

Other routes and corner tests: `docs/CODEX_RESULT.md` and the older entries in it (manual save 1 at (-90.7, 12.6, 259.0), the old test wall street spot (-170, 1, 119), the post/cornice faces).

## 6. Logs

Every game start writes `logs/MSM2-WS-v0.1c48-<date>-<time>.log`. Useful lines:

- `WS_FACE_STATE_CHANGE from= to= hold= face_state=` hero state changes. States: Jump 0xB44F0A0, edge Jump 0xB44F4C0, Fall 0xB44E0B0, Land 0xB44FD00, Swing 0xB454950, SwingJump 0xB45D6B0, Wings 0xB4691D0, idle on a face 0xB4595E0.
- `WS_FACE_SWING event=prep|start|begin|sample|tick|release|end|hunt|check|swing_jump|release_gate` swing on a face (`dist` = metres off the face, `cuts` = ticks held off the face, `extra_n` = move along n not made by the swing's step).
- `WS_FACE_WINGS event=start|sample|height|end`, `WS_FACE_NATIVE_MOVE event=start|sample|end kind=parkour|swing|wings`.
- `WS_GRAVITY_FORCE_REAPPROACH`, `WS_FACE_PLANE_STEP`, `WS_FACE_FALL`, `WS_FACE_REPIN` the hold's own corrections.
- `<TAG> event=hook_bad ... mh=N` a hook group refused (MinHook status N; 8 = unsupported function). Hook groups are all-or-nothing and check a SHA-256 of the first 64 bytes.
- `position=(x,y,z)` and `transform=0x...` (hero transform: +0x10 up, +0x20 forward, +0x30 position).

## 7. Where the work stands (2026-12-12)

Runtime-checked today:
- Web swing on a wall starts (bit 31 of TM+0x7C0 cleared for the start check and the release check), runs in the face frame with a made-up anchor 25 m out from the wall, stays off the wall (M21jg: the hold's REAPPROACH no longer pulls the hero in during a native move), and chains while Shift is held (M21jh-M21jj: swing and glide planes from the game's ground height X+0x440).
- Web wings on a wall glide and land on the wall (gap 0, M21jb; three runs).

Open in the swing (next steps):
- A swing that starts with no speed (right after a swing jump) dangles and reels in toward the anchor for up to 4 s and moves only 0.6-3.6 m. The game's own displacement then is a steady +0.01 m per tick toward the anchor. Cause inside the game's swing not found.
- Swings end through the game's release check 0x13323E0 (-> SwingJump 0x111C6A0, reason 255) after the minimum time once a flag is set: the path check 0x133BCA0 result (1 or 2), or [state+0x4F4] < 0.1 after 0x146A850(state+0x140) (VERIFIED-STATIC). 0x133BCA0 cannot be hooked with MinHook (mh=8, M21jk). Read these values from inside the existing release hook (`srDetour`) instead.
- Anchors are made up (no real geometry); the web is drawn to a point in the air.

Everything else that is open (camera, corners, zip, parkour moves other than the climb over an obstacle, fall/land pose swaps, owner items D) is in `docs/PROJECT_STATE.md` OPEN ITEMS. Do not lose any of them.

## 8. Static analysis

- The installed `Spider-Man2.exe` (image base 0x140000000) is plain code on disk. `cap.sh dsfn.py` (above) or VS `dumpbin /disasm /range:` both work. RTTI names and `.pdata` give class names and function bounds.
- New hooks: `HookSpec {rva, sha256 of 64 bytes, detour, &orig}` through `frameHooks(image, specs, n, tag)`. Pass-through detours use 8 `uintptr_t` parameters (`SjFn`) so stack arguments survive. Functions that start with a VEX instruction or are otherwise not decodable by MinHook's HDE are refused (`mh=8`).
- Swing internals found so far (offsets on the swing motion state): +0x110 transition manager, +0x160 visible matrix, +0x490 object matrix, +0x4D0 inverse rows, +0x4F8 attach (local), +0x544 minimum swing time, +0x598 velocity, +0x5BC rope direction; hunter query 0xF49540 reads the cached best point at hunter+0xFBCC..+0xFC2F. Wings landing check 0x1439CB0 reads a height at X+0x6E0 (>= 4 m before it looks further). Details and more in the Wisdoms guide, section 6b.

## 9. Known traps

- A test result from the wrong DLL: always check the DLL timestamp after Install mods.
- A stale `walk.out` (or any reused output file) makes a finished-looking walk: delete it before each run.
- Keys sent while another window is in front go to that window (once into Windows search); the kit checks this, keep the check in any new sender.
- A second key script running at the same time mixed keys into the title menu once and started a new game (autosave in slot 4). The lock file prevents this; do not bypass it.
- Path with an apostrophe: inline `cmd /c "..."` and `wsl -- bash -c '...'` quoting breaks; use the wrapper scripts and pass paths as arguments.
- `goto2.py` can stray (once to x = -83) or get stuck on a low face: restart with `start4.sh`, or load a checkpoint through Esc.
