# step.sh X,Z [X,Z ...] : walk to street points in short measured steps (turn with face.py, W for the distance). cwd = logs. TOL default 0.8 m.
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; KW="$(cygpath -m "$K")"; LD="$(cygpath -m "$PWD")"; . "$K/one.sh"; L=$(ls -t MSM2-WS*.log | head -1)
pos() { tail -c 200000 "$L" | grep -o 'position=([^)]*)' | tail -1; }
for w in "$@"; do for i in 1 2 3 4 5 6 7; do sleep 0.6
  read -r h d ms <<< "$(python -c "
import math,sys
p=[float(v) for v in sys.argv[1][10:-1].split(',')]; x,z=[float(v) for v in sys.argv[2].split(',')]
dx,dz=x-p[0],z-p[2]; d=math.hypot(dx,dz); print(round(math.degrees(math.atan2(dz,dx))), round(d,2), int(min(2500,max(60,d/${V:-4.5}*1000-80))))" "$(pos)" "$w")"
  python -c "import sys; sys.exit(0 if $d<${TOL:-0.8} else 1)" && break
  timeout 12 python "$KW/face.py" "$LD" $h >/dev/null 2>&1; bash "$K/kb.sh" down:W wait:$ms up:W >/dev/null; done; echo "$w d=$d $(pos)"; done
