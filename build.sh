#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mode=${1:-Release}
case "$mode" in Debug|Release) ;; *) echo "Use Debug or Release" >&2; exit 2;; esac
: "${VITASDK:?Set VITASDK}"
export PATH="$VITASDK/bin:$PATH"
for tool in cmake ctest ninja c++ arm-vita-eabi-g++ sha256sum node python ffmpeg; do
  command -v "$tool" >/dev/null || { echo "Missing $tool" >&2; exit 1; }
done
for file in share/vita.toolchain.cmake arm-vita-eabi/include/vita2d.h; do
  [[ -f $VITASDK/$file ]] || { echo "Missing $file" >&2; exit 1; }
done
python -c "import playwright.sync_api"
command -v magick >/dev/null || command -v convert >/dev/null
mkdir -p build/assets
node tools/export.cjs
python tools/media.py
python tools/stage.py
python tools/rescue.py
python tools/bin_entry.py
python tools/kiln.py
python tools/effects.py
root="build/$mode"
cmake -S . -B "$root/host" -G Ninja -DCMAKE_BUILD_TYPE="$mode"
cmake --build "$root/host" --parallel
ctest --test-dir "$root/host" --output-on-failure
cmake -S . -B "$root/arm" -G Ninja -DCMAKE_BUILD_TYPE="$mode" -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake"
cmake --build "$root/arm" --parallel
vpk=block-puzzle-torture-vita-v1.0.0.vpk
mkdir -p dist
python tools/validate.py "$root/arm/$vpk"
cp "$root/arm/$vpk" "dist/$vpk"
(cd dist && sha256sum "$vpk" > SHA256SUMS.txt && sha256sum -c SHA256SUMS.txt)
