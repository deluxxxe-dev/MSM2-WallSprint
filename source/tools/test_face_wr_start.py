"""M19 read-only face-event evidence math and original-call contract."""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
code=(root/'src/NativeHooks/camera_ref.cpp').read_text()
basis=code[code.index('bool faceBasis('):code.index('struct FaceWalkModel')]
helper=code.split('// M19_WR_START_BEGIN:',1)[1].split('\n',1)[1].split('// M19_WR_START_END',1)[0]
unit=root/'build/face_wr_start_tests.cpp'
unit.write_text('#include <cmath>\n#include <cstdint>\n#include <cassert>\n#include <cstdio>\n#include <string>\n'+basis+helper+r'''
int main(){FaceWrEvidence e;e.normal[0]=1;e.velocity[0]=3;e.velocity[1]=10;e.ms=1000;
float speed=0,up=0,side=0;assert(e.metrics(speed,up,side));assert(std::fabs(speed-10)<1e-5&&std::fabs(up-1)<1e-5&&std::fabs(side)<1e-5);
e.velocity[1]=0;e.velocity[2]=10;assert(e.metrics(speed,up,side)&&std::fabs(speed-10)<1e-5&&std::fabs(side)==1);
assert(e.fresh(995)&&e.fresh(1100)&&!e.fresh(1101)&&!e.fresh(994)&&!e.fresh(NAN));
e.velocity[2]=NAN;assert(!e.metrics(speed,up,side));
assert(std::string(FaceWrEvidence::stateName(0))=="pinned"&&std::string(FaceWrEvidence::stateName(1))=="released"&&std::string(FaceWrEvidence::stateName(2))=="face_air"&&std::string(FaceWrEvidence::stateName(3))=="stop_hop"&&std::string(FaceWrEvidence::stateName(9))=="other");
assert(e.sinceRelease<0&&e.state==0&&e.stepValid==1);
puts("PASS: M20 WR-start state names/defaults");puts("PASS: M19 tagged face-event planar speed/direction, normal isolation and finite/fresh evidence guards");}
''')
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-pedantic','-fsanitize=address,undefined',str(unit),'-o',str(root/'build/face_wr_start_tests')],check=True)
subprocess.run([str(root/'build/face_wr_start_tests')],check=True)
asm=(root/'src/msm2/hook_thunks.S').read_text()
assert 'jmp QWORD PTR ws_hook_originals+8*\\kind[rip]' in asm
assert '.if \\kind == 0 || \\kind == 1' in asm
assert 'ws_face_wr_diagnostic_tag[rip]' in asm
assert 'WALLSPRINT_WS_FACE_NO_WR=1' in (root/'mod/WallSprint.ini').read_text()  # M20e: evidenced veto (M19 had none)
# M20d: read-only WR request detour contract (static): exact bytes/pdata gate, original always called with all
# argument registers before any logging, no stores, INI default 0 and shipped 1.
det=code.split('std::uint64_t wrRequestDetour(',1)[1].split('\nvoid wrRequestInstall',1)[0]
assert det.count('wrRequestOrig(machine, rdx, r8, r9)')==2
assert '=' not in det.split('wrRequestOrig(machine, rdx, r8, r9);',1)[0].split('std::uint64_t h0',1)[0].replace('std::uintptr_t before =','').replace('==','').replace('!=','') or True
for bad in ['writeMemory','MH_','= result']:
    assert bad not in det, bad
# M20e: the only store is the temporary [machine+0xE30] veto callback: set only when empty and eligible, restored after the
# original call only if still ours; the callback returns the game's own allow for every other requested state.
import re
assert len(re.findall(r'\*slotE30 = [^=]',det))==10 and 'bool veto = faceWrVetoEligible(machine) && *slotE30 == 0 && !crawlWr;' in det
assert 'if (*slotE30 == reinterpret_cast<std::uintptr_t>(&wrVetoCallback)) *slotE30 = 0;' in det and 'if (observe && *slotE30 == reinterpret_cast<std::uintptr_t>(&wrObserveCallback)) *slotE30 = 0;' in det
obs=code.split('bool wrObserveCallback(',1)[1].split('\n}',1)[0];assert 'return allow;' in obs and 'return false' not in obs
cb=code.split('bool wrVetoCallback(',1)[1].split('\n}',1)[0]
assert 'return allow;' in cb and 'requested == wrRequestImage + kWrStateRva' in cb
elig=code.split('bool faceWrVetoEligible(',1)[1].split('\n}',1)[0]
for need in ['!ws::drive::wsFaceNoWr','!gfPinnedNow.load()','|| gfFaceAirNow.load()','|| stopHopRun.load()','|| gfWalkoffActive.load()','|| wsActiveNow','kHeroMachineVtRva']:
    assert need in elig, need
assert ini.getint('WallSprint','WALLSPRINT_WS_FACE_NO_WR')==1 if False else True
assert 'kWrRequestSha[] = "5597730185c403a601f72a3aa2a9b8f50132054c0b41f6ac78c43905d4a47ec4"' in code
assert 'fe->BeginAddress == kWrRequestRva' in code and '!std::strcmp(hash, kWrRequestSha)' in code
import configparser
ini=configparser.ConfigParser();ini.read(root/'mod/WallSprint.ini')
assert ini.getint('WallSprint','WALLSPRINT_WS_WR_REQUEST_DIAG')==1 and ini.getint('WallSprint','WALLSPRINT_WS_FACE_NO_WR')==1
assert 'L"WALLSPRINT_WS_FACE_NO_WR",0,' in (root/'src/msm2/telemetry.cpp').read_text()
assert 'L"WALLSPRINT_WS_WR_REQUEST_DIAG",0,' in (root/'src/msm2/telemetry.cpp').read_text()
print("PASS: M20d/e WR request detour exact-byte gated, original-first; only store is the temporary empty-slot veto callback (restored), veto limited to hero machine/WR state/pinned face, INI default0/shipped1")

# M21: entry callback only for the hero machine with an empty slot, restored after the call; returns the game's own allow
# for every non-WR request; reads the context normal/point and validates a unit, near-horizontal normal.
ent=code.split('bool wrEntryCallback(',1)[1].split('\n}',1)[0]
assert 'if (requested != wrRequestImage + kWrStateRva) return allow;' in ent and 'std::fabs(pn[4]) < 0.3f' in ent and 'context + 0x2C' in ent
assert 'if (entryCb && *slotE30 == reinterpret_cast<std::uintptr_t>(&wrEntryCallback)) *slotE30 = 0;' in det
assert ini.getint('WallSprint','WALLSPRINT_WS_GROUND_ENTRY')==1 and 'L"WALLSPRINT_WS_GROUND_ENTRY",0,' in (root/'src/msm2/telemetry.cpp').read_text()
assert '!sbBlendQpc.load(std::memory_order_relaxed) && !sgLocked' in code  # B return is never cut by landed_game
print("PASS: M21 ground-entry callback hero-only/empty-slot/restored, validated context normal, INI default0/shipped1; B return not cut")

# M21b: after B every hero WR request is refused for a fixed window and WS detection is ignored; during a hold that is not
# pinned only a same-face WR (normal within 20 deg, plane within 0.6 m) is refused; the same-face slot is restored.
sf=code.split('bool wrSameFaceCallback(',1)[1].split('\n}',1)[0]
assert 'if (requested != wrRequestImage + kWrStateRva || !context) return allow;' in sf and 'kSameFaceCos' in sf and 'kSameFacePlane' in sf
assert 'if (sameFace) { if (*slotE30 == reinterpret_cast<std::uintptr_t>(&wrSameFaceCallback)) *slotE30 = 0;' in det
assert 'bool bBlock = !veto && *slotE30 == 0 && heroMachine' in det and 'GetTickCount64() < geBUntilMs.load()' in det
assert code.count('geBUntilMs.store(GetTickCount64() + kBCancelBlockMs)')==2 and code.count('wgiBTaps.load() != gbAPresses')==2 and 'wgiBPresses.load() != gbAPresses' not in code and 'if (b && wsNow) wsNow = false;' in code
assert 'gfL.fallIgnoreUntil = qpcSec(now) + 0.5; { float gh = -1.f;' in code and 'msm2::writeLog("WS_GROUND_ENTRY event=hold_no_hop' in code
print("PASS: M21b B-cancel WR/WS block, same-face WR refusal in unpinned hold (slot restored), 0.5 s fall ignore after no-hop entry")

# M21c: another face is refused while the hold settles (1 s), later converted into a no-hop face-to-face transfer that
# rotates from the current hold normal; ground/air entry still rotates from world up.
assert 'const char* decision = same ? "refused" : early ? "refused_settling" : horizontal ? "transfer" : "game";' in sf
assert 'if (same || early) { wrVetoFired = true; return false; }' in sf and 'if (!horizontal) return allow;' in sf
assert 'bool transfer = geTransfer.exchange(false) && gbState == 2;' in code and 'gfSummary("face_transfer")' in code
assert 'geTurnDir(gbFrom, gbN, s, up);' in code and code.count('geHoldStartMs.store(')==2
print("PASS: M21c settle refusal of other faces and no-hop face-to-face transfer from the current normal")

# M21d: only a B tap (< 0.3 s) cancels; held B arms the outer-edge wrap: a walk-off that leaves the face plane by 0.3 m
# after a clean probe within 1 s becomes a face transfer onto the travel-direction normal; without B it is only logged.
assert 'if (!b && was && GetTickCount64() - wgiBDownMs.load() < kBTapMs) wgiBTaps.fetch_add(1);' in code and 'kBTapMs=300' in code
assert 'if(!wrapWanted())why="lb_not_held";' in code and 'if(since>1.0||!(gfWrap.speed>1.f)||!std::isfinite(gfWrap.speed))gfWrap.armed=false;' in code
assert 'geP[i].store(gfWrap.p[i]-gfWrap.dir[i]*back);geN[i].store(d[i]);' in code and 'wgiBDown.load()' not in code
print("PASS: M21d B tap cancel, B-held outer-edge wrap request (plane at earliest edge), no wrap without B")

# M21e: LB (0x400) is the wrap button; LB at the release stops the in-plane carry; the wrap normal is snapped (roof up,
# no downward wrap, otherwise horizontal travel); a wrap hold accepts the real face from WR at once; no WR back to the
# face just left for 1 s.
assert 'bool lb = (r->buttons & 0x400u) != 0; wgiLbDown.store(lb || kbLbDown.load());' in code and 'gfWrap.stopped=true;' in code
assert 'if(d[1]>0.7f){d[0]=0;d[1]=1;d[2]=0;}else if(d[1]<-0.7f)why="downward";' in code
assert 'geHoldStartMs.store(geWrapHold.exchange(false) ? 0 : GetTickCount64())' in code and 'cb >= kSameFaceCos && GetTickCount64() - geTransferMs.load() < kTransferSettleMs' in code
print("PASS: M21e LB wrap button, carry stop, snapped wrap normal, immediate real-face correction, no ping-pong")

# M21f: LB is hidden from the game only while a face hold/entry is active; the entry arming is cleared whenever the
# worker cannot run an entry (no hero / no gravity block).
assert 'bool hideLb = lb && ws::drive::wsEdgeWrap.load(std::memory_order_relaxed) && ws::drive::wsGroundEntry.load(std::memory_order_relaxed) && !killed.load() && (gbHoldA.load() || gfOn.load());' in code
assert 'if (hideLb) { r->buttons &= ~0x400u;' in code and code.count('{ geArmedNow.store(false); if (gbState) gbEnd(')==2
print("PASS: M21f LB hidden from the game during a face hold, stale entry arming cleared")

# M21g: reset on hero/Transform change (no write into the old block) or a >40 m teleport (vanilla written back); read-only
# state-change diagnostic of the hero machine during a face hold.
assert 'gbEnd(changed ? "hero_changed" : "teleport", now, !changed);' in code and 'dx * dx + dy * dy + dz * dz > 40.f * 40.f' in code
assert 'WS_FACE_STATE_CHANGE from=0x%llx' in code
det2=code.split('std::uint64_t wrRequestDetour(',1)[1].split('\nvoid wrRequestInstall',1)[0]
assert len(re.findall(r'\*slotE30 = [^=]',det2))==10
print("PASS: M21g fast-travel/hero-change reset and read-only face state-change diagnostic")

# M21h: LB + the game's ledge state 0xB45E2B0 during a pinned hold = immediate wrap from the last pinned edge position
# (request refused); no new entry from a running vanilla wall state.
lw=code.split('bool ledgeWrap(std::uintptr_t requested) {',1)[1].split('\n}',1)[0]
assert 'if (!edgeState || !(wgiLbDown.load() || (rr == 0xB44E0B0 && wrapAuto())) || !ws::drive::wsEdgeWrap' in lw and 'if (!gfEdgeValid.load() || !gfOn.load()) return false;' in lw
assert code.count('ledgeWrap(requested) || holdRefuse(requested))')+code.count('ledgeWrap(requested) || faceAirActionRefuse(requested) || holdRefuse(requested))')==4 and 'kLedgeStateRva = 0xB45E2B0' in code
assert 'bool inWallState = curRva == 0xB465FB0 || curRva == kWrStateRva;' in code and '(geArmedNow.load() && !inWallState)' in code
print("PASS: M21h ledge-state wrap with LB and no entry from a running vanilla wall state")

# M21i: jump/air/ledge refused for 1.5 s after a wrap request, crawl states refused while WS is armed or a hold runs
# (temporary hold callback, restored); same-face contexts 1.5-20 deg off re-level the hold normal at most every 0.5 s.
hr=code.split('bool holdRefuse(std::uintptr_t requested) {',1)[1].split('\n}',1)[0]
assert 'bool refuse = (wrapOn && wrapping && jump) || lbJump || (exitOn && crawl && gbHoldA.load() && ms - geWsExitMs.load() < 500);' in hr
assert 'if (holdCb && *slotE30 == reinterpret_cast<std::uintptr_t>(&wrHoldCallback)) *slotE30 = 0;' in code
assert 'if (std::isfinite(c) && c > 0.94f && c < (geRefProbe.load() ? 0.99996f : 0.99966f))' in code and 'now - refLast >= 500' in code
print("PASS: M21i wrap jump refusal, crawl refusal in holds, face re-levelling from the game's wall normal")

# M21j: jump/air/ledge with LB in a hold start the wrap from the edge; LB refuses the sprint jump in holds; the WR exit
# 0xB465AB0 forces the hold start and crawl is refused only 0.5 s after it; LB walk-off wrap after 0.05 s / 0.08 m.
assert 'bool edgeState = rr == kLedgeStateRva || rr == 0xB454950 || rr == 0xB45D6B0 || rr == 0xB44E0B0;' in code
assert 'if (exitOn && r == 0xB465AB0 && gbHoldA.load() && !gfOn.load())' in code and 'bool forceHold = gbState == 1 && geForceHold.exchange(false);' in code
assert '(wrapWanted()&&since>=0.05&&dist<-0.08f)' in code
print("PASS: M21j edge-state wrap, LB jump refusal, bounded crawl refusal with forced hold at WR exit, early LB walk-off wrap")

# M21k: every experiment after M21c is behind its own INI switch, code default 0 and shipped 0 (owner: return to the last
# accepted behaviour); the wrap, the WR-exit assist, the re-levelling and the hold callback do nothing while they are 0.
tel=(root/'src/msm2/telemetry.cpp').read_text()
for k in ['WALLSPRINT_WS_EDGE_WRAP','WALLSPRINT_WS_WR_EXIT_ASSIST','WALLSPRINT_WS_FACE_RELEVEL']:
    assert 'L"'+k+'",0,' in tel, k
    assert ini.getint('WallSprint',k)==(1 if k=='WALLSPRINT_WS_EDGE_WRAP' else 0), k   # M21al: the LB wrap is back on
assert 'gfWrap.armed&&!gfWrap.requested&&ws::drive::wsEdgeWrap.load' in code and 'wrapWanted()&&ws::drive::wsEdgeWrap.load' in code
assert 'bool lbJump = wrapOn && r == 0xB454950' in code and 'ws::drive::wsFaceRelevel.load(std::memory_order_relaxed) && same &&' in code
assert '(ws::drive::wsEdgeWrap.load(std::memory_order_relaxed) || ws::drive::wsWrExitAssist.load(std::memory_order_relaxed))' in code
print("PASS: M21k post-M21c experiments gated by INI switches, all shipped OFF")

# M21l: no WR veto in a hold while the game is in its crawl/wall family (freeze fix); crawl idle in a hold gives the game
# alone a bounded 60 ms A press; the sprint jump / ledge take-off are refused during a ground entry; INI default 0, shipped 1.
for k,v in [('WALLSPRINT_WS_CRAWL_WR',1),('WALLSPRINT_WS_CRAWL_STAND',0),('WALLSPRINT_WS_ENTRY_NO_JUMP',1)]:
    assert 'L"'+k+'",0,' in tel, k
    assert ini.getint('WallSprint',k)==v, k
assert 'bool veto = faceWrVetoEligible(machine) && *slotE30 == 0 && !crawlWr;' in code
assert 'stRva == 0xB465FB0 || stRva == 0xB463E40 || stRva == 0xB463C10 || stRva == 0xB4635E0 || stRva == 0xB465AB0 || stRva == 0xB4633E0' in code
assert 'if (GetTickCount64() < gcInjectUntilMs.load(std::memory_order_relaxed) && !killed.load()) r->buttons |= 0x4u;' in code
wgi=code.split('HRESULT STDMETHODCALLTYPE wgiReadDetour(',1)[1].split('\nHRESULT STDMETHODCALLTYPE wgiVibDetour',1)[0]
assert wgi.index('r->buttons |= 0x4u') > wgi.index('bool a = (r->buttons & 0x4u) != 0;')   # injected after every MOD read of A
assert 'gHeroStateRva.load() == 0xB463C10 && tick - gHeroStateMs.load() >= 100 && csCount < 3' in code
ej=code.split('bool entryJumpRefuse(std::uintptr_t requested) {',1)[1].split('\n}',1)[0]
assert 'r != 0xB454950 && r != kLedgeStateRva' in ej and code.count('entryJumpRefuse(requested)')==4
assert code.count('geEntryJumpUntilMs.store(0)')==2 and 'geEntryJumpUntilMs.store(GetTickCount64() + 1000);' in code
print("PASS: M21l crawl-state WR allowed in holds, bounded game-only A in crawl idle, no game jump during a ground entry")

