# Compile what changed and link the Xbox program: build/port/xbox/default.xbe.
set -e
cd "$(dirname "$0")/.."
. port/compile.sh
export PATH=/c/msys64/clang64/bin:/c/msys64/usr/bin:/c/nxdk/bin:$PATH NXDK_DIR=/c/nxdk
mkdir -p build/port/xbox
L=/c/nxdk/lib
/c/nxdk/bin/nxdk-link -order:@port/order.txt -ignore:4037 -entry:program_entry -include:_automount_d_drive -out:build/port/xbox/gh2.exe -map:build/port/xbox/gh2.map build/port/obj/*.obj build/port/usb/*.obj build/xbox/ghx_pbkit.obj \
    $L/libpbkit.lib     $L/xboxkrnl/libxboxkrnl.lib $L/libpdclib.lib $L/libwinapi.lib $L/libnxdk_hal.lib $L/libnxdk.lib $L/libnxdk_automount_d.lib $L/libxboxrt.lib $L/libc++.lib
PATH=/c/msys64/mingw64/bin:$PATH /c/nxdk/tools/cxbe/cxbe.exe -OUT:build/port/xbox/default.xbe "-TITLE:Guitar Hero Classic X" build/port/xbox/gh2.exe | tail -1
python -B port/xbe.py build/port/xbox/default.xbe
cmp -s build/port/image.bin build/port/xbox/program.bin || cp build/port/image.bin build/port/xbox/program.bin
ls -la build/port/xbox
