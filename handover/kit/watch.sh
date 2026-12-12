# exits when the update ends, or when update.log stops growing for 180 s
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; KW="$(cygpath -m "$K" 2>/dev/null || echo "$K")"
D=$K; last=-1; still=0
while :; do sleep 10; s=$(stat -c %s "$D/update.log" 2>/dev/null || echo 0)
 grep -q "^exit=" "$D/update.log" 2>/dev/null && { echo "DONE $(date +%T) $(grep '^exit=' "$D/update.log")"; exit; }
 if [ "$s" = "$last" ]; then still=$((still+10)); else still=0; last=$s; fi
 [ $still -ge 180 ] && { echo "STALLED $(date +%T) size=$s"; tail -3 "$D/update.log" | cut -c1-200; exit 1; }
done
