# slopetop.sh X [X ...] : from the street in front of the post (z 118) enter WS on its face at each X and walk W up over the slope top.
# SH = sprint ms at the entry (default 1000), UP = walk ms after it. Prints the slope-top decisions of each try. cwd = logs.
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
KW="$(cygpath -m "$K")"; LD="$(cygpath -m "$PWD")"; . "$K/one.sh"; L=$(ls -t MSM2-WS*.log | head -1)
ev() { grep -a "slope_top_check\|top_nonvertical_probe\|transfer_no_wall\|slope_top_no_wall\|top_nonvertical_no\|release_now\|FORCE_END\|GRAVITY_TEST start\|GRAVITY_FORCE_SAMPLE" $L; }
for x in "$@"; do
  timeout 45 bash "$K/step.sh" $x,118 | tail -1; timeout 12 python "$KW/face.py" "$LD" -90 | tail -1; n=$(ev | wc -l)
  bash "$K/kb.sh" down:SHIFT down:W wait:${SH:-1000} up:SHIFT wait:${UP:-2600} up:W wait:900 >/dev/null
  ev | tail -n +$((n+1)) | cut -c12-200 | sed 's/dy_game.*set_pos/set_pos/' | awk '/FORCE_SAMPLE/{if(++c%3!=1)next}{print}' | head -${N:-30}
  bash "$K/kb.sh" down:ALT wait:120 up:ALT wait:2500 >/dev/null; echo "after B $(grep -o 'position=([^)]*)' $L | tail -1)"; done
