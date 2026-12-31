#!/usr/bin/env bash
# revisar.sh 64|32 MOD.so: falla si el mod usa algo que el juego quizá no tenga (eso lo cerraba al abrir).
# Vale lo que ofrecen Geode, el juego y Android, y lo que ya usaba la 1.4.1 (64.txt y 32.txt).
# Lo nuevo de libc++ sale aquí: comprobarlo contra la libc++_shared.so del juego antes de añadirlo a la lista.
set -euo pipefail; export LC_ALL=C
A=$1; T=$NDK/toolchains/llvm/prebuilt/linux-x86_64; NM=$T/bin/llvm-nm; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
[ "$A" = 64 ] && TR=aarch64-linux-android || TR=arm-linux-androideabi
S=$T/sysroot/usr/lib/$TR/23
$NM -D --undefined-only "$2" | awk '{print $2}' | sed 's/@.*//' | sort -u > "$W/usa"
cp "$(dirname "$0")/$A.txt" "$W/todo"
for L in "$GEODE_SDK"/bin/*/Geode.android$A.so "$GEODE_SDK"/loader/include/link/android$A/*.so "$S"/lib{c,m,dl,log,GLESv2}.so; do
  # nm avisa de secciones raras en la libcocos2dcpp.so de 64 bits, pero la lee; si no leyera nada, se para
  { $NM -D --defined-only "$L" 2>/dev/null || true; } | awk 'NF>=3{print $3}' | sed 's/@.*//' > "$W/lib"
  [ -s "$W/lib" ] || { echo "no se pudo leer $L"; exit 1; }
  cat "$W/lib" >> "$W/todo"
done
sort -u "$W/todo" > "$W/hay"
[ -s "$W/usa" ] || { echo "no se pudo leer $2"; exit 1; }
comm -23 "$W/usa" "$W/hay" | "$T/bin/llvm-cxxfilt" > "$W/faltan"
echo "$A bits: $(wc -l < "$W/usa") símbolos usados, $(wc -l < "$W/faltan") nuevos sin comprobar"
cat "$W/faltan"; [ ! -s "$W/faltan" ]
