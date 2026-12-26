# Makes a character's DLC pack: DLC_WORK=<folder> tools/dlc/characters/make.sh stevie|dimebag [rigged]
# DLC_WORK holds what was taken off the user's own discs: disc/GEN (Guitar Hero II as built) and rb2/x/files (Rock Band 2, Wii).
# BLENDER names Blender 4.5's program. With "rigged" he is also written as .blend, .glb and .fbx.
set -e
export DLC_CHARACTER=$1 PYTHONDONTWRITEBYTECODE=1; H=$(cd "$(dirname "$0")" && pwd); command -v cygpath >/dev/null && H=$(cygpath -m "$H"); W=${DLC_WORK%/}/characters/$1
B=${BLENDER:-/c/Program Files/Blender Foundation/Blender 4.5/blender.exe}; draw() { "$B" -b --factory-startup -P "$@" > "$W/blender.log" 2>&1; }
[ -d "$DLC_WORK/rb2/parts/.$1" ] || { python "$H/parts.py"; mkdir -p "$DLC_WORK/rb2/parts/.$1"; }
python "$H/$1/build.py" > /dev/null; python "$H/$1/sculpt.py"; python "$H/togh2.py"; python "$H/ph.py"
(cd "$H/$1" && python -c "import look; [print(i,*p) for i,p in enumerate(look.PHOTOS)]") | tr -d '\r' | while read -r i yaw mid high; do draw "$H/sheet.py" -- "$W/ph$i.pkl" "$W/ph$i.png" 1 " $yaw" $mid $high < /dev/null; done
python "$H/$1/card.py"; python "$H/$1/packit.py"
[ "$2" != rigged ] || draw "$H/rigged.py" -- "$W/"
