# To do

1. Play a full career of GH1 and of Rocks the 80s, as guests in GH2, first song to last in one go.
2. The Xbox 360 GH2's 24 downloadable songs, as DLC: they go in the DLC setlist, not GH2's, with slowed-down recordings for practice. Twelve are GH1's songs, already here from its own disc, so twelve are left to find. Rock Band conversions of them would do: `tools/dlc/consongs.py` (branch feature-dlc) makes a pack of 360 packages whose recordings are not locked.
3. Costume select, on the Xbox: no late pictures while scrolling, each outfit moving as in its own game, how long a character is away when both players scroll at once, and Xavier Stone's GH2 entrance, whose sleeve was once drawn wrong in Xemu and never again.
4. DLC packs, on the branches feature-dlc and feature-dlc-characters, not in main yet. What is left:
   - Bring both into main.
   - Songs: how a Face-Off ends, practice, and a whole song below Expert.
   - Songs from other Guitar Hero games. Guitar Hero World Tour's customs should come with animation of some sort that can be planned for and translated.
5. DLC careers. The game takes any number of careers now, each with its own progress and all with one cash and shop: a list of venues, GH2's or brought, each with its songs. What is left is a way to make one, the DLC packs carrying it, and a venue map for one that has no artwork of its own (it borrows GH2's posters in order, whatever the venues are). Its songs are then a quickplay setlist of their own; DLC songs in no career stay in the DLC setlist.
6. Import custom characters: see one with GH2 moves fitted to its own skeleton on the Xbox. Then Neversoft Guitar Hero characters, which bring their own animations.
7. Instruments from Rock Band 2 Wii: the installer converts them from the user's own disc. For now they are only in the DLC test pack. The Stratocaster takes the place of GH1's unused one, which was left out.
8. Quickplay with your own band, as the user's earlier version had. Further down the road. Builds on costume select.
   - Blue becomes the fourth button on the quickplay setlist. It starts the song just as green does, but with your saved preferences: the one set saved in the band menu, whichever band was played last. Green keeps the song's own picks.
   - The preferences are set and saved in a new band menu inside the current Manage Band (Options): the band and your character, outfits for everyone (each can wear their GH1 or GH2 one), your instrument and a favorite venue.
9. In-game rebranding: everywhere the game says "Guitar Hero II", in text or in artwork such as logos, show "Guitar Hero Classic" instead. Done as overrides on top, so GH2's own files stay untouched. Further down the road.
10. Movies: the intro and the two in the store's videos are skipped, the port cannot play them yet.
11. Guitars: two at once, a wired 360 guitar, a guitar through an OGX360, and a PS2 guitar through a PS2 to Xbox adapter (it has to pass on the "left" these guitars always hold down).
12. A new venue picker for multiplayer, in place of the three walls that yellow turns between: one list of every game's venues that loops, the picked one's photo large with its name and its game under it, the rest as photos on a strip of film. Career keeps its walls. The prototype, still being settled, is in `review/main/2026-12-27_2329_venue-picker-prototype`. The installer brings the photos of the stages.
   - A DLC pack's `pack.json` says the same of each venue it brings: its name, the game it comes from (any text, shown as written) and its photo. Packs hold songs, guitars and characters so far, no venues.
