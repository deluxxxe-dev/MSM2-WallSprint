#!/usr/bin/env bash
# Compile check (4 files) and the two source tests, all at the same time. Creates source/build for the test and removes it if it made it.
K="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; R="$K/../../source"
cd "$R" || exit 2
T=/workspace/toolchains/windows; PY=/workspace/toolchains/analysis-python/bin/python; O=$(mktemp -d); MADE=0; [ -d build ] || { mkdir build; MADE=1; }
export LD_LIBRARY_PATH=$T/usr/lib/x86_64-linux-gnu
for f in src/NativeHooks/camera_ref.cpp src/msm2/telemetry.cpp src/NativeHooks/native_source_override.cpp src/msm2/actor_writer.cpp; do
  ( $T/usr/bin/x86_64-w64-mingw32-g++-posix -std=c++17 -O2 -c -o $O/$(basename $f).o -DWINVER=0x0601 -D_WIN32_WINNT=0x0601 -DLOGLEVEL=0 -DNOMINMAX -Iinclude -Ivendor/minhook/src/hde -Itools/compat -isystem vendor/SM2ScriptTemplate -Wall -Wextra -Werror -Ivendor/minhook/include $f > $O/$(basename $f).log 2>&1 && echo "SYNTAX_OK $f" || { cat $O/$(basename $f).log; echo "$f" >> $O/bad; } ) &
done
( $PY tools/test_face_wr_start.py > $O/t1 2>&1 || echo test_face_wr_start >> $O/bad ) &
( $PY tools/test_cam_step.py > $O/t2 2>&1 || echo test_cam_step >> $O/bad ) &
wait
tail -6 $O/t1; tail -12 $O/t2
[ -s $O/bad ] && echo "COMPILE OR TEST FAILED: $(tr '\n' ' ' < $O/bad)" || echo "COMPILE OK, TESTS OK"
rm -rf "$O"; [ $MADE = 1 ] && rm -rf build; exit 0
