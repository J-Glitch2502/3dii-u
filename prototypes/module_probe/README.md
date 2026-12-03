# Native module loading probe

Run `make` here with `DEVKITPRO` pointing to a Wii U SDK with WUT and devkitPPC. It builds a launcher RPX and two synthetic game RPLs. The modules have a direct `rpl_entry` and no C runtime dependencies.

For the installed-title experiment, place all three outputs in the test title's `code` directory and set its launch argument to `converter_probe.rpx`. Use a distinct test title ID. Run `make stage-sd STAGING_ROOT=/path/to/sd` to place differently named copies of the modules in the SD library. Launch the title under Aroma with console logging enabled. The process stays open until you close it via HOME.

Look for `[converter-probe] title code A/B/A: PASS` and `[converter-probe] SD library A/B/A: PASS`. The probe acquires and releases each module, checks the exported structure size, ABI version, and game ID, then calls into module-owned state twice. Reloading the first module must start its counter over. The SD case uses Aroma-style `~/` paths and unique module names so the title-code modules cannot satisfy the SD loads.

On December 1, 2026, both cases passed in the local Aroma-enabled Cemu fork, using a synthetic title folder and an isolated emulated SD card. Confirm both cases on real hardware before relying on SD RPL loading. This probe does not exercise game-sized modules, save isolation, or launcher updates.

## Converted game code

With a local Builder work directory, run `make converted GENERATED=/path/to/gen_resumable PROGRAM_ID=0xYOUR_3DS_PROGRAM_ID` using the effective program ID in that build's `info.json`. Set `GEOMETRY` to the generated `gs_native.c` if it exists. The compiler builds the generated functions against the versioned host callback table and links one RPL. Build outputs contain game code and must stay local.

For the probe, use `converted_launcher.rpx` as the test title executable and place `converted_game.rpl` at `3ds-converter/probe/converted_game.rpl` on the SD card. The probe rejects an incompatible host ABI, binds a valid host, verifies the dispatch table, releases the module, and repeats. A successful bind establishes that the code and its metadata are loadable. Guest execution also needs a full initialized runtime, guest memory, and the game's assets.

The December 1, 2026 Cemu run loaded and reloaded a 1.9 MiB converted RPL from the emulated SD card and validated all 16,245 dispatch entries. The case had no CRO or native geometry entries. Hardware loading and guest execution remain to be verified.

## Urban Champion save-area boot test

Build the boot RPX with `tools/linux/native_build.py code --resumable --module-runtime-probe` and the prepared Urban Champion inputs. Keep the normal title content alongside it. Place the matching Urban Champion RPL in the title's common save as `converter-module.rpl`. The boot RPX copies that file to a title-specific staging path on SD for Aroma's module loader. It keeps the loaded RPL bound for the life of the process.

On December 1, 2026, the Cemu Aroma fork booted Urban Champion through this path. Replacing only the common-save RPL with a separately compiled variant reached the first rendered frame again. The installed boot RPX and a fixture in the account-save directory retained their hashes. This test used an unpacked title and a synthetic save marker. Gameplay save creation, WUP installation, module authenticity and rollback, and the native filesystem behavior on hardware still require verification.

The shared-storage boot test rebuilt Urban Champion's GX2 shaders with the standard Builder compiler, including the separate fallback pack. The titles' shader files and three system archive files were moved out of the unpacked Cemu title. The module stayed in its common save, the shader pack came from `3ds-converter/shaders/0004000000054500` on emulated SD, and the shared archives were staged under `3ds-converter/system-archives`. Cemu bound 16,245 game entries, selected the SD shader pack and reported 958 fallback entries before its first frame. The runtime probe's SD shader path is temporary. Installed placement and GX2 automatic installation are outside this test.

The initial shared boot log reported a host VBlank while the Wii U launch artwork was still displayed. Python debugging identified a failed guest heap request. The module compiler had selected the generic CPU header and read little-endian 3DS memory in PowerPC byte order. With the Wii U CPU header first on the include path, the corrected module allocated its heap, presented guest graphics, and visibly reached the 3D Classics Urban Champion title screen in Cemu with the rebuilt shared shaders.


## Shared HOME Menu launch experiment

The module runtime consumes a one-shot 16-digit guest program ID from `/vol/save/common/converter-next-title`. For the Cemu fixture, place `module.rpl` and `content/` under `/vol/save/common/converter-games/<program-id>/`. The runtime verifies the ExHeader program ID before accepting the request, and the module binder checks the module ABI and program ID. The HOME Menu keeps its own initial module in `/vol/save/common/converter-module.rpl`. Its test catalog assets are staged in `/vol/content/converter-library`.

The guest issues PrepareToStartApplication and StartApplication. The runtime queues the validated title ID, flushes pending saves, and relaunches the current Wii U title after publishing the selection. The in-game Close Game and Return to 3DS HOME action flushes pending saves and requests a HOME Menu boot. The relaunch ends the current game session. The current fixture uses manually staged files. Catalog import, module integrity checks, and the game round trip remain to be verified.
