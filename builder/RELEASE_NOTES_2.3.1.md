3Dii U Builder 2.3.1 fixes the controllers added in 2.3.0: for some players a Nunchuk's stick, Classic Controllers, the GameCube adapter and the Wii Balance Board didn't work. The Linux Builder can now update itself too. The controller code is part of each game, so **build and install your games again with 2.3.1** to get the fixes.

These fixes come from players' reports and logs, and have passed our checks on a PC. They haven't been tried on a real Wii U yet, so please tell us in [issue 470](https://github.com/J-Glitch2502/3dii-u/issues/470) how they work for you.

## Downloads

- **Windows.** Download `3Dii-U-Builder-2.3.1-windows-2026-12-20.1.zip` from the assets below. If you already use the Windows Builder, choose **Update**, then **Restart now**.
- **Linux.** Download `3Dii-U-Builder-2.3.1-linux-2026-12-20.1.tar.gz` and unpack it in place of the old folder, one last time by hand: from 2.3.1 on, the Linux Builder updates itself. Your games and settings are kept elsewhere and stay.
- **macOS source build.** The source includes [build instructions](https://github.com/J-Glitch2502/3dii-u/blob/v2.3.1/builder/README.md) for Apple silicon Macs with macOS 13 or later.

## Controllers

- **Nunchuk.** Its stick could stay dead when the Wii Remote was on before the Nunchuk was found. The stick and the MotionPlus gyro are now meant to work together. If a Nunchuk can't be read that way, the gyro turns off after a few seconds and the stick keeps working.
- **Classic Controller.** Its buttons and sticks could be ignored for the same reason. It is now read by itself.
- **GameCube adapter.** Games never recognised Nintendo's adapter, so its controllers did nothing.
- **Wii Balance Board.** Its empty weight was read wrong, so a game thought someone was always standing on it. The board turns the 3DS (its gyro), so it does nothing in games that only use tilt.
- A game's log now says which controllers connect. If something still doesn't work, use **Get logs** and attach the files to your report.

## Updates on Linux

When a new version is out, the Linux Builder now offers it as the Windows one does: choose **Update**, then **Restart now**. The download is checked before it's used, the folder you unpacked is left as it is, and if a new version doesn't start, the old one keeps working.

Everything else is as in [2.3.0](https://github.com/J-Glitch2502/3dii-u/releases/tag/v2.3.0), with the latest playtest reports in the compatibility list.

## Known problems

- *A Link Between Worlds* can still stop in a long session with "out of memory for a ... byte surface". This is a different fault from the one 2.3.0 fixed.
- *Mario Kart 7* can freeze on the Wii U within the first minutes. The cause hasn't been found.

## Before you update

The first build with a new Builder version takes longer, as it compiles the runtime and shaders again. Back up your saves before replacing an installed game.

Thanks to everyone who reported the controller problems. [Third-party credits and licenses](https://github.com/J-Glitch2502/3dii-u/blob/v2.3.1/THIRD_PARTY_LICENSES.md)
