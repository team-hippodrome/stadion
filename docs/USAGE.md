# Using stadion

Detailed setup, configuration and recovery notes. For the overview, see the [README](../README.md).

## Quick start

stadion does not include game data. You must provide your own supported ROM dump.
Transfer Pak and Game Boy Tower features also require your own compatible Game Boy
ROMs and saves.

### 1. Verify your ROM

The supported base ROMs are the **US and European releases** (English, French, German, Spanish and Italian), in
**big-endian `.z64` format**, each 32 MiB (33,554,432 bytes):

| Release | SHA-1 |
| --- | --- |
| USA 1.0 | `ed7bef5a306f88c0a6e96b15e71fee2ef32058f3` |
| USA Rev 1 (1.1) | `488bb6d112427823d77fcecdd9297fd86875263d` |
| USA Rev 2 (1.2) | `0d3b1d740c6ee6da6923550bf24ad827262fd8c0` |
| Europe (English) 1.0 | `6f26e3c8b35c3232058375e30d19665facb23123` |
| Europe (English) Rev 1 | `9470f899ad0107677b7dfd24e1dd567723a5f84f` |
| France | `4f7267ccaba4a8a9b0ae2cb89e191bc69b153ddc` |
| Germany | `6a25903e733f071e7d6ea54529b7fd60b760cda3` |
| Spain | `f39911ad0bedccc3e44d4338507c73bfa97856bf` |
| Italy | `db5f2797c377fa8957b97465fc5738d6999ff240` |
| Japan (ポケモンスタジアム２) | `074582744c71d7f0569ce960964a7bbe947efd3c` |

The launcher verifies the dump before starting. Unlisted revisions and regions,
patched ROMs, and byte-swapped `.n64` or `.v64` files are not accepted.

Mind the names of the Japanese games: Japan got one Stadium game more than the rest of the world, so the numbers don't
match. The launcher says so when you pick one of the other two.

| In Japan | Outside Japan | |
| --- | --- | --- |
| ポケモンスタジアム | never released | not this one |
| ポケモンスタジアム２ | Pokémon Stadium | **the one Stadion needs** |
| ポケモンスタジアム金銀 | Pokémon Stadium 2 | not this one |

#### Restored content (optional extra ROMs)

Under **Enhancements → Restored content** the launcher asks for the other Stadium releases that have what your ROM
lacks. They are only read for that content:

| Your ROM | The ROM to add | What it adds |
| --- | --- | --- |
| USA 1.0 | Japan | Nintendo Cups, Nidoqueen's *Japanese* animation |
| | and any later western release | Jynx's *Purple* colour |
| Any other English release | Japan | Nintendo Cups, Nidoqueen's *Japanese* animation, Jynx's *Original* colour |
| | or USA 1.0 | Jynx's *Original* colour |
| French, German, Spanish or Italian | any English release | Gallery (your release's text, that ROM's graphics); from USA 1.0 also Jynx's *Original* colour |
| | and Japan | Nintendo Cups, Nidoqueen's *Japanese* animation, Jynx's *Original* colour |
| Japan | any western release | Nidoqueen's *International* animation; from any but USA 1.0 also Jynx's *Purple* colour |

The Japanese release has no Gallery, and no other ROM adds it. The SHA-1 of the Japanese ROM (ポケモンスタジアム２) is in
the table above.

### 2. Download and launch

