# Build the song converter the pack tool uses: build/dlc/song.exe
# /c/msys64/usr/bin/bash --noprofile --norc tools/dlc/build.sh [folder of linear and signalsmith-stretch]
cd "$(dirname "$0")/../.." || exit 1
export PATH=/c/msys64/clang64/bin:/c/msys64/usr/bin:$PATH
STRETCH=${1:-build/installer/deps} out=build/dlc
mkdir -p $out/obj $out/include; export TMP="$(cygpath -w $PWD/$out)" TEMP="$(cygpath -w $PWD/$out)"
python installer/headers.py $out/include || exit 1
export INC="-Iinstaller -Iinstaller/shim -I$out/include -Isrc -isystem $STRETCH/linear/include -isystem $STRETCH/signalsmith-stretch/include"
# Everything again when a header the charts share is newer.
[ -z "$(find src/custom src/formats src/milo src/disc installer -name '*.h' -newer $out/song.exe 2>/dev/null)" ] && [ -f $out/song.exe ] || rm -f $out/obj/*.o
one() { o=build/dlc/obj/$(echo $1 | tr '/' '_').o; [ -f $o ] && [ $o -nt $1 ] && [ $o -nt src/custom/stage/parts.h ] || clang++ -DUNICODE -D_UNICODE -std=c++20 -O2 -Wall -Wno-unused-function $INC -c $1 -o $o; }
export -f one
SOURCES="tools/dlc/song.cpp installer/slowed.cpp src/formats/midi.cpp src/formats/dtb.cpp src/formats/dtb_text.cpp src/disc/crypt.cpp src/milo/milo.cpp src/custom/lipsync.cpp
 src/custom/gh2_chart.cpp src/custom/chart.cpp src/custom/chart_rules.cpp src/custom/notes_chart.cpp src/custom/notes_mid.cpp src/custom/text.cpp
 src/custom/stage/band.cpp src/custom/stage/stage.cpp src/custom/stage/venue.cpp src/custom/stage/rock_band.cpp"
echo $SOURCES | tr ' ' '\n' | xargs -P 10 -I{} bash -c 'one {}' || exit 1
clang++ -static -s $(for s in $SOURCES; do echo $out/obj/$(echo $s | tr '/' '_').o; done) -lz -o $out/song.exe
