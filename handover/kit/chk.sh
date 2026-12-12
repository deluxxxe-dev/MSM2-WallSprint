#!/usr/bin/env bash
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; R="$K/../../source"
cd "$R" || exit 2
T=/workspace/toolchains/windows
export LD_LIBRARY_PATH=$T/usr/lib/x86_64-linux-gnu
for f in src/NativeHooks/camera_ref.cpp src/msm2/telemetry.cpp src/NativeHooks/native_source_override.cpp src/msm2/actor_writer.cpp; do
$T/usr/bin/x86_64-w64-mingw32-g++-posix -std=c++17 -O2 -c -o /tmp/ws_chk_$(basename $f).o -DWINVER=0x0601 -D_WIN32_WINNT=0x0601 -DLOGLEVEL=0 -DNOMINMAX -Iinclude -Ivendor/minhook/src/hde -Itools/compat -isystem vendor/SM2ScriptTemplate -Wall -Wextra -Werror -Ivendor/minhook/include $f && echo "SYNTAX_OK $f" || BAD="$BAD $f"
done
/workspace/toolchains/analysis-python/bin/python tools/test_face_wr_start.py 2>&1 | tail -6
/workspace/toolchains/analysis-python/bin/python tools/test_cam_step.py 2>&1 | tail -12

[ -n "$BAD" ] && echo "COMPILE FAILED:$BAD" || echo "COMPILE OK"
