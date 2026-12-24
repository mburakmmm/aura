#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
./scripts/build_skia.sh
SKIA="$ROOT/third_party/skia-m151"
LIBDIR="$(find "$SKIA" -name libskia.a -o -name skia.lib | head -n 1)"
if [ -z "$LIBDIR" ]; then
  echo "libskia bulunamadi" >&2
  exit 1
fi
LIBDIR="$(dirname "$LIBDIR")"
OS="$(uname -s)"
OUT="$ROOT/native/libaura_host.dylib"
mkdir -p "$ROOT/native/plugins"
case "$OS" in
  Darwin)
    clang -fno-objc-arc -dynamiclib -o "$ROOT/native/plugins/libaura_probe.dylib" "$ROOT/native/plugins/probe.c"
    clang -fno-objc-arc -dynamiclib -o "$ROOT/native/plugins/libaura_probe_partial.dylib" "$ROOT/native/plugins/probe_partial.c"
    clang -fno-objc-arc -c -I "$ROOT/native/skia" -I "$ROOT/native/host" -o "$ROOT/native/macos/aura_macos.o" "$ROOT/native/macos/aura_macos.m"
    clang -c -I "$ROOT/native/host" -o "$ROOT/native/host/plugin.o" "$ROOT/native/host/plugin.c"
    clang -c -I "$ROOT/native/host" -o "$ROOT/native/host/listing.o" "$ROOT/native/host/listing.c"
    # ADR-035: Metal'li Skia ağacı varsa (scripts/build_skia_macos_metal.sh) onunla derle ve bağla.
    # AURA_SKIA=raster eski hazır arşivi zorlar. Çalışma zamanı kipi AURA_RENDERER ile seçilir.
    GPU_FLAGS=""
    GPU_OBJ=""
    SKIA_INC="$SKIA"
    METAL_SRC="${AURA_SKIA_SRC:-$ROOT/third_party/skia-src-m151}"
    METAL_OUT="$METAL_SRC/out/macos-arm64-metal"
    if [ "${AURA_SKIA:-metal}" != "raster" ] && [ -f "$METAL_OUT/libskia.a" ]; then
      SKIA_INC="$METAL_SRC"
      LIBDIR="$METAL_OUT"
      GPU_FLAGS="-DNDEBUG -DAURA_GPU_METAL -DSK_GANESH -DSK_METAL -DSK_CODEC_DECODES_BMP -DSK_CODEC_DECODES_WBMP -DSK_ENABLE_PRECOMPILE -DSK_ASSUME_GL=1 -DSK_DISABLE_TRACING -DSK_USE_PERFETTO -DSK_ENABLE_API_AVAILABLE"
      # shellcheck disable=SC2086
      clang++ -std=c++17 -fobjc-arc $GPU_FLAGS -c -I "$SKIA_INC" -I "$ROOT/native/skia" -o "$ROOT/native/skia/paint_metal.o" "$ROOT/native/skia/paint_metal.mm"
      GPU_OBJ="$ROOT/native/skia/paint_metal.o"
    fi
    # shellcheck disable=SC2086
    clang++ -std=c++17 $GPU_FLAGS -c -I "$SKIA_INC" -I "$ROOT/native/skia" -I "$ROOT/native/mobile" -o "$ROOT/native/skia/paint.o" "$ROOT/native/skia/paint.cc"
    clang -c -I "$ROOT/native/mobile" -o "$ROOT/native/mobile/storage.o" "$ROOT/native/mobile/storage.c"
    # shellcheck disable=SC2086
    clang++ -fno-objc-arc -dynamiclib \
      -framework Cocoa -framework CoreGraphics -framework CoreVideo -framework CoreText -framework Metal -framework Foundation -framework QuartzCore \
      -install_name "$OUT" \
      -o "$OUT" \
      "$ROOT/native/macos/aura_macos.o" \
      "$ROOT/native/skia/paint.o" \
      $GPU_OBJ \
      "$ROOT/native/mobile/storage.o" \
      "$ROOT/native/host/plugin.o" \
      "$ROOT/native/host/listing.o" \
      "$LIBDIR/libskia.a" \
      "$LIBDIR/libpng.a" \
      "$LIBDIR/libjpeg.a" \
      "$LIBDIR/libwebp.a" \
      "$LIBDIR/libzlib.a" \
      "$LIBDIR/libfreetype2.a" \
      "$LIBDIR/libharfbuzz.a" \
      "$LIBDIR/libicu.a" \
      "$LIBDIR/libexpat.a" \
      "$LIBDIR/libskunicode_icu.a" \
      "$LIBDIR/libskunicode_core.a" \
      "$LIBDIR/libskcms.a" \
      "$LIBDIR/libskshaper.a"
    ;;
  Linux)
    clang -fPIC -shared -o "$ROOT/native/plugins/libaura_probe.dylib" "$ROOT/native/plugins/probe.c"
    clang -fPIC -shared -o "$ROOT/native/plugins/libaura_probe_partial.dylib" "$ROOT/native/plugins/probe_partial.c"
    PROTO="$(pkg-config --variable=pkgdatadir wayland-protocols 2>/dev/null || echo /usr/share/wayland-protocols)"
    wayland-scanner client-header "$PROTO/stable/xdg-shell/xdg-shell.xml" "$ROOT/native/linux/xdg-shell-client-protocol.h"
    wayland-scanner private-code "$PROTO/stable/xdg-shell/xdg-shell.xml" "$ROOT/native/linux/xdg-shell-protocol.c"
    wayland-scanner client-header "$PROTO/unstable/text-input/text-input-unstable-v3.xml" "$ROOT/native/linux/text-input-unstable-v3-client-protocol.h"
    wayland-scanner private-code "$PROTO/unstable/text-input/text-input-unstable-v3.xml" "$ROOT/native/linux/text-input-unstable-v3-protocol.c"
    WL_CFLAGS="$(pkg-config --cflags wayland-client wayland-cursor xkbcommon x11 dbus-1)"
    clang -fPIC -c -I "$ROOT/native/host" -o "$ROOT/native/host/plugin.o" "$ROOT/native/host/plugin.c"
    clang -fPIC -c -I "$ROOT/native/host" -o "$ROOT/native/host/listing.o" "$ROOT/native/host/listing.c"
    clang -fPIC -c -I "$ROOT/native/host" -o "$ROOT/native/host/queue.o" "$ROOT/native/host/queue.c"
    # shellcheck disable=SC2086
    clang -fPIC -c $WL_CFLAGS -I "$ROOT/native/linux" -o "$ROOT/native/linux/xdg-shell-protocol.o" "$ROOT/native/linux/xdg-shell-protocol.c"
    # shellcheck disable=SC2086
    clang -fPIC -c $WL_CFLAGS -I "$ROOT/native/linux" -o "$ROOT/native/linux/text-input-unstable-v3-protocol.o" "$ROOT/native/linux/text-input-unstable-v3-protocol.c"
    clang++ -std=c++17 -fPIC -c \
      -I "$SKIA" -I "$ROOT/native/skia" -I "$ROOT/native/host" -I "$ROOT/native/linux" \
      $WL_CFLAGS \
      -o "$ROOT/native/linux/aura_linux.o" "$ROOT/native/linux/aura_linux.cc"
    clang++ -std=c++17 -fPIC -c -I "$SKIA" -I "$ROOT/native/skia" -I "$ROOT/native/mobile" -o "$ROOT/native/skia/paint.o" "$ROOT/native/skia/paint.cc"
    clang -fPIC -c -I "$ROOT/native/mobile" -o "$ROOT/native/mobile/storage.o" "$ROOT/native/mobile/storage.c"
    # shellcheck disable=SC2086
    clang++ -fPIC -shared \
      -o "$OUT" \
      "$ROOT/native/linux/aura_linux.o" \
      "$ROOT/native/linux/xdg-shell-protocol.o" \
      "$ROOT/native/linux/text-input-unstable-v3-protocol.o" \
      "$ROOT/native/skia/paint.o" \
      "$ROOT/native/mobile/storage.o" \
      "$ROOT/native/host/plugin.o" \
      "$ROOT/native/host/listing.o" \
      "$ROOT/native/host/queue.o" \
      -Wl,--start-group \
      "$LIBDIR/libskia.a" \
      "$LIBDIR/libpng.a" \
      "$LIBDIR/libjpeg.a" \
      "$LIBDIR/libwebp.a" \
      "$LIBDIR/libzlib.a" \
      "$LIBDIR/libfreetype2.a" \
      "$LIBDIR/libharfbuzz.a" \
      "$LIBDIR/libicu.a" \
      "$LIBDIR/libexpat.a" \
      "$LIBDIR/libskunicode_icu.a" \
      "$LIBDIR/libskunicode_core.a" \
      "$LIBDIR/libskcms.a" \
      "$LIBDIR/libskshaper.a" \
      -Wl,--end-group \
      $(pkg-config --libs wayland-client wayland-cursor xkbcommon x11 dbus-1 fontconfig) \
      -lrt -ldl -lpthread -lm
    ;;
  MINGW*|MSYS*|CYGWIN*)
    export MSYS_NO_PATHCONV=1
    export MSYS2_ARG_CONV_EXCL='*'
    win_path() {
      if command -v cygpath >/dev/null 2>&1; then
        cygpath -m "$1"
      else
        printf '%s\n' "$1"
      fi
    }
    WROOT="$(win_path "$ROOT")"
    WSKIA="$(win_path "$SKIA")"
    WLIBDIR="$(win_path "$LIBDIR")"
    WOUT="$(win_path "$OUT")"
    WDEF="$(win_path "$ROOT/native/windows/aura_host.def")"
    mkdir -p "$ROOT/native/build"
    WBUILD="$(win_path "$ROOT/native/build")/"
    if ! command -v cl >/dev/null 2>&1; then
      echo "Windows kabugu MSVC cl ister" >&2
      exit 1
    fi
    cl /nologo /LD "/Fe$(win_path "$ROOT/native/plugins/libaura_probe.dylib")" "/Fo$WBUILD" "$WROOT/native/plugins/probe.c"
    cl /nologo /LD "/Fe$(win_path "$ROOT/native/plugins/libaura_probe_partial.dylib")" "/Fo$WBUILD" "$WROOT/native/plugins/probe_partial.c"
    resolve_lib() {
      base="$1"
      if [ -f "$LIBDIR/${base}.lib" ]; then
        printf '%s.lib' "$base"
        return 0
      fi
      if [ -f "$LIBDIR/lib${base}.lib" ]; then
        printf 'lib%s.lib' "$base"
        return 0
      fi
      echo "skia kutuphanesi yok: $base" >&2
      ls -la "$LIBDIR" >&2 || true
      return 1
    }
    cl /nologo /std:c++20 /EHsc /MT /LD /utf-8 \
      "/I$WSKIA" "/I$WROOT/native/skia" "/I$WROOT/native/host" "/I$WROOT/native/mobile" \
      "/Fo$WBUILD" "/Fe$WOUT" \
      "$WROOT/native/windows/aura_windows.cc" \
      "$WROOT/native/skia/paint.cc" \
      "$WROOT/native/mobile/storage.c" \
      "$WROOT/native/host/plugin.c" \
      "$WROOT/native/host/listing.c" \
      "$WROOT/native/host/queue.c" \
      /link "/DEF:$WDEF" "/LIBPATH:$WLIBDIR" \
      "$(resolve_lib skia)" \
      "$(resolve_lib png)" \
      "$(resolve_lib jpeg)" \
      "$(resolve_lib webp)" \
      "$(resolve_lib zlib)" \
      "$(resolve_lib freetype2)" \
      "$(resolve_lib harfbuzz)" \
      "$(resolve_lib icu)" \
      "$(resolve_lib expat)" \
      "$(resolve_lib skunicode_icu)" \
      "$(resolve_lib skunicode_core)" \
      "$(resolve_lib skcms)" \
      "$(resolve_lib skshaper)" \
      ole32.lib oleaut32.lib uuid.lib user32.lib gdi32.lib dwmapi.lib shell32.lib advapi32.lib \
      uiautomationcore.lib dwrite.lib windowscodecs.lib shlwapi.lib
    ;;
  *)
    echo "desteklenmeyen isletim sistemi: $OS" >&2
    exit 1
    ;;
esac
echo "kabuk hazir: $OUT"
