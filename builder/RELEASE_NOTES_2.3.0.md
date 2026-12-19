3Dii U Builder 2.3.0 adds Wii Remotes and GameCube controllers, more ways to show the two screens, a button that fetches logs from your Wii U, and a fix for games that stopped with "Out of memory". Rebuild your games with 2.3.0 to get the changes in the games themselves.

## Downloads

- **Windows.** Download `3Dii-U-Builder-2.3.0-windows-2026-12-19.1.zip` from the assets below. If you already use the Windows Builder, choose **Update**, then **Restart now**.
- **Linux.** Download `3Dii-U-Builder-2.3.0-linux-2026-12-19.1.tar.gz` and unpack it in place of the old folder. The Linux Builder doesn't update itself. Your games and settings are kept elsewhere and stay.
- **macOS source build.** The source includes [build instructions](https://github.com/J-Glitch2502/3dii-u/blob/v2.3.0/builder/README.md) for Apple silicon Macs with macOS 13 or later.

## Controllers

- **Wii Remote.** Play with a Wii Remote and Nunchuk, with a Classic Controller, or with the Wii Remote alone held sideways. Press + and − together for the in-game menu.
- **Touch from the couch.** Point a Wii Remote at the bottom screen on the TV and press A to touch it, so a game can be played on the TV alone.
- **Motion.** Tilting a Wii Remote moves the 3DS in games with motion controls. One with MotionPlus gives its gyro too.
- **Wii Balance Board.** While you stand on it, leaning turns the 3DS.
- **GameCube controllers.** Nintendo's GameCube Controller Adapter for Wii U works with up to four controllers. Press START and Z together for the in-game menu.

| 3DS | Wii Remote + Nunchuk | Wii Remote, sideways | Classic Controller | GameCube |
|---|---|---|---|---|
| Circle Pad | Nunchuk stick | – | left stick | stick |
| C-stick | – | – | right stick | C-stick |
| D-pad | D-pad | D-pad | D-pad | D-pad |
| A / B | A / B | 2 / 1 | A / B | A / B |
| X / Y | 1 / 2 | A / B | X / Y | X / Y |
| L / R | Z / C | – | L / R | L / R |
| START / SELECT | + / − | + / − | + / − | START / Z |

## Screen layouts

- **New GamePad layouts:** a large top screen with a small bottom one, a large bottom screen with a small top one, and the touch screen stretched over the whole GamePad.
- **Book layouts** turn both screens a quarter for games held like a book, with the touch screen on the right or the left, on the GamePad and the TV.
- The DS Virtual Console menu offers the new layouts too.

## Games

- **"Out of memory" fixed.** When a game's memory fills up, the runtime now makes room and keeps playing. A player whose *Kirby: Planet Robobot* stopped with this message confirmed the fix on a Wii U.
- **Single Screen Experience for *Ocarina of Time 3D*.** The mod's added code is now recompiled in full, and its character and environment shadows are drawn. It has been played in Cemu with version 3.3 for the American game. The final version has not been checked on a Wii U, and the European version has not been played yet.
- **Shader states for seven more games** are compiled ahead of time, which means fewer stutters the first time a scene appears.
- **Saves and the keyboard.** A possible hang between saving and the save quota check is fixed, quitting waits for saves with a time limit, and the Wii U keyboard follows the game's own rules for what may be typed.

## Builder

- **Get logs.** Beside your Wii U's address, this button copies your games' logs and crash reports from the console to your PC over FTP. Attach them when you report a problem.
- The finished game can be written to a different drive than the one the Builder works on.
- The compatibility list has new playtest reports, including *Super Mario 3D Land*, fully playable on the Wii U.

## Testing and credits

- On a Wii U: the controllers and the new layouts were tried in *Ocarina of Time 3D*, and the memory fix in *Kirby: Planet Robobot*. Not checked on a console yet: the directions of the motion controls, the Balance Board and the GameCube adapter. Reports are welcome.
- Thanks to **creeper88-boy** for the controllers, layouts, log button and memory fix, **supermafari007** for the shader states, and everyone who tested and sent playtest reports.
- Thanks also to **syntcity** for the Builder's design and art and **Walegy** for the Virtual Console-style icons. [Third-party credits and licenses](https://github.com/J-Glitch2502/3dii-u/blob/v2.3.0/THIRD_PARTY_LICENSES.md)

## Known problems

- *Mario Kart 7* can freeze on the Wii U within the first minutes. The cause hasn't been found. *Ocarina of Time 3D* froze once in a cutscene during testing. If a game freezes, use **Get logs** and send us the logs with a photo of the screen.

## Before you update

Rebuild games to receive the changes above. The first build with a new Builder version takes longer, as it compiles the runtime and shaders again. Back up your saves before replacing an installed game.