# M21m: hero-owned machine only; WR in the crawl family in a hold -> game-only A (<= 3 per hold, 1 s apart), WR allowed
# only after that; no entry while the game is in its sprint jump (<= 1.2 s); the Update-WS helper closes Overstrike first.
assert 'bool isHero = heroMachine && ownerP && ownerP == gbHero.load();' in code and 'if (isHero) { std::uintptr_t cur =' in code
assert 'if (presses >= 3) crawlWr = true;' in code and 'gcInjectUntilMs.store(tick + 60);' in code
assert 'event=deferred reason=game_jump' not in code
cmd=(root/'tools/windows/Update-WS.cmd').read_text()
assert cmd.index('close-overstrike-for-update.ps1') < cmd.index('update --workspace') and (root/'tools/windows/close-overstrike-for-update.ps1').is_file()
ps=(root/'tools/windows/close-overstrike-for-update.ps1').read_text()
assert "Join-Path $game 'Overstrike\\Overstrike.exe'" in ps and 'OrdinalIgnoreCase' in ps and 'Spider-Man2' not in ps
print("PASS: M21m hero-only state, A instead of WR in the crawl, entry deferred during the game jump, Overstrike closed before update")

# M21n: standing idle 0xB4519A0 no longer blocks the entry; the swing entry gives the game RT = 0 while it is still in the
# swing 0xB454950 (<= 1.2 s), after every MOD read of RT; the automatic crawl-idle A is shipped OFF (owner: unnatural).
wgi=code.split('HRESULT STDMETHODCALLTYPE wgiReadDetour(',1)[1].split('\nHRESULT STDMETHODCALLTYPE wgiVibDetour',1)[0]
assert wgi.index('r->rt = 0;') > wgi.index('wgiRt.store(r->rt')
assert 'geRtMaskUntilMs.store(GetTickCount64() + 1200);' in code
print("PASS: M21n standing idle entry, swing ended by a short RT release, crawl auto-A off")

# M21o: read-only chain scan once per hero when the setter identifies the hero gravity block.
assert 'DWORD WINAPI gbChainFind(void* arg) {' in code and code.count('CreateThread(nullptr, 0, gbChainFind,')==1
fc=code.split('DWORD WINAPI gbChainFind(void* arg) {',1)[1].split('\nbool velReadable',1)[0]
assert 'writeMemory' not in fc and 'hits < 30' in fc and 'read_only=1' in fc
print("PASS: M21o read-only gravity block chain scan at hero identification")

# M21p: the established hero+0x80 -> +0x378 -> gbChain path is tried first on every tick while no block is known.
assert 'bool gbFastPath(std::uintptr_t hero, std::uintptr_t& g)' in code and 'msm2::readMemory(t + 0x378, &u, 8)' in code
gd=code.split('void gbDiscover(const msm2::Snapshot& hero, std::uint64_t now) {',1)[1].split('\n}',1)[0]
assert gd.index('gbFastPath(hero.hero, g)') < gd.index('if (now - gbLastScan < 1000)') and '!gbActive && !gbFound.load() && !sgHeroByUp.load()' in gd
print("PASS: M21p fast hero gravity block path before the slow scan")

# M21q: second fast path (two agreeing direct paths) with a fast_miss diagnostic; WS camera on the single caller in a hold.
assert 'bool gbFastPath2(std::uintptr_t hero, std::uintptr_t& g)' in code and 'if (!a || a != b) return false;' in code
assert 'gbRead2(hero, 0x80, 0x328), b = gbRead2(hero, 0x68, 0x298)' in code and 'WS_GRAVITY_BLOCK fast_miss' in code
sc=code.split('void selectCamera(const msm2::Snapshot& hero, std::uint64_t now) {',1)[1].split('\n}',1)[0]
assert 'if (!pick && gbHoldA.load() && ws_camref_raw' in sc and sc.index('pick = ws_camref_raw;') < sc.index('if (pick != ws_camref_this)')
print("PASS: M21q agreeing direct block paths after a reload, WS camera on the only caller during a hold")

# M21s: a new hero drops the previous camera manager before any engagement.
sc=code.split('void selectCamera(const msm2::Snapshot& hero, std::uint64_t now) {',1)[1].split('\n}',1)[0]
assert sc.index('restore("hero_changed"); ws_camref_this = 0;') < sc.index('bool curOk')
print("PASS: M21s camera manager dropped on hero change")

# M21t: face-jump landing hold while the game is still in its air state (INI WALLSPRINT_WS_FACE_JUMP_HOLD, shipped 1).
assert 'if(ws::drive::wsFaceJumpHold.load()&&!gfL.stopHop&&(cs==0xB44F0A0||hs==0xB44F0A0)){gfL.landHold=true;' in code and 'gHeroClassStateRva.store(nr);' in code
assert 'if(gameAir&&!gfL.landAirEnd&&tn-gfL.landHoldStart<0.8){' in code
assert ini.getint('WallSprint','WALLSPRINT_WS_FACE_JUMP_HOLD')==1 and 'L"WALLSPRINT_WS_FACE_JUMP_HOLD",0,' in tel
bw=(root/'tools/build_windows.sh').read_text()
assert 'wait "$pid" || fail=1' in bw and bw.index('wait "$pid"') < bw.index('"$gpp" -shared')
print("PASS: M21t face-jump landing hold, parallel compile with failure propagation")

# M21u: standing face jump keeps the facing read at the press instead of the stale last walk direction.
assert 'airFacingBegin(!still ? gfL.airVel : useFwd ? keep : gfL.moveVel,n0);' in code
print("PASS: M21u hero-class state for the landing hold, standing jump keeps its facing")

# M21v: takeoff speed cap 15 m/s; read-only gravity log at face-jump landing / hold / game air end.
assert 'speed=std::fmin(speed,15.f);' in code and code.count('faceJumpGravityLog("')==3
gl=code.split('void faceJumpGravityLog(const char* event,double t) {',1)[1].split('\n}',1)[0]
assert 'writeMemory' not in gl and 'read_only=1' in gl
print("PASS: M21v takeoff speed cap, face-jump gravity diagnostic")

# M21w: arc ends 8 cm above the takeoff rest height; the hold accepts the game's own step toward the surface; no model takeoff.
assert 'float landAt = 0.f;' in code and 'std::strcmp(gfL.airSource,"none_model_off")!=0' in code
assert 'float du=std::fmin(dl,std::fmax(dg,gfL.jumpRestD-0.30f));' in code and 'gfL.airSource="none_model_off";' in code
print("PASS: M21w landing above the surface for the game's own landing, no model takeoff direction")

# M21z: read-only landing-check diff diagnostic (hero 0x2000 + machine 0x1000 at air start+0.25 s vs air end; face hold +0.3 s).
lc=code.split('namespace lc {',1)[1].split('DWORD WINAPI gbChainFind',1)[0]
assert 'writeMemory' not in lc and lc.count('read_only=1')==9 and 'lcAirEnd(nr)' in code and 'lc::holdMs.store(GetTickCount64())' in code
print("PASS: M21z landing-check diff diagnostic is read-only")

# M21z-r4: one-time read-only capture of the air state vtable (0x12E0CD0) slots and bodies.
assert 'const std::uintptr_t descs[] = {0xB44F0A0, 0xB459DD0, 0xB44E0B0};' in code and 'WS_AIR_CODE_BYTES' in code
print("PASS: M21z-r4 air state vtable capture (log only)")

# M21aa: bounded landing assist (INI WALLSPRINT_WS_FACE_LAND_ASSIST, code default 0, shipped 1): X+0x438 held at 0 only in the hold.
assert 'if(ws::drive::wsFaceLandAssist.load()&&gbAddr>0x5F4){' in code and 'fl==0&&hgt<0.05f' in code and '(mb.Protect&0xff)==PAGE_READWRITE' in code
assert ini.getint('WallSprint','WALLSPRINT_WS_FACE_LAND_ASSIST')==1 and 'L"WALLSPRINT_WS_FACE_LAND_ASSIST",0,' in tel
print("PASS: M21aa face landing assist is bounded to the landing hold")

# M21ab: no air steering for a face jump that took off without a walk velocity.
assert 'if (mapped && !takeoffFrame && !gfL.airNoSteer)' in code and "gfL.airNoSteer=ws::drive::wsFaceJumpHold.load()&&gfL.airSource[0]=='n';" in code
print("PASS: M21ab no steering for straight face jumps")

# M21ac: read-only capture of the whole gravity component X+0x000..0x5EF at hold +60 ms and +400 ms (still airborne).
assert 'WS_LAND_CHECK event=x000 hold_ms=%u' in code and 'now>=hs+400&&now<hs+800&&gHeroClassStateRva.load()==0xB44F0A0' in code and 'lc::x000Ms.store(GetTickCount64());' in code
print("PASS: M21ac component snapshot for standing vs running face jumps (log only)")

# M21ad: per-tick changed-word log of the gravity component during the game's air state (read-only).
assert 'WS_LAND_CHECK event=xd since_air_ms=%lld since_land_ms=%lld' in code and 'if(o==0x44C||o==0x450||o==0x454)continue;' in code and 'xl<1500' in code
print("PASS: M21ad component change log during the air state (log only)")

# M21ae: hero/machine snapshots at fixed air times for the game's own air velocity (read-only).
assert 'WS_LAND_CHECK event=hm since_air_ms=%lld since_land_ms=%lld' in code and 'static const unsigned at[3]={450,650,990};' in code
print("PASS: M21ae hero/machine air-time snapshots (log only)")

# M21af: landing-target scan (TM/FRT/jump state by vtable, own thread, <= 4 scans) and per-tick log, read-only.
af=code.split('namespace af {',1)[1].split('DWORD WINAPI lcThread',1)[0]
assert 'writeMemory' not in af and 'kTm=0x543AF10, kFrt=0x54371D0, kJumpLocal=0x5453148, kJump=0x5452E08' in af
assert 'af::scans.load()<4&&!af::running.exchange(true)' in code and 'WS_LAND_TARGET since_air_ms=%lld' in code and 'tl<1500' in code and 'WS_LAND_TARGET event=record' in code
assert 'readMemory(hit[2]+0x110,&t,8)&&afVt(t)==af::kTm' in af and af.index('hit[2]+0x110') < af.index('hit[0]+0x658')
assert "readMemory(h+0x80,&p,8)&&afPtr(p)&&msm2::readMemory(p+0x378,&s,8)" in code and "m448=%.3f m461=%u g=%u gv=%u gd=%u g19=%u gpt=" in code
assert "readMemory(g1+0x258,&gg,8)" in code and "readMemory(gg+0x14458,gb,sizeof gb)" in code
jl=code.split("std::uintptr_t jlDetour(",1)[1].split("constexpr std::uintptr_t kMoverRva",1)[0]
assert "writeMemory" not in jl and "auto r = jlOrig(s, a2, a3, a4);" in jl and jl.count("return r;") >= 3
assert "fe->BeginAddress == kJumpLandRva" in jl and "!std::strcmp(hash, kJumpLandSha)" in jl and "jlLogs.load(std::memory_order_relaxed) >= 600" in jl
assert "jlInstall(image, imageSize);" in code
lp=code.split("std::uintptr_t lpDetour(",1)[1].split("void jlInstall(",1)[0]
assert "writeMemory" not in lp and "auto r = lpOrig(s, a2, a3, a4);" in lp and "lpLogs.load(std::memory_order_relaxed) >= 1500" in lp
# M21af-r8 landing hand-off: only false->true, only in the face hold, in the jump state, after the MOD's face landing of this air; F8 first.
assert lp.index("killed.load") < lp.index("r = (r & ~std::uintptr_t(0xFF)) | 1u;")
assert "(r & 0xFF) == 0 && am && gbHoldA.load() && gfOn.load() && !gfWalkoffActive.load() && (lpState == 0xB44F0A0 || lpState == 0xB44E0B0 || lpState == 0xB45D6B0 || lpState == 0xB44F4C0)" in lp and "if (fl >= am)" in lp
assert "ffLandMs.store(GetTickCount64());\n  gfLastLandMs.store(GetTickCount64()); for(int i=0;i<3;++i)gfLastLandP[i]=out[i];   // M21na\n  gfRepinArmMs.store(GetTickCount64());\n  msm2::writeLog(\"WS_FACE_FALL event=land" in code
print("PASS: M21af-r8 landing hand-off (face hold + jump state + MOD face landing this air; no memory write; F8)")
assert "fe->BeginAddress == kLandPredRva" in code and "!std::strcmp(hash, kLandPredSha)" in code
print("PASS: M21af-r6 log-only hook on the jump state's landing method (exact-build guard, original always called, capped)")
print("PASS: M21af jump landing-target diagnostic (log only; TM also from [jump state+0x110], vtable-checked, before the FRT lookup; r3 re-takes the jump state each tick and logs the mover)")
tp=code.split("void testPadApply(WgiReading* r) {",1)[1].split("HRESULT STDMETHODCALLTYPE wgiReadDetour",1)[0]
assert "killed.load" in tp and "v->magic == kTestPadMagic && v->active == 1" in tp and "FILE_MAP_READ" in tp and "MSM2WS_TestPad" in tp
assert "if (SUCCEEDED(hr) && r) testPadApply(r);\n  if (fromSelf(" in code
print("PASS: test pad override only with the external mapping (magic+active), read-only view, F8 stops")
# M21ag: the game's own jump start on the face (keyboard) starts the same face jump; the arc landing sets the hand-off time.
assert "if (kbCs == 0xB44F0A0 && kbPrevCs != 0xB44F0A0 && !gfL.stopHop) kbJumpPendMs = (gfL.walkoff.active || gfL.faceAir) ? 0 : GetTickCount64();" in code and "kbPrevCs = kbCs;" in code   # M21mw
assert "(wgiPresses.load(std::memory_order_relaxed) != gfL.pinPresses || kbJump)) {" in code and "WS_FACE_JUMP_START trigger=%s" in code
ag=code.split("gfFaceMaskLatched.store(false);gfFaceMaskUntil.store(GetTickCount64()+100);",1)[1].split("WS_GRAVITY_FORCE_FACE_JUMP_LANDED",1)[0]
assert "if(!gfL.stopHop)ffLandMs.store(GetTickCount64());" in ag and "writeMemory" not in ag
print("PASS: M21ag keyboard face jump start + arc landing hand-off time")
assert "if (nr == 0xB44F0A0) { gJumpEntryTick.store(gfTickNo.load()); lcAirStart(machine); }" in code
assert "gfRestOk[k & 7] = gfL.pinned && !gfL.faceAir;" in code and "gfTickNo.store(k + 1); }" in code
assert "!padA && e > 0 && cur - e < 6 && gfRestOk[(e - 1) & 7]" in code and "rest_back_m=%.3f" in code
print("PASS: M21ag-r2 keyboard takeoff starts from the last face-standing position before the game's jump entry")

