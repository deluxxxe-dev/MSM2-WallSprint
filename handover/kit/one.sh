# one.sh : sourced by every script that sends keys. One such script at a time; children inherit WS_KEYS_OWNER.
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; KW="$(cygpath -m "$K" 2>/dev/null || echo "$K")"
WS_LOCK="$K/keys.lock"
if [ -z "$WS_KEYS_OWNER" ]; then
  if [ -f "$WS_LOCK" ] && kill -0 "$(cat "$WS_LOCK")" 2>/dev/null; then echo "REFUSED: another key script runs (pid $(cat "$WS_LOCK"))"; exit 9; fi
  echo $$ > "$WS_LOCK"; export WS_KEYS_OWNER=$$; trap 'rm -f "$WS_LOCK"' EXIT
fi
