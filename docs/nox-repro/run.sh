#!/bin/sh
# Kullanım: docs/nox-repro/run.sh [saniye]
# Her repro'yu derler, saniye sınırıyla çalıştırır ve sonucu yazar.
# Yalnız kendi başlattığı süreci sonlandırır.
set -u
LIMIT="${1:-20}"
HERE="$(cd "$(dirname "$0")" && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
echo "noxc: $(noxc --version 2>&1 | head -1)"

run_limited() {
  "$@" > "$TMP/out" 2>&1 &
  pid=$!
  i=0
  while [ "$i" -lt "$LIMIT" ]; do
    if ! kill -0 "$pid" 2>/dev/null; then
      wait "$pid"; rc=$?
      printf 'bitti rc=%s: ' "$rc"; head -2 "$TMP/out" | tr '\n' ' '; echo
      return
    fi
    sleep 1; i=$((i + 1))
  done
  kill -9 "$pid" 2>/dev/null
  printf 'ASKIDA (%ss sonra durduruldu): ' "$LIMIT"; head -2 "$TMP/out" | tr '\n' ' '; echo
}

for name in dict_cycle_exit list_cycle_exit dict_no_cycle_exit destructor_doc generic_base isinstance_missing; do
  printf '%-22s ' "$name"
  if noxc build "$HERE/$name.nox" -o "$TMP/$name.bin" > "$TMP/build.log" 2>&1; then
    run_limited "$TMP/$name.bin"
  else
    printf 'derleme hatası: '; head -1 "$TMP/build.log"
  fi
done

if noxc build "$HERE/delete_scaling.nox" -o "$TMP/delete_scaling.bin" > /dev/null 2>&1; then
  echo "silme ölçeği (kullanıcı CPU saniyesi, n = 5000 / 10000 / 20000):"
  for op in none del pop discard ordered; do
    printf '  %-8s' "$op"
    for n in 5000 10000 20000; do
      t=$( { /usr/bin/time -p "$TMP/delete_scaling.bin" "$op" "$n" > /dev/null; } 2>&1 | awk '/^user/ {print $2}')
      printf ' %s' "$t"
    done
    echo
  done
fi
