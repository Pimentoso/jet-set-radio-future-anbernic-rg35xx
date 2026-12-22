#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
# Only the developer binary supports automated scenes and capture.
test -x build/diagnostics/jsrf || { echo "Run port/build.sh --diagnostics first" >&2; exit 1; }
run=$(mktemp -d "$PWD/build/test.XXXXXX")
echo "$run"
unzip -q build/jsrf-knulli-test.zip -d "$run"
iso=("$PWD"/gamedata/*.iso)
docker run --rm --network none -e JSRF_INPUTLOG=0 \
    -v "$PWD/build/diagnostics/jsrf:/test/jetsetradiofuture/jsrf:ro" -v "$run:/test" \
    -v "${iso[0]}:/test/jetsetradiofuture/JSRF USA.iso:ro" -w /test \
    -e SDL_AUDIO_DRIVER=dummy -e SDL_VIDEODRIVER=x11 -e LIBGL_ALWAYS_SOFTWARE=1 \
    -e MESA_GLES_VERSION_OVERRIDE=3.0 -e MESA_DEBUG=context \
    -e JSRF_BACKGROUND=1 -e JSRF_EXIT="${JSRF_EXIT:-8}" -e JSRF_SHOT=2 \
    -e JSRF_START="${JSRF_START-title}" \
    jet2-h700 timeout 180 xvfb-run -a -s '-screen 0 640x480x24' bash './Jet Set Radio Future.sh'
cd "$run/jetsetradiofuture"
tail -20 jsrf.log
grep -q 'exit at .*JSRF_EXIT' jsrf.log
grep -q 'renderer OpenGL ES 3' jsrf.log
test -s shot001.bmp
! cmp -s shot000.bmp shot001.bmp
