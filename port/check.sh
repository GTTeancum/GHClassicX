# Build the comparison for this PC and run it on several processors.
export PATH=/c/msys64/clang64/bin:/c/msys64/usr/bin:$PATH
cd "$(dirname "$0")/.." && mkdir -p build/port/host
GP=$(cat build/port/gp.txt)
one() {
    o=build/port/host/$(basename "$1" .c).o
    [ -f "$o" ] && [ "$o" -nt "$1" ] && [ "$o" -nt port/ps2.h ] && [ "$o" -nt build/port/gen/functions.h ] && return 0
    clang -O1 -DPS2_HOST -DGP_VALUE=$GP -fno-strict-aliasing -fwrapv -ffp-contract=off -frounding-math -w -Iport -Ibuild/port/gen -c "$1" -o "$o"
}
export -f one; export GP
(echo port/check.c; echo port/strings.c; ls build/port/gen/*.c) | xargs -P 14 -I{} bash -c 'one {}' || exit 1
echo 'unsigned char* ps2_base;' > build/port/host/base.c && clang -c build/port/host/base.c -o build/port/host/base.o
clang -Wl,--stack,8388608 build/port/host/*.o -o build/port/host/check.exe || exit 1
seq 0 9 | xargs -P 10 -I{} timeout 50 build/port/host/check.exe {} 10 ${ROUNDS:-12} > build/port/check.log 2>&1
grep PART build/port/check.log; grep -c BAD build/port/check.log; grep "BAD\|STRAY" build/port/check.log | head -${SHOW:-30}
