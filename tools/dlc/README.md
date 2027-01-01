# Mod packs, from your own discs

Makes the characters' outfits, the custom guitars and Backyard Bash as DLC packs for Guitar Hero Classic. Nothing from the games is kept here: every shape, picture and move is read from the discs of whoever runs it, and the packs these scripts write are never committed.

    DLC_WORK=<folder> DLC_DISCS=<folder> DLC_GAME=<folder> bash tools/dlc/mods.sh <folder for the packs>

Words after the folder make only that part: `take`, `characters`, `guitars`, `rb2`, `venue`. `take` comes first, once. `AT_ONCE` is how many characters are made side by side (4); each takes a good deal of memory. Put the packs into the game's `DLC` folder.

## What it needs

- Windows with Git Bash, and Python 3.12 with `numpy`, `scipy` and `Pillow`. MSYS2's clang at `C:\msys64\clang64`.
- `DLC_GAME`: the folder whose `GEN` holds the prepared Guitar Hero II, as the installer makes it. `DLC_WORK/disc` when it is not given.
- `DLC_DISCS`: a folder with the PS2 discs' images, one `.iso` in each of `d_gh3` (Guitar Hero III), `d_wt` (World Tour), `d_ghm` (Metallica) and `d_bh` (Band Hero). The USA versions were used.
- `DLC_RB2`: the files of Rock Band 2's Wii disc, the folder with `gen/main_wii.hdr` in it. `DLC_WORK/rb2/x/files` when it is not given. `take` reads the guitars and basses from it: for `rb2`, and for the few other guitars that borrow a part.
- `painters/art`, which is here: pictures of the real guitars' artwork, for Fender's name, Godzilla, Clementine, Rocky, Monterey, Arm the Homeless, Blue, the paisleys and the camouflage Snakebyte.

## What comes out

| Pack | Holds | Made by |
| --- | --- | --- |
| `<character>.zip` (11) | All the outfits added to one character, whatever game they are from | `neochar.py` (World Tour, Metallica, Band Hero), `gh3char.py` (Judy, Xavier), `midori.py` and `moves.py` (Midori), then `people.py` |
| `workshop.zip` | The guitars built from scratch | `painters/`, `guitars.py`, `guitarpack.py` |
| `icons.zip`, `stanley.zip` | Signature guitars | the same |
| `testpack.zip` | Rock Band 2's guitars and basses | the same, with `painters/rbany.py` |
| `gh3v.zip` | Backyard Bash | `gh3venue.py`, `gh3photo.py`, `gh3venuepack.py` |

Stevie Ray and Dimebag are made in [characters](characters/README.md).

## Song upgrades

A pack can give a song the game already has a second part, so that it can be played in co-op. The song stays one song: career, quickplay and practice play it as before, and co-op plays the upgrade in its place. This is what Guitar Hero II does for its own songs with a co-op recording.

`upgrade.py pack recipe.json out.zip` makes the pack that is handed out. It holds the added part's notes and how its sound is to be split, and nothing from the game. `upgrade.py finish pack.zip out.zip` makes the one the game plays, from the player's own prepared game (`DLC_GAME`): it takes the bass out of the song's backing with Demucs (`DLC_SPLITTER`, its models beside it; nothing is downloaded), and adds the part to the song's own notes. The guitar's sound is copied as it is, and the two halves of the backing add up to the original. That takes about two minutes a song, and 35 MB each.

In `pack.json`:

    "upgrades": [{"song": "killerqueen", "files": "upgrades/killerqueen", "audio": {...}}]

- `song` is the game's own name for it. One that is not in the player's game, or that has a second part already, is left out, and the log says so.
- `files` has `coop.vgs` and, when the song's notes need the part added, `coop.mid`. A pack that is not finished has `bass.mid` instead and adds nothing yet.
- `audio` says what each channel is, as for a pack's own songs. `finish` writes it.

## Adding an outfit

1. In `neo.py`, say what it wears: `QUEUE` takes one of Band Hero's own by its number.
2. In `neochar.py`, give it its skin and the GH2 character it stands like.
3. In `people.py`, give it a name under its character. The moves are those of a GH2 folder that has them: `goth2` has none of its own and uses `goth1`'s.
4. `neolook.py` and `neoshow.py` draw it to look at.

`people.py` refuses a pack the game would leave out or not draw: a file missing, a part hung from the old model's name, moves that do not exist, a body the game cannot fit moves to.
