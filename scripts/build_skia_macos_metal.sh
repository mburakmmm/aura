#!/bin/sh
# ADR-035 P1: Skia m151'i Ganesh ve Metal ile macOS arm64 için kaynaktan derler.
# Çıktı: ${SKIA_SRC}/out/macos-arm64-metal/libskia.a ve bağımlı arşivler.
# Skia deposu depoya girmez (third_party/ yok sayılır).
# Hazır arşivin (scripts/build_skia.sh) GN bağımsız değişkenleri korunur; yalnız Metal eklenir.
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PIN="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["skia"])' "$ROOT/toolchain/manifest.json")"
SRC="${SKIA_SRC:-$ROOT/third_party/skia-src-$PIN}"
OUT="out/macos-arm64-metal"

if [ "$(uname -s)" != "Darwin" ] || [ "$(uname -m)" != "arm64" ]; then
  echo "bu betik yalnız macOS arm64 için" >&2
  exit 1
fi
if [ ! -d "$SRC/.git" ]; then
  git clone --depth 1 --branch "chrome/$PIN" https://skia.googlesource.com/skia.git "$SRC"
fi
cd "$SRC"
if [ ! -x bin/gn ]; then
  python3 bin/fetch-gn
fi
# tools/git-sync-deps Skia'nın tüm bağımlılıklarını çeker (birkaç GB, Google sunucusu 429 verir).
# Aura yalnız sabitlenmiş sekiz bağımlılığa ihtiyaç duyar.
SKIA_SRC="$SRC" sh "$ROOT/scripts/fetch_skia_deps.sh"
mkdir -p "$OUT"
cat > "$OUT/args.gn" <<'EOF'
is_debug = false
is_official_build = true
target_cpu = "arm64"
skia_enable_ganesh = true
skia_use_metal = true
skia_use_gl = false
skia_use_vulkan = false
skia_use_dawn = false
skia_enable_graphite = false
skia_use_system_expat = false
skia_use_system_icu = false
skia_use_system_libjpeg_turbo = false
skia_use_system_libpng = false
skia_use_system_libwebp = false
skia_use_system_zlib = false
skia_use_freetype = true
skia_use_harfbuzz = true
skia_use_system_freetype2 = false
skia_use_system_harfbuzz = false
skia_use_partition_alloc = false
skia_enable_pdf = false
skia_use_dng_sdk = false
skia_use_piex = false
skia_use_wuffs = false
skia_use_libjxl_decode = false
skia_use_libavif = false
skia_enable_skottie = false
skia_enable_svg = false
extra_cflags = ["-stdlib=libc++", "-mmacosx-version-min=11.0"]
extra_cflags_cc = ["-frtti"]
EOF
bin/gn gen "$OUT"
ninja -C "$OUT" skia skshaper skunicode_icu skunicode_core harfbuzz icu
test -f "$OUT/libskia.a"
if ! nm -gU "$OUT/libskia.a" 2>/dev/null | grep -q 'MakeMetal'; then
  echo "libskia.a içinde Metal sembolü yok" >&2
  exit 1
fi
echo "Metal sembolü: var"
echo "$SRC/$OUT/libskia.a"
