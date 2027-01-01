# Makes the mod packs from the player's own discs: tools/dlc/mods.sh <folder for the packs> [take] [characters] [guitars] [rb2] [venue]; all of them without a word.
# What it needs, and where, is in tools/dlc/README.md.
set -e -o pipefail
# The same packs every time: Python's own order of names changes from run to run unless it is told (PYTHONHASHSEED).
export PYTHONDONTWRITEBYTECODE=1 PYTHONHASHSEED=0; H=$(cd "$(dirname "$0")" && pwd); command -v cygpath >/dev/null && H=$(cygpath -m "$H"); : "${DLC_WORK:?names the folder to work in}"
OUT=${1:?the folder for the packs}; shift; [ $# -gt 0 ] || set -- take characters guitars rb2 venue
mkdir -p "$OUT" "$DLC_WORK"; W=${DLC_WORK%/}; AT_ONCE=${AT_ONCE:-4}
each() { local what=$1; shift; printf '%s\n' "$@" | xargs -P "$AT_ONCE" -I{} python "$H/$what" {}; } # several at once, and any that fails is all failing
for step; do case $step in
take) python "$H/gh3take.py"; python "$H/rb2take.py" ;;
characters)
    each midori.py testpack_midori1 testpack_midori2; python "$H/moves.py"; cp "$W"/pack/characters/midori1/moves*.milo "$W/pack/characters/midori2/"; python "$H/pics.py"; python "$H/portrait.py"
    each gh3char.py judy xavier
    each neochar.py clivewt clivem caseym midoribh midoripet midoricap judybh axel2 axel4 casey4 casey5 clive1 clive3 eddie3 izzy2 izzy4 johnny5 lars1 lars2 pandora2 pandora3 pandora4
    python "$H/people.py" "$OUT" ;;
guitars) for p in workshop icons stanley; do python "$H/guitars.py" $p $(python "$H/guitarpack.py" $p | tr -d '\r'); python "$H/guitarpack.py" $p "$OUT/$p.zip"; done ;;
rb2) python "$H/guitars.py" testpack $(python "$H/guitarpack.py" testpack | tr -d '\r'); python "$H/guitarpack.py" testpack "$OUT/testpack.zip" ;;
venue)
    python "$H/gh3photo.py" "$W/party" "$W/yard.png"; python "$H/gh3venue.py" "$W/party" "$W/pack_gh3v/venues/backyard" "$W/yard.png"; python "$H/gh3venuepack.py" "$W/pack_gh3v" "$OUT/gh3v.zip" ;;
*) echo "$step is none of: take characters guitars rb2 venue"; exit 1 ;;
esac; done