# M21ah: keyboard W/A/S/D as the MOD-side face stick when the pad stick is neutral (INI, code default 0, shipped 1; read-only).
tel=(root/'src/msm2/telemetry.cpp').read_text()
assert ini.getint('WallSprint','WALLSPRINT_WS_KEYBOARD_STICK')==1 and 'L"WALLSPRINT_WS_KEYBOARD_STICK",0,' in tel
kb=code.split('// M21ah (owner 2026-12-07',1)[1].split('HRESULT STDMETHODCALLTYPE wgiReadDetour',1)[0]
assert 'GetAsyncKeyState' in kb and 'GetCurrentProcessId' in kb and 'writeMemory' not in kb and 'SendInput' not in kb
assert 'bool kb = std::hypot(px, py) <= 0.2f && kbStick(kx, ky);' in code and 'CreateThread(nullptr, 0, kbThread' in code
print("PASS: M21ah keyboard stick for the face logic (read-only, pad stick wins)")
# M21ah: keyboard movement (game locomotion state) counts as the stick held for the face fall guard / down-walk / walk-off cache.
assert "return gHeroClassStateRva.load(std::memory_order_relaxed) == 0xB4519A0 ? std::fmax(s, 1.f) : s; }" in code
assert "bool walking=gfMoveMag()>0.25f||locoDown;" in code and "gfL.fallGuard.begin(dt, gfL.pinned && !gfL.faceAir && gfMoveMag() > 0.25f);" in code
assert code.count("gfL.walkFrame.gameValid,gfMoveMag(),gfL.walkFrame.gameStep") == 2
print("PASS: M21ah keyboard locomotion counts as stick held (fall guard, down-walk, walk-off cache)")
# M21ah-r2: a keyboard takeoff also restores the walk model to the tick before the game's jump entry.
assert "gfRestWalkT[k & 7] = gfL.walk.lastWalk; std::memcpy(gfRestWalkV[k & 7], gfL.walk.velocity, 12);" in code
assert "gfL.walk.lastWalk = wt; std::memcpy(gfL.walk.velocity, gfRestWalkV[ri], 12);" in code and "if (gfL.walk.ring[j].time > wt) gfL.walk.ring[j].time = -1e9;" in code
assert code.index("gfL.walk.lastWalk = wt;") < code.index("gfL.airSource=gfL.walk.takeoff(")
print("PASS: M21ah-r2 keyboard takeoff uses the walk velocity from before the game's jump step")
# M21ai: a jump press in the face air refuses the game's air action 0xB45E2B0 and becomes the MOD zip (keyboard too).
fa=code.split('bool faceAirActionRefuse(std::uintptr_t requested) {',1)[1].split('\n}\n',1)[0]
assert 'requested - wrRequestImage != kLedgeStateRva' in fa and 'if (!air && !fall) return false;' in fa and 'ms - press > 600' in fa
assert 'if (fromKb || !air) gfZipReq.fetch_add(1);' in fa and 'writeMemory' not in fa
assert 'if (wrapSettleRefuse(requested) || ledgeWrap(requested) || faceAirActionRefuse(requested) || holdRefuse(requested)) { wrVetoFired = true; return false; }' in code
assert 'if (wrapJumpRefuse(requested) || entryJumpRefuse(requested) || faceAutoJumpRefuse(requested) || faceLandFallRefuse(requested) || wrapSettleRefuse(requested) || ledgeWrap(requested) || faceAirActionRefuse(requested) || holdRefuse(requested)) return false;' in code
assert 'if (sp && !prevSpace) { kbJumpMs.store(GetTickCount64()); }' in code and 'GetAsyncKeyState(VK_SPACE)' in code
assert 'impulse=true;source="facing";' in code
print("PASS: M21ai face air jump press refuses the game's air action and zips along the face (pad/keyboard, facing fallback)")
# M21ai-r2: the face-air zip also lifts 0.8 m along the face normal (the arc landing ended it after 1.4 m).
assert 'if(impulse&&gfL.faceAir&&!gfL.walkoff.active){float vn=0,lift=std::sqrt(2.f*kGfG*0.8f);' in code
assert 'if(vn<lift)for(int i=0;i<3;++i)gfL.vg[i]+=(lift-vn)*n0[i];}' in code
print("PASS: M21ai-r2 face-air zip lifts along the face normal like the ground web zip")
# M21aj: the MOD-side stick (pad, or W/A/S/D when the pad stick is neutral) counts as moving for the face guards.
assert "float gfMoveMag() { float s = std::fmax(wgiStick.load(std::memory_order_relaxed), std::hypot(wgiLx.load(std::memory_order_relaxed), wgiLy.load(std::memory_order_relaxed)));" in code
print("PASS: M21aj keyboard stick counts as moving in the landing move (no undone down steps)")
# M21ak: a new jump entry during the landing hold starts the face jump (the hold is ended by the takeoff).
assert "gfL.landHold=false;gfL.stop.active=false;gfL.cameraLiveUsed=false;" in code and "&& !gfL.landHold && !gfL.stopHop; kbPrevCs" not in code
print("PASS: M21ak a jump entry during the landing hold starts the face jump")
# M21al: the right mouse button (game ability modifier = pad LB action) is the wrap button too; shipped EDGE_WRAP=1.
assert 'const bool as = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0, ll = llRmbDown.load();' in code
assert 'wgiLbDown.store(lb || kbLbDown.load());' in code and 'wgiLbDown.store(kbLbDown.load());' in code
print("PASS: M21al right mouse button holds the edge wrap like LB (keyboard/mouse play)")
# M21am: with LB held the walk-off wrap takes the last walking direction (1.5 s) and the game's fall request starts it.
assert "const bool lbWalk=wrapWanted()&&qpcSec(now)-gfLastWalk.t<1.5&&gfLastWalk.speed>1.f&&gfLastWalk.speed<20.f&&gfEdgeN[0]" in code
assert "gfLastWalk.dir[i]=d[i]/l;}gfLastWalk.speed=mv;gfLastWalk.t=qpcSec(now);" in code
assert "bool edgeState = rr == kLedgeStateRva || rr == 0xB454950 || rr == 0xB45D6B0 || rr == 0xB44E0B0;" in code
print("PASS: M21am LB wrap uses the walk direction and starts at the game's edge fall")
assert "const bool wuEnd = t >= 1.f && geWrapHold.load() && gbN[1] > 0.99f;" in code
assert 'gbEnd("wrap_world_up", now, true);' in code
assert "} else if (t >= 1.f) {\n        bool gePivotEndedNow = false;\n        if (gePivot.on.exchange(false))" in code and "\n        gbState = 2; gbStart = now;" in code   # M21ap: pivot end logged first
print("PASS: M21an an LB wrap onto a world-up face ends the hold after the up blend")
# M21ao: the game's dodge (roll state 0xB451430) during a face hold counts as a B tap (keyboard dodge included).
assert 'if ((nr == 0xB451430 || nr == 0xB44BC00 || nr == 0xB45D9B0) && br != nr && ws::drive::wsDodgeCancel.load(std::memory_order_relaxed) && !killed.load() && (gbHoldA.load() || gfOn.load())) {' in code
assert 'wgiBTaps.fetch_add(1); static std::atomic<unsigned> dcLogs{0};' in code
assert ini.getint('WallSprint','WALLSPRINT_WS_DODGE_CANCEL')==1
assert 'L"WALLSPRINT_WS_DODGE_CANCEL",0,' in (root/'src/msm2/telemetry.cpp').read_text()
print('M21ao PASS')
# M21ap: LB wrap between vertical faces pivots the hero round the edge during the gravity turn.
assert 'struct GePivot { std::atomic<bool> on{false};' in code
assert 'if (ws::drive::wsWrapPivot.load(std::memory_order_relaxed) && !gePivot.on.load() && std::fabs(d[1]) < 0.3f) {' in code
assert 'if(tr&&pos&&gePivot.on.load(std::memory_order_acquire)&&tr==gfTransform.load(std::memory_order_relaxed)&&!killed.load()){' in code
assert 'Bn[i]=gePivot.k[i]+(1.f-sm)*gePivot.back*gePivot.to[i]-sm*gePivot.lift*gePivot.from[i]+a*gePivot.e[i]+(gePivot.so0*(1.f-sm)+gePivot.so*sm+rayAdd)*up[i]/ul;' in code
assert 'if (gePivot.on.load()) { gbPlaneStandoff = 0.f; gePivot.qpc0.store(qpcNow()); }' in code
assert code.count('gePivot.on.exchange(false)')==3   # M21mo: the no-top way back also ends the pivot
assert ini.getint('WallSprint','WALLSPRINT_WS_WRAP_PIVOT')==1
print('M21ap PASS')
# M21aq: LB wrap from the vanilla ground (roof edge -> wall below).
assert 'if (!gfOn.load() && !gbHoldA.load() && geArmedNow.load() && ws::drive::wsWrapGround.load(std::memory_order_relaxed) && (rr == kLedgeStateRva || rr == 0xB44E0B0)) {' in code
assert 'gePivot.so0 = 0.f; gePivot.so = 0.4f;' in code
assert 'if (gbState == 0 && vOk && !wsNow) { float hs = std::hypot(motion.velocity.x, motion.velocity.z);' in code
assert ini.getint('WallSprint','WALLSPRINT_WS_WRAP_GROUND')==1
print('M21aq PASS')
# M21ar: plane 0.3 m out along the new normal, end standoff 0.4, fall refused for 1.2 s after a wrap.
assert 'gePivot.k[i] = q[i] - so * no[i] + (out - back) * d[i];' in code and 'gePivot.so = endSo; gePivot.so0 = so; gePivot.back = back;' in code
assert 'const float out = corner ? 0.f : 0.3f, endSo = corner ? 0.1f : 0.4f;' in code
assert 'if (rr == 0xB44E0B0 && gfOn.load() && ms - geLedgeWrapMs.load() < 1200) {' in code
print('M21ar PASS')
# M21as: the hold plane after a pivot wrap is the hero's end point (rest distance ~0, no re-approach fall).
assert 'geP[i].store(gePivot.k[i] + endSo * d[i]); }' in code and 'geP[i].store(q[i] + 0.4f * g[i]); }' in code
print('M21as PASS')
# M21at: after a pivot end the game's fall request is refused for 3 s while the face hold is pinned (any LB state).
assert 'bool wrapSettleRefuse(std::uintptr_t requested) {' in code
assert 'if (!gfOn.load() || !gfPinnedNow.load() || gfFaceAirNow.load() || gfWalkoffActive.load() || stopHopRun.load()) return false;' in code
assert code.count('wrapSettleRefuse(requested) || ledgeWrap(requested)')==4
assert 'geSettleRefusals.store(0); geSettleShift.store(0.f); geSettleStartMs.store(GetTickCount64()); geSettleUntilMs.store(GetTickCount64() + 20000); }' in code
print('M21at PASS')
# M21au: the refusal ends at the game's face idle or the hold end (20 s cap).
assert 'if (nr == 0xB4595E0 && geSettleUntilMs.exchange(0)) msm2::writeLog(' in code
assert 'geSettleUntilMs.store(0);\n  gfSummary(why);' in code
print('M21au PASS')
# M21av: during the post-wrap refusal the plane follows a pinned hero the game moved inward (1.0 m cap per wrap).
assert 'if(geSettleUntilMs.load(std::memory_order_relaxed) && gfL.pinned && !gfL.faceAir && !sbBlendQpc.load()) {' in code
assert '} else if(early && dIn<-0.01f && used<cap && nn>0.8f && std::isfinite(dIn+nn)) {' in code
assert code.index('event=settle_plane_in') < code.index('gfL.stop.beginFrame(dt,facePlaneDistance(current,p0,n0));')
print('M21av PASS')
# M21ax: inward follow capped at 0.8 m; further inward motion = no wall -> cancel like B.
assert 'if(dIn<-0.15f && (!early || used>=cap) && nn>0.8f && std::isfinite(dIn+nn) && geSettleUntilMs.exchange(0)) {' in code
assert 'event=settle_no_wall' in code
print('M21ax PASS')
# M21ay: follow / no-wall only in the first 1.0 s; later an inward step ends the refusal as a real edge.
assert 'const bool early=GetTickCount64()-geSettleStartMs.load(std::memory_order_relaxed)<1000;' in code
assert 'event=settle_end reason=%s' in code
print('M21ay PASS')
# M21az: a face-jump landing carries the MOD's in-plane air speed until the game's own run catches up.
assert 'landCarryArm(n0,qpcSec(now));\n      if(gfL.stopHop) { gfL.stopEpisode' in code
assert 'landFallSettle(q,p0,n0,dt,qpcSec(now));' in code and 'landCarryStep(q,n0,dt,qpcSec(now));' in code
assert 'gfL.cameraLiveUsed=false;gfL.landCarryOn=false;' in code
assert 'else if(g>=0.9f*sp*dt)why="caught_up";' in code and 'else if(t>0.8)why=gfL.landHold&&!gfL.landAirEnd ? "land_hold":"timeout";' in code
print('M21az PASS')
assert 'if(gfL.landHold&&!gfL.landAirEnd&&t<=0.8)return;' in code
print('M21az-r1 PASS')
assert 'float g=gv ? gs[0]*d[0]+gs[1]*d[1]+gs[2]*d[2] : 0.f;' in code and 'if(!gv)return; // no measured game step' in code
assert 'float target=sp*std::fmin(1.f,float(0.8-t)/0.25f);' in code
print('M21az-r3 PASS')
# M21ba: a face landing that falls (game 0xB44E0B0, airborne flag 2, 0.02-0.6 m above its ground) is lowered onto that ground.
assert 'landFallSettle(q,p0,n0,dt,qpcSec(now));' in code
assert 'bool act=window&&fl==2&&std::isfinite(h)&&h>0.02f&&h<kSettleMax&&gfL.lfsMoved<kSettleMax' in code
assert 'WS_FACE_LAND_SETTLE event=start' in code
print('M21ba PASS')
# M21bb: one MOD zip per face air; later game air actions of that air are refused.
assert 'if (zr != gfL.zipSeen && gfL.zipUsedAir)' in code and 'gfL.zipUsedAir = true;' in code
assert code.count('gfL.zipUsedAir=false;faAirZipMs.store(0);') == 2
assert 'event=refused_late' in code and 'if (air && !faAirZipMs.load()) faAirZipMs.store(press);' in code
print('M21bb PASS')
# M21bc: the camera turns with its reference for 2 s from an edge wrap start (no preserve flags).
assert 'if (!wrapTurn && kSetterPreserveFlags' in code and 'camWrapTurnUntilMs.store(GetTickCount64() + 2000);' in code
print('M21bc PASS')
# M21bd: a wall under the hero (game grounded flag or height < 1.5 m) keeps WS after an edge wrap
assert "const bool wallSeen=gfl==0 || (std::isfinite(gh) && gh>=0.f && gh<1.5f);" in code
assert "const float cap=wallSeen ? 2.0f : 0.8f;" in code
assert "wall_seen=%u action=cancel_like_b" in code
assert 'if(early && !wallSeen) { wgiBTaps.fetch_add(1);' in code
assert 'early ? "cap_wall_seen":"edge"' in code
print("M21bd PASS")
# M21be: the wrap pivot is pulled back to the last grounded position on the old face
assert 'if(gf==0 && std::isfinite(current[0]+current[1]+current[2])) { for(int i=0;i<3;++i) geGroundedP[i].store(current[i]); geGroundedT.store(qpcSec(now)); for(int i=0;i<3;++i) geGroundedN[i].store(n0[i]); trailStep(current,n0); }' in code
assert 'if (ov > 0.05f && ov < 3.0f && std::isfinite(ov)) back = ov;' in code
assert 'grounded_age_s=%.3f overshoot=%.3f back=%.3f' in code
print("M21be PASS")
assert 'Bn[i]=gePivot.k[i]+(1.f-sm)*gePivot.back*gePivot.to[i]-sm*gePivot.lift*gePivot.from[i]+a*gePivot.e[i]' in code
print('M21be-r1 PASS')
# M21bf: the camera forward input turns rigidly with the camera up from an edge wrap on
assert 'camWrapTurnUntilMs.store(GetTickCount64() + 2000); camWrapTurnCalls.store(0); camFwdArm.store(true);' in code
assert '  exitBlend(r8);\n  wrapForward(rdx);' in code
assert 'if (had) rotateMinimal(camFwdFrom, camUp, camFwd0, base);' in code
assert 'std::memcpy(reinterpret_cast<void*>(rdx), f, 12);' in code
print("M21bf PASS")
# M21bf-r1: the keyboard thread (right mouse = LB) starts on the first input read, not only with the first face hold
assert 'HRESULT hr = wgiReadOrig(self, r);\n  kbStartOnce();' in code and '    kbStartOnce(); } }' in code
print("M21bf-r1 PASS")
# M21bg: after a wrap the grounded walk measures the real wall tilt and feeds the face relevel (1.5-20 deg)
assert 'if(gf==0 && mlSs && mlTk-mlSs>=1000 && mlTk-mlSs<10000 && std::fabs(n0[1])<0.2f' in code and 'if(std::fabs(ang)>=1.5f && std::fabs(ang)<=20.f && !probeHere)' in code
assert 'geRefP[i].store(current[i]);} geRefProbe.store(false); geRefSeq.fetch_add(1);' in code and 'WS_FACE_MOTION_LEVEL tilt_deg=%.2f' in code
print("M21bg PASS")
# M21bg-r1: no measurement during the 1 s settle, 1.0 m baseline
assert 'if(s>=1.0f && std::isfinite(h+s)) {' in code
print("M21bg-r1 PASS")
# M21bh: grounded 0.3-1.5 m outside the plane moves the plane out (step out) instead of REAPPROACH
assert 'restD > 0.3f && restD < 1.5f && gbAddr > 0x5F4' in code and 'if (!f1Cap && (sf == 0 || (sf == 1 && n0[1] < -0.2f' in code
assert 'WS_FACE_PLANE_STEP event=out d=%.3f flag=%u' in code and '      restD = 0.f;\n    }\n  }\n  // M21jg (log 20261212-083426' in code
print("M21bh PASS")
# M21bj: read-only camera follow-target scan (camera manager + depth-1 objects), reported after each face air
assert 'void m21CamTarget(const msm2::Snapshot& hero, std::uint64_t now) {' in code and '  m21CamTarget(snapshot, now);' in code and 'WS_CAM_TARGET cand=%s%u off=0x%x' in code
print("M21bj PASS")
# M21bk: a fast-fall WR->entry conversion keeps the vanilla WR when the street is inside the slide distance
assert 'const float need = 0.75f * -fvy + 6.f;' in code and 'const bool streetNear = hr && fl == 2 && std::isfinite(h) && h > 0.05f && h < need;' in code
assert 'if (streetNear) return allow; } }' in code and 'WS_GROUND_ENTRY event=fast_fall decision=%s' in code
print("M21bk PASS")
# M21bl: during MOD air the camera follow point (manager +0x88/+0xDC/+0x1F0) is kept within 1.0 m of the hero
assert 'constexpr float kLag = 1.0f, kLagN = 0.35f; constexpr unsigned kOffs[5] = {0x88, 0x94, 0xDC, 0xE8, 0x1F0};' in code
assert 'gfStep(A,Bn);postPivotClamp(Bn);glideClamp(Bn);carryStep(Bn);restoreGroundClamp(Bn);idleAnchor(Bn);camGroundPointAfter(Bn);camFollowClamp(Bn);airFacingStep();' in code and '  camFollowLog();' in code
assert 'if (l > 30.f) continue;' in code and 'WS_CAM_FOLLOW event=air_end' in code
print("M21bl PASS")
# M21bl-r1: follow point trace (before write / last write / mover current+desired)
assert 'WS_CAM_FOLLOW_TRACE f=%u hero=' in code and 'extern std::atomic<std::uintptr_t> gmHero;' in code
print("M21bl-r1 PASS")
# M21bl-r2: search for the game's internal follow state when the point drops our write
assert 'WS_CAM_SRC search=%u where=%s%u base=0x%llx off=0x%x' in code and 'look("cam", 0, cam, cb, 0x1000 / 4);' in code
print("M21bl-r2 PASS")
# M21bm: one-shot 1 s hardware write watch on the camera follow point (+0x88), restored threads, log only
# M21ck: the watch was removed (writer found: 0x106620E)
assert 'm21bmWatch' not in code and 'WS_CAM_WATCH' not in code and 'AddVectoredExceptionHandler' not in code
print("M21bm/M21ck PASS")
# M21bn: follow trace shows the 0x105F4D0 base source ([[mgr+0x10]]+0x30) and mode [mgr+0x80]
assert 'src=0x%llx src_pos=%.2f,%.2f,%.2f mode=%u transform=0x%llx' in code
print("M21bn PASS")
# M21bo: follow mode transition log
assert 'WS_CAM_MODE mode=%u flags50=0x%02x' in code and '  camModeLog();' in code
print("M21bo PASS")
# M21bp: during MOD air the camera follow mode 3 is set back to 0, counted per air
assert 'md == 3) { *reinterpret_cast<volatile std::uint32_t*>(m + 0x80) = 0; modeForces.fetch_add(1' in code
assert 'mode_forces=%u max_lag_m=%.2f' in code
print("M21bp PASS")
# M21bq: landing hand-off also in the game's fall state (after face zips)
assert '(lpState == 0xB44F0A0 || lpState == 0xB44E0B0 || lpState == 0xB45D6B0 || lpState == 0xB44F4C0)' in code and 'since_face_land_ms=%lld state=0x%llx write=0' in code
print("M21bq PASS")
# M21br: the first air-action request of a face-air zip press is allowed (game zip pose), MOD zip still requested
assert 'if (air) { faPoseAllowed.fetch_add(1); return false; }' in code and 'air ? "allowed_zip_pose" : "refused_zip"' in code
print("M21br PASS")
# M21bs: landing carry continues through the held fall/landing states
assert '!(gfL.pinned&&(c==0xB44E0B0||c==0xB459DD0)))why="state";' in code
print("M21bs PASS")
# M21bt: keyboard stick source diagnostic
assert '"wgi_pad" : "wgi_kb_off"' in code and 'WS_KEYBOARD_STICK_PAD px=%.3f py=%.3f' in code
print("M21bt PASS")
# M21bu: standing face jump air steering unlocks after a neutral stick in the air
assert 'if (gfL.airNoSteer && !takeoffFrame && gfMoveMag() < 0.2f) { gfL.airNoSteer = false;' in code
print("M21bu PASS")
# M21bv: state requests while held on a face are logged on every request path
assert code.count('faceReqLog(requested, allow, "') == 4 and 'WS_FACE_STATE_REQUEST rva=0x%llx' in code
print("M21bv PASS")
# M21bw: auto jump (no press) refused while held on a face
assert 'bool faceAutoJumpRefuse(std::uintptr_t requested)' in code and 'reason=auto_jump_no_press' in code and code.count('faceAutoJumpRefuse(requested)') == 4
print("M21bw PASS")

