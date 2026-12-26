# thinrun.sh : from the manual-4 spawn (game just loaded) enter WS on the east wall, set y, then the LEGS sprints ("KEY Y MS"). cwd = logs.
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; KW="$(cygpath -m "$K")"
: "${MSM2_GAME:?set MSM2_GAME to the game folder in Git-Bash form}"
. "$K/one.sh"
fg() { powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$K/fg.ps1")" | grep -q Spider-Man2; }
bash "$K/near4.sh" here 2>&1 | tail -1; LD="$(cygpath -m "$PWD")"; L=$(ls -t MSM2-WS*.log | head -1)
for w in "-164,121" "-150,121.5" "-131,114.2"; do timeout 70 python -u "$KW/goto2.py" "$LD" $w tol=0.8 2>&1 | tail -1; done
timeout 15 python "$KW/face.py" "$LD" ${FACE:-0} 2>&1 | tail -1; fg || exit 3
bash "$K/kb.sh" down:SHIFT down:W wait:${ENT:-1300} up:W up:SHIFT wait:${ENTW:-1300} >/dev/null
sety() { for i in 1 2 3 4; do y=$(grep -o 'position=([^)]*)' $L | tail -1 | cut -d, -f2); d=$(python -c "print(int(($1-float('$y'))*250))"); a=${d#-}; [ $a -lt 50 ] && break; k=W; [ $d -lt 0 ] && k=S; fg || return; bash "$K/kb.sh" down:$k wait:$a up:$k wait:700 >/dev/null; done; }
IFS=';' read -ra legs <<< "${LEGS:-A 5.3 3000}"
for leg in "${legs[@]}"; do set -- $leg; sety $2; echo "== $1 from $(grep -o 'position=([^)]*)' $L | tail -1)"; fg || break
  bash "$K/kb.sh" down:SHIFT down:$1 wait:$3 up:$1 up:SHIFT wait:1500 >/dev/null; done
grep -o 'position=([^)]*)' $L | tail -1
