# To do

1. Import GH1 and GH Encore: Rocks the 80s, along with the Xbox 360 GH2's on-disc exclusives and DLC.
   - Order: full GH2 first, then GH1 and Rocks the 80s the way the PC port sets them up.
   - GH1 becomes all MILO but stays true to GH1: its own models, bones and animations. No grafting onto GH2 outfits, no GH2 animations. The PC port does both, so its conversion needs adjusting.
   - From the Xbox 360 GH2, only the converted songs. None of its graphics.
   - Instruments: one the other games share with GH2 is not brought over a second time. A paint job they have and GH2 doesn't shows up as another finish of GH2's own guitar. If that paint job is a separate model on the disc, only the menu changes: the player still sees one guitar with more finishes.
     Checked on the discs, 2026-12-22: Rocks the 80s has no guitar, bass or finish GH2 lacks. Every body on GH1's list is also in GH2, and the installer already files GH1's extra finishes under GH2's guitars. Still to check: that the guitar picker shows them all.
   - All of this preparation happens in an installer on the PC, before the player copies the game to their Xbox.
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
11. Calibration menu: separate sound and picture settings, plus an auto-calibrate like the later Guitar Hero games had. GH2's own lag screen has one combined setting and a calibrate button. As of 2026-12-22 the gameplay comes consistently early against the sound on the user's screen (no drift): set close default values for both when this is built. Timed inside the console (`build/port/syncfit.py`) an earlier recording has notes about 10 ms after the sound, so that check does not show what is seen.
12. Saving. The port has none yet: the game is told there is no memory card, so career progress, unlocks, scores and settings are lost when it closes. Build it so that saves go to a folder in the Xbox's `UDATA` under a unique ID, in the 6xxxxx range if possible, so nothing else can ever clobber them and they can't clobber anything else. The build has no ID of its own set today.
13. A game icon. The user will provide it.
14. PS2 wording to Xbox: everywhere the game talks about the PS2 ("memory card (8MB)", "MEMORY CARD slot 1", DualShock and its button names), in text or in artwork, say the Xbox equivalent. Done as overrides on top, like item 10, so GH2's own files stay untouched. The save messages go with item 12.
