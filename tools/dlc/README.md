# Mod packs, from your own discs

Makes the characters' outfits, the custom guitars and Backyard Bash as DLC packs for Guitar Hero Classic. Nothing from the games is kept here: every shape, picture and move is read from the discs of whoever runs it, and the packs these scripts write are never committed.

    DLC_WORK=<folder> DLC_DISCS=<folder> DLC_GAME=<folder> bash tools/dlc/mods.sh <folder for the packs>

Words after the folder make only that part: `take`, `characters`, `guitars`, `rb2`, `venue`. `take` comes first, once. `AT_ONCE` is how many characters are made side by side (4); each takes a good deal of memory. Put the packs into the game's `DLC` folder.

## What it needs

- Windows with Git Bash, and Python 3.12 with `numpy`, `scipy` and `Pillow`. MSYS2's clang at `C:\msys64\clang64`.
- `DLC_GAME`: the folder whose `GEN` holds the prepared Guitar Hero II, as the installer makes it. `DLC_WORK/disc` when it is not given.
- `DLC_DISCS`: a folder with the PS2 discs' images, one `.iso` in each of `d_gh3` (Guitar Hero III), `d_wt` (World Tour), `d_ghm` (Metallica) and `d_bh` (Band Hero). The USA versions were used.
- `DLC_RB2`: the files of Rock Band 2's Wii disc, the folder with `gen/main_wii.hdr` in it. `DLC_WORK/rb2/x/files` when it is not given. `take` reads the guitars and basses from it: for `rb2`, and for the few other guitars that borrow a part.
- `painters/art`: pictures of the real guitars' artwork, which are not in the repository. Every Stratocaster and Telecaster needs `fender.png`; Godzilla, Clementine, Rocky, Monterey, Arm the Homeless, Blue, the paisleys and the camouflage Snakebyte need their own. Without them `guitars` stops at the first that is missing.

## What comes out

| Pack | Holds | Made by |
| --- | --- | --- |
| `<character>.zip` (11) | All the outfits added to one character, whatever game they are from | `neochar.py` (World Tour, Metallica, Band Hero), `gh3char.py` (Judy, Xavier), `midori.py` and `moves.py` (Midori), then `people.py` |
| `workshop.zip` | The guitars built from scratch | `painters/`, `guitars.py`, `guitarpack.py` |
| `icons.zip`, `stanley.zip` | Signature guitars | the same |
| `testpack.zip` | Rock Band 2's guitars and basses | the same, with `painters/rbany.py` |
| `gh3v.zip` | Backyard Bash | `gh3venue.py`, `gh3photo.py`, `gh3venuepack.py` |

Stevie Ray and Dimebag are made in [characters](characters/README.md).

## Adding an outfit

1. In `neo.py`, say what it wears: `QUEUE` takes one of Band Hero's own by its number.
2. In `neochar.py`, give it its skin and the GH2 character it stands like.
3. In `people.py`, give it a name under its character. The moves are those of a GH2 folder that has them: `goth2` has none of its own and uses `goth1`'s.
4. `neolook.py` and `neoshow.py` draw it to look at.

`people.py` refuses a pack the game would leave out or not draw: a file missing, a part hung from the old model's name, moves that do not exist, a body the game cannot fit moves to.
