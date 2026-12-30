#!/usr/bin/env bash
# Builds one image for the reference board: tools/build.sh dev|release|selftest [mp3]
# Needs ESP-IDF v6.1.1, activated in this shell (". export.sh") or set up in .tools/ of this project or a folder above.
# The result is in build-dev/, build-release/ or build-selftest/. Never touches a device.
set -euo pipefail
cd "$(dirname "$0")/.."
variant=${1:-}
[[ $variant == dev || $variant == release || $variant == selftest ]] || { echo "Usage: tools/build.sh dev|release|selftest [mp3]"; exit 2; }
out=build-$variant
defaults="sdkconfig.defaults;sdkconfig.$variant"
if [[ ${2:-} == mp3 ]]; then
  out=$out-mp3
  mkdir -p "$out"
  echo "CONFIG_RECORDER_MP3=y" > "$out/sdkconfig.mp3"
  defaults="$defaults;$out/sdkconfig.mp3"
elif [[ -n ${2:-} ]]; then
  echo "Unknown option: $2"; exit 2
fi
if ! command -v idf.py > /dev/null; then
  folder=$PWD
  while [[ $folder != / && ! -f $folder/.tools/env.sh ]]; do folder=$(dirname "$folder"); done
  [[ $folder != / ]] || { echo "ESP-IDF v6.1.1 is not active in this shell. Run its export script first."; exit 1; }
  # shellcheck disable=SC1091
  . "$folder/.tools/env.sh"
fi
found=$(idf.py --version | grep -Eo 'v[0-9]+\.[0-9]+(\.[0-9]+)?' | head -1)
[[ $found == v6.1.1 ]] || { echo "This project needs ESP-IDF v6.1.1, but found ${found:-none}."; exit 1; }
# The settings always come from the files above; an old sdkconfig would hide a change in them.
rm -f "$out/sdkconfig"
source=$(python3 tools/size_gate.py --source)
idf.py -B "$out" -DSDKCONFIG="$out/sdkconfig" -DSDKCONFIG_DEFAULTS="$defaults" reconfigure build   # reconfigure finds new source files
python3 tools/size_gate.py "$out" "$source"