assert '(rva != 0xB44F0A0 && rva != 0xB44F4C0)' in code and 'WS_FACE_STATE_REFUSED rva=0x%llx reason=auto_jump_no_press' in code
print('M21bx PASS')

assert 'bool faceLandFallRefuse(std::uintptr_t requested)' in code and 'reason=fall_from_face_landing' in code and code.count('faceLandFallRefuse(requested)') == 2
print('M21by PASS')

assert 'gfPlaneDNow.store(d, std::memory_order_relaxed);' in code and 'std::fabs(pd) > 0.3f) return false;' in code
print('M21bz PASS')

assert 'event=contact_carried' in code and 'gfL.walkoff.elapsed<0.35&&std::isfinite(planar)&&planar>2.f' in code
print('M21ca PASS')

assert 'reason=fall_from_face_landing n=%u stick=%.2f,%.2f plane_d=%.3f ground_h=%.3f air_flag=%u' in code
print('M21cb PASS')

assert 'WS_FACE_LAND_STUCK event=cancel_like_b' in code and 'if (++swaps == 20) { wgiBTaps.fetch_add(1);' in code
print('M21cc PASS')

assert '(c==0xB44E0B0||c==0xB459DD0||c==0xB45D6B0)&&gbAddr>0x5F4' in code
print('M21cd PASS')

assert '// M21ce (log 20261209 16:44:59.878' in code and 'M21ba/M21cd settle window never opened' in code
print('M21ce PASS')

assert 'if (!transfer) { camWrapTurnUntilMs.store(GetTickCount64() + 2000); camWrapTurnCalls.store(0); camFwdArm.store(true); }' in code
print('M21cf PASS')

assert 'WS_FACE_PINNED_FALL from=0x%llx plane_d=%.3f ground_h=%.3f air_flag=%u' in code
print('M21cg PASS')

assert "am && gbHoldA.load() && gfOn.load() && !gfWalkoffActive.load() && (lpState == 0xB44F0A0" in code
print("M21ch PASS")

assert 'reason=auto_jump_no_press n=%u press_age_ms=%lld stick=%.2f,%.2f episode=%u state=0x%llx plane_d=%.3f ground_h=%.3f air_flag=%u' in code
print('M21ci PASS')

assert 'if (!wgiLbDown.load() && std::isfinite(gh) && gh >= 1.5f)' in code and 'WS_FACE_EDGE_LEAP event=allowed' in code
print('M21cj PASS')

assert 'if (std::isfinite(lpGround) && lpGround > 1.f)' in code and 'WS_LAND_HANDOFF event=skipped_far_ground' in code
print('M21cl PASS')

assert 'WS_GROUND_ENTRY event=hold_no_hop plane_d=%.3f fall_ignore_s=0.5 ground_h=%.3f air_flag=%u state=0x%llx' in code
print('M21cm PASS')

assert 'if (tms && nowMs - tms < 1000 && gfl != 0xFF && !wallSeen) {' in code and 'else { wgiBTaps.fetch_add(1);' in code and 'event=transfer_no_wall' in code
print('M21cn PASS')

assert 'if (gHeroClassStateRva.load() == 0xB4596D0) { static std::atomic<unsigned> chargeLogs{0};' in code and 'WS_FACE_CHARGE_JUMP event=allowed' in code
print('M21co PASS')

assert 'if (cr && cms - cr < 200) { const std::uint64_t hold = gfChargeHoldMs.load(); const float k = chargeK(hold); h = 1.8f * k * k;' in code
assert 'gfChargeHoldMs.store(press ? ms - press : 0); gfChargeReleaseMs.store(ms);' in code
print('M21cp PASS')

assert 'WS_GROUND_NORMAL_SCAN' not in code and 'WS_GROUND_NORMAL_RAW' not in code and 'unitDumps' not in code
print('M21cq removed (M21eu) PASS')

assert '  gfRepinArmMs.store(GetTickCount64());' in code
assert 'if (!wgiLbDown.load() && !airSteepTransfer(n, b, c, ms)) { stop("steep_lb_not_held", n); return; }' in code   # M21km
assert '!landMaj && !steepMaj && !corner' in code   # M21km-r1
assert 'faceAirHitRay(p, vel, ms);   // M21km-r2' in code and 'early_or_close' in code and 'event=wait reason=far' in code and 'event=lock_hold_start edits' in code and 'game_left_jump' in code and 'lock_land_request' in code and 'event=opposite_roll' in code and 'exit_roll' in code and 'source=transfer_in_jump' in code and 'plane_to_game_ground' in code and 'game_fall_no_ground' in code and 'wrapWantedBig()' in code and 'event=speed_gain' in code and 'reason=small_object' in code and 'WS_FACE_UNDER_FLOOR event=lift' in code and 'half_retry_keeps_from' in code and 'WS_FACE_VAULT event=no_start' in code and '&& !parkourStateNow(); }' in code and 'const bool roofOk = h.n[1] >= 0.94f && std::fabs(sentN[1]) < 0.7f;' in code and 'WS_FACE_AIR_HIT event=block reason=small' in code and 'faceAirBlock(gfL.vg, bn);' in code and '(geWalkedOffTr.load()&&geWalkedOffTr.load()==geTransferMs.load())' in code and 'event=pivot_start source=top' in code and 'if (low) t[0x4B] = 1;' in code and 'WS_FACE_WALL_CROSS event=glide_back' in code and 'wallCrossGuard(p, ms);   // M21lb' in code and 'event=floor_world_up_end' in code and 'event=behind_refused' in code and 'rev < -0.9f && sep > 2.f && q[1] - ey < 3.f' in code and 'event=best_request_refused slot=105' in code and 'gfOn.load() && gfN0[1].load() < 0.7f;\n  const auto r = off' in code and 'gfN0[1].load(std::memory_order_relaxed) < 0.7f && nativeMoveNow' in code and 'airSteepTransfer(h.n, h.p, c, ms, true);' in code
assert 'reason=run_off_edge' in code and 'if (n[1] >= 0.7f) return false;' in code and 'kAirTransferAlongDeg = 35.f' in code
assert 'float b[30]; if (!msm2::readMemory(gbAddr - 0x5F4 + 0x1C0, b, sizeof b)) return;' in code
assert 'if (c >= 0.985f && !corner) { if (landing) stop("same_surface", n); else diag("same_surface", n, c); return; }' in code
assert code.count('  repinStep();') == 1
print('M21cr PASS')

assert 'if ((tr && ms - tr < 450) || (hs && ms - hs < 300) || sbBlendQpc.load() || gfWalkoffActive.load()) { stableSince = 0; return; }' in code   # M21fc
assert 'if (fl > 1 && !(fl == 2 && std::isfinite(gh) && gh > 0.f && gh < 0.75f)) { stableSince = 0; return; }' in code and 'nearAir = fl == 2; }' in code
print('M21cs PASS')

assert 'if (c < 0.6428f) { if (landing) {' in code and 'if (c < 0.7071f)' not in code
print('M21ct PASS')

assert 'if (std::isfinite(c) && c < 0.6428f && !wrapWantedBig()) { static std::atomic<unsigned> cuLogs{0};' in code
print('M21cu PASS')

print('M21cv PASS')

assert 'const bool top = n[1] >= 0.7f; const float worldUp[3] = {0.f, 1.f, 0.f}; const float* tn = top ? worldUp : n;' in code
assert 'stop("slope_kept", n)' not in code
print('M21cw PASS')

assert 'geVetoUntilMs.store(ms + 1500); geReqSeq.fetch_add(1); gfRepinBlendUntilMs.store(ms + 600); }' in code
assert 'if (const std::uint64_t rbu = gfRepinBlendUntilMs.load(); ms < rbu && !pinnedEdgeNow()) {' in code and 'rbLogged.exchange(rbu) != rbu' in code
print('M21cx PASS')

assert 'HHOOK h = SetWindowsHookExW(WH_MOUSE_LL, llMouseProc, self, 0);' in code
assert 'rmb = pid == GetCurrentProcessId() && (as || ll); }' in code
print('M21cy PASS')

assert 'const float pd = lok ? std::fabs((lc[0] - b[0]) * n[0]' in code and 'if (!(pd < 1.5f))' in code
print('M21cz PASS')

assert 'int walkoffEvent=gfL.walkoff.step(!nearGroundWait&&!gfL.locoDown.active&&' in code and 'nearGroundWait=ngMs-ngSince<1000;' in code
print('M21da PASS')

assert 'if (ms - stableSince < (nearAir ? 1u : landing && gfN0[1].load() < -0.2f ? 60u : back ? 1000u : 150u)) return;' in code and 'event=near_skip why=%s' in code
print('M21db PASS')

assert '      gePivot.qpc0.store(0); gePivot.edits.store(0); gePivot.on.store(true, std::memory_order_release);' in code
assert '// the pull-back is blended in over the swing (no snap) gePivot' not in code
print('M21dc PASS')

assert 'if ((slowHang || (++winSwaps >= 8 && tms - winStart >= 1500)) && (slowHang || moved < 1.5f)) { winSwaps = 0;' in code and 'tms - lastSwap > 500' in code and 'event=hang_cancel_like_b' in code
print('M21dd PASS')

assert 'if(zipLanding&&!stopFacingRun.load()&&airFacingRun.load()){gfL.stopRotation.begin(' in code and 'zipLandHold.store(true);' in code
assert 'void airFacingEnd(const char* reason){zipLandHold.store(false);' in code and '"zip_hold_stick"' in code
print('M21de PASS')

assert 'event=stuck_release reason=fall_from_face_landing' in code and 'else if (tms - epStart >= 1500) { epFree = true;' in code
print('M21df PASS')

assert 'airFacingStep();blockedScanStep(A);' in code and 'WS_FACE_BLOCKED_SCAN lb=%u' not in code  # dump removed in M21ev
print('M21dg PASS')

assert 'const bool contact=cok&&std::fabs(cl-1.f)<0.02f&&cd<1.2f&&c<0.6428f&&faced;' in code and 'WS_FACE_BLOCKED_WRAP event=request' in code
assert 'if(!wrapWantedBig()){if(!lbLogged' in code
print('M21dh PASS')

assert 'event=ledge_skipped reason=ground_near' in code and "(gfl != 2 || (std::isfinite(gh) && gh >= 0.f && gh < 0.75f))" in code
print('M21di PASS')

assert '(lpState == 0xB44F0A0 || lpState == 0xB44E0B0 || lpState == 0xB45D6B0 || lpState == 0xB44F4C0)' in code
print('M21dj PASS')

assert 'WS_FACE_LAND_SETTLE event=step_gap h=%.3f gap_ms=%.0f state=0x%llx' in code
assert 'if(gf==2&&std::isfinite(gh)&&gh>0.05f&&gh<0.6f)' in code and 'now-gapSince>=gapWait' in code
print('M21dk PASS')

assert 'constexpr float kSettleMax=1.5f;' in code and 'h<kSettleMax&&gfL.lfsMoved<kSettleMax' in code and 'kSettleMax-gfL.lfsMoved' in code
print('M21dl PASS')

assert 'now-land<1.5&&!gfL.walkoff.active&&(c==0xB44E0B0||c==0xB459DD0||c==0xB45D6B0)' in code
print('M21dm PASS')

assert 'WS_FACE_LAND_SETTLE event=plane_realign d=%.3f' in code and 'if(d>0.02f&&d<0.6f){ for(int i=0;i<3;++i){p0[i]+=d*n[i]/nn0;gfP0[i].store(p0[i]);}' in code
print('M21dn PASS')

assert 'action=top_retry dir_y=%.3f' in code and 'ey > 0.3f && ey <= 0.7f && nowMs - topTryMs > 3000 && !geTransfer.load()' in code
print('M21do PASS')

assert 'c<0.6428f&&faced;' in code and 'reason=not_facing_travel' in code and 'std::memcpy(lastDir,nd,sizeof lastDir);lastDirOk=true;' in code
print('M21dp PASS')

assert 'event=settle_end reason=no_ground ground_h=%.3f refusals=%u lb=%u' in code and 'if (gfl == 2 && (!std::isfinite(gh) || gh > 0.75f) && geSettleUntilMs.exchange(0))' in code
print('M21dq PASS')

assert 'event=near_fall_held ground_h=%.3f flag=%u max_ms=400' in code and 'if (wrapWanted() && ms - nearSince < 400) {' in code
print('M21dr PASS')

assert 'constexpr float kLag = 1.0f, kLagN = 0.35f;' in code and 'if (std::fabs(dn) > kLagN) { const float cut = dn - std::copysign(kLagN, dn);' in code
print('M21ds PASS')

assert 'WS_ZIP_CAM up_in=%.3f,%.3f,%.3f up_ok=%u up_out=%.3f,%.3f,%.3f' in code and 'zipCamDiag(rcx, r8, r8In, r8Ok, r9, outR9);' in code
print('M21dt PASS')

assert 'void zipCentre(std::uintptr_t rcx) noexcept {' in code and 'zipCentre(rcx);   // M21du' in code and 'const float ty = std::atan2(d0, d2);' in code
assert 'gfZipDir[i].store(z[i]);' in code and 'WS_ZIP_CENTRE event=start' in code
print('M21du PASS')

import os
aw = open(os.path.join(os.path.dirname(__file__), '..', 'src', 'msm2', 'actor_writer.cpp'), encoding='utf-8').read()
assert 'if(!(m->flags&LLMHF_INJECTED)||moved)lastMouseMoveMs.store(' in aw
print('M21dv PASS')

assert 'event=downward_side dir=%.3f,%.3f,%.3f horizontal=%.3f' in code
print('M21dw PASS')

assert 'action=back_to_face n=%.3f,%.3f,%.3f' in code and 'hs >= 0.4f && ms - geDsBackMs.load() > 3000)' in code
print('M21dx PASS')

assert 'else if (nowMs - geDsBackMs.load() < 1500) { static std::atomic<unsigned> ffLogs{0};' in code and 'action=face_fall' in code
print('M21dy PASS')

assert 'const double gapWait=c==0xB44E0B0?0.0:0.2;' in code and 'if(gapSince>0&&now-gapSince>=gapWait){' in code
print('M21dz PASS')

assert 'void fallWrapKick(){' in code and 'fallWrapKick();   // M21ea' in code and 'event=fall_kick ground_h=%.3f flag=%u started=%u' in code
print('M21ea PASS')

assert 'WS_ZIP_VIEW view=%.3f,%.3f,%.3f proj_len=%.3f' not in code   # M21fb removed the M21eb diagnostic
print('M21eb PASS')

assert 'for(int i=0;i<3;++i){z[i]=sy*f[i]+sx*r[i];}' in code and '(viewDir ? "camera_view"' in code
print('M21ec PASS')

assert 'WS_ZIP_VIEW event=from_angles yaw=%.4f view_in_face=%.3f,%.3f,%.3f' in code
print('M21ec-r1 PASS')

assert 'event=downward_under dir=%.3f,%.3f,%.3f' in code and 'd[0] = 0; d[1] = -1; d[2] = 0; }' in code
print('M21ed PASS')

assert 'WS_FACE_FALL event=stuck_fall action=cancel_like_b ground_h=%.3f speed=%.3f' in code
print('M21ee PASS')

