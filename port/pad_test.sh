#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
# Only the developer binary supports automated scenes and capture.
test -x build/diagnostics/jsrf || { echo "Run port/build.sh --diagnostics first" >&2; exit 1; }
run=$(mktemp -d "$PWD/build/pad.XXXXXX")
echo "$run"
unzip -q build/jsrf-knulli-test.zip -d "$run"
docker run --rm --network none -e JSRF_INPUTLOG=0 \
    -v "$PWD/build/diagnostics/jsrf:/test/jetsetradiofuture/jsrf:ro" -v "$run:/test" -v "$PWD/build/game:/test/jetsetradiofuture/game:ro" \
    -v "$PWD/port:/srcport:ro" -w /test -e SDL_AUDIO_DRIVER=dummy -e SDL_VIDEODRIVER=x11 \
    -e LIBGL_ALWAYS_SOFTWARE=1 -e MESA_GLES_VERSION_OVERRIDE=3.0 -e JSRF_EXIT=14 -e JSRF_SHOT=2 \
    -e JSRF_START="${JSRF_START:-1,0,0}" -e JSRF_RECORD=buttons.txt jet2-h700 bash -ec '
    gcc -shared -fPIC /srcport/virtual_pad.c -o /tmp/pad.so -ldl
    timeout 150 xvfb-run -a -s "-screen 0 640x480x24" env LD_PRELOAD=/tmp/pad.so bash "./Jet Set Radio Future.sh"'
cd "$run/jetsetradiofuture"
cat buttons.txt
test -s shot004.bmp
grep -q '^back@' buttons.txt
grep -q '^start@' buttons.txt
grep -q '^up@' buttons.txt
grep -q '^a@' buttons.txt
grep -q 'the window was closed' jsrf.log
