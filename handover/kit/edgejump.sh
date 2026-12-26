# edgejump.sh KEY N : on a face, repeat "sprint KEY 0.7 s + jump, keep KEY held" up to N times until a jump leaves the wall (no_wall_flight). cwd = logs.
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; . "$K/one.sh"; L=$(ls -t MSM2-WS*.log | head -1); k=${1:-A}
c() { grep -ac "event=no_wall_flight" "$L"; }; n0=$(c)
for i in $(seq ${2:-5}); do powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$K/fg.ps1")" | grep -q Spider-Man2 || exit 3
  bash "$K/kb.sh" down:SHIFT down:$k wait:${RUN:-700} down:SPACE wait:120 up:SPACE wait:200 up:SHIFT wait:900 up:$k wait:900 >/dev/null
  echo "$k $i on=$(grep -a "GRAVITY_TEST start\|GRAVITY_FORCE_END" $L | tail -1 | grep -o "TEST start\|reason=[a-zA-Z_]*") $(grep -o 'position=([^)]*)' $L | tail -1)"; [ $(c) -gt $n0 ] && { echo FLIGHT; break; }; done