Choose the package for your system from the
[latest release](https://github.com/team-hippodrome/stadion/releases/latest).
Current downloads and executables use the `stadion` filename prefix.

| Platform | Package | Start |
| --- | --- | --- |
| Windows x64 / ARM64 | ZIP for your architecture | Extract into a writable folder, then run `stadion.exe`. |
| macOS Apple Silicon | ARM64 ZIP | Extract into a writable folder, then open the included app. |
| Linux x86_64 | AppImage | Make it executable, then launch it. Requires glibc 2.39 or newer and system OpenGL drivers. |
| Android ARM64 | APK | Install the APK, then open the app. Requires Android 10 or newer; current releases are debug-signed. |

On macOS, the app is not notarized. If macOS blocks it, use **System Settings →
Privacy & Security → Open Anyway**. On Linux without FUSE, launch the AppImage with
`--appimage-extract-and-run`.

### 3. Select your files and play

In the launcher, select your base ROM. Optionally use **Import save** to bring in
an existing N64 cartridge save, and choose a Game Boy ROM and battery save for each
player's Transfer Pak. Select **PLAY** to start; your choices are remembered.

**Files & help** checks your ROMs, save files and writable folders when it opens
(**Check again** repeats it). Without an imported N64 save, stadion creates a fresh one.

## Configuration

### Launcher language

The launcher is in English, Spanish, Japanese, Portuguese, German, Korean, French and
Italian. It uses the first of your system's preferred languages that it supports, or a
closely related one (Spanish for Catalan, for example), and English otherwise. **Language**
at the top of the launcher picks another one at once. The game's own text has its own
setting, in the game's Options menu, and the save editor is in English.

### Playing the Japanese release

The Japanese ROM (ポケモンスタジアム２) runs as the game itself, with its own rules, screens and text; it needs no other
ROM. It reads Japanese Game Boy cartridges and has its own save file, `stadium-jp.flash`, because its save data is laid
out differently from the other releases'.

The original game writes everything in kana. The first time the launcher has a Japanese ROM, it asks, in its own
language and in Japanese, how to write the game's text:

- **With kanji**: the game's text is shown with kanji, drawn in the port's own font. Kana stay in the game's font.
- **Kana only**: the text as it was on the N64, in the game's font alone.

**Options** in the game changes it at any time.

### Controllers and local multiplayer

Controllers are detected automatically. Each one gets its own player in the order
they were connected: the first is player 1 (on a handheld such as the AYN Thor, its
built-in controls), the second player 2, and so on; the keyboard always plays player 1.
A player with a controller is plugged in for the game, so the multiplayer modes appear
without any setup. Controllers SDL knows (Xbox, PlayStation, Switch Pro, 8BitDo and
most others) work with the default buttons; the Controls panel names them as printed
on the controller (Cross and L1 on a PlayStation pad, for example).

Use **Controls** in the launcher to change a player's buttons. Its header shows the
player's controller with a light that shows button presses; **Change** gives the
player the next connected controller (the player who had it takes this one's place),
and the choice is remembered. A player without a controller can still be marked
**Plugged in**. A connected controller that SDL does not recognize is announced at the
bottom of the panel: **Set it up** asks you to press each button in turn and saves the
result to `gamecontrollerdb.txt` in the data folder, so it is recognized from then on.

| N64 input | Keyboard | Controller |
| --- | --- | --- |
| A / B | X / Z | A / B |
| Z | Left Shift or Space | Right trigger |
| LZ | Left Ctrl | Left trigger |
| Start | Return | Start |
| L / R | Q / E | Shoulder buttons |
| D-pad | Arrow keys | D-pad |
| C-buttons | I / K / J / L | Right stick |
| Analog stick | W / A / S / D | Left stick |

LZ is an extra button of the port (it has no N64 counterpart). It works as Z, except while you pick your Pokémon from
the rentals or a Game Boy and, with the combo button on Map or Guard, in battles (both below). With the **Analog to
digital** enhancement on (the default), the analog stick also works as the D-pad everywhere except the Gallery, Ekans'
Hoop Hurl and the hue picker on a Pokémon's card.

The **Combo button** enhancement (**Enhancements** > **Quality of Life**) is for controllers with four face buttons,
where the C buttons sit on the right stick:

- **Map**: in a battle's move and Pokémon menus, hold LZ and the face buttons are the C buttons: top C Up, right C
  Right, bottom C Down, left C Left. Z is then R (show the list), except that Z still cancels an order you are
  queueing. In a Pokémon menu for more than three, where A and B pick Pokémon, L is B, R is A and Start is L (back).
  The menus show your controller's buttons meanwhile: choose them under **Enhancements** > **Aesthetics** > **Combo
  glyphs** (C buttons, Nintendo, Xbox or PlayStation).
- **Guard**: in battles the C buttons only work while LZ is held, so the stick cannot pick a move by accident.
- **Off** (the default): LZ is Z in battles.

With the **Better rental navigation** enhancement on (the default), these buttons work while you pick your Pokémon from
the rentals or a Game Boy's boxes. The party slot with the gold corners is the one the next pick goes into:

| Button | Function |
| --- | --- |
| A | Put the Pokémon into the chosen slot, after its card is confirmed (replacing the one there) |
| B | Remove the chosen slot's Pokémon (on the empty slot, the last one); leaves the screen when the party is empty |
| Start | Enter with the party as it is, from three Pokémon (from one in Free Battle and Vs. Mewtwo) |
| Z / LZ | Choose the next / previous party slot |
| L / R | Previous / next box |
| C Up / C Down | One page up / down |
| C Right | Sort the list from A to Z, or back to the game's order |
| C Left | Trainer memory (not in Free Battle) |

With the **Level adjustment** enhancement on (the default), a Game Boy Pokémon whose level is outside a cup's range can
still be entered, in the cups and in Event Battle. When you pick it, it goes up to the cup's lowest level or down to its
highest one (51 in the Poké Cup, 26 in the Petit Cup and 16 in the Pika Cup, so that three stay within the total). It
does not go down when it can't be obtained at so low a level, or knows a move it can't have there: it is then listed
greyed out, and a panel names the move. Your save is never changed; a team you register keeps the levels it was picked
at.

In battle the game shows moves a Pokémon can't know, and its trainer's name, in pink. It only knows Red, Blue and
Yellow; the port also accepts moves brought back from Gold, Silver and Crystal (their TMs, egg moves, Crystal's move
tutor and earlier level-up moves).

### Display and graphics

**Screen** selects 4:3 or 16:9. Widescreen shows more of 3D scenes at the sides;
windows with a different aspect ratio use black bars.

**Renderer** selects from the graphics backends included in your build: DirectX 11,
OpenGL, Metal or Vulkan. Restart to apply a change. Vulkan requires a compatible
driver; availability depends on the platform and build. On Windows, **Restart and
apply** reopens the launcher with the selected renderer.

**Graphics** opens the drawing settings; changes apply at once and are kept:
- **Display**: windowed or fullscreen (borderless), applied when the game starts.
  F11 switches in-game. On Android the game is always full screen, and this row is
  **Screen** (4:3 or 16:9) instead.
- **Internal resolution**: the pixels the game is drawn with. **Match window** (the
  default) draws every pixel of the window, Retina and other HiDPI displays included.
  **Native** is the N64's own 320 x 240 (426 x 240 in 16:9); **2x** to **6x** are
  multiples of it; **480p** to **2160p** are fixed heights. Each entry shows its size.
  Lower is much faster on integrated graphics.
- **Scaling**: how a fixed resolution is stretched to the window. **Integer** uses the
  largest whole multiple that fits (sharp, even pixels, black borders), **Sharp** fills
  the window without blurring, **Smooth** fills it with linear filtering. Not used with
  Match window. Picking Native or a multiple switches it to Integer.
- **Anti-aliasing**: MSAA off, 2x, 4x or 8x. It costs speed on weak chips.
- **VSync**: on stops tearing.
- **Smooth motion**: in-between frames for 3D scenes. Doubles the drawing work.
- **Keep full speed**: when the graphics chip cannot keep up, frames are skipped so
  the game and its sound keep their speed instead of slowing down and stuttering.
- **HD textures**: a Stadium4x texture pack (`.sds4`), read when the game starts; see
  [HD texture packs](#hd-texture-packs).

Two presets light up when the settings match them: **Recommended** (Match window, 4x
anti-aliasing, VSync, Smooth motion and Keep full speed on; the default for a new
configuration) and **Low-power** (for chips such as Intel HD 520: 2x, Smooth scaling,
anti-aliasing and Smooth motion off, VSync and Keep full speed on). A smaller window
helps as well, and DirectX or OpenGL can be faster than the other on some chips.

#### HD texture packs

Stadion reads the `.sds4` packs of **Stadium4x**, the builder of the
[Stadion DS](https://github.com/exusxt/stadion-ds) fork. There is no pack to download: you
build it on a PC from your own ROM, following the
[builder's guide](https://github.com/exusxt/stadion-ds/blob/main/tools/stadium4x/README.md).
It exports the ROM's textures, an AI upscaler (chaiNNer) enlarges them 4x, and the builder
packs the result.

Then choose the file under **Graphics > HD textures > Add** (on Android it is copied into the
app, which can take a while). A pack works best with the ROM it was built from. With another
release, the pictures both have in common are still replaced, and the rest, such as pictures
with text, stay as they are. The builder does not cover everything, so a few textures keep
their original resolution with any pack. Older `.htc` packs cannot be used.

**Sound** opens the sound settings; changes apply at once and are kept:
- **Master**, **Music**, **Sound effects**, **Voices** (Pokémon cries and the announcer)
  and **Game Boy** (the GB Tower) volumes.
- **Sound**: on or off. **In the background**: keep playing or mute while another
  window is in front.
- **Sound delay**: short, normal or long. Long helps when the sound crackles on a slow
  PC; it applies when the game starts.

Stereo or mono is set in the game's own Options menu.

Compiled shaders are saved in `shadercache/` beside the settings for DirectX 11,
Vulkan, and OpenGL drivers that support program binaries. Later launches reuse
matching compiler output. Invalid entries are rebuilt automatically. For
diagnostics, `PORT_TRACE_SHADER_CACHE=1` logs cache hits and writes, and
`PORT_NO_SHADER_DISK_CACHE=1` disables this cache.

`PORT_TRACE_RENDER_SPIKES=1` reports frames exceeding 50 ms with shader, texture
upload, draw, and presentation timings. `PORT_RENDER_SPIKE_MS` sets the threshold.
Use `PORT_TRACE_RENDER_TIMING=1` for the full per-frame timing trace.
The optional `shader_cache_check` build target tests corrupted and truncated
entries, concurrent writes, and unavailable storage. Run it with an empty scratch
directory as its argument.

For a GPU copy regression check, configure an evidence build with
`-DCMAKE_PROJECT_INCLUDE="$PWD/cmake/evidence.cmake"`
`-DPORT_EVID_FILES="(game_state.c|battle_prep_)"`, then run
`python3 tools/rtt_check.py <output> --bin <binary> --backend opengl`
(or `metal`, `vulkan`, `directx`). It displays the castle's defeated-trainer card
and checks the preserved portrait target against its original RGBA16 pixels, including alpha.
`PORT_CHECK_RTT_INIT=1` enables the same readback diagnostics during other runs.

### Transfer Pak and Game Boy Tower

Select a compatible Game Boy cartridge ROM and battery save for each player in the
launcher. Transfer Pak features use these files for cartridge access; the Game Boy
Tower runs compatible cartridges through the built-in Game Boy core. Use a separate
save file for each player. **Check setup** reports file and save-size problems before
you start.

On desktop, Stadion reads the linked save each time it starts, so progress you save in another
emulator shows up without linking it again. Close Stadion before you play the Game Boy game
elsewhere. If another program changes the save file while Stadion is running, the game stops
with a message and leaves the newer save as it is. Close Stadion and start it again to
continue with the newer save. A Stadium Cup or Gym Leader Castle battle you were playing is
suspended, as with the game's own save between battles: choose **Pokémon Stadium** on the main menu to
resume it from the start of the battle. It takes the place of a battle you had suspended
before. The castle's rival battle can't be suspended.

On Android, **Change** under a player's save keeps access to the file you pick. Stadion reads it
at each start and writes trades and moved Pokémon back to it, through a copy in the app's own
files. Saves linked with a version before this was added are plain copies: pick them again once.
If the file is moved, or your storage app gives no lasting access, Stadion says so and uses its copy.

### Showdown replays

**REPLAYS** on the main menu, beside Gallery and Options, plays Gen 1 battles from Pokémon Showdown as Stadium battles.
Save a battle with the **Download** button on its page at replay.pokemonshowdown.com, then drag the file onto the
Stadion window, or put it in the `replays` folder beside your settings (Stadion makes the folder on your first visit).
The page's `.html`, its `.json` and a plain battle log all work. On Android only the folder does.

The list shows the newest first: A plays a replay, B goes back, and left and right turn the page. START ends a battle
early and returns to the list. To take a replay off the list, delete its file from `replays`.

Replays run on the battle engine's own setting for Game Boy rules, and every order, hit, critical hit, side effect and
amount of damage follows the log. A few things are filled in:

- A log only names the moves that were used and the Pokémon that came out, so a replay holds only those.
- DVs and Stat Exp are the maximum, Showdown's Gen 1 defaults.
- A log may give HP as a percentage, so the numbers shown can be a few HP off the original battle's.
- Trainer names are cut to 10 characters, and characters that the game's font lacks are left out.

Logs carry no colours. **Replay hues** (**Enhancements** > **Aesthetics**, off by default) gives the replays' Pokémon
random ones: Non-nicknamed (only those without a nickname) or All. Each keeps the same colour every time, also in other
replays of the same trainer. The hues stay in the species' own range unless Hue choice is Unrestricted.

Cheats and queued orders do nothing during a replay. Battles of other generations are refused.

### Gags

Jokes, all off by default, under **Enhancements** > **Gags**:

- **Baldtres**: Moltres without the flame on its head.
- **Metronome Mode**: every move turns into Metronome, for both sides, and no move costs PP. Showdown replays are left
  alone.
- **Missingno Rental**: MissingNo., after the last rental Pokémon in every mode.

### Cheats

Cheats are all off by default. Tick **Debug** in the launcher, then open **Cheats**
beside **Save editor** (on handhelds: **Files & help** > **Cheats**). The button stays
visible, in amber, while any cheat is set.

- **Stadium battles**: Infinite HP, Infinite PP, Status always good, Your moves never
  miss, Opponent never hits, Always your turn first, Perfect stats and Opponent
  minimum stats. Each is ticked per player (1P to 4P, by controller port) and never
  applies to the COM. They change the running battle only, never the N64 save.
- **Enter any Pokémon** (in the same list) lifts the entry rules when that player picks
  or registers a party: any species at any level, and the same Pokémon as often as you
  like, in every cup, with no total level limit. The rental list has all 151 species, at
  the level of the cup's own rentals. A team registered this way is saved as usual and
  can still be used after the cheat is turned off.
- **Game Boy**: GameShark codes (`01VVLLHH`, work RAM `C000`-`DFFF`) for the cartridge
  in each Transfer Pak, written every Game Boy frame while the GB Tower runs it. If
  you save in the Game Boy game, what the codes changed is kept in its save.

## Saves and settings

On desktop, `stadion.cfg.json`, logs and the default `saves/` folder live beside
the launcher: the executable on Windows, the app bundle on macOS, or the AppImage on
Linux. Keep these in a writable folder. Move the config and `saves/` with the launcher
to keep your settings and progress. `SHIP_HOME` overrides the data folder.

Android uses `/sdcard/Android/data/com.teamhippodrome.stadion/files`.
Files selected through its picker are copied into the app's `imported/` folder.

**Import save** accepts raw 128 KiB N64 cartridge saves (`.flash`, `.fla`, `.sra`,
`.sav` or `.bin`), including recognized byte-swapped emulator dumps. It creates a
working copy in `saves/` and preserves the original. Emulator save states and
Controller Pak files are not supported cartridge saves.

**Files & help** shows the active N64 save (size, last change, backups kept) with
**Save editor** and **Export save**, and where the settings and saves are; on desktop
it can open those folders. Android exports also offer the system **Save as** picker.

Save writes replace the active file atomically. Before the first overwrite in each
session, the previous save is backed up in `<save filename>.backups/`; the five newest
session snapshots are kept. To restore one, close the game, keep a copy of your
current save, then copy the chosen `.bak` over the active save file.

## Help and recovery

If **Auto-play** skips the launcher, hold **Shift** while starting, or run:

```sh
stadion --launcher
```

If graphics initialization fails, run `stadion --safe-mode` to reopen the
launcher with OpenGL, or Metal on macOS. Windows commands use `stadion.exe`.
`PORT_FORCE_LAUNCHER=1` and `PORT_SAFE_MODE=1` provide the same recovery options.

Use **Files & help → Export diagnostics** when reporting a problem. Review the
report before attaching it to an
[issue](https://github.com/team-hippodrome/stadion/issues/new/choose), along with your
release version, platform, renderer and steps to reproduce.
