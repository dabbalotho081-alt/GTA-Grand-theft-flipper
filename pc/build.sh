#!/bin/sh
# Builds GTF for Windows (build/GTF.exe) and the web (build/gtf.html, one self-contained page).
# Needs Python 3 and Zig (pip install ziglang works: ZIG="python3 -m ziglang").
set -e
cd "$(dirname "$0")"
ZIG=${ZIG:-zig}
SRC="src/core.c src/gfx.c src/world.c src/story.c src/audio.c src/hud.c src/game.c src/mesh.c src/city.c src/models.c src/render3d.c src/shaders.c src/nav.c src/inflate.c ../gtf_map_data.c ../gtf_cars.c build/assets.c"
FLAGS="-O2 -Isrc -std=c11 -Wall -Wno-unused-function"

mkdir -p build
python3 -I tools/embed.py build/assets.c

echo "Windows..."
$ZIG cc -target x86_64-windows-gnu $FLAGS platform/win32.c platform/gl.c $SRC -o build/GTF.exe \
    -lgdi32 -lwinmm -luser32 -lopengl32 -Wl,--subsystem,windows -s
rm -f build/GTF.pdb build/GTF.lib

echo "Web..."
$ZIG cc -target wasm32-freestanding $FLAGS -DGTF_WEB -DGTF_FREESTANDING -mbulk-memory -fno-builtin-memset \
    -nostdlib -Wl,--no-entry -Wl,--export-memory -Wl,--strip-all -Wl,-z,stack-size=1048576 \
    platform/web.c $SRC -o build/gtf.wasm
python3 -I tools/pack_web.py web/shell.html build/gtf.wasm build/gtf.html
ls -la build/GTF.exe build/gtf.html