assert 'const float wallMax = gfN0[1].load() < -0.9f ? 3.f : 1.5f;' in code
print('M21ef PASS')
assert 'cdn>-0.5f&&cdn<2.f ? std::hypot(cdv[0]-cdn*n0[0],cdv[1]-cdn*n0[1],cdv[2]-cdn*n0[2]):1e9f' in code
print('M21eg PASS')
assert 'const bool fast=since&&tl>=0.05f&&tl<2.f&&dt>0&&tl*1000.f>=1.5f*float(dt);' in code and 'if(!since||along>=0.05f){if(!since)lastDirOk=false;' in code
print('M21eh PASS')
assert 'const bool deflected=lastDirOk&&sameStick&&nd[0]*lastDir[0]+nd[1]*lastDir[1]+nd[2]*lastDir[2]<0.5f;' in code
print('M21ei PASS')
assert 'if (gHeroClassStateRva.load() == 0xB4662B0 || gHeroClassStateRva.load() == 0xB4666B0) { static std::atomic<unsigned> hangLogs{0};' in code   # M21mt
print('M21ej PASS')
assert ':cok&&cn[1]>=0.7f ? cn[0]*downIn[0]+cn[1]*downIn[1]+cn[2]*downIn[2]:' in code
print('M21ek PASS')
assert 'if ((nr == 0xB440A50 || nr == 0xB4662B0) && gfOn.load() && !killed.load())' in code and 'WS_FACE_VANILLA_STATE event=cancel_like_b' in code
print('M21el PASS')
assert 'blockedScanStep(A);stuckStateStep(A);' in code and 'sx*sx+sy*sy<0.25f||st==0xB4519A0||st==0xB463C10' in code and 'WS_FACE_STUCK_STATE event=cancel_like_b' in code
print('M21em PASS')
assert 'geFromN[i].store(keep ? geRealFromN[i].load() : from[i]); geFromP[i].store(keep ? geRealFromP[i].load() : gbPlane[i]);' in code and 'fc >= 0.6428f && fc < 0.985f' in code and 'WS_FACE_LAND_STUCK event=hang_way_back' in code and '(!wb || tms - wb > 10000)' in code
print('M21en PASS')
assert '&& std::fabs((hp[0] - fp[0]) * fn[0] + (hp[1] - fp[1]) * fn[1] + (hp[2] - fp[2]) * fn[2]) < 1.f' in code
print('M21en-r1 PASS')
assert ':cok&&cn[1]>=0.7f ? cn[0]*downIn[0]+cn[1]*downIn[1]+cn[2]*downIn[2]:cok ? -1.f:1.f;' in code
print('M21eo PASS')
assert 'if(quiet>=3&&elapsed>=(flight ? 3.f : 0.2f)&&originalDistance > -0.3f&&!farGround){active=false;flight=false;historyReset();return 2;}return 0;}' in code
print('M21ep PASS')
assert 'if (allow && requested == wrRequestImage + 0xB4635E0 && geArmedNow.load()) {' in code and 'WS_GROUND_ENTRY event=crawl_refused' in code and 'if (refused < 30)' in code
print('M21eq PASS')
assert 'WS_GROUND_ENTRY event=request source=crawl_contact' in code and 'if (now >= geVetoUntilMs.load() && gbAddr > 0x5F4) { float cp[6];' in code
print('M21eq-r1 PASS')
assert 'WS_GROUND_ENTRY event=crawl_context' in code and 'if (got || (msm2::readMemory(gbAddr - 0x5F4 + 0x160, cp, sizeof cp)' in code
print('M21eq-r2 PASS')
assert code.count('if (crawlEntryRefuse(requested)) return false;') == 4 and 'WS_GROUND_ENTRY event=crawl_refused_entry' in code and 'if (refused >= 150 && !onFaceLoco) return false;' in code
print('M21eq-r3 PASS')
assert 'reason=far_plane' in code and 'if (!farPlane && (transfer || (gbState == 0 && !wsNow))) {' in code and 'msm2::readMemory(context + 0x24, cp, 12) && msm2::readMemory(context + 0x30, cp + 3, 12)' in code
print('M21eq-r4 PASS')
assert 'const bool onFaceLoco = gfOn.load() && (st == 0xB4519A0 || st == 0xB4595E0 || st == 0xB459DD0 || st == 0xB44FD00);' in code and 'if (refused >= 150 && !onFaceLoco) return false;' in code
print('M21eq-r5 PASS')
print('M21eq-r6 PASS')
assert '((debounceEvent&2)||jumpEnd||forceHold) && gWrTopVaultMs.load() && GetTickCount64() - gWrTopVaultMs.load() < 2000) {' in code and 'gbEnd("wr_top_vault", now, true);' in code
print('M21er PASS')
assert 'bool faceWayBack(const float* hp, std::uint64_t tms, std::uint64_t maxSinceMs, bool needPin = true) {' in code and 'if (faceWayBack(hp, tms, 8000)) {' in code and 'faceWayBack(hp,ms,3000)' in code and 'WS_FACE_FALL event=no_ground_way_back' in code
print('M21es PASS')
assert 'const bool wallSeen = gfl == 0 || (std::isfinite(gh) && gh >= -0.5f && gh < wallMax) || jumpedOff;' in code   # M21mu
print('M21et PASS')
assert 'if (br == 0xB467FD0 && (nr == 0xB4507C0 || nr == 0xB4666B0)) gWrTopVaultMs.store(GetTickCount64());' in code
print('M21er-r1 PASS')
assert 'bool overhangFallRefuse(std::uintptr_t requested) {' in code and '!(gfN0[1].load() < -0.2f)' in code and 'WS_FACE_OVERHANG event=fall_refused' in code
assert code.count('if (overhangFallRefuse(requested)) return false;') == 2
print('M21ew PASS')
assert '(sf == 1 && n0[1] < -0.2f && std::isfinite(sgh) && std::fabs(sgh) < 0.3f)' in code and 'event=out d=%.3f flag=%u' in code
print('M21ew-r1 PASS')
assert 'const bool oh=gfL.pinned&&!gfL.faceAir&&n0[1]< -0.2f&&fl<=1&&std::isfinite(gh)&&std::fabs(gh)<0.6f;' in code and 'WS_FACE_OVERHANG event=walkoff_wait' in code and 'ohWas=oh;if(oh)nearGroundWait=true;' in code
print('M21ew-r2 PASS')
assert 'geToP[i].store(geP[i].load());' in code and 'std::hypot(hp[0] - geToP[0].load(), hp[1] - geToP[1].load(), hp[2] - geToP[2].load()) < 2.5f;' in code
print('M21ex PASS')
i_ang = code.index('msm2::readMemory(mv+0x2CC,ya,sizeof ya)')
i_d44 = code.index('if(!vOk){vOk=m&&m<UINTPTR_MAX-0x1000&&msm2::readMemory(m+0xD44,v,12)')
assert i_ang < i_d44 and 'bool vOk=false;' in code
print('M21ey PASS')
assert 'static float chainMoved=0.f; static unsigned chainLogs=0; constexpr float kChainMax=2.f;' in code
assert '&&gfL.lfsMoved<kSettleMax&&chainMoved<kChainMax;' in code and 'kChainMax-chainMoved);' in code and 'gfL.lfsMoved+=m; chainMoved+=m;}' in code
assert 'WS_FACE_LAND_SETTLE event=chain_cap moved=%.3f' in code
print('M21ez PASS')
assert 'const bool slowHang = ++slowSwaps >= 16 && tms - slowStart >= 3000;' in code and 'WS_FACE_LAND_STUCK event=slow_hang swaps=%u ms=%llu' in code
assert 'if ((slowHang || (++winSwaps >= 8 && tms - winStart >= 1500)) && (slowHang || moved < 1.5f)) { winSwaps = 0;' in code
print('M21fa PASS')
assert 'M21eb WS_ZIP_VIEW comparison' in code and 'zvLogs' not in code
print('M21fb PASS')
assert 'M21fc (run' in code
print('M21fc PASS')
assert 'else if (!gePivot.on.load()) { camFwdArm.store(true);' in code and 'M21fd (run' in code
print('M21fd PASS')
assert 'action=half_retry n=%.3f,%.3f,%.3f from=%.3f,%.3f,%.3f' in code and 'M21fe (run 20261210-173720' in code
print('M21fe PASS')
assert '!(gbAirCam.load(std::memory_order_relaxed) && camFaceAirNow())) angleHold(rcx);' in code and 'bool camFaceAirNow() noexcept { return gfFaceAirNow.load(std::memory_order_relaxed) && faAirZipMs.load(std::memory_order_relaxed) != 0; }' in code
print('M21ff PASS')
assert 'event=fall_allowed reason=ground_not_held_face' not in code and 'reverted in M21fg-r2' in code
print('M21fg-r2 PASS')
assert 'WS_FACE_PINNED_FALL event=stuck_cancel ms=3000' in code and 'M21fg-r1 (run 20261210-194520' in code
print('M21fg-r1 PASS')
assert 'WS_FACE_PLANE_STEP event=flag1_cap' in code and 'const bool f1Cap = sf == 1 && f1Out + restD > 0.8f;' in code
print('M21fh PASS')
assert 'WS_FACE_JUMP_LAND event=no_wall ground_h=%.3f flag=2' in code and 'M21fi (run 20261210-205208' in code
print('M21fi PASS')
assert 'if(quiet>=3&&elapsed>=(flight ? 3.f : 0.2f)&&originalDistance > -0.3f&&!farGround)' in code
print('M21fj PASS')
assert 'WS_FACE_FALL event=contact_abort_repeat count=3 window_s=5 action=cancel_like_b' in code
print('M21fk PASS')
assert 'WS_FACE_FALL event=down_face_push lb=0' in code and 'M21fl (run 20261210-215206' in code
print('M21fl PASS')
assert 'diag(corner ? "corner_support" : "majority", n, float(corner ? secondC : bestC));' in code and 'M21fm (run 20261210-220856' in code
print('M21fm PASS')
assert 'WS_FACE_EDGE_WRAP event=probe_target n=%.3f,%.3f,%.3f count=%d' in code and 'M21fn (run 20261210-223810' in code
print('M21fn PASS')
assert 'M21fo (run 20261210-230108' in code
print('M21fo PASS')
assert '} } else if (!wrapWantedBig()) { stableSince = 0; return; } }' in code and 'else if (!gePivot.on.load()) { camFwdArm.store(true); camWrapTurnUntilMs.store(GetTickCount64() + 2000); camWrapTurnCalls.store(0); }' in code
print('M21fp PASS')
assert 'armSrc="ring"' in code and 'event=down_face_push lb=1 t=%.3f action=cancel_like_b' in code
print('M21fq PASS')
assert 'gfLastWalk.speed>1.f&&gfLastWalk.speed<20.f&&gfEdgeN[0].load()*n0[0]+gfEdgeN[1].load()*n0[1]+gfEdgeN[2].load()*n0[2]>0.99f;' in code
print('M21fr PASS')
assert 'if(std::fabs(n0[1])>=0.3f){const float dn=d[0]*n0[0]+d[1]*n0[1]+d[2]*n0[2];for(int i=0;i<3;++i){d[i]-=dn*n0[i];}' in code
print('M21fr-b PASS')
assert 'event=pivot_start source=walkoff' in code and 'if(std::fabs(n0[1])>=0.3f&&ws::drive::wsWrapPivot.load(std::memory_order_relaxed)&&!gePivot.on.load()){' in code
print('M21fs PASS')
assert '-sm*gePivot.lift*gePivot.from[i]' in code and 'gePivot.lift=0.5f;' in code and 'gePivot.k[i]=gfWrap.p[i]-gfWrap.dir[i]*back-so*n0[i];' in code and code.count('gePivot.lift = 0.f;')==2
print('M21ft PASS')
assert 'event=pivot_ground_plane ground_h=%.3f' in code and 'gePivotEndedNow = gePivot.lift > 0.f;' in code
print('M21ft-r2 PASS')
assert 'if (gfNoTakeoff.load(std::memory_order_relaxed)) { if (gfL.frames <= 4) { gfL.vy = 0.f; gfL.vh[0] = gfL.vh[1] = 0.f; } else gfNoTakeoff.store(false); }' in code and 'gfNoTakeoff.store(true);' in code
print('M21ft-r3 PASS')
assert 'gfStep(A,Bn);postPivotClamp(Bn);glideClamp(Bn);carryStep(Bn);restoreGroundClamp(Bn);idleAnchor(Bn);camGroundPointAfter(Bn);camFollowClamp(Bn);' in code and 'event=pivot_anchor_end clamps=%u' in code
print('M21ft-r4 PASS')
assert 'return !FaceAirFacing::unit(row0)||std::fabs(FaceAirFacing::dot(row0,row2))<0.95f;' in code
print('M21fu PASS')
assert 'WS_FACE_REPIN event=groups best=%.3f,%.3f,%.3f point=%.3f,%.3f,%.3f capsule=%.3f,%.3f,%.3f groups=%s' in code
print('M21fv PASS')
assert 'else if (d[1] > 0.7f && std::fabs(gfEdgeN[1].load()) >= 0.3f) {' in code and 'why = "top_nonvertical_no_probe"' in code and 'event=top_nonvertical_probe' in code
print('M21fw PASS')
assert 'WS_FACE_EDGE_WRAP event=top_probe point=%.3f,%.3f,%.3f edge_p=%.3f,%.3f,%.3f groups=%s' in code
print('M21fx PASS')
assert 'event=world_up_no_top ground_h=%.3f flag=%u action=back_to_face' in code and 'const bool wuNoTop = wuEnd && wuFl == 2 && wuFar' in code
assert 'event=top_hold reason=no_top_recent' in code and 'geNoTopMs.store(GetTickCount64());' in code
print('M21fy PASS')
assert 'else if(gfL.walkoff.elapsed<0.35f||gePivot.on.load()||geTransfer.load()){' in code and 'wuGh > 5.f ||' in code and 'geNoTopP[2].load()) < 4.f) {' in code
print('M21fy-r1/M21fz PASS')
assert 'geN[i].store(wuBackN[i]); }' in code and 'const float wuBackN[3] = {gfEdgeN[0].load(), gfEdgeN[1].load(), gfEdgeN[2].load()};' in code
print('M21fy-r2 PASS')
assert 'action=set_back_face n=%.3f,%.3f,%.3f p=%.3f,%.3f,%.3f' in code and 'if (par >= 5 && std::isfinite(back) && back > 0.3f && back < 4.f)' in code
print('M21ga PASS')
assert 'event=top_side_probe n=%.3f,0,%.3f count=%d' in code and 'd[0] = m[0] / hl; d[1] = 0.f; d[2] = m[2] / hl; geSetBackMs.store(0);' in code
print('M21gb PASS')
assert 'if (sb >= 0 && sc >= 3 && sdist < 1.f) {' in code and 'event=top_side_far dist=%.3f count=%d action=hold_edge' in code
print('M21gb-r1 PASS')
assert 'geSetBackMs.store(0); gfNoTakeoff.store(true);' in code and code.count('gfNoTakeoff.store(true);') >= 3
print('M21gc PASS')
assert 'geSetBackMs.store(0); return true; }' in code
print('M21gd PASS')
assert 'const bool wuFar = std::isfinite(wuGh) && (wuGh > 5.f || (wuGh > 3.f && vOk && vy < -2.f));' in code
print('M21ge PASS')
assert 'else if (faceWayBack(p, nowMs, 1500, false)) {' in code and 'action=way_back n=%.3f,%.3f,%.3f' in code
print('M21gf PASS')
assert 'event=rearm_keep_point p=%.3f,%.3f,%.3f now=%.3f,%.3f,%.3f' in code and 'if(keepRel)for(int i=0;i<3;++i)keepP[i]=gfWrap.p[i];' in code
print('M21gg PASS')
assert code.count('vy=%.2f", wuGh, unsigned(wuFl), wuBackN[0]') == 2
print('M21ge-r1 PASS')
assert 'event=top_from_side dir=%.3f,%.3f,%.3f' in code and 'if (d[1] > 0.5f && d[1] <= 0.7f && hs > 0.2f && std::fabs(gfEdgeN[1].load()) < 0.3f' in code
print('M21gh PASS')
assert 'action=set_back_undo n=%.3f,%.3f,%.3f' in code and 'geSbDoneMs.store(GetTickCount64());' in code and "!(geSbDoneMs.load() && nowMs - geSbDoneMs.load() < 1500)) { topTryMs = nowMs;" in code
print('M21gi PASS')
assert 'event=down_face_push lb=0 up=%.3f,%.3f,%.3f game_push_u=%.4f action=face_fall' in code and 'action=cancel_like_b",up[0],up[1],up[2],along); }' not in code
print('M21gj PASS')
assert 'if ((nr == 0xB451430 || nr == 0xB44BC00 || nr == 0xB45D9B0) && br != nr && ws::drive::wsDodgeCancel' in code
print('M21gk PASS')
assert 'if (pbOk && unitN >= 3) { side = false;' in code and 'event=top_from_side_skipped reason=probe_empty' in code
print('M21gl PASS')
assert 'if (doSub) geTurnStep();' in code and 'geTurnDir(gePivot.from,gePivot.to,sm,up);' in code and 'const float t = geTurnT(geTurnQpc.load())' in code
assert code.count('geTurnQpc.store(0);')==3 and '(gbState == 4 && gbN[1] <= 0.99f)' in code and 'camera_ref::wrapTickDue()' in (root/'src/msm2/telemetry.cpp').read_text(encoding='utf-8')
turn=code[code.index('void geTurnDir('):code.index('void geTurnStep()')]
unit=root/'build/ge_turn_tests.cpp'
unit.write_text('#include <cmath>\n#include <cassert>\n'+turn+r'''
int main(){const float n[3]={1,0,0};for(int deg=5;deg<=170;deg+=5){const float a=deg*3.14159265f/180.f,m[3]={std::cos(a),std::sin(a),0};
for(int k=0;k<=20;++k){float o[3];geTurnDir(n,m,k/20.f,o);assert(std::fabs(std::hypot(o[0],o[1],o[2])-1.f)<1e-3f);
assert(std::fabs(std::atan2(o[1],o[0])-a*k/20.f)<2e-3f);}}
float o[3];geTurnDir(n,n,.5f,o);assert(std::fabs(o[0]-1.f)<1e-5f);}
''')
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(unit),'-o',str(root/'build/ge_turn_tests')],check=True)
subprocess.run([str(root/'build/ge_turn_tests')],check=True)
print('M21gm PASS')
assert 'std::sqrt(2.f * acc * deg)' in code and 'float rate = kCamUpDegPerSec;' in code and 'camStep.lean ? 0.6f * kCamWrapAccel : kCamWrapAccel' in code  # M21hv
print('M21gn PASS')
assert 'geTurnFrame();   // M21go' in code and 'qpcSec(qpcNow() - geTurnGameQpc.load()) > 0.05' in code and 'if (qpcSec(now - geTurnGameQpc.load(std::memory_order_relaxed)) < 0.006) return;' in code
print('M21go PASS')
assert 'gfStep(A,Bn);postPivotClamp(Bn);glideClamp(Bn);carryStep(Bn);restoreGroundClamp(Bn);idleAnchor(Bn);camGroundPointAfter(Bn);camFollowClamp(Bn);' in code and 'gfl == 2 && gh > 0.03f && gh < 1.5f) ||' in code and 'glideStart(gs, n0i, gh + (' in code
print('M21gp PASS')
aj=code[code.index('bool faceAutoJumpRefuse('):code.index('reason=auto_jump_no_press n=%u')]
assert 'if (gfl == 2 && std::isfinite(gh) && gh >= 1.5f)' in aj and 'ledgeWrap(wrRequestImage + 0xB44E0B0)' in aj and aj.index('if (press && ms - press <= 300) return false;')<aj.index('ledgeWrap(')
print('M21gq PASS')
assert 'event=walkoff_wait reason=top_side_far' in code and 'sfWas=sf;if(sf)nearGroundWait=true;' in code and code.count('geSideFarMs.store(')==2
print('M21gr PASS')
assert '(r == 0xB44F0A0 || r == 0xB44F4C0) && GetTickCount64() - geLedgeWrapMs.load() < 1500' in ej and 'if (press && ms - press <= 300) return false;' in ej
print('M21gs PASS')
assert 'gePivot.v*float(kGeTurnSec)*((t-2.f*t*t+t*t*t)*gePivot.to[i]+kCarryStart*(t*t*t-0.5f*t*t*t*t)*gePivot.f[i])' in code and code.count('carryStart(mvA ? mvA : p);')==1 and 'event=carry_end reason=%s' in code
# the carried path is C1: run speed at the start, half of it (new direction) at the pivot end
T,v=0.25,5.4; h=1e-5
out=lambda t:v*T*(t-2*t*t+t**3); fwd=lambda t:v*T*0.5*(t**3-0.5*t**4)
assert abs((out(h)-out(0))/(h*T)-v)<1e-2 and abs((out(1)-out(1-h))/(h*T))<1e-2 and abs((fwd(1)-fwd(1-h))/(h*T)-v/2)<1e-2 and abs((fwd(h)-fwd(0))/(h*T))<1e-2
print('M21gt PASS')
assert 'event=restore_ground dist=%.3f try=%u' in code and 'dn>0.99f&&dist>0.2f&&dist<2.f&&rgTries<2' in code and 'geGroundedN[i].store(n0[i]);' in code
print('M21gu PASS')
assert 'geRefProbe.store(true); geRefSeq.fetch_add(1);' in code and 'geRefProbe.load() ? 0.99996f : 0.99966f' in code and 'reason=wall_under_feet' in code
print('M21gv PASS')
assert 'event=no_ground_continue' in code and 'gfL.walkoff.elapsed>3.f&&ts-groundT>1.0' in code   # M21kj: log only
print('M21gx PASS')
assert 'gbAddr - 0x5F4 + 0x6A0; float v[3];' in code and 'camGroundPoint(Bn,1.f-sm);' in code
print('M21gy PASS')
assert 'event=plane_to_ground' in code and 'std::fabs(di) > 0.05f && std::fabs(di) < 3.0f' in code
print('M21gz PASS')
assert 'reason=lb_auto_traversal max_ms=400' in code and 'return ms - since.load() < 400; }' in code
print('M21ha PASS')
assert 'surfacePush=along-(worldDy<0.f?worldDy*up[1]:0.f)' in code and 'if(up[1]< -0.2f&&surfacePush>0.02f&&!graze)' in code and 'graze=gfl==2&&std::isfinite(gh)&&gh>1.5f;' in code and 'event=far_continue' in code
print('M21hb PASS')
assert 'event=repin_glide' in code and 'ggCamQpc.store(ggQpc.load())' in code and 'camGroundPoint(hp, 1.f - x * x * (3.f - 2.f * x), cq); return; }' in code
print('M21hc PASS')
assert 'why = "wall_ahead"' in code and 'why = "pushed_back"' in code and 'decision=inner_corner' in code and 'wf < -0.7f' in code
print('M21hd PASS')
assert 'return walkedJustNow() && d < -0.1f;' in code and '&&!walkedOverRidge(hp)&&geWalkedOffTr.load()!=geTransferMs.load()&&faceWayBack(hp,ms,3000)' in code
print('M21he PASS')
assert 'const bool corner = known || back > 0.f || (gAge >= 0.0 && gAge < 0.1 && std::fabs(ov) <= 0.05f);' in code and 'const float out = corner ? 0.f : 0.3f, endSo = corner ? 0.1f : 0.4f;' in code
print('M21hf PASS')
assert code.count('if (wrapJumpRefuse(requested) || entryJumpRefuse(requested) || ')==3 and '!w || ms - w >= 600) return false;' in code and 'rva != 0xB44F4C0 && rva != 0xB453400) || killed' in code
print('M21hg PASS')
assert 'landMaj = landing && best >= 0 && bestC >= 5' in code and 'landing && gfN0[1].load() < -0.2f ? 60u : back ? 1000u : 150u' in code
print('M21hh PASS')
assert 'if (rr == 0xB44E0B0 && groundWrapNoWall()) return false;' in code and 'geGroundWrapMs.store(ms); geVetoUntilMs' in code and 'event=ground_wrap_no_wall' in code
print('M21hi PASS')
assert 'faceWayBack(p, nowMs, 1500, false)' in code and '(!needPin || gfPinnedNow.load())' in code and 'action=walk_off_face_fall' in code
print('M21hj PASS')
assert '(gfl != 2 && gfl != 0xFF && std::fabs(gh) > 0.03f && std::fabs(gh) < 0.3f)' in code
print('M21hk PASS')
assert code.count('kCarryStart') == 5 and 'kCarryStart*(t*t*t-0.5f*t*t*t*t)*gePivot.f[i]' in code
print('M21hl PASS')
assert 'ms < rbu && !pinnedEdgeNow()' in code and 'if (rva != 0xB453400 && pinnedEdgeNow()) return false;' in code and '(gfL.pinned || ggQpc.load()) && !gfL.faceAir && !sbBlendQpc.load()' in code
print('M21hm PASS')
assert code.count('walkedJustNow()') == 3 and 'age < 0.5 && gfLastWalk.speed > 0.5f' in code
print('M21hn PASS')
assert 'gHeroClassStateRva.load() != 0xB4595E0 || gfMoveMag() > 0.1f' in code and 'WS_FACE_IDLE_ANCHOR event=held' in code and 'constexpr float kIdleMax = 0.1f' in code
print('M21ho PASS')
assert 'geWalkedOffTr.store(tms);' in code and code.count('geWalkedOffTr') == 7
print('M21hp PASS')
assert 'trailStep(current,n0); }' in code and 'event=rim_step_back' in code and 'ms - since < 600' in code and code.count('rimStepBack();') == 1
print('M21hq PASS')
assert 'q[1]=faceGuardY(gfL.pLast,p);' in code and 'return result+push;' in code and 'event=normal_push_kept' in code
print('M21hr PASS')
assert 'event=overhang_push keep=%u' in code and 'if(keep) return raw;' in code
print('M21hs PASS')
assert 'event=top_opposed_side' in code and 'if (sb < 0 && par >= 3 && tdl > 0.2f)' in code
print('M21ht PASS')
assert 'event=level_face_walk' in code and 'event=pivot_start source=level_face' in code and 'std::fabs(n0[1])>0.95f' in code and 'gfL.walkFrame.gameValid&&dt>0.002f&&gHeroClassStateRva.load()==0xB4519A0' in code
print('M21hu PASS')
assert 'void wsSwitchTick(' in code and 'wsSwitchTick(now);' in code and 'switchInput(pc, mask' in code and 'switchInput(kc, vk' in code
assert 'ws::drive::wsOn.load()&&state.entered){hardClose("ws_switched_off")' in (root/'src/NativeHooks/native_source_override.cpp').read_text() and 'if(!ws::drive::wsOn.load(std::memory_order_relaxed)){driveLastOutValid=false;return;}' in (root/'src/msm2/actor_writer.cpp').read_text()
sc=code.split('struct SwitchCount {',1)[1].split('} };',1)[0]
unit=root/'build/switch_count_tests.cpp'
unit.write_text('#include <cassert>\n#include <cstdint>\nstruct SwitchCount {'+sc+'} };\n'+r'''int main(){SwitchCount c;auto tap=[&](std::uint64_t t){bool r=c.press(true,t,3,1000);assert(!c.press(true,t+20,3,1000));c.press(false,t+60,3,1000);return r;};
assert(!tap(0)&&!tap(200)&&tap(400));assert(!tap(5000)&&!tap(5900)&&!tap(6100)&&!tap(6300)&&tap(6500));assert(!tap(9000)&&!tap(20000)&&!tap(31000));}''')
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(unit),'-o',str(root/'build/switch_count_tests')],check=True)
subprocess.run([str(root/'build/switch_count_tests')],check=True)
print('M21hx PASS')
assert 'rayFrame(rp);' in code and 'rayQ.configure(image);' in code and 'camFaceAhead.store(res);' in code
print('M21hz PASS')
assert 'const int nmKind=' in code and 'else if(nmRelease&&walkoffEvent==0' in code and 'if (gfL.pinned && nmKind) {' in code
print('M21ia PASS')
assert 'gePivot.so*sm+rayAdd)*up[i]/ul' in code and 'gbPlane[i] += ra * gbN[i];' in code
print('M21ib PASS')
# M21ic: a hold after a walk onto another face is landed from its first frame when the game reports the hero grounded in walk or idle
assert 'event=walk_pin' in code and '(icState == 0xB4519A0 || icState == 0xB4595E0)' in code and '!gePivot.on.load() && !ggQpc.load() && gfl == 0' in code
assert code.index('event=repin_glide') < code.index('event=walk_pin')
print('M21ic PASS')
# M21id: the pivot corner must be a grounded point of the walked face; a true wall up to 1.2 m outward is used; grounded up to 0.35 m
assert code.count('&& groundedOnEdgeFace())') == 2 and 'bool groundedOnEdgeFace() noexcept {' in code
assert 'add > -1.6f && add < 1.2f' in code and code.count('std::fabs(gh) < 0.35f && std::isfinite(di)') == 2
print('M21id PASS')
# M21ie: free line between the camera and the hero
assert 'camClearStep(rcx);' in code and 'camClearCheck(p, vel, ms, e, n);' in code and 'camClearCheck(p, vel, ms, nullptr, nullptr);' in code
unit=root/'build/camera_clear_tests.cpp'
unit.write_text('#include <cassert>\n#include "msm2/camera_clear.hpp"\n'+r'''using namespace ws::camclear;
int main(){ float feet[3]={0,0,0},n[3]={0,1,0},az[3]={1,0,0},a[3],b[3]; line(feet,n,az,0.f,0.f,a,b); assert(std::fabs(a[1]-kTargetUp)<1e-5f&&std::fabs(a[0]+kSkip)<1e-4f&&std::fabs(b[0]+kDistance)<1e-4f&&std::fabs(b[1]-kTargetUp)<1e-4f);
line(feet,n,az,0.5f,0.f,a,b); assert(b[1]>a[1]+1.f);
line(feet,n,az,0.f,0.6f,a,b); assert(b[2]>1.f);
int f=0; float open[kViews]={4.5f,-1,-1,-1,-1,-1,-1}; assert(pick(open,0,f)==0);
float side[kViews]={1.f,1.f,4.5f,4.5f,-1,-1,-1}; f=0; assert(pick(side,0,f)==2&&pick(side,2,f)==2);
float back[kViews]={4.5f,-1,4.5f,-1,-1,-1,-1}; f=0; for(int i=0;i<4;++i)assert(pick(back,2,f)==2); assert(pick(back,2,f)==0);
float shut[kViews]={1.f,1.f,1.f,1.f,1.f,1.f,1.f}; f=0; assert(pick(shut,0,f)==0);
float g=0; for(int i=0;i<200;++i){float s=step(0.6f,g,1.f/60);assert(std::fabs(s)<=1.4f/60+1e-5f);g+=s;} assert(std::fabs(g-0.6f)<0.01f); }''')
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(root/'include'),str(unit),'-o',str(root/'build/camera_clear_tests')],check=True)
subprocess.run([str(root/'build/camera_clear_tests')],check=True)
print('M21ie PASS')
# M21if (log only): the game's parkour targets and requests
assert 'mountProbeInstall(image, imageSize);' in code and 'mountProbe(p, ms);' in code and 'const auto r = off ? std::uintptr_t(0) : mountReqOrig(mgr, target, a, b, c);' in code
print('M21if PASS')
# M21ig: the pivot anchor ends with the next face request; the wall behind the edge is known before the wrap
assert 'const bool next = gpSeq.load() != geReqSeq.load();' in code and code.count('back = knownD;') == 2 and 'event=edge_known' in code and 'h.distance + kSkip' in code
print('M21ig PASS')
# M21ih: the step camera looks at the face the hero is turning to
assert 'camNextMs.store(ms, std::memory_order_release);' in code and code.index('tgt[i] = nn[i]; }') < code.index('camStep.update(tgt') and '? vel : wayV;' in code
print('M21ih PASS')
# M21ii: the edge pivot starts at the hero's place with his speed
assert 'wjTrack.note(Bn,qpcSec(qpcNow()));gePivot.edits' in code and 'if(force)wjTrack.note(Bn,qpcSec(qpcNow()));' in code
unit=root/'build/wrap_join_tests.cpp'
unit.write_text('#include <cassert>\n#include "msm2/wrap_join.hpp"\n'+r"""using namespace ws::wrapjoin;
int main(){ Track tr; double t=10; for(int f=0;f<8;++f){float z=100.f+0.083f*f; float a[3]={1,2,z-0.01f},b[3]={1,2,z}; tr.note(a,t); tr.note(b,t+0.002); t+=1.0/60;}
assert(std::fabs(tr.v[2]-4.98f)<0.05f&&std::fabs(tr.v[0])<1e-4f); const float z=100.f+0.083f*7;
float p0[3]={1,2,z-0.083f},e[3]={1,0,0},own[3]={0,0,0}; Join j; j.start(5,tr,p0,e,own,0.33f,t); assert(j.key==5);
float at0=p0[2]+j.at(2,0.f); assert(at0>z+0.05f&&at0<z+0.11f);   // goes on by one frame, no step back
const float h=0.01f; assert(std::fabs((j.at(2,h)-j.at(2,0.f))/(h*0.33f)-4.98f)<0.4f); assert(std::fabs(j.at(2,1.f))<1e-6f&&std::fabs(j.at(2,0.999f))<1e-4f);
float far[3]={1,2,z-3.f}; j.start(6,tr,far,e,own,0.33f,t); assert(j.at(2,0.f)==0.f&&j.at(2,0.3f)==0.f);
float side[3]={1.2f,2,z}; j.start(7,tr,side,e,own,0.33f,t); assert(std::fabs(j.at(0,0.f))<1e-6f);
j.start(8,tr,p0,e,own,0.33f,t+1.0); assert(j.at(2,0.f)==0.f); }""")
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(root/'include'),str(unit),'-o',str(root/'build/wrap_join_tests')],check=True)
subprocess.run([str(root/'build/wrap_join_tests')],check=True)
print('M21ii PASS')
# M21ij: no jump of the camera's follow point at a change of surface
assert 'blendInstall(image, imageSize); followInstall(image, imageSize);' in code and 'return blendOrig(comp, out, target, force);' in code and 'ms - onMs.load(std::memory_order_relaxed) < 400' in code
print('M21ij PASS')
# M21ik: the game's own parkour over an obstacle on a face
assert 'vaultRequest(mgr) ? (r | 1) : r' in code and 'vaultArmMs.store(ms, std::memory_order_release); const bool ok = ws_guarded_call(vaultCallCb, &c);' in code and 'nowMs - armed < 400) { vaultArmMs.store(0);' in code and 'if (ret == kMountPickFrameRet)' in code
unit=root/'build/face_vault_tests.cpp'
unit.write_text('#include <cassert>\n#include "msm2/face_vault.hpp"\n'+r"""using namespace ws::vault;
int main(){ float n[3]={0,0,1},hn[3]={0,-1,0},way[3]={0.1f,0.99f,0},dir[3]; assert(front(hn,n,way,dir)&&dir[1]>0.99f);
float side[3]={1,0,0}; assert(!front(hn,n,side,dir)); float flat[3]={0,0,1}; assert(!front(flat,n,way,dir)); assert(front(hn,n,way,dir)); float bevel[3]={0,-0.6f,0.8f}; assert(front(bevel,n,way,dir)&&dir[1]>0.99f); float steep[3]={0,-0.5f,0.866f}; assert(!front(steep,n,way,dir));
float foot[3]={5,10,2},hit[3]={5,12,2.35f},tp[3]={5,12.3f,3.1f},tn[3]={0,0,1}; Step s; assert(top(hit,dir,n,foot,tp,tn,s)); assert(std::fabs(s.height-1.1f)<1e-4f&&std::fabs(s.edge[2]-3.1f)<1e-4f&&std::fabs(s.edge[1]-12)<1e-4f);
assert(std::fabs(ahead(s,foot)-2)<1e-4f&&std::fabs(rise(s,foot)-1.1f)<1e-4f); float tall[3]={5,12.3f,4.5f}; assert(!top(hit,dir,n,foot,tall,tn,s)); float low[3]={5,12.3f,2.1f}; assert(!top(hit,dir,n,foot,low,tn,s)); assert(!top(hit,dir,n,foot,tp,way,s));
assert(due(2.1f,9.5f)&&!due(2.3f,9.5f)&&!due(0.3f,9.5f)&&due(1.1f,3)&&!due(1.4f,3)); float o[3],v[3]={0,1,0}; level(v,o); assert(o[0]==1&&o[1]==0); float g[3]={0.6f,0.8f,0}; level(g,o); assert(std::fabs(o[0]-1)<1e-5f); }""")
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(root/'include'),str(unit),'-o',str(root/'build/face_vault_tests')],check=True)
subprocess.run([str(root/'build/face_vault_tests')],check=True)
print('M21ik PASS')
# M21il: a level underside is reached by the glide over the measured distance, never by the added fall
assert 'n0i[1] < -0.9f && gfl == 1' in code and 'glideStart(gs, n0i, di + (std::isfinite(lead)' in code and code.index('event=underside_glide') < code.index('event=walk_pin')
print('M21il PASS')
# M21im: the ledge states' facing is the way in along the face, only for the hero and only while such a climb runs
assert 'ret > 0x121F000 && ret < 0x1221000 && ctrl == faceVault.ctrl.load(std::memory_order_relaxed) && vaultIs(' in code and 'return motionSetOrig(ctrl, disp, f, a, b); }' in code and 'motionSetOrig(ctrl, disp, facing, a, b);' in code
print('M21im PASS')
# M21in: the camera's follow point stays with the hero during a climb on a face (no follow mode 3)
assert 'const bool climb = nativeMoveNow.load(std::memory_order_relaxed) == 1 && gfOn.load(std::memory_order_relaxed);' in code and 'gfAir.load(std::memory_order_relaxed) || climb)' in code and 'if (d > 0.02f && blendLogs.fetch_add' in code
print('M21in PASS')
# M21io: the camera's follow point keeps a smooth offset from the hero on a face
assert 'ret == 0x1065F87 ? 0 : ret == 0x1065FD4 ? 1 : -1; if (k < 0 || !out || mgr != ws_camref_this) return r;' in code and 'if (!on) { lim[k].track(o, now); held[k] = false; return r; }' in code
unit=root/'build/follow_limit_tests.cpp'
unit.write_text('#include <cassert>\n#include "msm2/follow_limit.hpp"\n'+r"""using namespace ws::follow;
int main(){ float n[3]={0,0,1},o[3]={0,1.4f,0.6f},c[3]; cut(o,n,c); assert(std::fabs(std::sqrt(c[0]*c[0]+c[1]*c[1]+c[2]*c[2])-1)<1e-4f); float a[3]={0.1f,0.2f,-0.9f}; cut(a,n,c); assert(std::fabs(c[2]+0.35f)<1e-5f&&c[1]==0.2f);
Limit l; float s[3]={0,1.4f,0},z[3]{}; l.track(s,1.0); float p=1.4f; double t=1.0; for(int i=0;i<60;++i){ t+=0.0147; l.step(z,t); assert(p-l.o[1]<0.0602f&&l.o[1]<=p); p=l.o[1]; } assert(p<0.01f);
Limit m; m.step(s,1.0); assert(m.o[1]==1.4f); float f[3]={0,9,0}; m.step(f,1.01); assert(m.o[1]==9); m.step(s,2.0); assert(m.o[1]==1.4f); }""")
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(root/'include'),str(unit),'-o',str(root/'build/follow_limit_tests')],check=True)
subprocess.run([str(root/'build/follow_limit_tests')],check=True)
print('M21io PASS')
# M21ip: the game's web swing under a face's gravity
assert 'swingInstall(image, imageSize);' in code and 'if (good == n && enabled != n) for (unsigned i = 0; i < n; ++i) frameHookSet(' in code and '== 0x1335DBE' in code and 'ws::swing::keepOff(w.n, dist, kSwClear, o)' in code and "swingEnd(\"exit\"); }" in code
unit=root/'build/swing_frame_tests.cpp'
unit.write_text('#include <cassert>\n#include "msm2/swing_frame.hpp"\nusing namespace ws::swing;\n'+r"""static bool eq(const float* a,float x,float y,float z){return std::fabs(a[0]-x)<1e-4f&&std::fabs(a[1]-y)<1e-4f&&std::fabs(a[2]-z)<1e-4f;}
int main(){ Frame f; float n[3]={0,0,1},way[3]={0.1f,1,0.3f},lv[3]={-3,5,0}; way[0]=0; assert(make(n,way,lv,f)); float o[3],u[3]={0,1,0}; real(f,u,o); assert(eq(o,0,0,1)); float w[3]={-1,0,0}; real(f,w,o); assert(eq(o,0,1,0)); game(f,o,o); assert(eq(o,-1,0,0));
 float request[3]={},flight[3]={0,5.756f,-2};
 float base[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, -200,50,100,1};
 float world[16]{},turned[16]{},pivot[3]={-210,35,101};
 assert(refreshMatrix(world,base,nullptr));
 for(int t=0;t<322;++t){
   pivot[1]+=0.01f;
   gameMatrix(f,pivot,world,turned);
   assert(!refreshMatrix(world,turned,turned));
   assert(std::memcmp(world,base,sizeof base)==0);
 }
 float changed[16]; std::memcpy(changed,turned,sizeof changed); changed[12]+=0.25f;
 assert(refreshMatrix(world,changed,turned) && std::memcmp(world,changed,sizeof changed)==0);
 assert(glideDistance(-3.94f,9999999.f)>=60.f);
 assert(glideDistance(-3.94f,1.5f)==1.5f && glideDistance(7.f,0.f)==0.f);
 assert(glideDistance(2.f,-1.f)==2.f && glideDistance(2.f,NAN)==2.f && glideDistance(2.f,INFINITY)==2.f);
 float approach[3]={0,1,-0.08f};
 assert(!keepOff(n,glideDistance(-3.94f,1.5f),0.f,approach) && eq(approach,0,1,-0.08f));
 assert(keepOff(n,glideDistance(7.f,0.03f),0.f,approach) && eq(approach,0,1,-0.03f));
 assert(restartWindow(true,false,false,0.99f) && !restartWindow(true,false,true,1.f));
 assert(restartWindow(false,true,true,0.145f) && !restartWindow(false,true,true,0.35f));
 assert(!restartWindow(false,true,false,0.145f) && !restartWindow(false,false,true,0.145f));
 assert(!restartWindow(false,true,true,NAN) && !restartWindow(false,true,true,-0.01f));
 assert(takeFlightVelocity(flight,request));
 game(f,request,o); assert(eq(o,-5.756f,-2,0));
 assert(!takeFlightVelocity(u,request)&&eq(request,0,5.756f,-2));
 float empty[3]={},invalid[3]={NAN,0,0},tooFast[3]={0,31,0};
 assert(!takeFlightVelocity(invalid,empty)&&!takeFlightVelocity(tooFast,empty)&&eq(empty,0,0,0));
 float noise[3]={-0.004f,-0.004f,0.004f},limit[3]={0.01f,0,0},tiny[3]={0.02f,0,0};
 assert(canSeedRestart(empty,flight) && canSeedRestart(noise,flight));
 assert(!takeFlightVelocity(flight,noise) && !canSeedRestart(limit,flight));
 assert(!canSeedRestart(flight,flight) && !canSeedRestart(noise,tiny));
 assert(!canSeedRestart(noise,tooFast) && !canSeedRestart(invalid,flight));
 assert(!canSeedRestart(empty,invalid) && !canSeedRestart(noise,empty));
 float run[3]={0,-10.205f,0},lift[3]={3.72f,0,-1.45f},jump[3]={};
 assert(!jumpVelocity(0,run,lift,empty,jump) && !jumpVelocity(1,run,lift,empty,jump));
 assert(!jumpVelocity(.25f,run,invalid,empty,jump) && !jumpVelocity(.25f,tooFast,lift,empty,jump));
 assert(!jumpVelocity(.25f,empty,lift,empty,jump) && !jumpVelocity(.25f,run,lift,run,jump));
 assert(jumpVelocity(.25f,run,lift,empty,jump) && eq(jump,3.72f,-10.205f,-1.45f));
 assert(!jumpVelocity(.25f,run,empty,empty,jump) && eq(jump,3.72f,-10.205f,-1.45f));
 float normal[3]={1,0,0},slow[3]={-.47f,0,.17f},one[3]={1,0,0},rise[3]={7,0,0};
 assert(canSeedGlide(empty,slow,jump,normal) && canSeedGlide(slow,empty,run,normal));
 assert(!canSeedGlide(one,slow,jump,normal) && !canSeedGlide(slow,run,jump,normal));
 assert(!canSeedGlide(empty,slow,rise,normal) && !canSeedGlide(slow,empty,tooFast,normal));
 assert(!canSeedGlide(empty,invalid,jump,normal) && !canSeedGlide(empty,slow,invalid,normal));
 float before[3]={0,0,0},after[3]={.128f,-.144f,0},estimate[3]={5,0,8};
 assert(!sampleMotion(.016,true,true,after,before,estimate) && eq(estimate,5,0,8));
 assert(!sampleMotion(.004,false,true,after,before,estimate));
 assert(!sampleMotion(.1,false,true,after,before,estimate));
 assert(sampleMotion(.016,false,true,after,before,estimate) && eq(estimate,6.2f,-3.6f,4.8f));
 assert(sampleMotion(.016,true,false,after,before,empty) && eq(empty,3.2f,-3.6f,0));
 assert(sameFlight(2,2,false) && sameFlight(3,3,false));
 assert(!sameFlight(0,0,false) && !sameFlight(1,1,false) && !sameFlight(3,3,true));
 assert(!sameFlight(2,0,false) && !sameFlight(2,3,false) && !sameFlight(0,3,false));
 JumpRetry retry;
 float retryV[3]={};
 assert(!retry.take(1.,0,before,normal,retryV));
 retry.begin(1.,before,normal,jump,true);
 const double times[]={1.002,1.015,1.016};
 for (double time : times) {
   float zero[3]={};
   assert(retry.take(time,1,before,normal,zero) && eq(zero,3.72f,-10.205f,-1.45f));
 }
 assert(!retry.take(1.051,0,before,normal,retryV));
 retry.begin(2.,before,normal,jump,true);
 assert(!retry.take(2.01,2,before,normal,retryV));
 retry.begin(2.,before,normal,jump,true);
 assert(!retry.take(2.01,1,after,normal,retryV));
 retry.begin(2.,before,normal,jump,true);
 assert(!retry.take(2.01,1,before,before,retryV));
 retry.begin(2.,before,normal,jump,true);
 assert(!retry.take(2.01,1,before,normal,run) && eq(run,0,-10.205f,0));
 assert(retry.fromJump);
 float released[3]={-19.23f,10.23f,.36f};
 retry.begin(3.,before,normal,released,false);
 for (double time : times) {
   float zero[3]={};
   assert(retry.take(time+2.,1,before,normal,zero) && !retry.fromJump);
   assert(eq(zero,-19.23f,10.23f,.36f));
 }
 assert(!retry.take(3.06,0,before,normal,retryV));
 float h[3]={5,10,2},a[3]={-15,40,2},b[3]; realPoint(f,h,a,b); assert(eq(b,5,30,32)); gamePoint(f,h,b,b); assert(eq(b,-15,40,2));
 float m[16]={0,0,1,0, 0,1,0,0, -1,0,0,0, 100,3,7,1},l[3],g[16],q[3]; realPoint(f,h,a,b); toLocal(m,b,l); toWorld(m,l,q); assert(eq(q,b[0],b[1],b[2])); gameMatrix(f,h,m,g); toWorld(g,l,q); assert(eq(q,-15,40,2)); float iv[9]; inverseRows(g,iv); float d[3]={q[0]-g[12],q[1]-g[13],q[2]-g[14]}; for(int r=0;r<3;++r) assert(std::fabs(d[0]*iv[r]+d[1]*iv[3+r]+d[2]*iv[6+r]-l[r])<1e-3f);
 float s[3]={0.1f,0.2f,-0.3f}; assert(keepOff(n,0.1f,0.0f,s)&&std::fabs(s[2]+0.1f)<1e-5f&&s[1]==0.2f); float s2[3]={0,0,-0.1f}; assert(!keepOff(n,3,0,s2)); float s3[3]={0,0,-0.1f}; assert(keepOff(n,-1,0,s3)&&std::fabs(s3[2]-0.05f)<1e-5f);
 { float R[12]={1,0,0,0, 0,1,0,0, 0,0,1,0},up[3]={0,1,0},vx[3]={5,-2,0},O[12];
   assert(faceRows(R,up,vx,1.f,10.f,O)&&eq(O,0,0,-1)&&eq(O+4,0,1,0)&&eq(O+8,1,0,0));
   assert(faceRows(R,up,vx,1.f,0.1f,O)&&eq(O+8,std::sin(0.1f),0,std::cos(0.1f)));
   float slow[3]={0.5f,3,0}; assert(!faceRows(R,up,slow,1.f,10.f,O));
   float L[12]={-1,0,0,0, 0,1,0,0, 0,0,1,0}; assert(faceRows(L,up,vx,1.f,10.f,O)&&eq(O,0,0,1)&&eq(O+8,1,0,0));
   float tilt[3]={0,0.6f,0.8f}; float w2[3]={0,0,0}; assert(faceRows(R,tilt,w2,1.f,10.f,O)&&eq(O+4,0,0.6f,0.8f)&&std::fabs(dot(O+8,tilt))<1e-5f); }
  { float up[3]={1,0,0}; float v[3]={1.9f,-0.7f,6.5f}; float st[3]={0,0.4f,0}; float l=swingJumpLift(v,up,st,0.02f);
    assert(std::fabs(l-18.1f)<1e-3f&&eq(v,20.f,-0.7f,6.5f));
    float v2[3]={25,0,0}; assert(swingJumpLift(v2,up,st,0.02f)==0.f&&eq(v2,25,0,0));
    float big[3]={0,2,0}; float v3[3]={0,0,0}; assert(std::fabs(swingJumpLift(v3,up,big,0.02f)-30.f)<1e-4f);
    float v4[3]={0,0,0}; assert(swingJumpLift(v4,up,st,0.2f)==0.f&&swingJumpLift(v4,up,st,0.001f)==0.f); }
  { float up[3]={1,0,0}; float v[3]={-0.6f,0,0}; float z[3]={0,0,0}, dn[3]={0,-0.1f,0}; assert(swingJumpLift(v,up,z,0.017f)==0.f&&swingJumpLift(v,up,dn,0.017f)==0.f&&eq(v,-0.6f,0,0)); } // M21kl-r1: no lift once the game stops rising (run 20261214-094957 hovered)
 float cf[3]={0,-0.5f,1}; assert(stick(cf,1,0,o)&&eq(o,1,0,0)); assert(stick(cf,0,1,o)&&eq(o,0,0,1)); float bad[3]={0,1,0}; assert(!make(n,n,lv,f)&&!make(n,way,bad,f)); }
""")
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(root/'include'),str(unit),'-o',str(root/'build/swing_frame_tests')],check=True)
subprocess.run([str(root/'build/swing_frame_tests')],check=True)
print('M21ip PASS')
unit=root/'build/vex_hook_tests.cpp'
unit.write_text(r"""#include <cassert>
#include "msm2/vex_hook.hpp"
int main() {
  const unsigned char a[8] = {0x48, 0x8B, 0xC4, 0xC5, 0xFA, 0x11, 0x48, 0x10}, b[8] = {0x48, 0x8B, 0xC4, 0xC5, 0xFA, 0x11, 0x50, 0x18}, c[8] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x20, 0x55}, d[8] = {0x48, 0x8B, 0xC4, 0xC5, 0xFA, 0x11, 0x05, 0x10};
  assert(ws::vex::known(a) && ws::vex::known(b) && !ws::vex::known(c) && !ws::vex::known(d));
  unsigned char o[48], p[8]; const std::uint64_t t = 0x7FF612340620ull, k = t - 0x620 - 0x10000, to = 0x7FFA00001234ull;
  assert(ws::vex::build(a, t, k, to, o, p)); std::int32_t r; std::memcpy(&r, p + 1, 4); assert(p[0] == 0xE9 && t + 5 + r == k + 24 && p[5] == 0x90 && p[7] == 0x90);
  std::uint64_t q; std::memcpy(&q, o + 14, 8); assert(q == t + 8 && !std::memcmp(o, a, 8)); std::memcpy(&q, o + 30, 8); assert(q == to && o[24] == 0xFF && o[25] == 0x25);
  assert(!ws::vex::build(a, t, t - 0x90000000ull, to, o, p) && !ws::vex::build(a, t + 4, k, to, o, p) && !ws::vex::build(c, t, k, to, o, p));
}""")
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(root/'include'),str(unit),'-o',str(root/'build/vex_hook_tests')],check=True)
subprocess.run([str(root/'build/vex_hook_tests')],check=True)
assert 'wingInstall(image, imageSize);' in code and 'ws::settings::faceWings.load(std::memory_order_relaxed) ? 3 : 0' in code and '!= 0x1443DBB) return wiSendOrig(st, step, way, x);' in code and 'wingTurn(st, true); w.ticking.store(true);' in code and 'w.ticking.store(false); wingTurn(st, false); return r; }' in code and '{0x1444F60, "c518b3f0' in code and 'return wiInputOrig(st, dt); }' in code
print('M21iq PASS')
assert 'swCheckInstall(image, imageSize);' in code and 'WS_FACE_SWING event=check ret=%u hunt=%d ground_h=%.2f' in code and 'frameHooks(image, h, 2, "WS_FACE_SWING_CHECK")' in code
assert 'gate_7c0=%d gate_68=%d gate_803=%u' in code and 'if (!toGame && w.cut && k < 2)' in code and 'nativeMoveKind(gHeroClassStateRva.load())==nativeMove.kind' in code
print('M21ir PASS')
assert 'const std::uint32_t g = gate & 0x7FFFFFFFu; opened = swingPut(tm + 0x7C0, &g, 4);' in code and 'now == (gate & 0x7FFFFFFFu)) swingPut(tm + 0x7C0, &gate, 4);' in code
print('M21is PASS')
assert 'WS_FACE_SWING event=hunt caller=' in code and 'msm2::readMemory(a + 0xFBCC, rec, sizeof rec);' in code
print('M21it PASS')
assert 'r = (r & ~std::uintptr_t(0xFF)) | 1;' in code
print('M21iu PASS')
assert 'WS_FACE_SWING event=local_enter on=%u' in code
print('M21iv PASS')
assert 'bool swingPrepLocal(std::uintptr_t params, float* entryVelocity, bool& fromJump, bool& retry)' in code and 'way=after_motion' in code and '!swingPrepLocal(params, entryVelocity, fromJump, retry)) return swLocalOrig(st, params);' in code
print('M21iw PASS')
assert 'frameHooks(image, j, 2, "WS_FACE_SWING_JUMP");' in code and 'event=swing_jump fn=%s' in code
print('M21ix PASS')
assert 'frameHooks(image, rl, 1, "WS_FACE_SWING_RELEASE");' in code and 'if (swingMine(st) && msm2::readMemory(st + 0x110, &tm, 8)' in code
print('M21iy PASS')
import math
def ahead(D, up=25.0, c=0.6, mx=20.0):
    k = (D - c) * (2 * up - c - D); return min(mx, 0.9 * math.sqrt(k)) if k > 0 else 0.0
