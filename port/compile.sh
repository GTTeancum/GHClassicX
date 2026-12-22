# Compile the translated game for the Xbox, all processors at once. Unchanged parts are kept.
export NXDK_DIR=/c/nxdk PATH=/c/msys64/clang64/bin:/c/msys64/usr/bin:/c/nxdk/bin:$PATH
cd "$(dirname "$0")/.." && mkdir -p build/port/obj && export OPT="${OPT:--O2}"
python -B port/shaders.py
one() {
    o=build/port/obj/$(basename "$1" .c).obj
    if [ -f "$o" ] && [ "$o" -nt "$1" ] && [ "$o" -nt port/ps2.h ] && [ "$o" -nt port/gpu.h ] && [ "$o" -nt build/port/gen/functions.h ]; then return 0; fi
    /c/nxdk/bin/nxdk-cc -DXBOX $OPT -march=pentium3 -mfpmath=sse -fno-strict-aliasing -fwrapv -ffp-contract=off -frounding-math \
        -w -Iport -Ibuild/port -Ibuild/port/gen -I/c/nxdk/lib/pbkit -c "$1" -o "$o" 2> "$o.log" || { echo "FAILED $1"; grep -m3 error "$o.log"; return 1; }
}
export -f one
(ls build/port/gen/*.c; ls port/strings.c port/kernel.c port/graphics.c port/gpu.c port/xbox.c) | xargs -P 14 -I{} bash -c 'one {}'
