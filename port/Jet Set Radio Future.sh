#!/bin/bash
set -eu
cd -- "$(dirname -- "$0")/jetsetradiofuture"
umask 077
ulimit -c 0
mkdir -p tmp save
export HOME="$PWD" TMPDIR="$PWD/tmp"
export XDG_CACHE_HOME="$PWD/tmp" XDG_CONFIG_HOME="$PWD" XDG_DATA_HOME="$PWD"
if [[ ! -f game/.jsrf-usa || ! -f game/default.xbe || ! -d game/Media ]]; then
    shopt -s nullglob nocaseglob
    discs=(*.iso)
    if (( ${#discs[@]} != 1 )); then
        echo >&2 "Put exactly one standalone USA Jet Set Radio Future Xbox ISO in $PWD"
        exit 2
    fi
    python3 disc.py "./${discs[0]}"
fi
if [[ ! -e jsrf.ini ]]; then cp default.ini jsrf.ini; fi
local_mapping=$(python3 -B sdl_mapping.py)
if [[ -n "$local_mapping" ]]; then
    SDL_GAMECONTROLLERCONFIG="$local_mapping"
    export SDL_GAMECONTROLLERCONFIG
fi
export LD_LIBRARY_PATH="$PWD/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
[[ -x ./jsrf ]] || chmod 755 ./jsrf
exec ./jsrf
