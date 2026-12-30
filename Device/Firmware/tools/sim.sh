#!/usr/bin/env bash
# The Recorder in a window on this Mac: tools/sim.sh [options of tools/sim/main.cpp, such as --notes 0 or --setup owner]
# Keys: see the window. Builds first if something changed. Listens on 127.0.0.1 only.
set -euo pipefail
cd "$(dirname "$0")/.."
if ! command -v ninja > /dev/null; then
  folder=$PWD
  while [[ $folder != / && ! -f $folder/.tools/env.sh ]]; do folder=$(dirname "$folder"); done
  [[ $folder != / ]] || { echo "CMake and Ninja are missing. See docs/GUIDE.md, chapter 2."; exit 1; }
  # shellcheck disable=SC1091
  . "$folder/.tools/env.sh"
fi
cmake -G Ninja -S tests -B build-host > /dev/null
ninja -C build-host recorder_sim | tail -1
exec build-host/recorder_sim "$@"
