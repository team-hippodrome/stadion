# stadion
> Stadium - From Latin stadium (“a measure of length, a race course”) (commonly one-eighth of a Roman mile; translated in early English Bibles by furlong), from Ancient Greek στάδιον (**stádion**, “a measure of length, a running track”), especially the track at Olympia, which was one stadium in length.

Stadion is a native PC and Android port of an N64 game, built on a fork of [libultraship](https://github.com/team-hippodrome/libultraship) and our decomp [pokestadium](https://github.com/team-hippodrome/pokestadium). The game is now available to be played on:
- Windows (x64 and ARM64)
- macOS (Apple Silicon)
- Linux (x86_64 AppImage)
- Android (ARM64, Android 10 or newer)

To download the game, please see the [latest release](https://github.com/team-hippodrome/stadion/releases/latest).

> **Note:** You must supply your own big-endian `.z64` ROM (32 MiB): USA 1.0, Rev 1 or Rev 2, Europe (English 1.0 or Rev 1), France, Germany, Spain, Italy or Japan (ポケモンスタジアム２). See the [supported ROM checksums](docs/USAGE.md#1-verify-your-rom). Transfer Pak and Game Boy Tower features also need your own Game Boy ROMs and saves.

<a href="https://quiverlauncher.com/apps/pokemon-stadium-stadion">
  <img src="https://cdn.quiverlauncher.com/v1/badges/pokemon-stadium-stadion/installs.svg" alt="Quiver Launcher installs" height="26" />
</a>

- [**Join our Discord server**](https://discord.com/invite/8EvuQxbxu8)
- [**Report an issue**](https://github.com/team-hippodrome/stadion/issues/new/choose)
- [**Building Instructions**](docs/BUILDING.md)
- [**Setup, settings and troubleshooting**](docs/USAGE.md)

## Features
- Full Transfer Pak support with your own Game Boy ROMs and saves.
- Built-in Game Boy Tower.
- Local multiplayer for up to 4 players, with keyboard and controller mapping.
- Widescreen support.
- High internal resolutions, up to 2160p or your window's full size.
- Anti-aliasing.
- HD texture packs built from your own ROM with [Stadium4x](docs/USAGE.md#hd-texture-packs).
- Frame interpolation for smooth motion.
- DirectX 11, OpenGL, Metal and Vulkan renderers.
- A launcher that checks your ROM and save files, imports existing N64 saves and backs them up automatically.
- Restored Content from the Japanese and English versions.
- Harder Vs Mewtwo Fight.
- Continues in the Gym Leader Castle.
- Bug Fixes.
- Trainer Memory: have a record of what moves opponent trainers have used,
- Move Queuing: Press Z during move animations to queue a move.
- Hue editor to change your Pokemon's hue without changing its nickname.
- Move descriptions: Press the D pad to get a description of moves.
- Watch Pokemon Showdown replays in-game.
- Highly Customizable mechanics rules: from gen1 purist to modern Pokemon.

## Acknowledgments
- The [decompilation contributors](https://github.com/michiiik/pokestadium).
- The [libultraship contributors](https://github.com/Kenix3/libultraship).
- [Harbour Masters](https://github.com/HarbourMasters) for the porting framework and tooling used by this project.

---

Part of the [R.A.I.D. (Retro AI Development) Community](https://discord.gg/tCpZzcFwv8)

## Verify a release download

For a release with [Minisign](https://jedisct1.github.io/minisign/) signatures, download the package and its matching `.minisig` file into the same directory. Replace `PACKAGE` with the package filename and run the following command.

```sh
minisign -Vm PACKAGE -P RWRr+rK0dKvxwhsCRkosXJqlMER9uDB+5PtCH8ZYp/sZpaWb7y9DpPmi
```

The [Team Hippodrome public key](team-hippodrome.pub) verifies release packages for Stadion, Plethron, and Diaulos. Check that the filename in the verified comment matches the package and version you intended to download.
