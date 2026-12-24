#!/bin/sh
# ADR-035 P3: GPU yüzeyi kaynak ömrü ve bellek testi. Yalnız macOS arm64 ve Metal'li Skia ağacı varsa çalışır.
set -eu
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
METAL_SRC="${AURA_SKIA_SRC:-$ROOT/third_party/skia-src-m151}"
METAL_OUT="$METAL_SRC/out/macos-arm64-metal"
if [ "$(uname -s)" != "Darwin" ] || [ ! -f "$METAL_OUT/libskia.a" ]; then
  echo "gpu native test atlandi: Metal'li Skia ağacı yok (scripts/build_skia_macos_metal.sh)"
  exit 0
fi
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
GPU_FLAGS="-DNDEBUG -DAURA_GPU_METAL -DSK_GANESH -DSK_METAL -DSK_CODEC_DECODES_BMP -DSK_CODEC_DECODES_WBMP -DSK_ENABLE_PRECOMPILE -DSK_ASSUME_GL=1 -DSK_DISABLE_TRACING -DSK_USE_PERFETTO -DSK_ENABLE_API_AVAILABLE"
INC="-I $METAL_SRC -I $ROOT/native/skia -I $ROOT/native/mobile"
# shellcheck disable=SC2086
clang++ -std=c++17 $GPU_FLAGS $INC -c -o "$TMP/paint.o" "$ROOT/native/skia/paint.cc"
# shellcheck disable=SC2086
clang++ -std=c++17 -fobjc-arc $GPU_FLAGS $INC -c -o "$TMP/paint_metal.o" "$ROOT/native/skia/paint_metal.mm"
# shellcheck disable=SC2086
clang++ -std=c++17 $INC -c -o "$TMP/test.o" "$ROOT/native/skia/paint_gpu_test.cc"
clang -c -I "$ROOT/native/mobile" -o "$TMP/storage.o" "$ROOT/native/mobile/storage.c"
clang++ -fno-objc-arc -framework Cocoa -framework CoreGraphics -framework CoreText -framework Metal -framework Foundation -framework QuartzCore \
  -o "$TMP/gpu_test" "$TMP/test.o" "$TMP/paint.o" "$TMP/paint_metal.o" "$TMP/storage.o" \
  "$METAL_OUT/libskia.a" "$METAL_OUT/libpng.a" "$METAL_OUT/libjpeg.a" "$METAL_OUT/libwebp.a" "$METAL_OUT/libzlib.a" \
  "$METAL_OUT/libfreetype2.a" "$METAL_OUT/libharfbuzz.a" "$METAL_OUT/libicu.a" "$METAL_OUT/libexpat.a" \
  "$METAL_OUT/libskunicode_icu.a" "$METAL_OUT/libskunicode_core.a" "$METAL_OUT/libskcms.a" "$METAL_OUT/libskshaper.a"
"$TMP/gpu_test"
