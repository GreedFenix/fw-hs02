#!/usr/bin/env bash
# Renders every colour screen (EN + RU) with the production drawing code into one HTML page.
#   tools/hs02-wasm-preview/render_gallery.sh [out.html]   (default: web/generated/gallery.html)
# Needs: g++ and python3 (no Pillow, no Emscripten).
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
here="$root/tools/hs02-wasm-preview"
out="${1:-$here/web/generated/gallery.html}"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

# 1) Generated EN font tables, as in render_docs.sh (bdflib is only needed for CJK, so stub it).
mkdir -p "$work/stubs/bdflib" "$root/source/Core/Gen" "$(dirname "$out")"
printf 'class _F(dict):\n    pass\ndef read_bdf(f): return _F()\n' > "$work/stubs/bdflib/reader.py"
printf 'class Font: pass\nclass Glyph: pass\n' > "$work/stubs/bdflib/model.py"
touch "$work/stubs/bdflib/__init__.py"
python3 -c "import bdflib" 2>/dev/null && stub="" || stub="$work/stubs"
echo '#include <configuration.h>' | g++ -x c++ -dM -E -DMODEL_HS02A -DMODEL_HS02 -I"$root/source/Core/BSP/Fnirsi" - > "$root/source/Core/Gen/macros.txt"
PYTHONPATH="$stub" python3 "$root/Translations/make_translation.py" --macros "$root/source/Core/Gen/macros.txt" \
  -o "$root/source/Core/Gen/Translation.EN.cpp" --output-pickled "$work/EN.pickle" \
  --small-font default_12x16 --large-font default_24x32 EN > "$work/gen.log" 2>&1 || { cat "$work/gen.log" >&2; exit 1; }

# 2) Build and run once per UI language (1 = Russian, 2 = English).
g++ -std=c++17 -O1 -DMODEL_HS02 -DMODEL_HS02A \
  -I"$here/src" -I"$here/host_include" \
  -I"$root/source/Core/BSP/Fnirsi" -I"$root/source/Core/Inc" -I"$root/source/Core/Drivers" \
  "$here/native/render_gallery.cpp" -o "$work/render"
mkdir -p "$work/ru" "$work/en"
"$work/render" "$work/ru" 1
"$work/render" "$work/en" 2

# 3) Assemble the page.
python3 "$here/native/make_gallery.py" "$work" "$out"
echo "Wrote $out"
