# Run after loading manual 5. Stop before any jump.
set -e
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
: "${MSM2_GAME:?set MSM2_GAME to the game folder in Git-Bash form}"
. "$K/one.sh"
LD="$(cygpath -m "$MSM2_GAME")/Mods Library/Mods-Developing/MSM2-WS/logs"
cd "$LD"
L=$(ls -t MSM2-WS*.log | head -1)
near() {
  local p
  p=$(tail -c 300000 "$L" | grep -o 'position=([^)]*)' | tail -1)
  echo "route $p $(date +%T)"
  echo "$p" | awk -F '[(),]' -v x="$1" -v y="$2" -v z="$3" -v r="$4" '
    NF==5 && ($2-x)^2+($3-y)^2+($4-z)^2 <= r*r {ok=1}
    END {exit !ok}' || { echo "Off route. Inspect position before moving." >&2; exit 1; }
}
near -194.565 7.442 117.654 0.25
bash "$K/kb.sh" down:ALT wait:120 up:ALT wait:3500
near -201.47 0.85 120.17 2
python "$KW/face.py" "$LD" -90
bash "$K/kb.sh" down:SHIFT down:W wait:810 up:W up:SHIFT wait:700
near -201.47 0.85 112 4
python "$KW/face.py" "$LD" 180
bash "$K/kb.sh" down:SHIFT down:W wait:3650 up:W up:SHIFT wait:900
near -219 18 107 7
tail -c 300000 "$L" | grep 'Actor axes valid=1' | tail -1 | grep -E 'Up=\(0\.932[0-9]*,-?0\.00[0-9]*,-0\.362'
