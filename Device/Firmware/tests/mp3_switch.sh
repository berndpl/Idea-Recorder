#!/usr/bin/env bash
# The build setting for the optional MP3 encoder (REQ-ENC-4, REQ-ENC-6), with the stand-in from tests/fixtures.
# Works in external/mp3_encoder and refuses to run if a real encoder is there. Takes a few minutes.
set -uo pipefail
cd "$(dirname "$0")/.."
folder=external/mp3_encoder
[[ ! -e $folder ]] || { echo "$folder exists; not touched. Test not run."; exit 2; }
trap 'rm -rf "$folder" build-release-mp3; rmdir external 2> /dev/null' EXIT
chapter="Optional: smaller audio files with MP3"
bad=0
check() { if [[ $1 == 0 ]]; then echo "ok   $2"; else echo "FAIL $2"; bad=1; fi; }
stops() {  # the build must fail, say why and name the chapter (CMake wraps lines, so spaces are evened out)
  out=$(tools/build.sh release mp3 2>&1) && { check 1 "$1"; return; }
  tr -s ' \n' ' ' <<< "$out" | grep -qF "$2" && tr -s ' \n' ' ' <<< "$out" | grep -qF "$chapter"
  check $? "$1"
}
stops "missing encoder" "there is no encoder"
mkdir -p "$folder" && cp tests/fixtures/mp3_encoder/* "$folder"
echo "stand-in 0.9" > "$folder/encoder.txt"
stops "other version" "holds \"stand-in 0.9\""
cp tests/fixtures/mp3_encoder/encoder.txt "$folder"
out=$(tools/build.sh release mp3 2>&1)
check $? "right version builds"
grep -qx "MP3 encoder: stand-in 1.0" <<< "$out"
check $? "build output names the encoder"
out=$(tools/mp3/tone.sh 2>&1)
[[ $? == 1 ]] && grep -q "copy is silent" <<< "$out" && grep -q " 5\.[01]" <<< "$out"
check $? "the tone check decodes the copy and notices that the stand-in is silent"
exit $bad
