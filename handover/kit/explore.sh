# explore.sh LOG ROUNDS : on a face, sprint in four directions, jump + air trick in four directions, then a swing; prints positions.
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; L="$1"; R="${2:-3}"; . "$K/one.sh"
fgk() { powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$K/fg.ps1")" | grep -q Spider-Man2; }
pos() { grep -o 'position=([^)]*)' "$L" | tail -1; }
guard() { y=$(pos | cut -d, -f2 | cut -d. -f1); if [ "${y#-}" -gt 70 ] 2>/dev/null; then fgk && bash "$K/kb.sh" down:ALT wait:120 up:ALT wait:6000 >/dev/null; echo "  B at $(pos)"; fi; }
for r in $(seq 1 $R); do
  for m in "SHIFT W 1800" "SHIFT D 1800" "SHIFT S 1800" "SHIFT A 1800"; do set -- $m
    fgk || { echo "not in front"; exit 1; }
    bash "$K/kb.sh" down:$1 down:$2 wait:$3 up:$2 up:$1 wait:800 >/dev/null; echo "r$r run $2 $(pos)"; guard
  done
  for k in W D S A; do fgk || exit 1
    bash "$K/kb.sh" down:SHIFT down:$k wait:600 down:SPACE wait:120 up:SPACE wait:250 up:SHIFT wait:100 down:X wait:900 up:X up:$k wait:1500 >/dev/null; echo "r$r jumptrick $k $(pos)"; guard
  done
  fgk || exit 1
  bash "$K/kb.sh" down:W wait:300 down:SPACE wait:120 up:SPACE wait:400 down:SHIFT wait:1500 up:SHIFT wait:200 up:W wait:2500 >/dev/null; echo "r$r swing $(pos)"; guard
done
