# Characters from Rock Band 2 parts

Makes Stevie Ray and Dimebag as characters in a DLC test pack. Nothing from either game is kept here: every shape and picture is read from the discs of whoever runs it, and the models, textures and packs these scripts write are never committed or handed out.

    DLC_WORK=<folder> tools/dlc/characters/make.sh stevie
    DLC_WORK=<folder> tools/dlc/characters/make.sh dimebag rigged

`DLC_WORK` needs `disc/GEN` (Guitar Hero II, as built) and `rb2/x/files` (Rock Band 2, Wii). The pack is written to `DLC_WORK/disc/DLC`. With `rigged` he is also written as .blend, .glb and .fbx to `DLC_WORK/characters/<name>/out`. It takes Python with numpy, scipy and Pillow, and Blender 4.5 (`BLENDER` names its program).

| Step | What it does |
| --- | --- |
| `parts.py` | Takes the pieces off the Rock Band 2 disc |
| `<name>/build.py` | Puts head, hair, clothes and hands on one skeleton; Stevie's hat, belt and shirt needlework are made in `extra.py` |
| `<name>/sculpt.py` | Reshapes and repaints the face |
| `bulk.py` | Adds muscle to chest, shoulders, arms and legs, never the waist |
| `fit.py`, `togh2.py` | Gives him a GH2 skeleton of his own size and writes the game's models |
| `retarget.py`, `moved.py` | Run the game's own retargeting on this PC: his feet, hands and reach over every move, beside the base character's |
| `ph.py`, `sheet.py` | Poses him and draws his portraits |
| `<name>/card.py` | Inks his card for the character menu |
| `<name>/packit.py` | Paints his highway and makes the pack |

## Moves

`pack.json` says whose moves a character has:

    "base_character": "classic"

With it, the character moves as that character of Guitar Hero II's does (the name of its folder: `classic`, `alterna1`, `metal1`, ...), and the game fits those moves to the new character's own skeleton as it loads them (`port/moves.c`). The pack holds no moves. Without it, the pack must bring its own: `moves.milo`, `moves_menu.milo`, `moves_fret.milo` and `moves_strum.milo` beside each outfit's `model.milo`.

The model keeps its own bone lengths. Its bones need GH2's names, parents and axes, with arms and legs along each bone's first axis.

What differs between the two in the shared steps is in `<name>/look.py`.
