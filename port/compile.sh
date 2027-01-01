# Compile the translated game for the Xbox, all processors at once. Unchanged parts are kept.
export NXDK_DIR=/c/nxdk PATH=/c/msys64/clang64/bin:/c/msys64/usr/bin:/c/nxdk/bin:$PATH
cd "$(dirname "$0")/.." && mkdir -p build/port/obj && export OPT="${OPT:--O2}"
python -B port/shaders.py || exit 1
python -B port/setup.py || exit 1
export USB='-I/c/nxdk/lib/usb/libusbohci/inc -I/c/nxdk/lib/usb/libusbohci_xbox -DUSBH_USE_EXTERNAL_CONFIG="usbh_config_xbox.h" -DUSB_MEMORY_POOL_SIZE=196608 -DUSB_MEM_BLOCK_SIZE=256 -DMEM_POOL_UNIT_NUM=160 -DENABLE_ERROR_MSG -DENABLE_DEBUG_MSG -DdebugPrint=usb_says'
one() {
    case $1 in */code_*) OPT=${SMALL:--Os};; esac # most of the game's code runs once a picture, and waiting for it to come costs more than running it
    o=build/port/obj/$(basename "$1" .c).obj
    if [ -f "$o" ] && [ "$o" -nt "$1" ] && [ "$o" -nt port/compile.sh ] && [ "$o" -nt port/ps2.h ] && [ "$o" -nt port/gpu.h ] && [ "$o" -nt build/port/programs.h ] && { [ "$1" != port/saves.c ] || [ "$o" -nt build/port/setup.h ]; } && { [ "$1" != port/games.c ] || [ "$o" -nt build/port/games.h ]; } && { { [ "$1" != port/packs.c ] && [ "$1" != port/moves.c ]; } || [ "$o" -nt port/moves.h ]; } && [ "$o" -nt port/runtime.h ] && [ "$o" -nt port/data.h ] && [ "$o" -nt build/port/gen/functions.h ] && [ "$o" -nt build/port/gen/calls.h ]; then return 0; fi
    /c/nxdk/bin/nxdk-cc -DXBOX $OPT -march=pentium3 -mfpmath=sse -fno-strict-aliasing -fno-math-errno -fwrapv -fno-delete-null-pointer-checks -Xclang -no-enable-noundef-analysis -ffp-contract=off -ffunction-sections \
        $([ "$1" = port/memory.c ] && echo -fno-builtin) -w -Iport -Ibuild/port -Ibuild/port/gen -I/c/nxdk/lib/pbkit $([ "$1" = port/pads.c ] && echo $USB) -c "$1" -o "$o" 2> "$o.log" || { echo "FAILED $1"; grep -m3 error "$o.log"; return 1; }
}
export -f one
for o in build/port/obj/code_*.obj; do [ -f build/port/gen/$(basename $o .obj).c ] || rm -f $o $o.log; done
(ls build/port/gen/*.c; ls port/strings.c port/ahead.c port/kernel.c port/graphics.c port/gpu.c port/remote.c port/saves.c port/games.c port/careers.c port/film.c port/movies.c port/packs.c port/moves.c port/camera.c port/record.c port/memory.c port/audio.c port/xbox.c port/pads.c) | xargs -P 14 -I{} bash -c 'one {}'
for f in port/sound.cpp src/synth/spu.cpp src/synth/reverb.cpp; do
    o=build/port/obj/$(basename $f .cpp).obj
    [ -f $o ] && [ $o -nt $f ] && [ $o -nt port/sound.h ] && [ $o -nt src/synth/spu.h ] && [ $o -nt src/synth/reverb.h ] || /c/nxdk/bin/nxdk-cxx -DXBOX -std=c++20 $OPT -march=pentium3 -mfpmath=sse -fms-compatibility-version=19.29 \
        -w -Iport -Isrc -c $f -o $o || echo "FAILED $f"
done
# The toolkit's USB driver. It gives out memory by the block, two at least, and its blocks of 4 KB ran out with a wireless receiver.
# This is enough for one of those (some 35 KB) and four controllers with a hub and two memory cards each (some 23 KB).
U=/c/nxdk/lib/usb; mkdir -p build/port/usb
for f in $U/libusbohci/src_core/{hub,mem_alloc,ohci,support,usb_core}.c $U/libusbohci_xbox/{usbh_xbox,xid_driver}.c; do
    o=build/port/usb/$(basename $f .c).obj
    [ -f $o ] && [ $o -nt $f ] && [ $o -nt port/compile.sh ] || /c/nxdk/bin/nxdk-cc -DXBOX -O2 -march=pentium3 -w $USB -c $f -o $o || echo "FAILED $f"
done
