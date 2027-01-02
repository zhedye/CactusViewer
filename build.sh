#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
mkdir -p bin
cc=${CC:-cc}
cxx=${CXX:-c++}
if [[ $cc == *clang && -z ${CXX:-} ]]; then cxx=clang++; fi
flags=(-std=gnu11 -O2 -g -Wall -Wextra -pthread)
if ! pkg-config --exists dav1d; then
    echo "Install dav1d and pkgconf (Omarchy: sudo pacman -S --needed dav1d pkgconf)" >&2
    exit 1
fi
entry=src/linux_main.c
out=bin/CactusViewer
ldflags=()
if [[ ${1:-} == test ]]; then
    entry=tests/linux.c
    out=bin/linux_tests
    ldflags+=(-Wl,--wrap=XMapWindow -Wl,--wrap=glXSwapBuffers)
    shift
fi
if [[ ${1:-} == debug ]]; then
    flags+=(-O1 -fsanitize=address,undefined -fno-omit-frame-pointer)
fi

# The bundled WebP sources use both "src/..." and relative includes.
tmp=$(mktemp -d "$PWD/bin/webp.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
ln -s "$PWD/include/webp" "$tmp/src"
webp=(include/webp/{dec/*_dec,demux/*,utils/{bit_reader_utils,color_cache_utils,filters_utils,huffman_utils,quant_levels_dec_utils,random_utils,rescaler_utils,thread_utils,utils},dsp/{alpha_processing*,cpu,dec*,filters*,lossless,lossless_sse*,rescaler*,upsampling*,yuv*}}.c)
# Keep -Iinclude off this compile: dav1d headers must match the system library.
"$cc" "${flags[@]}" $(pkg-config --cflags dav1d) -DHEIC_HAVE_DAV1D -DHEIC_NO_SIMD \
    -Wno-type-limits -Wno-array-parameter -c include/heic/heic.c -o "$tmp/heic.o"
# Compile the same original widgets and layout as the Windows unity build.
"$cxx" -std=c++14 "${flags[@]:1}" -Wno-pessimizing-move -c include/easyexif/exif.cpp -o "$tmp/exif.o"
"$cxx" -std=c++14 "${flags[@]:1}" -isystem include -isystem include/ui -isystem src/viewer \
    -c src/render/opengl.cpp -o "$tmp/ui.o"
"$cc" "${flags[@]}" -Iinclude -I"$tmp" -Iinclude/webp -ffunction-sections -Wl,--gc-sections \
    "$entry" src/cJSON.c "$tmp/heic.o" "$tmp/ui.o" "$tmp/exif.o" "${webp[@]}" "${ldflags[@]}" -lX11 -lGL -lstdc++ -lm $(pkg-config --libs dav1d) -o "$out"
if [[ $entry == tests/linux.c ]]; then
    "$cc" "${flags[@]}" tests/viewer.c -o bin/viewer_tests
    bin/viewer_tests
    "$cc" "${flags[@]}" tests/preferences.c -lm -o bin/preferences_tests
    bin/preferences_tests
    "$out"
fi
