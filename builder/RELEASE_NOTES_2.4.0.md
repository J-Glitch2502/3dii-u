3Dii U Builder 2.4.0 gives your games a new in-game menu in the style of the Wii U, where you can also choose what each button does. Miis and names now use the Wii U's own look and keyboard, and the Builder explains what went wrong when a game stops. The menu and most fixes are part of each game, so **build and install your games again with 2.4.0** to get them.

The Mii list, the keyboard and the DS Virtual Console menu made on the console were tried on a Wii U, in *Tomodachi Life* only. The new menu was tried in Cemu. The other fixes have passed our checks on a PC, but not a real Wii U yet, so please [tell us](https://github.com/J-Glitch2502/3dii-u/issues) how they work for you.

## Downloads

- **Windows.** Download `3Dii-U-Builder-2.4.0-windows-2026-12-22.1.zip` from the assets below. If you already use the Windows Builder, choose **Update**, then **Restart now**.
- **Linux.** With 2.3.1, choose **Update**, then **Restart now**. Otherwise download `3Dii-U-Builder-2.4.0-linux-2026-12-22.1.tar.gz` and unpack it in place of the old folder. Your games and settings are kept elsewhere and stay.
- **macOS source build.** The source includes [build instructions](https://github.com/J-Glitch2502/3dii-u/blob/v2.4.0/builder/README.md) for Apple silicon Macs with macOS 13 or later.

## The new in-game menu

- **Six pages** (Game, Screens, Saves, Online, System and Exit) replace the one long list. Every controller and the touch screen work it, and you choose a screen layout from pictures while the TV shows your game in it. Returning to the Wii U Menu now asks first.
- **Choose what each button does.** System > Buttons shows your controller with what each button works as: the GamePad, Pro Controller, GameCube controller, Wii Remote with or without a Nunchuk, and Classic Controller. Your choices are kept for each game and each kind of controller. The menu itself always has the usual buttons.
- **The Wii U's own pictures.** On a console with Aroma, the menu's icons and the hand that points with a Wii Remote come from your own System Settings. If the Builder finds your own copy of *Super Smash Bros. for Wii U* in Cemu's games, Downloads, Documents or Desktop, the controllers' pictures come from it. Without them you get our own drawings. None of Nintendo's pictures are in the Builder.
- The Classic menu is still there, under the menu styles.

## Miis, the keyboard and the DS menu

By sennecaelen, in [pull request 489](https://github.com/J-Glitch2502/3dii-u/pull/489):

- **Choosing a Mii** has the look of the Wii U's own list, with each Mii's face, on the TV and the GamePad.
- **Typing** uses the Wii U's own keyboard. It no longer crashes the console when you confirm a name, and it takes every controller. Our own GamePad keyboard is gone.
- **The DS Virtual Console menu** can be made on the Wii U itself, from a DS Virtual Console game installed there. This needs Aroma.

## The Builder

- **What the logs say.** Get logs now reads the logs it copies, and says in plain words why a game stopped, froze or couldn't save and what you can do.
- **What's new for your games** lists what a new build gives each game you built with an older Builder.
- The pages have names in the side bar, and Your games shows more games at once.
- Building works when your files and the Builder are on different drives, and missing 3DS system files are named.

## Fixes

- **Closing a game** has a time limit, so it shouldn't freeze the console any more.
- **Memory.** The game frees more memory when it runs full, which should help long sessions of *A Link Between Worlds*.
- **3DS saves** you pack into a build go in at the first start.
- **Classic Controller.** Pushing its left stick to the right no longer opens the menu.
- **Wii Remote and Balance Board.** Tilting them now moves the 3DS the right way, and the pointer is steadier.
- A GamePad may be switched on after the game has started.

The compatibility list has the latest playtest reports.

## Known problems

- *Mario Kart 7* can freeze on the Wii U within the first minutes. The cause hasn't been found.
- *Pokémon Ultra Sun* and some other games can still stop on the Wii U. If a game does, use **Get logs** and attach the files to your report.

## Before you update

The first build with a new Builder version takes longer, as it compiles the runtime and shaders again. Back up your saves before replacing an installed game.

Thanks to sennecaelen, and to everyone who sent reports and logs. [Third-party credits and licenses](https://github.com/J-Glitch2502/3dii-u/blob/v2.4.0/THIRD_PARTY_LICENSES.md)
