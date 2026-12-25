#!/bin/sh
# Usage: scripts/shot.sh out.png [extra DAW.exe switches]. Builds nothing; run it after ninja -C build-win.
o=$(readlink -f "$(dirname "$1")")/$(basename "$1" .png); shift; b=${BUILD:-build-win}
cd "$(dirname "$0")/../$b" && flock -o /tmp/wine.lock timeout 180 winrun DAW.exe --shot "Z:$(echo "$o.bmp" | tr / '\\')" "$@"; c=$?
python3 -c "import sys;from PIL import Image;Image.open(sys.argv[1]+'.bmp').convert('RGB').save(sys.argv[1]+'.png')" "$o" && rm -f "$o.bmp"; exit $c
