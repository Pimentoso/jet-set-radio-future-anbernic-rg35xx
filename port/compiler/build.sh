#!/bin/sh
set -eu
g++ -O2 -mcpu=cortex-a53 -fPIC -shared /port/compiler/shader.cpp -o libtranslate.so -Wl,--exclude-libs,ALL -Wl,-z,defs -lspirv-cross-glsl -lspirv-cross-core -lglslang-default-resource-limits $(pkg-config --libs spirv)
