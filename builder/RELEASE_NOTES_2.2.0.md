3Dii U Builder 2.2.0 expands mod support, adds texture packs and GameBanana browsing, and improves memory handling in recompiled games. Rebuild an existing game with 2.2.0 to pick up the new runtime.

## Downloads

- **Windows.** Download `3Dii-U-Builder-2.2.0-windows-2026-12-12.2.zip` from the assets below. If you already use the Windows Builder, choose **Update**, then **Restart now**.
- **macOS source build.** The source includes [build instructions](https://github.com/J-Glitch2502/3dii-u/blob/v2.2.0/builder/README.md) for Apple silicon Macs with macOS 13 or later.

## Mods and texture packs

- **Add more kinds of mods from the game’s Mods section.** Pick or drop a folder, a `.zip`, `.7z`, `.rar`, or an `.xdelta` patch. The Builder reads Luma3DS, Azahar, and Citra layouts, loose game files, and `code.bin`, IPS, and BPS code patches. It recompiles modded code alongside the game.
- **Find mods on GameBanana.** Open **More mods** to browse, search, and download into the game’s mod list. The Builder checks each download’s size and checksum against GameBanana’s listing and filters adult listings and downloads that fail the site’s virus check.
- **Match mods to your game version.** The Builder selects the matching folder in mods that ship multiple versions and warns about a version mismatch when it can read the game version. The order of enabled mods still determines which file wins when two mods replace it.
- **Install a modded game beside the original.** A separate WUP install can have its own name, art, sound, and save. You can start it with a copy of the original game’s save.
- **Use Citra and Azahar texture packs.** Add packs with supported `tex1_*` PNG or DDS textures. The Builder resizes and packs replacements for the Wii U GPU. The runtime loads them as needed and frees unused textures when memory is tight.
- **The Builder rejects runtime-only Luma plugins** such as the `.3gx` used by CTGP-7. Modded builds are treated as untested in the compatibility list.

## Wii U and Cemu

- **The Wii U keyboard is now the default.** The native keyboard had been falling back to the GamePad overlay because its working memory limit was too low. The overlay and **Off** are still available in the in-game menu. Cemu falls back to the overlay when the system keyboard is unavailable.
- **Click the left stick to open the in-game menu.** ZL+ZR is free for game controls by default. You can re-enable that shortcut in Builder settings.
- **Game start-up sounds play from the game itself.** Rebuild to hear the configured sound when the game launches.
- **Mario Kart 7 preloads course music.** New builds and WUP update builds include read-ahead data for the American, European, and Japanese versions, intended to reduce stalls while music loads; Wii U frame-pacing results still need hardware confirmation.
- **Fixed a Cemu first-save failure.** Shared Mii data lookups no longer unmount save storage. This fixes the first-save format error reported for *Luigi’s Mansion: Dark Moon*.
- **Lower memory use during play.** The renderer limits how many draw states it keeps and frees idle graphics resources when memory gets tight. Finished game threads are cleaned up while existing handles and saved checkpoints still work. Graphics transfers also do less redundant work.
- **Expanded shader discovery and precompilation.** The Builder detects shaders in LZ13-compressed assets and includes shader states recorded from the openings of *Pokémon Ultra Sun* and *Pokémon Ultra Moon*. Repeat Windows builds reuse completed shader compiler work.
- **Improved startup service handling.** The runtime now handles the BOSS task-property requests made by *Ambassador Certificate* during startup.

## Builder and compatibility

- Windows builds and Homebrew output use compatible short paths for accented and non-ASCII folder names. If Windows cannot supply a compatible path, the Builder explains how to choose another folder.
- Linux builds of the Builder use the distribution’s trusted certificates, fixing HTTPS downloads on systems such as Manjaro. Start-up sound previews also work through the Builder’s Linux audio player.
- GameTDB covers keep their full artwork when resized. The project now includes a [French README](https://github.com/J-Glitch2502/3dii-u/blob/v2.2.0/README.fr.md).
- **How did it play?** accepts reports for Wii U, Cemu, or both. Approved community results feed the compatibility list, and the Builder refreshes library status hourly. The 2.2.0 **What’s new** screen is translated into the existing 12 languages.

## Testing and credits

- All 117 automated check groups passed across the full run and targeted reruns. In Cemu, the updated *Pokémon Ultra Sun* build reached a wild Yungoos battle, returned to the field, saved, and reloaded after restarting. The measured run had a median of 30.1 FPS. Earlier Cemu checks covered the opening of *Metroid: Samus Returns* at 1080p and outdoor gameplay in *Pokémon Ultra Moon*.
- Thanks to **creeper88-boy** for the Builder, mod and texture support, macOS work, keyboard, start-up sound, and Mario Kart 7 changes. Thanks to **Coolguy5001** and **Mertoxx07** for graphics and memory work, **Clone-34242342 (Little_mac)** for the shader caching work, **supermafari007** for the cover-sizing approach, **CGdiego** for the BOSS service work, and **I-Playz-S** for the French README.
- Thanks also to **syntcity** for the Builder’s design and art, **Walegy** for the Virtual Console-style icons, **sennecaelen**, **matte-oss**, **s58faster**, and everyone who submitted playtest reports. [Third-party credits and licenses](https://github.com/J-Glitch2502/3dii-u/blob/v2.2.0/THIRD_PARTY_LICENSES.md)

## Before you update

Rebuild games to receive runtime changes. This update does not establish that every game or mod works: the gameplay results above are from Cemu, and physical Wii U verification remains important. Native Mac and Linux 2.2.0 packages are not included in this Windows release.
