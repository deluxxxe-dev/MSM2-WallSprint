# near4.sh [here]: start4.sh -> street at the old test wall, about (-165,121). cwd = logs
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; KW="$(cygpath -m "$K" 2>/dev/null || echo "$K")"
: "${MSM2_GAME:?set MSM2_GAME to the game folder in Git-Bash form, e.g. /c/Games/<game folder>}"
SC=$K; S=$K; LD="$(cygpath -m "$MSM2_GAME")/Mods Library/Mods-Developing/MSM2-WS/logs"
[ "$1" = here ] || bash "$SC/start4.sh" | tail -1
L=$(ls -t MSM2-WS*.log | head -1); bash "$S/kb.sh" 'down:ALT' 'wait:120' 'up:ALT' 'wait:3500' >/dev/null
timeout 60 python -u "$SC/goto2.py" "$LD" -147,126 -160,124 -164,121 tol=2 2>&1 | tail -1; grep -o 'position=([^)]*)' "$L" | tail -1
