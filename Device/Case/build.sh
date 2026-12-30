#!/bin/zsh
# Makes the printable parts from source/ into build/ (ignored by Git). Needs OpenSCAD with the Manifold engine;
# made with version 2026.10.11 (https://openscad.org/downloads.html, development snapshot).
# The order matters: the rail inside the back is cut to fit the finished front. All of it takes about four minutes.
set -e
cd "${0:A:h}"; mkdir -p build; cp source/* build/; cd build
m=clean-skin-print-firm-fit
make() { openscad --backend=manifold -D "print_part=\"$1\"" "${@:3}" -o "$2" $m.scad }
make front-assembled $m-front-assembled.stl --export-format binstl
make none $m-rail.off -D make_rail=true
for part in back front buttons; do make $part $part.stl --export-format binstl & done
wait
ls -l {back,front,buttons}.stl
