#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
dest=build/package/jetsetradiofuture
mkdir -p "$dest/lib"
cp 'port/Jet Set Radio Future.sh' build/package/
cp port/sdl_mapping.py port/disc.py port/default.ini port/PLAYER.txt "$dest/"
docker run --rm -v "$PWD/build/work:/work:ro" -v "$PWD/$dest:/out" jet2-h700 bash -ec '
cp /work/jsrf /out/
cp /work/libtranslate.so /out/lib/
for name in libSDL3.so.0 libc++.so.1 libc++abi.so.1 libunwind.so.1; do
    src=$(ldconfig -p | awk -v n=$name "\$1==n {print \$NF; exit}")
    if [ -n "$src" ]; then cp -L "$src" /out/lib/; fi
done
llvm-strip /out/jsrf /out/lib/*.so*
export LD_LIBRARY_PATH=/out/lib
readelf -h /out/jsrf | grep AArch64
ldd /out/jsrf
if ldd /out/jsrf | grep -q "not found"; then exit 1; fi
cat /src/build/SDL3-*/LICENSE.txt /usr/share/doc/{libc++-20-dev,glslang-dev,libspirv-cross-c-shared-dev}/copyright >/out/NOTICES.txt
'
cat upstream/Jet2Decomp/LICENSE >>"$dest/NOTICES.txt"
chmod 755 build/package/*.sh "$dest/jsrf"
cd build/package
python3 - <<'PY'
from zipfile import ZipFile, ZIP_DEFLATED
from pathlib import Path
root = Path('jetsetradiofuture')
if b'jsrf.log' in (root / 'jsrf').read_bytes():
    raise SystemExit('Refusing to package a diagnostic executable')
with ZipFile('../jsrf-knulli-test.zip','w',ZIP_DEFLATED) as z:
    z.write('Jet Set Radio Future.sh')
    for f in ('jsrf','sdl_mapping.py','disc.py','default.ini','PLAYER.txt','NOTICES.txt'):
        z.write(root/f)
    for f in ('libSDL3.so.0','libtranslate.so','libc++.so.1','libc++abi.so.1','libunwind.so.1'):
        if (root/'lib'/f).exists():
            z.write(root/'lib'/f)
PY
shasum -a 256 ../jsrf-knulli-test.zip
