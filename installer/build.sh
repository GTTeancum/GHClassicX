# Build the installer: build/installer/GHClassicX Installer.exe
# /c/msys64/usr/bin/bash --noprofile --norc installer/build.sh
cd "$(dirname "$0")/.." || exit 1
export PATH=/c/msys64/clang64/bin:/c/msys64/usr/bin:$PATH
out=build/installer AUDIO=${AUDIO:-/c/Programming/Dependencies/jpb-video} # libogg and libvorbis, BSD-3-Clause
# github.com/Signalsmith-Audio/linear and /signalsmith-stretch, MIT, at the versions CMakeLists.txt names
STRETCH=${STRETCH:-build/installer/deps}
[ -f $STRETCH/linear/include/signalsmith-linear/stft.h ] && [ -f $STRETCH/signalsmith-stretch/include/signalsmith-stretch/signalsmith-stretch.h ] ||
 { echo "no linear and signalsmith-stretch in $STRETCH"; exit 1; }
mkdir -p $out/tmp; export TMP="$(cygpath -w $PWD/$out/tmp)" TEMP="$(cygpath -w $PWD/$out/tmp)" TMPDIR="$(cygpath -w $PWD/$out/tmp)"
mkdir -p $out/obj $out/include/ogg
${PYTHON:-python} installer/headers.py $out/include || exit 1
cat > $out/include/ogg/config_types.h <<'H'
#pragma once
#include <stdint.h>
typedef int16_t ogg_int16_t; typedef uint16_t ogg_uint16_t; typedef int32_t ogg_int32_t;
typedef uint32_t ogg_uint32_t; typedef int64_t ogg_int64_t; typedef uint64_t ogg_uint64_t;
H
INC="-Iinstaller -Iinstaller/shim -I$out/include -Isrc -isystem $STRETCH/linear/include -isystem $STRETCH/signalsmith-stretch/include"
SOURCES="installer/disc.cpp installer/answers.cpp installer/prepare.cpp installer/slowed.cpp installer/window.cpp
 src/disc/volume.cpp src/disc/crypt.cpp src/disc/sha1.cpp src/formats/dtb.cpp src/formats/dtb_text.cpp src/formats/midi.cpp src/formats/bitmap.cpp
 src/milo/milo.cpp src/milo/objects.cpp src/gh1/install.cpp src/gh1/scene.cpp src/gh1/rig.cpp src/gh1/clips.cpp
 src/gh1/clip_set.cpp src/gh1/cameras.cpp src/gh1/crowd.cpp src/gh1/venues.cpp src/gh1/venue_scene.cpp src/gh1/scripts.cpp
 src/gh1/career.cpp src/gh1/menus.cpp src/gh1/menu_scripts.cpp src/gh1/look.cpp src/gh1/screen.cpp src/gh1/screens.cpp
 src/gh1/screen_gh2.cpp src/gh1/screen_objects.cpp src/gh1/screen_pictures.cpp src/gh1/screen_widgets.cpp
 src/gh1/songs.cpp src/gh1/sound.cpp src/gh1/guitars.cpp src/gh1/band.cpp src/content/vgs.cpp src/content/mogg.cpp
 src/content/vorbis.cpp src/content/games.cpp src/custom/lipsync.cpp src/custom/gh2_chart.cpp
 src/custom/chart.cpp src/custom/chart_rules.cpp src/custom/notes_chart.cpp src/custom/notes_mid.cpp src/custom/text.cpp src/custom/stage/band.cpp src/custom/stage/stage.cpp src/custom/stage/venue.cpp src/custom/stage/rock_band.cpp
 src/content/hidden_guitars.cpp src/content/payouts.cpp src/gh80s/install.cpp"
AUDIOS="ogg/src/bitwise ogg/src/framing $(printf 'vorbis/lib/%s ' mdct smallft block envelope window lsp lpc analysis synthesis psy info floor1 floor0 res0 mapping0 registry codebook sharedbook lookup bitrate vorbisfile)"
for s in $SOURCES; do o=$out/obj/$(echo $s | tr '/' '_').o; echo "$s $o"; done > $out/list
xargs -P 6 -L 1 sh -c '[ -f $0 ] || { echo "no $0"; exit 1; }; [ $1 -nt $0 ] && [ $1 -nt installer/library.h ] && [ $1 -nt installer/prepare.h ] && [ $1 -nt installer/slowed.h ] && [ $1 -nt src/disc/ark.cpp ] || clang++ -DUNICODE -D_UNICODE -std=c++20 -O2 -Wall -Wno-unused-function '"$INC -I$AUDIO/ogg/include -I$AUDIO/vorbis/include"' -c $0 -o $1' < $out/list || exit 1
for s in $AUDIOS; do o=$out/obj/$(basename $s).c.o; [ -f $o ] || clang -O2 -w -I$out/include -I$AUDIO/ogg/include -I$AUDIO/vorbis/include -I$AUDIO/vorbis/lib -c $AUDIO/$s.c -o $o || exit 1; done
(cd installer && windres installer.rc -O coff -o ../$out/obj/installer.res.o) || exit 1
clang++ -static -s -mwindows -municode $(awk '{print $2}' $out/list) $out/obj/*.c.o $out/obj/installer.res.o -lz -lcomctl32 -lole32 -luuid -lshell32 -ldwmapi -luxtheme -o "$out/GHClassicX Installer.exe"
