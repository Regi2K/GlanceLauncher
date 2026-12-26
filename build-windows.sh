#!/bin/sh
# Cross-compiles the portable Windows folder into dist/Glance (needs mingw-w64 and curl)
set -eu
A=x86_64-w64-mingw32; GH=https://github.com/libsdl-org
rm -rf build dist; mkdir -p build dist/Glance
for u in SDL/releases/download/release-2.32.10/SDL2-devel-2.32.10 \
         SDL_ttf/releases/download/release-2.24.0/SDL2_ttf-devel-2.24.0 \
         SDL_image/releases/download/release-2.8.12/SDL2_image-devel-2.8.12; do
  curl -fsSL -o build/pkg.tar.gz "$GH/$u-mingw.tar.gz"; tar xzf build/pkg.tar.gz -C build
done
F=""; L=""
for d in build/SDL2*/; do F="$F -I${d}$A/include/SDL2"; L="$L -L${d}$A/lib"; cp "${d}$A"/bin/*.dll dist/Glance/; done
$A-gcc -Os -s -Wall src/glance.c -o dist/Glance/glance.exe $F $L \
  -lmingw32 -lSDL2main -lSDL2 -lSDL2_ttf -lSDL2_image -lpsapi -mwindows -static-libgcc
cp -r data/. dist/Glance/; cp README.md dist/Glance/
