# launch the game and open the load list on manual save 4 (old test wall); START with ENTER after a screenshot check
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; KW="$(cygpath -m "$K" 2>/dev/null || echo "$K")"
: "${MSM2_GAME:?set MSM2_GAME to the game folder in Git-Bash form, e.g. /c/Games/<game folder>}"
. "$K/one.sh"
S=$K; LD="$MSM2_GAME/Mods Library/Mods-Developing/MSM2-WS/logs"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$K/killgame.ps1")"
old=$(ls -t "$LD"/*.log | head -1); powershell.exe -NoProfile -Command "Start-Process steam://rungameid/2651280"
for i in $(seq 24); do L=$(ls -t "$LD"/*.log | head -1); [ "$L" != "$old" ] && break; sleep 3; done
[ "$L" = "$old" ] && { echo "no new log: launch failed"; exit 1; }; echo "log=$(basename "$L")"
for i in $(seq 30); do grep -q "position=(" "$L" && break; sleep 2; done; sleep 9
bash "$S/kb.sh" 'down:ENTER' 'wait:150' 'up:ENTER' 'wait:7000' 'down:S' 'wait:120' 'up:S' 'wait:700' 'down:ENTER' 'wait:150' 'up:ENTER' 'wait:2500' 'down:S' 'wait:120' 'up:S' 'wait:500' 'down:S' 'wait:120' 'up:S' 'wait:500' 'down:S' 'wait:120' 'up:S' 'wait:500' 'down:S' 'wait:120' 'up:S' 'wait:500' 'down:S' 'wait:120' 'up:S' 'wait:700' 'down:ENTER' 'wait:150' 'up:ENTER'
for i in $(seq 25); do grep -o "position=([^)]*)" "$L" | tail -1 | grep -q "(-15" && break; sleep 2; done; sleep 5; echo "start $(grep -o 'position=([^)]*)' "$L" | tail -1) $(date +%T)"
