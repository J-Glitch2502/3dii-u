The first version for Mac, and mods are here: give a game mods straight from the Builder, or find them on GameBanana without leaving the window. A mod's code is recompiled with the game, so modded games play at full speed on your Wii U. Also new: games use the Wii U's own keyboard, start-up sounds play, and the game menu no longer takes ZL+ZR.

## Downloads

- **Windows:** `3Dii-U-Builder-2.2.0-windows-2026-12-12.1.zip`. Already have the Builder? It offers this update by itself: press **Update**, then **Restart now**.
- **Mac (new):** `3Dii-U-Builder-2.2.0-macos-2026-12-12.1.dmg`, for Macs with an Apple chip (M1 or newer) and macOS 13 or newer. Drag the app onto Applications and open it from there. macOS says it can't check the app, as it isn't signed with a paid Apple developer account: open System Settings › Privacy & Security, scroll down and press **Open Anyway**. You do this once. On a Mac the Builder doesn't update itself yet.
- **Linux:** `3Dii-U-Builder-2.2.0-linux-2026-12-12.1.tar.gz`. Unpack it over the old folder or in a new one, and open `3Dii U Builder`. On Linux the Builder doesn't update itself yet.

## New: mods

- **A Mods section for each game.** Add a mod as a file (`.zip`, `.7z`, `.rar`, `.xdelta`) or a folder, or drop it on the window. Turn each one on or off and choose the order: where two mods change the same file, the lower one wins. The Builder remembers a game's mods.
- **Mods from GameBanana.** Under **More mods**, browse and search a game's mods on GameBanana and download them straight into its list. Only the game's name, your search and what you click go to the site. Mods marked for adult content, and files that failed GameBanana's virus check, aren't shown. Every download is checked against the size and checksum the site gives.
- **Most kinds of mods work:**
  - mods for Luma3DS (`luma/titles/<title id>/`), Azahar and Citra (`load/mods/<title id>/`);
  - loose game files, which go where the game has a file like them;
  - `.xdelta` patches to the whole game;
  - code patches (`code.bin`, `.ips`, `.bps`), including mods that need more memory for their own code.
- **Texture packs** made for Citra or Azahar (`tex1_*.png`). They are packed for the Wii U's GPU and shown in place of the game's own textures as it plays.
- **Mods for your version of the game.** A mod with a folder for each version (`v1.0`, `v1.1`, …) gets the one for the version you build, with or without its update. The Builder warns when a mod was made for another version.
- **A modded game as a separate game**, if you want: it is installed next to the normal one, with its own name, pictures, sound and save. The normal game's save can be copied over once.
- **Checked when you add it.** Luma plugins (`.3gx`, like CTGP-7) change the game in memory while it plays, which a recompiled game never reads, so they can't be used. The Builder says so when you add one.
- A game with a mod counts as untested in the compatibility list.

## Also new

- **Mac.** The Builder runs on Macs with an Apple chip: the same window and builds as on Windows and Linux.
- **The Wii U keyboard.** When a game asks for text (a name, a message), it now opens the Wii U's own keyboard. The GamePad overlay and "Off" are still under **Keyboard** in the game's menu. A choice you made before is kept.
- **Start-up sounds play.** A game's start-up sound now plays as it starts, on the Wii U and in Cemu. Rebuild a game to get it.
- **The game menu opens with a click of the left stick.** ZL+ZR stays with the game, so drifting with an item in Mario Kart 7 no longer opens the menu. ZL+ZR can still be chosen under Settings › In-game menu.
- **How did it play?** now asks whether you played on the Wii U, in Cemu or both.
- **Your games** follows the compatibility list as it's updated, every hour.

## Fixed

- Builds failed for Windows user names with accents or other alphabets (José, Łukasz, 山田). They work now.
- The Linux app couldn't reach GitHub or GameBanana on some distributions (Manjaro): it uses the system's own certificates now.
- The "Wii U" keyboard choice always fell back to the GamePad overlay.
- **Mario Kart 7 (USA):** races hitch less when the next course's music loads. The Builder now gives the game what it needs to read the music ahead. Rebuild the game to get it; an update build adds it to an older install too.
- **In Cemu,** some games couldn't make their first save (Luigi's Mansion: Dark Moon stopped with a format error). The Wii U itself wasn't affected.

After the update the Builder shows a short "What's new" once.
