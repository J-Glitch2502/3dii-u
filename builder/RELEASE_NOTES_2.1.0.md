A new window on Windows: after this update the Builder opens in a new, faster window that also works on PCs where the old one stayed white. Everything is where it was. If it gives you trouble, open "3Dii U Builder (safe mode)" for the old window. Also new: a Linux version, 7 colour themes, 12 languages, the Virtual Console menu, sorting and filters, several mods per game and a new keyboard choice.

## Downloads

- **Windows:** `3Dii-U-Builder-2.1.0-windows-2026-12-05.1.zip`. Already have the Builder? It offers this update by itself: press **Update**, then **Restart now**.
- **Linux (new):** `3Dii-U-Builder-2.1.0-linux-2026-12-05.1.tar.gz`. Unpack it, open `3Dii U Builder`, and run `Add to menu.sh` once to find it in your apps menu. On Linux the Builder doesn't update itself yet: download the new .tar.gz when there is one.

## New

- **A new window on Windows.** `3Dii U Builder.exe` now opens a window made with Windows' own tools. It starts faster and works on PCs where the old window stayed white or hung (#124). Everything is still where it was, and your games, settings and builds come along. `3Dii U Builder (safe mode).exe` keeps the old window, for a PC where the new one doesn't work well.
- **Linux.** The whole Builder runs on Linux: the same window, sounds and builds.
- **Colour themes.** Seven of them, under Settings › Appearance.
- **12 languages.** English, Dutch, French, Spanish, German, Italian, Portuguese (Brazil), Russian, Polish, Japanese, Chinese and Korean, each with its help page. Choose yours under Settings. The translations besides Dutch are new: if you speak one, tell us what reads wrong.
- **Virtual Console menu.** Besides New and Classic, a game's menu style can be Virtual Console: the Wii U's DS Virtual Console menu, made from your own copy of a DS Virtual Console game.
- **Your games.** Sort and filter them, star your favourites, and rebuild every game built by an older Builder with **Rebuild outdated**.
- **Several mods per game.** Turn each one on or off and choose the order they go on.
- **How did it play?** After a build, tell the team how the game played on your Wii U or in Cemu. Approved reports update the compatibility list in every Builder.
- **Keyboard choice.** A new Keyboard line in each game's menu: the Wii U's own keyboard (the default), the GamePad overlay, or none (the game gets the text it suggested).
- **Setup wizard** for the files a build needs, **build statistics** on the Builds page, and a Windows notification when a build ends.
- **New 3DS-only games** such as Xenoblade Chronicles 3D can be built now.

## Fixed

- A game whose shaders crashed the shader compiler (Super Street Fighter IV 3D) now builds without those shaders instead of failing. The ones left out are listed in `shader-compiler-crashes.txt`.
- A PC switched off during a build no longer leaves broken compiled files behind that made the next build fail to link.
- Save backups from the game menu say why they failed: no save yet, SD card locked or full, the game still saving.

After the update the Builder shows a short "What's new" once.
