K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; KW="$(cygpath -m "$K" 2>/dev/null || echo "$K")"
export LD_LIBRARY_PATH=/workspace/toolchains/windows/usr/lib/x86_64-linux-gnu
D="$K"
for Q in /workspace/toolchains/analysis-python/bin/python python3; do $Q -c "import capstone" 2>/dev/null && { $Q "$D/$1" "${@:2}"; exit; }; done; echo "no capstone"; ls /workspace/toolchains
