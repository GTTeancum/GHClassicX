# Guitar Hero Classic X

![Guitar Hero Classic Original Xbox box sleeve](docs/artwork/xbox-full-sleeve.jpg)

**Guitar Hero II, running natively on the original Xbox**, with Guitar Hero and Guitar Hero Encore: Rocks the 80s built into the same game.

This is not an emulator and not a remake. The PS2 game's own program is translated into native Xbox code, and it reads its own original files. Only what the Xbox does differently is new: drawing, sound, controllers and file access.

> [!NOTE]
> This is in active development and there is no public release yet. Expect bugs and missing features.

## What it does

- **One game, three careers.** Guitar Hero II is the base. Guitar Hero and Rocks the 80s join it as careers of their own, each with its own progress and all sharing one shop and one wallet.
- **Mix and match.** Play a song from one game with a character from another, in a venue from a third. Characters keep the animations of the game each outfit came from.
- **The Xbox 360 songs.** The ten extra songs on the Xbox 360 disc of Guitar Hero II sit in its setlist.
- **Two players.** Face-off, pro face-off and co-op, with a venue picker for every venue you have installed.
- **Practice mode**, including slowed-down recordings for the songs that never had them.
- **The behind-the-scenes videos** of Guitar Hero and Guitar Hero II, bought in the shop and watched from the options menu.
- **Calibration** for picture and sound on first start, and again whenever you like from the options or pause menu.
- **DLC packs.** Songs, characters, outfits, guitars, venues and videos can be added as zip files in the game's `DLC` folder.
- **480i or 480p, in 4:3 or 16:9**, following your Xbox's own video settings.

The target is a steady 60 frames a second on a stock 64 MB console without cutting back the picture. It is close. The busiest moments can still drop a frame.

## What you need

- An original Xbox that can run homebrew. The standard 64 MB of memory is enough.
- About 9 GB free on its hard drive with all four discs.
- A Windows PC to prepare the game.
- Your own disc images, as `.iso`:

| Disc | |
| --- | --- |
| Guitar Hero II (PS2), USA, SLUS-21447 | **Required** |
| Guitar Hero II (Xbox 360) | Optional |
| Guitar Hero (PS2) | Optional |
| Guitar Hero Encore: Rocks the 80s (PS2) | Optional |

No game files are in this repository, and none will be provided.

## Installing

1. Run the installer on your PC.
2. Pick a folder for the finished game, then pick your disc images.
3. Press **Install** and wait for it to finish. Your disc images are not changed.
4. Copy the finished folder to your Xbox's games folder and start it from your dashboard.

The installer converts everything ahead of time, so the Xbox doesn't have to. Until there is a release, you need to build the installer and the game yourself.

## Controllers

| Controller | Status |
| --- | --- |
| Original Xbox gamepad, or an adapter that acts as one | Works |
| Wireless Xbox 360 guitar, through a wireless receiver plugged into the Xbox with a USB adapter | Works, tested with a Rock Band 2 Stratocaster |
| Two guitars at once | Built, needs testing |
| Wired Xbox 360 guitar | Built, needs testing |
| PS2 guitar through a PS2 to Xbox adapter | Built, needs testing |

To leave the game at any time and return to your dashboard:

- **Guitar:** hold all five frets and press Back.
- **Gamepad:** hold both triggers, Black and Back.

## Still to come

- Guitars and basses converted from your own Rock Band 2 (Wii) disc.
- Careers in DLC packs.
- Quickplay with your own saved band, guitar and venue.

The full list is in [TODO.MD](TODO.MD).

## Building from source

This is set up for the machine it is developed on, so expect to adjust paths. It needs Windows, Python 3.11 or later, [nxdk](https://github.com/XboxDev/nxdk) in `C:\nxdk` and [MSYS2](https://www.msys2.org/) in `C:\msys64`. The game's code is generated from your own disc and is never committed.

| Folder | What is in it |
| --- | --- |
| [`port/`](port) | The Xbox game: the translator, and the new code around the original |
| [`installer/`](installer) | The Windows installer |
| [`src/`](src) | Shared code from the PC project, used to read and convert the discs |
| [`tools/dlc/`](tools/dlc) | Tools that make DLC packs, and [how to rebuild the mod packs](tools/dlc/README.md) from your own discs |
| [`xbox/`](xbox) | An earlier Xbox attempt, of which only small pieces are still used |

## Use of AI

Nearly all of the Xbox code, and this page, was written by AI, mostly Claude Code. The project's owner directs it, makes the decisions and tests on real hardware.

## Artwork

A printable sleeve, disc label and dashboard art are in the [Original Xbox artwork kit](docs/artwork/README.md). It is fan-made, and not an official release or rating.

## Credits

This is a fork of [GHClassic](https://github.com/noahbaxter/GHClassic) by Noah Baxter, which plays these games on Windows, macOS and Linux. **If you want to play on a PC, go there.** Much of the work of understanding and converting the discs is theirs. Please don't take Xbox problems to them.

Also built on the work of:

- [nxdk](https://github.com/XboxDev/nxdk): the open-source Xbox development kit
- [PS2Recomp](https://github.com/ran-j/PS2Recomp), which GHClassic is built on
- [MiloHax](https://github.com/hmxmilohax) and [ihatecompvir](https://github.com/ihatecompvir): Harmonix file formats, scripts and documentation
- Project Deluge: the debug builds that function names come from
- [PCSX2](https://github.com/PCSX2/pcsx2), [psx-spx](https://psx-spx.consoledev.net/) and [ps2tek](https://github.com/PSI-Rockin/ps2tek): PS2 hardware reference
- [ps2sdk](https://github.com/ps2dev/ps2sdk) and mymc: memory card format and sound library names
- [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch): slowed-down practice recordings
- [libogg and libvorbis](https://xiph.org/vorbis/): reading the Xbox 360 songs
- [Redump](http://redump.org/): disc hashes

GHClassic's own [credits](https://github.com/noahbaxter/GHClassic#credits) cover the PC version's artwork and contributors.

## License

GPL-3.0, see [LICENSE](LICENSE).

This is an unofficial fan project, not affiliated with or endorsed by Activision, Harmonix, RedOctane or Microsoft. Guitar Hero, Xbox and all related names and marks belong to their owners. You need your own copies of the games.
