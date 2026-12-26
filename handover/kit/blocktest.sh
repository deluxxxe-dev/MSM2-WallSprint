# blocktest.sh X MODE : from the street in front of the post (z 118) at X. down = climb 1.4 s, then hold S to the street; up = short entry, then hold W into what is above.
# PRE = extra kb steps before S (e.g. a second Shift+W when the entry ended in a wall crawl).
# PT="x,z" FACE=deg: another start point and heading. SH, HOLD = ms of the entry sprint and of the held key. cwd = logs.
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
KW="$(cygpath -m "$K")"; LD="$(cygpath -m "$PWD")"; . "$K/one.sh"; L=$(ls -t MSM2-WS*.log | head -1); x=$1; n=$(wc -l < $L)
[ -z "$NOWALK" ] && { TOL=0.7 timeout 40 bash "$K/step.sh" ${PT:-$x,118} | tail -1; timeout 12 python "$KW/face.py" "$LD" ${FACE:--90} | tail -1; }
n=$(wc -l < $L)
if [ "$2" = down ]; then bash "$K/kb.sh" down:SHIFT down:W wait:${SH:-1400} up:SHIFT up:W wait:${GAP:-900} $PRE down:S wait:${HOLD:-4000} up:S wait:700 >/dev/null
else bash "$K/kb.sh" down:SHIFT down:W wait:${SH:-600} up:SHIFT wait:${HOLD:-3500} up:W wait:700 >/dev/null; fi
tail -n +$n $L | grep -a "blocked_push\|BLOCKED_WRAP\|FACE_VAULT event=\(seen\|request\|no_start\|pick\|end\)\|slope_top_check\|transfer_no_wall\|release_now\|FORCE_END\|GRAVITY_TEST start\|STATE_CHANGE\|GRAVITY_FORCE_SAMPLE" | cut -c12-${W:-215} | sed 's/from_vt=0x[0-9a-f]* //;s/to_vt=0x[0-9a-f]* //;s/dy_game.*set_pos/set_pos/;s/setpos_hero_calls.*//;s/read_only=1//' | awk '/FORCE_SAMPLE/{if(++c%3!=1)next}{print}' | head -${N:-46}
grep -o 'position=([^)]*)' $L | tail -1
