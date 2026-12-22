#!/bin/bash
# Boot the packaged game twice, including a direct launch with developer
# variables set. Keep the existing game data read-only and test saves isolated.
set -eu
cd "$(dirname "$0")/.."
run=$(mktemp -d "$PWD/build/update.XXXXXX")
echo "$run"
mkdir -p "$run/jetsetradiofuture/save"
echo keep >"$run/jetsetradiofuture/save/marker"
unzip -qo build/jsrf-knulli-test.zip -d "$run"
docker run --rm --network none -v "$run:/test" -v "$PWD/build/game:/test/jetsetradiofuture/game:ro" \
    -v "$PWD/port/test_close.c:/test_close.c:ro" -w /test \
    -e SDL_AUDIO_DRIVER=dummy -e SDL_VIDEODRIVER=x11 -e LIBGL_ALWAYS_SOFTWARE=1 \
    -e MESA_GLES_VERSION_OVERRIDE=3.0 -e MESA_SHADER_CACHE_DISABLE=true jet2-h700 bash -ec '
    gcc -shared -fPIC /test_close.c -o /tmp/close.so -ldl
    boot() {
        timeout 120 xvfb-run -a -s "-screen 0 640x480x24" env LD_PRELOAD=/tmp/close.so "$@" >/tmp/stdout 2>/tmp/stderr ||
            { cat /tmp/stdout /tmp/stderr; exit 1; }
        test -f /tmp/reached-frame
        mv /tmp/reached-frame /tmp/completed
        if test -s /tmp/stdout || test -s /tmp/stderr; then cat /tmp/stdout /tmp/stderr; exit 1; fi
    }
    boot bash "./Jet Set Radio Future.sh"
    cd jetsetradiofuture
    test ! -e jsrf.log
    test ! -e logs
    compgen -G "shaders/es2-*" >/dev/null
    export HOME="$PWD" TMPDIR="$PWD/tmp" LD_LIBRARY_PATH="$PWD/lib"
    export JSRF_INPUTLOG=1 JSRF_SHOT=1 JSRF_EXIT=1 JSRF_TRACE=1 JSRF_RECORD=buttons.txt
    export JSRF_REPORT=1 JSRF_SOUNDDUMP=audio.raw JSRF_HASHLOG=hash.txt
    boot ./jsrf
    grep -qx keep save/marker
    test ! -e logs && test ! -e reports && test ! -e jsrf.log || exit 1
    find . -path ./game -prune -o -type f -print | sort
    test -z "$(find . -path ./game -prune -o -type f \( -name "*.log" -o -name "*.jsrfinput" -o -name "*.bmp" -o -name "*.png" -o -name "*.hlsl" -o -name "*.raw" -o -name "buttons.txt" -o -name "hash.txt" -o -name "trace.txt" -o -name "capture.bin" \) -print)"
'
