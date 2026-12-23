# Build the comparison for this PC and run it on several processors: every translated function against a plain reading
# of the original. MODE=--results also has every function give its results, wanted or not.
export PATH=/c/msys64/clang64/bin:/c/msys64/usr/bin:$PATH
cd "$(dirname "$0")/.." && mkdir -p build/port/host build/port/gen_host
python -B port/translate.py '!ignore_Assets_and_Testing/Guitar Hero II (USA).iso' build/port/gen_host --all $MODE > build/port/translate_host.log 2>&1 || { tail -3 build/port/translate_host.log; exit 1; }
GP=$(cat build/port/gp.txt)
one() {
    o=build/port/host/$(basename "$1" .c).o
    [ -f "$o" ] && [ "$o" -nt "$1" ] && [ "$o" -nt port/ps2.h ] && [ "$o" -nt build/port/gen_host/calls.h ] && return 0
    clang -O1 -DPS2_HOST -DGP_VALUE=$GP -fno-strict-aliasing -fwrapv -Xclang -no-enable-noundef-analysis -ffp-contract=off -frounding-math -w -Iport -Ibuild/port/gen_host -c "$1" -o "$o"
}
export -f one; export GP
(echo port/check.c; echo port/strings.c; echo port/ahead.c; ls build/port/gen_host/*.c) | xargs -P 14 -I{} bash -c 'one {}' || exit 1
echo 'unsigned char* ps2_base;' > build/port/host/base.c && clang -c build/port/host/base.c -o build/port/host/base.o
clang -Wl,--stack,8388608 build/port/host/*.o -o build/port/host/check.exe || exit 1
seq 0 9 | xargs -P 10 -I{} timeout ${LIMIT:-50} build/port/host/check.exe {} 10 ${ROUNDS:-12} > build/port/check.log 2>&1
grep PART build/port/check.log; grep -c BAD build/port/check.log; grep "BAD\|STRAY" build/port/check.log | head -${SHOW:-30}
