#!/bin/bash
# Extract only the headers needed by the Linux build. Never run the installer.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/sdk
cd build/sdk
archive=../sdk.7z
if [[ ! -f $archive ]]; then
    curl -fLSs --retry 3 'https://archive.org/download/xbox-sdks/2002-03%20-%204361%20-%20SDK.7z' -o "$archive.part"
    mv "$archive.part" "$archive"
fi
echo '02d1879ec6ec5af662919ad0920b5616cb1aba857bb87ecc22311d3992d973fc  ../sdk.7z' | shasum -a 256 -c -
if [[ ! -f March_XDKSetup4361.exe ]]; then
    bsdtar -xf "$archive"
    unrar x -o- -inul 'Xbox SDK March 4361 Accession.rar'
    unrar x -o- -inul xbox.sdk.march.4361-accession.rar
fi
docker run --rm -v "$PWD:/sdk" -w /sdk jet2-h700 cabextract -q -F 'XDK/xbox/include/*' March_XDKSetup4361.exe
test -f XDK/xbox/include/XTL.h
