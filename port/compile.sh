# Compile the translated game for the Xbox, all processors at once. Unchanged parts are kept.
export NXDK_DIR=/c/nxdk PATH=/c/msys64/clang64/bin:/c/msys64/usr/bin:/c/nxdk/bin:$PATH
cd "$(dirname "$0")/.." && mkdir -p build/port/obj && export OPT="${OPT:--O2}"
python -B port/shaders.py || exit 1
one() {
    case $1 in */code_*) OPT=${SMALL:--Os};; esac # most of the game's code runs once a picture, and waiting for it to come costs more than running it
    o=build/port/obj/$(basename "$1" .c).obj
    if [ -f "$o" ] && [ "$o" -nt "$1" ] && [ "$o" -nt port/compile.sh ] && [ "$o" -nt port/ps2.h ] && [ "$o" -nt port/gpu.h ] && [ "$o" -nt build/port/programs.h ] && [ "$o" -nt build/port/gen/functions.h ] && [ "$o" -nt build/port/gen/calls.h ]; then return 0; fi
    /c/nxdk/bin/nxdk-cc -DXBOX $OPT -march=pentium3 -mfpmath=sse -fno-strict-aliasing -fno-math-errno -fwrapv -fno-delete-null-pointer-checks -Xclang -no-enable-noundef-analysis -ffp-contract=off -ffunction-sections \
        $([ "$1" = port/memory.c ] && echo -fno-builtin) -w -Iport -Ibuild/port -Ibuild/port/gen -I/c/nxdk/lib/pbkit -c "$1" -o "$o" 2> "$o.log" || { echo "FAILED $1"; grep -m3 error "$o.log"; return 1; }
}
export -f one
for o in build/port/obj/code_*.obj; do [ -f build/port/gen/$(basename $o .obj).c ] || rm -f $o $o.log; done
(ls build/port/gen/*.c; ls port/strings.c port/ahead.c port/kernel.c port/graphics.c port/gpu.c port/remote.c port/record.c port/memory.c port/audio.c port/xbox.c) | xargs -P 14 -I{} bash -c 'one {}'
for f in port/sound.cpp src/synth/spu.cpp src/synth/reverb.cpp; do
    o=build/port/obj/$(basename $f .cpp).obj
    [ -f $o ] && [ $o -nt $f ] && [ $o -nt port/sound.h ] && [ $o -nt src/synth/spu.h ] && [ $o -nt src/synth/reverb.h ] || /c/nxdk/bin/nxdk-cxx -DXBOX -std=c++20 $OPT -march=pentium3 -mfpmath=sse -fms-compatibility-version=19.29 \
        -w -Iport -Isrc -c $f -o $o || echo "FAILED $f"
done
