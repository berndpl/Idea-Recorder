#!/usr/bin/env bash
# Step 5 of the MP3 chapter in docs/GUIDE.md: encodes a generated tone with external/mp3_encoder and checks the result.
set -euo pipefail
cd "$(dirname "$0")/../.."
folder=external/mp3_encoder out=out/mp3-tone
[[ -d $folder ]] || { echo "There is no encoder in $folder. See docs/GUIDE.md, chapter \"Optional: smaller audio files with MP3\"."; exit 2; }
rm -rf "${out:?}" && mkdir -p "$out"
parts=()
while IFS= read -r file; do
  part=$out/${#parts[@]}.o
  if [[ $file == *.c ]]; then clang -O2 -w -I "$folder" -c "$file" -o "$part"; else clang++ -std=c++20 -O2 -w -I . -I "$folder" -c "$file" -o "$part"; fi
  parts+=("$part")
done < <(find "$folder" third_party/minimp3 -name '*.c' -o -name '*.cpp' | sort)
clang++ -std=c++20 -O2 -Wall -Wextra -Werror -I . tools/mp3/tone.cpp "${parts[@]}" -o "$out/tone"
"$out/tone" "$out/tone.mp3"
