#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
if (( $# > 1 )); then exit 2; fi
case "${1:-}" in
    "") work=build/work ;;
    --diagnostics) work=build/diagnostics ;;
    *) echo "Usage: $0 [--diagnostics]" >&2; exit 2 ;;
esac
mkdir -p "$work"
rsync -ac --exclude=.git --exclude=.local --exclude=build/ upstream/ "$work/"
cp port/gpu_es.cpp "$work/host/"
python3 -B port/patch.py "$@"
docker run --rm --platform linux/arm64 -v "$PWD/$work:/work" -v "$PWD/port:/port:ro" -v "$PWD/build/sdk/XDK/xbox/include:/sdk:ro" -w /work -e JOBS=8 jet2-h700 bash -ec 'clang -O2 -mcpu=cortex-a53 -fPIC -c /port/display.c -o display.o && sh /port/compiler/build.sh && python3 -u /port/compile.py'