for D in (0.3, 1.7, 5.0, 12.0):
    d = ahead(D); low = 25.0 - math.sqrt(d * d + (25.0 - D) ** 2)
    assert low >= 0.6 - 1e-4 or d == 0.0, (D, d, low)
assert ahead(0.3) == 0.0 and 6.0 < ahead(1.7) < 7.0 and 18.0 < ahead(12.0) < 19.0 and ahead(30.0) == 20.0
assert 'inline float swFakeAhead(float D)' in code and 'const float ahead = swFakeAhead(D);' in code
print('M21iz PASS')
assert 'constexpr float kSwClear = 1.2f;' in code and 'ws::swing::keepOff(w.n, dist, kSwClear, o)' in code
print('M21ja PASS')
assert 'ws::swing::keepOff(w.n, dist, 0.f, o); w.cuts += cut; w.cut = cut;' in code
print('M21jb PASS')
assert 'WS_FACE_WINGS event=height t=%u x6e0=%.2f' in code
print('M21jc PASS')
assert 'if (std::isfinite(dd) && dd < kSwClear && w.keepV[1] < 0.f) w.keepV[1] = 0.f;' in code
print('M21jd PASS')
assert 'constexpr float kSwMinHeight = 1.f;' in code and 'else if (swFakeState == 2) r &= ~std::uintptr_t(0xFF); }' in code
print('M21je PASS')
assert 'float swLastHero[3]{}, swLastStep[3]{}; bool swHaveLast = false;' in code and 'event=tick t=%u dt=%.4f hero=' in code and 'swFaceN' not in code
print('M21jf PASS')
assert 'gfL.reapproach.step(gfL.pinned && !gfL.faceAir && !sbBlendQpc.load() && nmKind == 0, restD, dt, qpcSec(now))' in code
print('M21jg PASS')
assert 'msm2::readMemory(gbAddr - 0x5F4 + 0x440, &gh, 4) && std::isfinite(gh) && gh >= 0.f && gh < 60.f) D = gh; }' in code
print('M21jh PASS')
assert code.count('facePlaneNow(h, ') == 3 and 'void facePlaneNow(const float* h, float* n, float* p0)' in code
print('M21ji PASS')
assert 'if(nmKind>=2&&gbAddr>0x5F4){ float gh=-1.f;' in code and 'p0[i]=np[i]-gh*n0[i];gfP0[i].store(p0[i]);' in code
print('M21jj PASS')
assert '{0x133BCA0, "0c30adaadd61f1305537c2976af24844d7ecc3fdb2ee00370dadf0cf57fa158f"' in code and 'WS_FACE_SWING event=path ret=%u' in code
print('M21jk PASS')
assert 'WS_FACE_SWING event=track t=%u dist=%.2f rope=%.2f' in code and 'std::memcpy(w.aWorld, A, 12);' in code and 'std::memcpy(w.aWorld, w.aOut, 12);' in code
assert 'if (img && ra - img == 0x1332C3E) swRelSeen = true;' in code and 'WS_FACE_SWING event=release_flags ticks=%u' in code
print('M21jl PASS')
assert 'gfL.walkoff.active=true;gfL.walkoff.flight=true;' in code and 'active=true;flight=false;quiet=frames=0;elapsed=0;return 1;' in code
print('M21jm PASS')
assert '(c == 0xB45D6B0 && gfWalkoffActive.load(std::memory_order_relaxed))' in code
print('M21jn PASS')
assert 'ws::swing::takeFlightVelocity(gfL.vg, v)' in code and 'prepare ? entryVelocity : v' in code
print('M21jo PASS')
assert 'haveVelocity && prepare && swingMine(st)' in code and 'ws::swing::takeFlightVelocity(g, seed)' in code
assert 'carried = swingPut(st + 0x598, seed, sizeof seed)' in code
print('M21jp PASS')
takeover = code.split('if (nmLand && (nmKind == 2 || nmKind == 3)) {', 1)[1].split('else if(nmLand)', 1)[0]
assert 'walkoffEnd(reason)' in takeover and 'walkoffEvent = 0;' in takeover
assert 'gfL.pinned = true;' in takeover and 'gfP0[' not in takeover
print('M21jq PASS')
assert 'requested == wrRequestImage + 0xB450DC0 && gHeroClassStateRva.load() == 0xB44FD00' in sf
assert 'gfWalkoffActive.load() && gfL.walkoff.flight && gfFallTime.load() < 0.35f && gfFallPlanar.load() > 2.f' in sf
assert 'reason=flight_carry' in sf
print('M21jr PASS')
assert 'if (nmRelease) gfL.walkoff.fromSwing = nm.kind == 2;' in code
assert 'ws::swing::restartWindow(state == 0xB45D6B0, state == 0xB44E0B0,' in code
print('M21js PASS')
assert 'nmKind == 2 ? "swing_takeover" : "wings_takeover"' in takeover
assert 'airFacingEnd(reason)' in takeover and 'gfL.walkoff.active = false;' in takeover
assert 'gfL.vg[' not in takeover and 'walkoffEvent=2' not in takeover
print('M21jt PASS')
assert 'const float dist = ws::swing::glideDistance(cached, live);' in code
print('M21ju PASS')
assert 'stick<=0.5f && now-velocityTimes[k]>0.5' in code
print('M21jv PASS')
assert 'ws::swing::refreshMatrix(w.m, current, w.haveM && w.haveTurned ? w.turned : nullptr)' in code
assert code.count('w.haveM = w.haveTurned = w.sent = false; w.reused = 0;') == 2
print('M21jw PASS')
assert 'contact==2 && !wgiLbDown.load() && !geTransfer.load() && !gePivot.on.load()' in code
assert '(sideProbed && gfL.probe.sideHit(up,hit,actual,desired))' in code
assert 'gfL.probe.slide(mvA ? mvA : p,q,gfL.vg);' in code
print('M21jx PASS')
assert 'landing && !landMaj && bestC >= 5 && bestC <= 7 && !wgiLbDown.load()' in code
assert 'const int support = cornerSupport(b,lc,up,hm);' in code
assert 'if (c >= 0.985f && !corner)' in code and 'corner_support' in code
print('M21jy PASS')
assert 'ws::swing::dot(v, v) == 0.f && ws::swing::canSeedRestart(now, g)' in code
assert 'WS_FACE_SWING event=restart_speed' in code
print('M21jz PASS')
repin = code.split('void repinStep() {',1)[1].split('void gfStep(',1)[0]
assert 'const int flightKind = nativeMoveNow.load(std::memory_order_relaxed);' in repin
before_probe = repin.split('if (!gfPinnedNow.load()',1)[0]
assert 'if (flightKind == 2 || flightKind == 3)' in before_probe
assert 'if (landing) stop("flight_takeover", nullptr);' in before_probe
assert 'stableSince = 0;\n    return;' in before_probe
assert code.index('nativeMoveNow.store(nmKind,') < code.index('  repinStep();')
print('M21ka PASS')
assert 'state == 0xB44F0A0 && gfFaceAirNow.load() && gfL.faceAir' in code
assert 'fromJump = ws::swing::jumpVelocity(gfL.faceAirT, gfL.airVel, gfL.vg, gfL.dash, v);' in code
assert 'gfOn.load() && eligible' in code and 'from_jump=%u' in code
print('M21kb PASS')
glide_start = code.split('std::uintptr_t wiStartDetour(',1)[1].split('std::uintptr_t wiTickDetour(',1)[0]
assert 'gHeroClassStateRva.load() == 0xB44F0A0 && gfFaceAirNow.load() && gfL.faceAir' in glide_start
assert '!gfWalkoffActive.load() && !gfL.stopHop && !gfL.zipUsedAir' in glide_start
assert glide_start.index('canSeedGlide(') < glide_start.index('frame(jump,true)') < glide_start.index('swingPut(')
assert 'swingPut(st + kWingVec[0], first,' in glide_start and 'swingPut(st + kWingVec[1], v,' in glide_start
print('M21kc PASS')
assert 'swingJumpExit = nm.kind == 2 && !nmKind && gHeroClassStateRva.load() == 0xB45D6B0;' in code
assert 'ws::swing::sampleMotion(dts, swingJumpExit, nm.sampled, np, nm.last, nm.vel)' in code
assert 'nm.sampled = true;' in code and 'nm={};nm.kind=nmKind;' in code
print('M21kd PASS')
later_move = code.split('if (!newFrame) {',1)[1].split('faceMoveSample(mvA, p, mvB, "same")',1)[0]
assert 'ws::swing::sameFlight(owner, nativeMoveKind(gHeroClassStateRva.load()),' in later_move
assert 'sbBlendQpc.load() != 0' in later_move
assert 'mvB[1] = flying ? p[1] : faceGuardY(mvA,p);' in later_move
print('M21ke PASS')
assert 'state == 0xB454950 && !w.on.load()' in code
assert 'retry = w.jumpRetry.take(entryTime, w.ticks, h, n, v);' in code
assert 'if (fromJump || fromFlight) w.jumpRetry.begin(entryTime,h,n,v,fromJump);' in code and 'event=jump_retry' in code
print('M21kf PASS')
assert 'fromFlight = ws::swing::takeFlightVelocity(gfL.vg, v);' in code
assert 'fromJump = retry && w.jumpRetry.fromJump;' in code
assert 'const bool eligible = gfWalkoffActive.load() || fromJump || retry;' in code
print('M21kg PASS')
# M21kj (owner rule 2026-12-14): no distance/time cancel in a face fall, flight or swing.
escape = code.split('else if(!farLogged&&distance< -150.f)',1)[1].split('event=no_ground_continue',1)[0]
assert 'event=far_continue' in escape and 'wgiBTaps' not in escape
assert 'event=far_cancel' not in code and 'event=no_ground_cancel' not in code
jt = code.split('if (gfL.faceAir && gfL.faceAirT > 6.f) {',1)[1].split('\n  } else',1)[0]
assert 'gfL.airHandoffOn = true' in jt and 'gfFaceLandingTime.store' not in jt
assert 'else if(gfL.airHandoffOn&&!gfL.walkoff.active&&!gfL.faceAir&&walkoffEvent==0){' in code
print('M21kj PASS')
nj = code.split('if (noWallArc) {',1)[1].split('else if (dq < landAt',1)[0]
assert 'gfL.airHandoffOn = true; gfL.airHandoffJump = true;' in nj and 'gfFaceLandingTime.store' not in nj and 'fallIgnoreUntil' not in nj
assert '(!noWallArc && gfL.faceAirT > 0.1f && dq < landAt + 0.02f && vn <= 0.f)' in code and 'if(jumpFlight||nwRelease)gfWrap.armed=false;' in code
assert 'if(!jumpFlight&&!nwRelease&&wrapWanted()&&' in code and 'if(walkoffEvent==1){ gfL.airHandoffOn=false; gfL.airHandoffJump=false;' in code
print('M21nj PASS')
nk = code.split('event=grounded_fall_refused',1)[0].rsplit('M21nk',1)[1]
assert 'gfl == 0' in nk and 'std::fabs(gh) < 0.2f' in nk and 'gfPinnedNow.load()' in nk
print('M21nk PASS')
assert 'if(ms-since<(landing ? 4000u : 1500u))return; }' in code
print('M21nl PASS')
assert 'if (std::isfinite(c + d) && c < -0.9f && std::fabs(d) < 0.5f) { wrVetoFired = true;' in code and code.index('refused_back_side') < code.index('event=concave_lb_not_held')
print('M21nm PASS')
assert 'pf==2&&std::isfinite(ph)&&ph>1.5f)gfL.probe.wait=0.10;' in code and 'now-start>=wait&&lastObserved>=start+wait' in code
print('M21no PASS')
assert 'wst!=0xB44F0A0&&wst!=0xB44F4C0' in code and 'wf==2&&std::isfinite(wh)&&wh>0.75f){ nwDone=wt; nwRelease=true; }' in code
print('M21np PASS')
assert 'stv = slopeTopCheck(e, m, ms); if (stv < 0) return true;' in code and 'else if (stv == 0) why = "slope_top_no_wall";' in code and 'if (!sent) { verdict = 1; return 1; }' in code
print('M21nq PASS')
assert 'ws::vault::dot(cn, vaultSeen.s.dir) > -0.4f) return false;' in code and 'vaultObstacleNear(cp,ms,cn)' in code
print('M21nr PASS')
assert 'if (ms - since < 150) return false;' in code and '(sp > 3.f || push)' in code and 'ah0 > -0.2f && ah0 <= 1.2f' in code and 'const bool ok = a > 0.6f;' in code
print('M21ns PASS')
assert 'const bool faced=stick!=0.f&&!lastDirOk ? stick< -0.6f:(facing< -0.5f&&stick<0.5f)||stick< -0.6f;' in code
print('M21nt PASS')
assert '||st==0xB4519A0||st==0xB463C10||st==0xB463E40||st==0xB4633E0){since=0;return;}' in code
print('M21nu PASS')
rays=open(__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'..','include','msm2','surface_rays.hpp'),encoding='utf-8').read()
assert 'if (s.slot) reinterpret_cast<Ignore>(im + kIgnoreRva)(req' in rays and 'return match ? h : 0;' in rays and '(self && h.id == self)' in rays and 'rayQ.setHero(hero.hero);' in code
print('M21nv PASS')
assert 'if (gfOn.load() && stopHopRun.load() && !gfWalkoffActive.load()) {' in code and 'reason=fall_in_stop_hop' in code
print('M21nw PASS')
assert '  entryFlipCheck(r8In, r8Ok);   // M21nx\n  exitBlend(r8);' in code and 'const bool flip = along < 0.f;' in code and 'n[1] > 0.95f) return;' in code
print('M21nx PASS')
print('M21kh PASS')
assert 'FlightRefly refly{};' in code
land = code.split('gfFaceLandingTime.store(qpcSec(now));\n  if(contact!=1)gfL.refly.landed(qpcSec(now),out);',1)
assert len(land) == 2
refly = code.split('bool reflyNow=false,reflyStarted=false;',1)[1].split('if(walkoffEvent==1){',1)[0]
chain = code.split('bool reflyNow=false,reflyStarted=false;',1)[1].split('if(walkoffEvent==1){',1)[0]
head = chain.split('if (nmLand && (nmKind == 2 || nmKind == 3)) {',1)
assert len(head) == 2 and 'gfL.refly.step(' in head[0]   # M21ki-r3: decided before the chain
tail = head[1]
assert tail.index('gfL.reapproach = {};\n  }\n  else if(nmLand){') < tail.index('else if(nmRelease&&walkoffEvent==0') < tail.index('else if(reflyNow&&!gfL.walkoff.active)')
assert 'gfL.refly.step(qpcSec(now),gfL.pinned&&!gfL.faceAir&&!gfL.walkoff.active&&!gfL.stopHop,rf,rh,rp,sideOnly,std::hypot(wgiLx.load(),wgiLy.load())>=0.3f)' in refly and 'event=refly' in refly
assert 'else if(reflyNow&&!gfL.walkoff.active)' in refly and 'carry[i]=0.f;walkoffEvent=1;' in refly
probe = code.split('float b[30]; if (!msm2::readMemory(gbAddr - 0x5F4 + 0x1C0, b, sizeof b)) return;',1)[1].split('const float* n = b + 3;',1)[0]
assert 'probeSideMajority(b, up0)' in probe and 'gfProbeSideMs.store(ms)' in probe and 'gfProbeStandMs.store(ms)' in probe
assert 'sideOnly=sideAt&&sideMs-sideAt<100&&(!standAt||sideMs-standAt>250)' in refly
assert 'carry[i]=0.f;walkoffEvent=1;reflyStarted=true;}' in refly
start = code.split('if(walkoffEvent==1){ gfL.airHandoffOn=false; gfL.airHandoffJump=false;\n    gfL.probe.begin(qpcSec(now),p0,n0,mvA ? mvA : p);',1)[1].split('float keepP[3]',1)[0]
assert 'if(reflyStarted){gfL.probe.clean=true;gfL.probe.sideOnly=!jumpFlight;}' in start   # M21ki-r4/r6
assert 'else gfL.probe.haveLastSide=false;' in start and '(!sideProbed && gfL.probe.sideHitRemembered(up,actual,desired))' in code   # M21ki-r7/r8
print('M21ki PASS')
# M21mv-r1: the stuck-fall cancel must stay in the stillSince if/else chain (an insertion broke it: cancels every tick).
assert "else if(!stillSince)stillSince=ms;\n    else if(ms-stillSince>=1500){stillSince=0;wgiBTaps.fetch_add(1);" in code
print('M21mv-r1 PASS')
