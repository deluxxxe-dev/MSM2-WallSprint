# Preview manual 4 (old route) or 5 (big wall). Initial selection varies.
# Check the highlighted row on screen before sending Enter separately.
slot=${1:-4}
case $slot in
  4|5) moves=$slot ;;
  *) echo "usage: start4.sh [4|5]" >&2; exit 2 ;;
esac
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; KW="$(cygpath -m "$K" 2>/dev/null || echo "$K")"
: "${MSM2_GAME:?set MSM2_GAME to the game folder in Git-Bash form, e.g. /c/Games/<game folder>}"
. "$K/one.sh"
S=$K; LD="$MSM2_GAME/Mods Library/Mods-Developing/MSM2-WS/logs"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$K/killgame.ps1")"
old=$(ls -t "$LD"/*.log | head -1); powershell.exe -NoProfile -Command "Start-Process steam://rungameid/2651280"
for i in $(seq 24); do L=$(ls -t "$LD"/*.log | head -1); [ "$L" != "$old" ] && break; sleep 3; done
[ "$L" = "$old" ] && { echo "no new log: launch failed"; exit 1; }; echo "log=$(basename "$L")"
for i in $(seq 30); do grep -q "position=(" "$L" && break; sleep 2; done
grep -q "position=(" "$L" || { echo "no startup position" >&2; exit 1; }
sleep 9
steps=(down:ENTER wait:150 up:ENTER wait:7000 down:S wait:120 up:S wait:700 down:ENTER wait:150 up:ENTER wait:2500)
for ((i=0; i<moves; ++i)); do steps+=(down:S wait:120 up:S wait:500); done
bash "$S/kb.sh" "${steps[@]}" || exit $?
echo "Stopped before loading. Verify manual $slot on screen."
exit 0
