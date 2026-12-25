# To do

1. Import GH1 and GH Encore: Rocks the 80s, along with the Xbox 360 GH2's on-disc exclusives and DLC.
   - Order: full GH2 first, then GH1 and Rocks the 80s the way the PC port sets them up.
   - GH1 becomes all MILO but stays true to GH1: its own models, bones and animations. No grafting onto GH2 outfits, no GH2 animations. The PC port does both, so its conversion needs adjusting.
   - From the Xbox 360 GH2, only the converted songs. None of its graphics.
   - Instruments: one the other games share with GH2 is not brought over a second time. A paint job they have and GH2 doesn't shows up as another finish of GH2's own guitar. If that paint job is a separate model on the disc, only the menu changes: the player still sees one guitar with more finishes.
     Checked on the discs, 2026-12-22: Rocks the 80s has no guitar, bass or finish GH2 lacks. Every body on GH1's list is also in GH2, and the installer already files GH1's extra finishes under GH2's guitars. Still to check: that the guitar picker shows them all.
   - All of this preparation happens in an installer on the PC, before the player copies the game to their Xbox.
   - Built 2026-12-25: career asks which game's, and going over to another starts the program again as that game, with its own menus, songs, venues, shop and save (`port/games.c`, `front/<game>/` in the installer's library). Beside GH2's own songs, the yellow fret turns the lists of quickplay, practice and versus over to the other games'. GH1 keeps its own band, faces, crowd and focus, and has no encores.
   - Found on the discs, 2026-12-22: GH2's own scene loader still has paths for GH1's file version and object versions, and renames GH1's old menu types to GH2's. Not yet tried with a real GH1 file. Rocks the 80s uses only object versions GH2 already uses.
2. Costume select for characters: choose from any available, including the GH1, GH2 and Rocks the 80s variants of the same character. Later, DLC characters and outfits too. Each character and outfit is added to every menu where one is picked.
3. Import custom songs and songs from other games (Guitar Hero, Rock Band) as a DLC playlist.
4. Custom campaign playlists, including venues.
5. Import custom characters. Neversoft Guitar Hero characters bring their own animations, possibly Rock Band 2 Wii characters too. Others are handled by animation retargeting: pick a donor character.
6. Import instruments from Rock Band 2 Wii. GH1's unused tobacco sunburst guitar is a Stratocaster (confirmed from its model, 2026-12-22), so it is left out in favour of these.
7. A settings file (JSON) made for each Clone Hero song the first time it's played. It takes over from the song's own song.ini and can set more: guitarist, guitar, venue and so on. It starts out with the automatic picks.
8. Rock Band 3 and Guitar Hero World Tour custom songs, likely the better route: they should come with animation of some sort that can be planned for and translated.
9. Quickplay setup, as the user's earlier version had: choose the band, your character, your instrument and the venue before a song. Each character can wear their GH1 or GH2 outfit, and the song plays with exactly those picks. Further down the road. Builds on item 2 (costume select).
10. In-game rebranding: everywhere the game says "Guitar Hero II", in text or in artwork such as logos, show "Guitar Hero Classic" instead. Done as overrides on top, so GH2's own files stay untouched. Further down the road.
11. Calibration menu. Built and seen on the Xbox on 2026-12-24 (`port/setup.dta`): separate sound and picture settings, auto-calibrate by strumming to notes and then to clicks, up at the first start and behind the options' own Calibrate Lag. Still to do: a reading with a real controller and a person, a song played with the settings on, close default values for both, and the way in from the pause menu.
12. Saving. Built and seen on the Xbox on 2026-12-24 (`port/saves.c`): `E:\UDATA\67684378`, the save before kept as a spare; it comes back after a restart. Still to do: career progress saved and loaded in real play. (The debug connection calls the real `E:\UDATA` drive `V:`; its own `E:` is another folder.)
13. A game icon. Built from the cover art (`port/icon.py`). Still to do: a look at it in the Xbox's own menus.
14. PS2 wording to Xbox: everywhere the game talks about the PS2 ("memory card (8MB)", "MEMORY CARD slot 1", DualShock and its button names), in text or in artwork, say the Xbox equivalent. Done as overrides on top, like item 10, so GH2's own files stay untouched. The save messages go with item 12. The save messages are done; the rest is not.
15. Movies: the intro and the two in the store's videos are skipped, the port cannot play them yet.
16. Guitars and gamepads (`port/pads.c`): the Xbox finds the one plugged in; its buttons, and telling a guitar from a gamepad, have not been tried by a person yet.
17. In-game reset, as in Perfect Dark X: both triggers, Back and black together go to the dashboard (`port/pads.c`). Seen on the Xbox on 2026-12-24 with made-up presses. Still to do: a real controller, and what a guitar should press, having no triggers.
