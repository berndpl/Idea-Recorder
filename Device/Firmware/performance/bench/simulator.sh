#!/usr/bin/env bash
# Scenarios of performance/scenarios.json that need no Recorder. `simulator.sh build` prepares, without argument it measures.
# The program counts card reads and refreshes and adds up their times, so its numbers do not depend on this computer.
set -euo pipefail
cd "$(dirname "$0")/../.."
if [[ ${1:-} == build ]]; then
  # Old commits are measured in a worktree elsewhere, which has no .tools: take those of the main checkout.
  folder=$PWD
  while [[ $folder != / && ! -f $folder/.tools/env.sh ]]; do folder=$(dirname "$folder"); done
  [[ $folder != / ]] || folder=$(dirname "$(git rev-parse --path-format=absolute --git-common-dir)")/$(git rev-parse --show-prefix)
  # shellcheck disable=SC1091
  if [[ -f $folder/.tools/env.sh ]]; then . "$folder/.tools/env.sh"; fi
  cmake -G Ninja -S tests -B build-host -DSANITIZE=address,undefined > /dev/null
  exec ninja -C build-host budget
fi
out=$(mktemp)
trap 'rm -f "$out"' EXIT
build-host/budget --out "$out" > /dev/null
python3 - "$out" <<'P'
import json, sys
# The program lists the start and two answers over Wi-Fi among the presses; they are no presses.
everything = {r["press"]: r for r in json.load(open(sys.argv[1]))["presses"] if r["notes"] == 1000}
others = {n: everything.pop(n) for n in ("restart_to_home", "list_first_byte", "list_first_byte_worst", "device_first_byte")}
rows = list(everything.values())
assert len(rows) == 16 and all(r["ms"] > 0 for r in [*rows, *others.values()]), "a press is missing or was not measured"
print("METRIC start", others["restart_to_home"]["ms"])
print("METRIC list", others["list_first_byte"]["ms"])
print("METRIC slowest", max(r["ms"] for r in rows))
print("METRIC average", sum(r["ms"] for r in rows) / len(rows))
print("METRIC card", sum(r["bytes_all"] for r in rows))
print("METRIC refreshes", sum(r["refreshes"] for r in rows))
P
