#!/bin/bash
# Compare the same stationary scene with a shared shader cache in an isolated ZIP install.
set -eu
cd "$(dirname "$0")/.."
# Only the developer binary supports automated scenes and capture.
test -x build/diagnostics/jsrf || { echo "Run port/build.sh --diagnostics first" >&2; exit 1; }
run=$(mktemp -d "$PWD/build/scale.XXXXXX")
echo "$run"
unzip -q build/jsrf-knulli-test.zip -d "$run"
for scale in 75 50 75; do
    sed "s/^renderscale=.*/renderscale=$scale/" port/default.ini >"$run/jetsetradiofuture/jsrf.ini"
    echo "Garage, scale $scale"
    docker run --rm --network none -e JSRF_INPUTLOG=0 \
    -v "$PWD/build/diagnostics/jsrf:/test/jetsetradiofuture/jsrf:ro" -v "$run:/test" -v "$PWD/build/game:/test/jetsetradiofuture/game:ro" \
        -w /test -e SDL_AUDIO_DRIVER=dummy -e SDL_VIDEODRIVER=x11 -e LIBGL_ALWAYS_SOFTWARE=1 \
        -e MESA_GLES_VERSION_OVERRIDE=3.0 -e MESA_DEBUG=context -e JSRF_EXIT=p4,18 -e JSRF_SHOT=2 \
        -e JSRF_BACKGROUND=1 -e JSRF_START=1,0,0 \
        jet2-h700 timeout 120 xvfb-run -a -s '-screen 0 640x480x24' bash './Jet Set Radio Future.sh'
    grep -q 'exit at .*JSRF_EXIT' "$run/jetsetradiofuture/jsrf.log"
done
