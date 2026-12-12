# usage: kb.sh step step ...   (each step quoted, e.g. 'down:W' 'wait:300' 'up:W' 'move:40,0,20')
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
IFS="|"; steps="$*"; unset IFS
powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$K/kbseq.ps1")" -StepList "$steps"
