# Build and run GH2's code on this PC, without a screen.  pc.sh [seconds] [steps, see pc.c]
export PATH=/c/msys64/clang64/bin:/c/msys64/usr/bin:$PATH
cd "$(dirname "$0")/.." && mkdir -p build/port/pc
one() {
    o=build/port/pc/$(basename "$1" .c).o
    [ -f "$o" ] && [ "$o" -nt "$1" ] && [ "$o" -nt port/ps2.h ] && [ "$o" -nt port/runtime.h ] && [ "$o" -nt build/port/gen/functions.h ] && return 0
    clang -O1 -DPS2_HOST -fno-strict-aliasing -fwrapv -Xclang -no-enable-noundef-analysis -ffp-contract=off -frounding-math -w -Iport -Ibuild/port -Ibuild/port/gen -c "$1" -o "$o"
}
export -f one
(ls port/kernel.c port/strings.c port/ahead.c port/graphics.c port/remote.c port/saves.c port/games.c port/pc.c; ls build/port/gen/*.c) | xargs -P 14 -I{} bash -c 'one {}' || exit 1
for f in port/sound.cpp src/synth/spu.cpp src/synth/reverb.cpp; do clang++ -O1 -std=c++20 -DPS2_HOST -w -Iport -Isrc -c $f -o build/port/pc/$(basename $f .cpp).o || exit 1; done
clang++ -Wl,--stack,16777216,--image-base,0x140000000,--disable-dynamicbase build/port/pc/*.o -o build/port/pc/gh2.exe || exit 1
[ "$1" = build ] && exit 0
LOG=${LOG:-build/port/pc.log}
timeout ${LIMIT:-60} build/port/pc/gh2.exe ${1:-15} $2 > $LOG 2>&1
echo "exit $?"; tail -${LINES_SHOWN:-60} $LOG | cut -c1-200
