#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
[[ ! -L build ]] || exit 1
for path in build/{Release,Debug}/{arm,host} build/vita; do
  [[ ! -L ${path%/*} && -f $path/CMakeCache.txt ]] || continue
  grep -Fxq "CMAKE_HOME_DIRECTORY:INTERNAL=$PWD" "$path/CMakeCache.txt" && rm -rf -- "$path"
done
exit 0
