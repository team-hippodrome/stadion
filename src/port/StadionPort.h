#ifndef STADION_PORT_H
#define STADION_PORT_H

// The boundary between the vendored game (game/) and the port (src/port/, the libultraship fork).
//
// Every function that crosses that boundary is declared here, once, in both directions:
//   - the port's services the game calls (most of this file), and
//   - the hooks the game implements for the port (the last section).
// Game files that use any of it include this header ("StadionPort.h"); the port files that implement it include it
// too, so the compiler checks each definition against the declaration the other side sees.
//
// Rules for this header:
//   - Declare a boundary function here instead of with a local `extern` in a .c/.cpp file.
//   - Use only <stdint.h>/<stddef.h> types: the game sees its SDK shim (src/port/sdk) and the port sees
//     libultraship's headers, and both must be able to include this file.
//   - Port-internal functions (called only between files in src/port/) belong in the port's own headers.
//   - The libultra replacements the game reaches through SDK names (port_osGetTime and the like) stay in
//     src/port/sdk/port_compat.h, next to the #defines that route the SDK names to them.

#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>

#include "rom_layouts.h" // PortRomVersion (plain C, <stdint.h> only)

#ifdef __cplusplus
extern "C" {
#endif

// ---------------------------------------------------------------------------------------------------------------------
// Timing and pacing (src/port/os_devices.cpp)
// ---------------------------------------------------------------------------------------------------------------------

// Retraces (N64 vertical blanks) since boot, on the port's clock: virtual in lockstep mode.
uint64_t Port_ViTick(void);
// Display lists the game has submitted (graphics tasks), drawn or not: the window title's frame rate leaves out the
// stretches in which the game submits none (Engine.cpp UpdateFpsTitle).
uint64_t Port_GameFramesSubmitted(void);
// Whether the N64 logo's hold is paced by retraces (PORT_PACED_LOGO_HOLD, or a replayed recording; n64_logo.c).
int Port_PacedLogoHold(void);
// The N64's loading time where the game's timing counts on it (the boot diorama's model loads, which the music is
// timed around), as waits; off when replaying an input recording made before them.
int Port_LoadWaits(void);
// The display worker's frame buffer for the task it submits (dp_intro.c DisplayTask_Submit), so a scene's new frame
// buffer is known before its first swap.
void Port_NoteFrameBuffer(const void* fb);

// ---------------------------------------------------------------------------------------------------------------------
// Audio (src/port/os_devices.cpp, sound_settings.cpp, audio_hle.cpp, gb_audio_out.cpp)
// ---------------------------------------------------------------------------------------------------------------------

// The game's sound engine runs unless switched off (PORT_GAME_AUDIO=0, or replaying an input recording made before
// the engine was ported). Off, its entry points return at once as they did then.
int Port_GameAudio(void);
#define PORT_AUDIO_OFF() (!Port_GameAudio())
// The launcher's Sound volumes for the parts of the mix (src/port/sound_settings.cpp).
#define PORT_SOUND_MUSIC 0
#define PORT_SOUND_EFFECTS 1
#define PORT_SOUND_VOICES 2
// One part's gain in Q15 (32768: as the game plays it).
// Called by the game's mixer. For music and effects it scales the music player's voice volume (which the synthesizer
// squares), for voices the samples: the result is the same amplitude curve, (slider/100)^2.
int Port_SoundPartGainQ15(int part);
// Records an audio command's full host pointer in a side table keyed by the command's slot; returns the 32-bit value
// the command carries (game/src/libnaudio/n_abi.h PORT_ACMD_ADDR).
unsigned int Port_AcmdAddr(void* cmd, uintptr_t addr, int kind);
// One mixed Game Boy Tower buffer: 16-bit stereo samples in host byte order.
void Port_GbAudioSubmit(const void* samples, uint32_t bytes);
// Bytes still queued in the host's Game Boy Tower sound output.
uint32_t Port_GbAudioQueuedBytes(void);

// ---------------------------------------------------------------------------------------------------------------------
// The loaded ROM (src/port/rom_version.cpp): the game is US Rev 2 code whatever the ROM
// ---------------------------------------------------------------------------------------------------------------------

// A link address read from the loaded ROM's own code (a fragment image) as the Rev 2 link address of the same symbol.
// fragmentRom is the Rev 2 ROM offset of the fragment holding it, 0 for the main segment.
uint32_t Port_RomCodeAddrToGame(uint32_t fragmentRom, uint32_t addr);
uint32_t Port_RomToRaw(uint32_t gameOffset);              // src/port/rom_version.h
size_t Port_RomRead(uint32_t gameOffset, void* dst, size_t size);
uint32_t Port_RomRangeEndToRaw(uint32_t gameStart, uint32_t gameEnd);
// The loaded ROM's release, a PortRomVersion (src/port/rom_layouts.h). The game is Rev 2 code for every ROM, except
// where a European release changed the code itself (wider windows for longer words, other credits, quieter sound
// while the battle music plays): there it takes that release's path, chosen with these at run time where the decomp
// chooses with VERSION_FR and the like when it builds.
int Port_RomVersion(void);
#define PORT_VERSION_IS(v) (Port_RomVersion() == (v))
#define PORT_VERSION_EU PORT_VERSION_IS(PORT_ROM_EU)
#define PORT_VERSION_EU_REV1 PORT_VERSION_IS(PORT_ROM_EU_REV1)
#define PORT_VERSION_FR PORT_VERSION_IS(PORT_ROM_FR)
#define PORT_VERSION_DE PORT_VERSION_IS(PORT_ROM_DE)
#define PORT_VERSION_ES PORT_VERSION_IS(PORT_ROM_ES)
#define PORT_VERSION_IT PORT_VERSION_IS(PORT_ROM_IT)
// the French, German, Spanish and Italian releases (the decomp's VERSION_FR || VERSION_DE || ...)
#define PORT_VERSION_TRANSLATED (PORT_VERSION_FR || PORT_VERSION_DE || PORT_VERSION_ES || PORT_VERSION_IT)
// every European release (VERSION_PAL)
#define PORT_VERSION_PAL (PORT_VERSION_EU || PORT_VERSION_EU_REV1 || PORT_VERSION_TRANSLATED)
// A segment address the code names (an image inside a UI archive, such as D_2001A20) as the loaded ROM keeps it: the
// translated releases rearranged some archives (tools/gen_seg_syms.py).
uintptr_t Port_SegSym(uintptr_t rev2);
#define PORT_SEGSYM(addr) ((__typeof__(&*(addr)))Port_SegSym((uintptr_t)(addr)))
// 0 when the Gallery cannot be entered: the French, German, Spanish and Italian cartridges have no Gallery graphics,
// unless an English ROM was also provided (restored content, src/port/restored_content.cpp)
int Port_GalleryAvailable(void);
// Data the translated releases keep in their own copy of a fragment (images that carry text, which the port does not
// keep): size bytes at link address vram, read once out of the loaded ROM's image of the fragment that Rev 2 keeps at
// ROM offset fragmentRom and links at fragmentVram. NULL when the ROM is too short. Port_FragmentRomWords reads count
// big-endian words as host u32s (the way the port's u32 arrays hold them); Port_FragmentRomWord reads one (0 if none).
const void* Port_FragmentRomData(uintptr_t fragmentRom, uint32_t fragmentVram, uint32_t vram, uint32_t size);
const uint32_t* Port_FragmentRomWords(uintptr_t fragmentRom, uint32_t fragmentVram, uint32_t vram, uint32_t count);
uint32_t Port_FragmentRomWord(uintptr_t fragmentRom, uint32_t fragmentVram, uint32_t vram);
// A file of a ROM archive that restored content takes from another release (src/port/restored_content.h): archiveRaw
// is the archive's start as Port_RomToRaw marks it; sets *start (marked) and *size and returns 1, else 0.
int Port_RestoredArchiveFile(uint32_t archiveRaw, int index, uint32_t* start, uint32_t* size);
// A species' battle cues (PokemonBattleCues, at ROM offset romStart) from the release its model is taken from: the
// offset to read them at (romStart itself for the loaded ROM's own).
uint32_t Port_RestoredBattleCues(int species, uint32_t romStart);

// The Nintendo Cups (nintendo_cup.cpp). Port_NcAvailable: a Japanese ROM was provided beside a western one, so the
// stadium select screen offers Nintendo Cup '97, '98 and '99 beside the Poké Cup. Session mode 3 is the Poké Cup or,
// while Port_NcIs99() is set, Nintendo Cup '99 (the stadium select screen and a resumed session set it).
int Port_NcAvailable(void);
int Port_NcIs99(void);
void Port_NcSet99(int on);
// The session mode, from Session_SetMode (Nintendo Cup '97 takes the Japanese rentals), and reading it back
void Port_NcSetMode(int mode);
int Port_NcMode(void);
// A trainer archive file (archiveRaw: the archive's marked start) that the Nintendo Cups take from the Japanese ROM,
// converted to the western layout: its bytes and size, or NULL for the loaded ROM's own.
const void* Port_NcTrainerFile(uint32_t archiveRaw, int index, uint32_t* size);
// The name, in the chosen text language, of trainer `slot` of such a file (NULL: not a Nintendo Cup's trainer file)
const char* Port_NcTrainerName(int file, int slot);
// The Nintendo Cups' text in the game's encoding and the chosen text language (translation/jp.csv)
#define PORT_NC_TEXT_NAME_97 0
#define PORT_NC_TEXT_NAME_98 1
#define PORT_NC_TEXT_NAME_99 2
#define PORT_NC_TEXT_DESC_97 3
#define PORT_NC_TEXT_DESC_98 4
#define PORT_NC_TEXT_DESC_99 5
#define PORT_NC_TEXT_NO_CHAMPIONS 6
const char* Port_NcText(int id);
// Whether the chosen text language is Japanese (the cleared cup's name is then the Japanese ROM's picture)
int Port_NcTextIsJapanese(void);
// The cup names in the western message tables, for the Nintendo Cups (NULL: the table's own string)
const char* Port_NcTableText(uint32_t table, uint32_t index);
// The backgrounds archive file for a mode's pictures (`file`: the western table's), where the Nintendo Cups differ
int Port_NcBackgroundFile(int mode, int file);
// The marked offset of a Japanese ROM offset (0: no Japanese ROM)
uint32_t Port_NcJapanRom(uint32_t jpOffset);

// ---------------------------------------------------------------------------------------------------------------------
// Input and saves (src/port/os_devices.cpp)
// ---------------------------------------------------------------------------------------------------------------------

// The controllers plugged in, as osContInit's controller bits: 1 always, 2-4 as the launcher's Controls panel,
// PORT_CONTROLLERS or a replayed recording say.
int Port_ControllerBits(void);
// Bracket a multi-page flash write (save_data.c): the save file is written once, at the end, if anything changed.
void Port_BeginFlashBankWrite(void);
void Port_EndFlashBankWrite(void);

// ---------------------------------------------------------------------------------------------------------------------
// Graphics and data translation (src/port/gfx_translate.cpp, interp.cpp, gb_core.c, libultraship fork)
// ---------------------------------------------------------------------------------------------------------------------

// Whether p points into raw ROM-loaded data (N64 byte order, 32-bit addresses) rather than a host-converted copy.
int Port_IsRawData(const void* p);
// A texture/palette descriptor in model data, converted to the host layout (pointer-sized address field).
void* Port_ConvertDesc(void* link);
// Element idx of an array of texture descriptors: 12 bytes apart in ROM data, hostStride apart in host copies.
void* Port_DescAt(void* base, int idx, size_t hostStride);
// The game's segment or fragment maps changed: drop translated display lists, vertices and matrices.
void Port_GfxFlushCache(void);
// A RAM range was freed: forget render targets that lived in it (libultraship fork, interpreter.cpp).
void Port_GfxForgetRenderTargets(const void* start, size_t size);
// Frame interpolation (src/port/interp.cpp): a new frame's display-list buffer, the scene-graph node being drawn.
void Port_InterpBeginFrame(const void* dlStart);
void Port_InterpNode(const void* node);
// Composes a Game Boy Tower frame on the host (the N64 did it in an RSP task; src/port/gb_core.c).
void Port_GbPresent(void* frameBuffer, const void* statusStrip, const void* frameImage, int ox, int oy, int sy,
                    int brightness, int frameBrightness);

// ---------------------------------------------------------------------------------------------------------------------
// Widescreen (src/port/Engine.cpp, os_devices.cpp, libultraship fork interpreter.cpp)
// ---------------------------------------------------------------------------------------------------------------------

// A horizontal view half-angle (binary angle, 0x10000 = 360 degrees) widened for the picture's shape: unchanged at
// 4:3, wider at 16:9. For game checks of what the camera sees, which assume the N64's 4:3 picture.
int16_t Port_WidenViewAngle(int16_t angle);
// Horizontal camera spans follow the projection's width relative to the original 4:3 view.
float Port_WidenViewSpan(float span);
// N64 pixels beside the 4:3 frame on each side of a widescreen picture (0 at 4:3).
int Port_WideMarginN64(void);
// The x of a node of the battle's camera-facing effect grids (Hypnosis' swirl: Trail40, Trail40Variant,
// Trail40GridAlt) for the picture's shape: unchanged at 4:3, wider in widescreen so the grid covers the whole picture.
float Port_WidenEffectGridX(float x);
// The battle's two portrait cameras (CameraNode*): their portraits are anchored like the HUD when drawn
// (battle_engine_main.c Battle_FillActivePokemonThumbnail); set by the battle every frame it draws its HUD; a
// registration older than a few frames no longer counts.
void Port_SetHudAnchorCameras(const void* left, const void* right);
int Port_HudAnchorSide(const void* camera); // -1 left, 1 right, 0 none

// Display-list markers the libultraship fork reads (no-op tags on the N64's microcode). They expand to gDPNoOpTag3,
// so they need the game's GBI headers where they are used.
// Full-screen 2D effects made for the 4:3 picture (the battle's strip wipe): the textured rectangles between these
// markers are stretched over the whole width of a widescreen picture (interpreter.cpp sWideRects).
#define gDPPortWideRectsBegin(pkt) gDPNoOpTag3(pkt, 0x50, 0, 1)
#define gDPPortWideRectsEnd(pkt) gDPNoOpTag3(pkt, 0x50, 0, 0)
// Preserve the CPU pixels of the next colour image before a GPU blend (interpreter.cpp RttInitialize).
#define gDPPortPreserveColorImage(pkt) gDPNoOpTag3(pkt, 0x51, 0, 1)
// The battle HUD in a widescreen picture: what is drawn between these markers moves to the left or right edge of the
// picture (by the margin beside the 4:3 frame) and is not cut at the 4:3 sides (interpreter.cpp sAnchor), so the
// status boxes, portraits and menus slide in from the screen's edges. Nothing changes at 4:3.
#define gDPPortAnchorLeft(pkt) gDPNoOpTag3(pkt, 0x52, 0, 1)
#define gDPPortAnchorRight(pkt) gDPNoOpTag3(pkt, 0x52, 0, 2)
#define gDPPortAnchorEnd(pkt) gDPNoOpTag3(pkt, 0x52, 0, 0)
// Not moved, only not cut at the 4:3 sides (what runs off the N64 screen's edge runs on to the picture's edge); end it
// with gDPPortAnchorEnd.
#define gDPPortNoCut(pkt) gDPNoOpTag3(pkt, 0x52, 0, 3)
// The main picture is a 3D scene's even where 2D drawing comes first: a backdrop of full-screen rectangles drawn
// before any 3D (the Elite Four room's sky, battle_engine_main.c Battle_DrawStageBackdrop) must not make the frame a
// 2D screen, which widescreen keeps inside the 4:3 area (interpreter.cpp s2DRectArea). Nothing changes at 4:3.
#define gDPPort3DScene(pkt) gDPNoOpTag3(pkt, 0x53, 0, 1)

// ---------------------------------------------------------------------------------------------------------------------
// Code and fragments (src/port/port_platform.c, generated by tools/gen_frag_sections.py and gen_fragment_thunks.py)
// ---------------------------------------------------------------------------------------------------------------------

// Web build: whether addr is a WebAssembly function-table index rather than an N64 address.
int Port_IsHostFunction(uintptr_t addr);
// Restores a fragment's .data/.bss as the N64 did on every load (generated frag_sections.c).
void Port_FragmentResetData(void* entry);
// Web build: a thunk of FragmentEntry's type for a fragment entry (generated fragment_thunks.c).
void* Port_FragmentCallable(void* entry);

// ---------------------------------------------------------------------------------------------------------------------
// Debug logging and tracing (src/port/stubs.c, xcheck.cpp); all off unless their PORT_* environment switch is set
// ---------------------------------------------------------------------------------------------------------------------

void Port_LogAlloc(void* p, int n, void* caller);
void Port_LogF2L(float mf[4][4], void* m);
void Port_TraceState(int state);
// Texture packs (texture_pack.cpp): what the game does to a picture between the ROM and the renderer, so the pack's
// copy of it is still found. No-ops without a pack.
// PackTintBegin / End: around recolouring w x h texels in place (func_80018C40, PokeIcon_AdjustImageColors), of 2 or 4
// bytes each; End gets what Begin returned (0: nothing to do) and the game's own colour function for RGBA8888.
// PackPaletteBegin / End: the same around recolouring a palette; End once for each CI texture (siz 0 or 1) that may
// use it. PackJpeg: a JPEG stream and the 16 x 16 RGBA5551 blocks decoded from it (Jpeg_DecodeImage).
typedef uint32_t (*PortTintFn)(uint32_t rgba, uint32_t variant);
uint64_t Port_PackTintBegin(const void* texels, int w, int h, int count, int bytes);
void Port_PackTintEnd(uint64_t original, const void* texels, int w, int h, int bytes, uint32_t variant, PortTintFn tint);
int Port_PackPaletteBegin(const void* palette, int colors);
void Port_PackPaletteEnd(const void* indices, int w, int h, int count, int siz, const void* palette, int colors,
                         uint32_t variant, PortTintFn tint);
void Port_PackJpeg(const uint8_t* jpeg, const void* blocks, int count);
void Port_TraceJpeg(const char* what, int a, int b, int c);
// Camera log (PORT_CAMLOG): the game frame number, and frames since the current move animation started.
unsigned long long Port_CamlogGameFrameNo(void);
unsigned long long Port_CamlogAnimFrame(void);

// A debug switch from the environment, read once per call site: getenv scans the whole environment, and the port's
// debug checks sit in per-frame and per-draw code (Font_DrawChar, the geo renderer, the battle HUD). The switches
// are set before launch and never change while the game runs. (Statement expression: the game builds with clang.)
#define PORT_GETENV_ONCE(name)                                                  \
    ({                                                                          \
        static const char* sPortEnvValue_ = (const char*)1; /* 1: not read */   \
        if (sPortEnvValue_ == (const char*)1) sPortEnvValue_ = getenv(name);    \
        sPortEnvValue_;                                                         \
    })

// ---------------------------------------------------------------------------------------------------------------------
// Battle cross-check against the original game in ares, and scripted battle boot (src/port/xcheck.cpp,
// tools/battle_xcheck.py); all off unless PORT_XCHECK* / PORT_BATTLE* is set
// ---------------------------------------------------------------------------------------------------------------------

int Port_XcheckEnabled(void);
int Port_XcheckForcingRandom(void);
int Port_XcheckCom(void);
int Port_XcheckRandom(int fn, int arg, int* out, void* caller);
int Port_XcheckHasCase(void);
void Port_XcheckPatchMon(int side, int slot, void* battleMon);
int Port_XcheckWantDraw(void);
int Port_XcheckNoMusic(void);
void Port_XcheckGameFrame(void);
void Port_XcheckSfx(int kind, unsigned a, int b, int c);
unsigned long long Port_XcheckOsGetTime(void);
void Port_XcheckWriteEvent(const char* name, const void* state0, const void* state1, const void* scene, unsigned damage,
                           const void* messageQueues);
void Port_XcheckMoveAnim(int side, int move);
int Port_XcheckLoadWait(void);
int Port_XcheckAnimActive(void);
const char* Port_XcheckFramePath(void);
// guRandom's callers while an animation is captured (PORT_XCHECK_GURANDOM=1).
void Port_XcheckGuRandomCalled(void* caller);

int Port_BattleBootActive(void);
int Port_BattleBootMon(int side, int slot, int* species, int* level, char* nick);
int Port_BattleBootHasField(int side, int slot, const char* name);
const char* Port_BattleBootTrainer(int side);
int Port_BattleBootScripted(int side);
int Port_BattleBootMode(int* rule, int* ai);
int Port_BattleBootThink(void);
int Port_BattleBootArena(void); // the case's arena, or -1
int Port_BattleBootRound2(void); // the case says the battle is Round 2's (Vs. Mewtwo: harder_mewtwo.c)
int Port_BattleBootNextAction(int side, int consume, int* arg);
void Port_BattleBootPhase(int phase);
void Port_BattleBootFinished(void);

// ---------------------------------------------------------------------------------------------------------------------
// Pokémon Showdown replays (showdown_replay.cpp reads them, enhancements/showdown_battle.c plays them)
// ---------------------------------------------------------------------------------------------------------------------

// PortReplay_Roll's rolls: what the value decides
enum {
    PORT_REPLAY_ROLL_CRIT,
    PORT_REPLAY_ROLL_CONFUSION,   // whether a confused Pokémon hurts itself
    PORT_REPLAY_ROLL_PARALYSIS,   // whether a paralyzed one moves
    PORT_REPLAY_ROLL_SIDE_EFFECT, // a damaging move's status, lowered stat, confusion or flinching
    PORT_REPLAY_ROLL_HITS,        // how often a move hits
    PORT_REPLAY_ROLL_METRONOME,
    PORT_REPLAY_ROLL_LONG         // how many turns something lasts
};
enum { PORT_REPLAY_DAMAGE_TARGET, PORT_REPLAY_DAMAGE_SELF };

// While no replay plays, every hook does nothing, or gives back the value the game handed it.
struct ActivePokemon;
int PortReplay_Active(void);
int PortReplay_QuitRequested(void);                                                         // Battle_FrameCallback
int PortReplay_CollectAction(struct ActivePokemon* pokemon, struct ActivePokemon* other);   // a side's order
void PortReplay_OrdersGiven(void);                                                          // both orders are in
int PortReplay_Order(int natural);                                                          // who acts first
void PortReplay_Entering(struct ActivePokemon* pokemon);                                    // a Pokémon comes in
void PortReplay_BeforeAction(void);                                                         // Battle_ResolveMonAction
void PortReplay_AfterMove(void);
void PortReplay_AfterResidual(void);
int PortReplay_Roll(int roll, int natural);
int PortReplay_HitCheck(void); // 0 the move hits, 1 it misses, -1 no replay
void PortReplay_Damage(int kind); // sets sBattleDamage
int PortReplay_GotMove(int natural); // Mimic
int PortReplay_DisabledSlot(const uint8_t* moves, int natural);

// The replays folder (showdown_files.cpp). The battles are SdBattle (showdown_replay.h).
struct SdBattle;
void Port_ShowdownReplays_Init(void);    // the window's drop handler
int Port_ShowdownReplays_List(void);     // reads the folder, newest first; how many there are
int Port_ShowdownReplays_Changed(void);  // one was added since
const struct SdBattle* Port_ShowdownReplays_Get(int index);  // valid until the next List
const char* Port_ShowdownReplays_Format(int index);          // "OU", "Ubers"...; valid until the next List
const struct SdBattle* Port_ShowdownReplays_Open(int index); // valid until the next Open: the one to play
const struct SdBattle* Port_ShowdownReplays_BootFile(void);  // PORT_SHOWDOWN_REPLAY=<file>, or NULL
void PortReplay_Begin(const struct SdBattle* battle); // showdown_battle.c: the next battle is this one
void PortReplay_End(void);

// ---------------------------------------------------------------------------------------------------------------------
// Translated text (src/port/text_lookup.cpp; hippodrome-utils docs/specs/TRANSLATION.md)
// ---------------------------------------------------------------------------------------------------------------------

// The text language the player chose (gPort.TextLanguage): translation/<ROM language>.csv's column for it replaces
// the ROM's textdata strings, an empty cell keeping the ROM's own. The strings are in the game's encoding: its
// font's bytes (ASCII, Latin-1, 0xBE/0xA9 for the female/male signs), and two bytes for a character the font lacks:
// lead 0x81-0x9F (PORT_TEXT_WIDE_FIRST..LAST), then 0x80-0xFF (the font draws it from hippodrome-utils' Unifont or Pop).
#define PORT_TEXT_WIDE_FIRST 0x81
#define PORT_TEXT_WIDE_LAST 0x9F
// Table `table`'s string `index` in the chosen language, or NULL for the ROM's own (none chosen, or an empty cell).
// The pointer stays valid until the language changes.
const char* Port_TextLookup(uint32_t table, uint32_t index);
// The Japanese ROM's strings are in its code: with kanji chosen (gPort.JapaneseText 2) a string of the ROM's gives its
// cell in translation/kanji.csv, anything else itself. The printf forms look up the format and each %s string.
const char* Port_JpText(const char* text);
// A name from the ROM's trainer data (a rental or COM Pokémon's, a trainer's) in the chosen text language when that is
// Korean or Portuguese, which have no Stadium release; anything else itself. Only for drawing: the game's records keep the
// ROM's bytes (saves hold them, and a Pokémon's colour comes from its nickname's). The pointer stays valid.
const char* Port_NameText(const char* text);
int Port_JpVsnprintf(char* out, size_t size, const char* fmt, va_list args);
int Port_JpSprintf(char* out, const char* fmt, ...);
// A wide character's glyph at the font set's height (10 to 32 pixels): an IA8 texture of tex_width (a multiple of 8)
// by height texels, draw_width of them drawn, then the pen moves advance pixels. 0 when there is none.
typedef struct PortTextGlyph {
    const uint8_t* tex;
    int tex_width;
    int draw_width;
    int advance;
    int height;
} PortTextGlyph;
int Port_TextGlyph(uint32_t wide_index, int height, PortTextGlyph* out);
// The same glyph in the middle of a 16x16 cell, for letters that are textures of a model (the Hall of Fame's names);
// NULL when there is none. The texels stay valid.
const uint8_t* Port_TextGlyphCell(uint32_t wide_index);
// Portuguese is drawn in the port's font throughout (the ROM font has no ã or õ, and a word in two fonts is hard to
// read): the wide character that stands for the ROM font's byte `code`, or -1 for the ROM font's own glyph.
int Port_TextFontCode(int code);
// The options screen's text-language row (game/src/fragments/options/options.c): its label, the choices (0 is the
// ROM's own text, then each language translation/<ROM language>.csv has a column for), the current choice, and
// setting it (saved in the port's settings). Labels are in the game's encoding.
const char* Port_TextLanguageLabel(void);
int Port_TextLanguageCount(void);
const char* Port_TextLanguageName(int choice);
int Port_TextLanguageChoice(void);
void Port_TextLanguageSet(int choice);
// The options screen's move names row, shown while the language chosen there (Port_TextLanguageName's choice) is
// Portuguese only: whether its text keeps the moves' English names (gPort.EnglishMoveNames). There is no official
// Portuguese translation, and some players prefer the names they know.
int Port_MoveNamesOptionShown(int language);
int Port_MoveNamesEnglish(void);
void Port_MoveNamesSetEnglish(int english);
const char* Port_MoveNamesOptionLabel(void);
const char* Port_MoveNamesOptionValue(int english);
// Whether another program changed the save of the Game Boy game on controller `port` (0-3) since the game started
// (src/port/transfer_pak.cpp): its cartridge reports errors until the next start.
int Port_GbSaveDisturbed(int port);
// The run that is suspended when that stops the game (enhancements/suspend_on_changed_save.c). BattleStarts: the round
// intro of a cup or castle battle; BattleEnds: its result screen; RunEnds: the player leaves the run or finishes it;
// ForChangedSave: the Transfer Pak error for `port` comes up (does nothing for a real one).
void Port_SuspendBattleStarts(void);
void Port_SuspendBattleEnds(void);
void Port_SuspendRunEnds(void);
void Port_SuspendForChangedSave(int port);
// The port's own string `id` (translation/port.csv) in the chosen text language, or the ROM's language when none is
// chosen, in the game's encoding (as Port_TextLookup's); English when that cell is empty, `id` when there is none.
const char* Port_TextPortString(const char* id);
// Whether the text language is one no ROM has (Korean, Portuguese): the pictures with words on them, which are in the
// ROM's language, are then drawn as language-neutral symbols (game/src/type_symbols.h).
int Port_TextNeedsSymbols(void);
// `text` (the game's encoding) as UTF-8 into out (size bytes, always terminated): for the port's own windows (ImGui).
// Returns the bytes written.
int Port_TextToUtf8(const char* text, char* out, int size);

// ---------------------------------------------------------------------------------------------------------------------
// Announcer and subtitles (src/port/announcer.cpp, src/port/enhancements/subtitles.c; hippodrome-utils
// docs/specs/SUBTITLES.md)
// ---------------------------------------------------------------------------------------------------------------------

// The announcer is about to play clip `id` (1-based) of its bank, at romOffset in the loaded ROM
// (Audio_UpdateBattleAudioFrame): the offset to stream instead (the Japanese announcer's clip, a marked offset in the
// Japanese ROM, where the restored content plays it). Publishes the line for the subtitles.
uint32_t Port_AnnouncerClip(uint32_t id, uint32_t romOffset);
// The row of the mode music table the battle's opening lines come from (Audio_SelectModeMusic: 10 and 11 are the
// Nintendo Cups '97 and '98, whose own lines only the Japanese announcer has).
void Port_AnnouncerModeRow(int row);
// The subtitles setting (gPort.Subtitles): off, only for a line spoken in another language than the text's, or always.
#define PORT_SUBTITLES_OFF 0
#define PORT_SUBTITLES_NON_NATIVE 1
#define PORT_SUBTITLES_ON 2
int Port_SubtitlesSetting(void);
void Port_SubtitlesSetSetting(int value);
// Bumped by each line Port_AnnouncerClip publishes; the current line's subtitle in the text language (the game's
// encoding), or NULL when it has none or the setting hides it. PORT_SUBTITLE_TEST=<EN_|JP_><hex id> pins a line.
int Port_SubtitleSerial(void);
int Port_SubtitleTestActive(void);
const char* Port_SubtitleText(void);
// The game side (subtitles.c): the subtitle box, drawn at the end of each frame (StageLoader_SetupFrame).
void Port_SubtitlesDraw(void);
// The options screen's row: its label and the values' names, in capitals, in the game's encoding.
const char* Port_SubtitlesOptionLabel(void);
const char* Port_SubtitlesOptionValue(int value);
// A wide character's code point (for line breaking), or 0.
uint32_t Port_TextWideCodePoint(uint32_t wide_index);

// ---------------------------------------------------------------------------------------------------------------------
// Enhancements (src/port/enhancements/; hippodrome-utils docs/specs). Each hook does nothing while its option is off.
// ---------------------------------------------------------------------------------------------------------------------

#include "rules/port_rules.h" // the battle rules' hooks (PortRule_*)

struct BattleMon;
struct TeamRoster;
// Stat Exp difficulty (statexp_difficulty.c): the rental setting on the Pokémon select screen's rental roster as it
// is loaded (fragment61 Rental_LoadRosterForMode); a setting (0 rental, 1 opponent) on a roster's Pokémon (Battle
// Now's preset teams, Team_BuildQuickBattleTeams); the opponent setting on every COM roster as a battle starts
// (BattleScene_Init, before Battle_SelectComRoster).
void PortEnh_StatExpRentals(struct BattleMon* mons, int count);
void PortEnh_StatExpRoster(struct TeamRoster* roster, int group);
void PortEnh_StatExpBattleTeams(void);

struct ActivePokemon;
// A battle starts (BattleScene_Init, once its participants are set up) and, every frame the battle draws its HUD, after
// it (battle_engine_messages.c Battle_RenderHud). battle_enhancements.c.
void PortEnh_BattleBegin(void);
void PortEnh_BattleFrame(void);
// Every battle frame, once the Pokémon's portraits are drawn over the HUD (Battle_FillActivePokemonThumbnail).
void PortEnh_BattleOverPortraits(void);
// The battle's command menus (battle_menus.c): mid-battle move descriptions and order queueing.
// BattleScene_HandlePlayerMoveSelection, before its C buttons; BattleScene_CollectPlayerAction, first (with the
// command phase's frame count, sElapsedOrderSelectionTime) and last.
void PortEnh_MoveMenuInput(struct ActivePokemon* a);
void PortEnh_PlayerCommandBegin(struct ActivePokemon* a, struct ActivePokemon* foe, float elapsed_frames);
void PortEnh_PlayerCommandEnd(struct ActivePokemon* a);
// The side summary bars and speed estimates (battle_enhancements.c): who acts first, once Battle_StartTurn has the
// order (-1 from BattleScene_InitializeSwitchActions: a side switches, Speed decided nothing); the acting Pokémon
// attempts a move (ProcessBattleTurn, after the inability-to-act checks); the move's presentation starts
// (BattleScene_ActionSetupCameraStep, as its message box opens), which reveals the attempted move on its card.
void PortEnh_TurnOrder(int first_side);
void PortEnh_MoveAttempted(void);
void PortEnh_MoveStart(void);
// Disable's message names the target's disabled move (BattleScene_PresentDisable, as its message box opens): the move
// is revealed on the target's card and kept in the trainer memory (battle_enhancements.c).
void PortEnh_DisableShown(void);
// The battle order screen (battle_order_select.c): the summary bars show both parties there too. Each frame it draws
// (BattleMenu_UpdateOrderSelect, after the screen), and once it has closed (BattleMenu_RunOrderSelectScreen).
// The frame receives each human side's required pick count and current roster-slot mask; COM sides have count 0.
// PortEnh_OrderSelectBackdrop: in widescreen its tiled background goes on into the sides of the picture (with the
// image the screen tiles), so the bars there sit on the screen's own background; nothing at 4:3.
void PortEnh_OrderSelectFrame(const uint8_t required[2], const uint8_t picked[2]);
void PortEnh_OrderSelectEnd(void);
// Cheats (enhancements/cheats_battle.c, settings in cheats.h; GitHub issue #203, as in Plethron). Each hook leaves the
// game's own behaviour unless a cheat is on for the player concerned; all are off by default.
struct BattleMonRuntime;
void PortCheat_BattleFrame(void);                            // Battle_RenderHud, every frame: Infinite HP, status
int32_t PortCheat_ShieldDamage(struct BattleMonRuntime* target); // Battle_ApplyDamage: 1 = the target keeps its HP
int32_t PortCheat_KeepPp(int32_t side);                      // Battle_DecrementPP: 1 = no PP is spent
// HandleMoveEffectFlags: 1 = the move misses (Opponent never hits) / skips the accuracy roll (Your moves never miss)
int32_t PortCheat_ForceMiss(struct BattleMonRuntime* user, struct BattleMonRuntime* target);
int32_t PortCheat_SureHit(struct BattleMonRuntime* user);
int32_t PortCheat_MoveOrder(int32_t first_side);       // Battle_StartTurn: the side that acts first
int32_t PortCheat_MoveOrderForced(void);               // whether that cheat decides it
void PortCheat_InitRuntime(struct ActivePokemon* ap);  // end of Battle_InitPokemonRuntimeState: stats
// Enter any Pokémon (enhancements/cheats_entry.c). EntryFree: 1 = the player on this controller port enters what they
// like: the species, level, duplicate and total level checks of the team screens, the battle order screen and Event
// Battle ask it. EntryAny: it is on for some player. EntryRentalsLoad: Rental_LoadRosterForMode, the mode's roster and
// the one that supplies the species it lacks (NULL: nothing to add); EntryRentals: Rental_PrimeCarousel, the list this
// player picks from.
struct RentalRoster;
int32_t PortCheat_EntryFree(int32_t port);
int32_t PortCheat_EntryAny(void);
void PortCheat_EntryRentalsLoad(const struct RentalRoster* roster, const struct RentalRoster* donor);
struct RentalRoster* PortCheat_EntryRentals(struct RentalRoster* roster, int32_t port);
// More room for display list buffers (Gfx_InitDisplayListBuffers' size) for the summary bars' card models.
uint32_t PortEnh_OrderSelectDisplayListRoom(void);
uint32_t PortEnh_BattleDisplayListRoom(void);
void PortEnh_OrderSelectBackdrop(const void* image);
// Per-card effect state active while card_models.c renders a summary-bar card model (NULL during normal rendering).
// Keeps card models isolated from battle's shared model_callback_library globals and freezes effects when held/fainted.
typedef struct PortEnhCardParticle {
    int16_t active;
    int16_t padding0;
    float position[3];
    float velocity[3];
    float scale[3];
    int16_t age;
    int16_t padding1;
} PortEnhCardParticle;
typedef struct PortEnhCardEffect {
    int32_t frame;
    int16_t scrollOffset;
    uint8_t shouldStep;
    uint8_t particlesSeeded;
    int32_t textureNodeIndex;
    int32_t particleNodeIndex;
    int32_t particleDrawCount;
    uint32_t randomState;
    PortEnhCardParticle particles[10];
} PortEnhCardEffect;
PortEnhCardEffect* PortEnh_ActiveCardEffect(void);
uint32_t PortEnh_CardEffectRandom(PortEnhCardEffect* effect);
// Hue choice (hue_picker.c). PortEnh_HueShift: the hue to build `mon`'s model and icon with, `game_shift` being the
// game's own (Model_ComputeNicknameColorVariant); PortEnh_HueBypass(1) keeps the game's own for the calls until
// PortEnh_HueBypass(0) (a Hall of Fame record, which has no DVs). The team select screens' Pokémon card
// (TeamSelection_Preview): PortEnh_HuePickerInput takes its L / R / Z, D-pad left / right and stick, 1 when the hue changed (the card then
// rebuilds the model and the icon); PortEnh_HuePickerDraw draws the hue bar over the card's model picture.
int16_t PortEnh_HueShift(struct BattleMon* mon, int16_t game_shift);
void PortEnh_HueBypass(int on);
int PortEnh_HuePickerInput(struct BattleMon* mon, uint16_t pressed, float stick_x);
void PortEnh_HuePickerDraw(int x, int y, int w, int h, struct BattleMon* mon);
// Analog to digital (analog_to_digital.c, hippodrome-utils docs/specs/ANALOG_TO_DIGITAL.md): Cont_ReadInputs passes
// each controller's buttons and raw stick through PortEnh_ControllerButtons, which turns LZ into Z (the game has
// no LZ; see below) and, with the enhancement on, adds the D-pad direction the stick is pushed in.
// PortEnh_StickDpad: the D-pad bits of controller `index` that only the stick holds (a screen that reads the stick
// itself masks them out of its buttons: the Pokémon card's hue picker). PortEnh_A2DGameState: the game state the main
// loop runs (the Gallery is left alone); PortEnh_A2DSuspend(1 / 0) around Ekans' Hoop Hurl, which reads both.
uint16_t PortEnh_ControllerButtons(int index, uint16_t buttons, int16_t stick_x, int16_t stick_y);
uint16_t PortEnh_StickDpad(int index);
void PortEnh_A2DGameState(int state);
void PortEnh_A2DSuspend(int on);
// LZ (hippodrome-utils docs/specs/LZ_BUTTON.md): a port button (a bit the N64 pad leaves unused) the controls map
// like any other, by default to the left trigger (Z is on the right one). It is Z for the game, except on a screen
// that claims it for an enhancement (PortEnh_LZClaim, every frame it wants it: hu_lz_claim; the rental screen).
// Port_ContLZ: 1 while controller `index` holds it (`pressed`: only on the frame it went down).
#define BTN_LZ 0x0040
int Port_ContLZ(int index, int pressed);
void PortEnh_LZClaim(int index);
// Combo button (combo_button.c, hippodrome-utils docs/specs/COMBO_BUTTON.md). PortEnh_ComboPickMenu: the battle's move
// menu (`switching` 0) or Pokémon menu (1) takes input, every frame it does. PortEnh_ComboIcon: while controller
// `port` holds the combo, draws the button that now presses N64 button `button` over the menu icon at (x, y), `h` high
// (`wide`: in a Pokémon menu for more than three), and returns 1; 0: draw the game's own icon. Call it between
// gUiMaskedTextureDL and gUiRestoreTextureDL, as the icons are.
// Port_ComboMode: the setting (hu_combo_mode), or what a replayed recording was made with. Port_FaceButtons: the face
// buttons controller `index` held at the last osContGetReadData, by position (HU_FACE_*).
void PortEnh_ComboPickMenu(struct ActivePokemon* pokemon, int switching);
int PortEnh_ComboIcon(int port, uint16_t button, int wide, int x, int y, int h);
int Port_ComboMode(void);
unsigned Port_FaceButtons(int index);
// Trainer memory (stadion_trainer_memory.c, memory_screen.c). Team_LoadOpponentPreset has loaded the COM trainer (its
// name and team go into the memory). The screen right before the player picks their Game Boy or rental Pokémon
// (TeamSelection_RunModal, each frame after Controller_PollInputs): the choosing player's C button opens the memory
// screen; while it is open it takes the buttons (it clears them, so the screen under it sees none).
// PortEnh_MemoryScreenEnd: that screen has closed.
void PortEnh_TmTrainerLoaded(void);
void PortEnh_MemoryScreenFrame(void);
void PortEnh_MemoryScreenEnd(void);
// The same on the rental screen (rental_navigation.c), where only C-Left opens it, and only when `can_open`.
void PortEnh_MemoryScreenPickFrame(int can_open);
// Level adjustment (level_adjustment.c; hippodrome-utils docs/specs/LEVEL_ADJUSTMENT.md). AdjustPick: a Pokémon read from
// a Game Boy for the pick screen's list is levelled to the cup's range in place; BLOCKED when it can't be (it is listed
// greyed out, which LevelBlocked asks of a Pokémon in the list). Reset: the list is made. Frame: each frame of that
// screen, `carousel` its RentalCarouselState. LevelPartyLoaded / LevelAdjustParty / LevelPartyFrame: Event Battle's
// parties, levelled anew for each cup. TradebackMoves: after the illegality mask (`active` is an ActivePokemon), whatever
// the setting: moves a Pokémon can bring back from Gold, Silver and Crystal are legal.
enum { PORT_LEVEL_FITS, PORT_LEVEL_BLOCKED };
struct BattleMon;
int32_t PortEnh_LevelAdjustPick(struct BattleMon* mon, int32_t controller, int32_t gb_port);
int32_t PortEnh_LevelBlocked(int32_t controller, int32_t gb_port, int32_t source, int32_t level);
void PortEnh_LevelAdjustReset(void);
void PortEnh_LevelAdjustFrame(void* carousel);
void PortEnh_LevelPartyLoaded(int32_t port, const struct BattleMon* party);
void PortEnh_LevelAdjustParty(int32_t port, struct BattleMon* party, int32_t min_level, int32_t max_level, int32_t total,
                              uint32_t species_mask);
void PortEnh_LevelPartyFrame(void);
void PortEnh_TradebackMoves(void* active);
int Port_GbCartIsJapanese(int port); // the Transfer Pak's game is a Japanese one (transfer_pak.cpp)
// Better rental navigation (rental_navigation.c; hippodrome-utils docs/specs/BETTER_RENTAL_NAVIGATION.md), on the
// screen where the player picks their Pokémon (fragment61). `carousel` is its RentalCarouselState, `tray` its
// RentalTeamTray. Input: the carousel takes buttons (Rental_CarouselHandleInput), 1 when it used one. BeforePoll,
// Frame and End: around TeamSelection_RunInputLoop's frames. Reset / PrepareRow / Index / Sorted: the alphabetical order
// (Rental_PrimeCarousel, Rental_FillPageFromRoster: the place in the list -> in the game's order). PageRows /
// PageScroll: what Rental_CarouselDraw shows while a page slides. ShowsEntry / ShowsHovered / HoverEnd: the tray's.
int PortEnh_RentalNavEnabled(void);
int PortEnh_RentalNavInput(void* carousel);
void PortEnh_RentalNavBeforePoll(void* carousel);
void PortEnh_RentalNavFrame(int list_ready);
void PortEnh_RentalNavEnd(void);
void PortEnh_RentalNavReset(void);
void PortEnh_RentalNavPrepareRow(void* carousel);
int PortEnh_RentalNavIndex(int i);
int PortEnh_RentalNavSorted(void);
void* PortEnh_RentalNavPageRows(void* carousel, int* count, int* above);
int PortEnh_RentalNavPageScroll(void* carousel);
int PortEnh_RentalNavShowsEntry(void* tray);
int PortEnh_RentalNavShowsHovered(void* tray);
void PortEnh_RentalNavHoverEnd(void* tray);
// Rival bug fix (rival_fix.c). RegisteredTeam_Register: the source the player picked for the new registered team (0-3
// a Game Boy, 4 the rentals); func_8420DBA0: that team (an unk_D_84229EB0_00024) has been written to the save;
// Team_CommitSelectionToTrainer: a registered team was picked (its gbStarterChoice comes from the side file).
void PortEnh_RivalRegisterSource(int source);
void PortEnh_RivalTeamSaved(void* team);
void PortEnh_RivalTeamPicked(void* team);
// Gags (gags.c; hippodrome-utils docs/specs/GAGS.md), all off by default.
// Baldtres: DisplayList_InitAnimatedModelTexture leaves out the flame of the species being drawn.
// Metronome Mode: MetronomeTurn as a turn starts, before its order is worked out (Battle_StartTurn); MetronomeMove as a
// Pokémon that can act does (ProcessBattleTurn); KeepsPp: 1 = no PP is spent (Battle_DecrementPP) or given back
// (Battle_RefundSelectedMovePP); InitRuntime: end of Battle_InitPokemonRuntimeState.
// Missingno Rental: MissingNo. is species 152, the Substitute's doll. IsMissingno: 1 when `species` is it and the option
// is on. MissingnoName: its name, or NULL for any other species. MissingnoRentals: the rental roster with it added
// (Rental_LoadRosterForMode). MissingnoPresentation: Battle_LoadAnimationAndMarkMoveIllegality, what the per-species
// tables lack for the doll; FaintFrame: the frame of a faint animation (BattleScene_UpdateFaintAnimation and its
// alternate). MissingnoVariant / MissingnoModel: the colour variant that stands for its glitched textures
// (Model_ComputeNicknameColorVariant, Trainer_RequestPokeIcon), which the code that recolours a model's textures or an
// icon tells by IsGlitch and draws with GlitchTexels.
int PortEnh_BaldtresHidesFlame(int species);
void PortEnh_MetronomeTurn(void);
void PortEnh_MetronomeMove(struct BattleMonRuntime* runtime);
int PortEnh_MetronomeKeepsPp(void);
void PortEnh_MetronomeInitRuntime(struct ActivePokemon* active);
struct RentalRoster;
struct BattleSessionTeams;
union arg1_func_80010CA8;
int PortEnh_IsMissingno(int species);
const char* PortEnh_MissingnoName(int species);
struct RentalRoster* PortEnh_MissingnoRentals(struct RentalRoster* roster);
void PortEnh_MissingnoPresentation(struct ActivePokemon* active, int32_t side);
int32_t PortEnh_FaintFrame(struct ActivePokemon* active);
void PortEnh_MissingnoVariant(int species, union arg1_func_80010CA8* variant);
void PortEnh_MissingnoModel(struct BattleSessionTeams* teams, int species, union arg1_func_80010CA8* variant);
int PortEnh_IsGlitch(uint32_t variant);
void PortEnh_GlitchTexels(uint8_t* texels, int32_t width, int32_t height);
// Continues in the Gym Leader Castle (glc_continues.c; hippodrome-utils docs/specs/CONTINUES_IN_GLC.md).
// Active: a castle battle with the option on (battle_prep: perfect wins, Keep battling?, the loss menu). LastBattle: the
// castle battle is the last of its run (the gym leader or the rival: no extra continue label). RivalBattle: active and
// against the rival (the loss menu's Save is not offered). RivalTeamSelect: Team_SelectTeams has reset the count for
// the rival; give back the Elite Four's.
int PortEnh_GlcContinuesActive(void);
int PortEnh_GlcLastBattle(void);
int PortEnh_GlcRivalBattle(void);
void PortEnh_GlcRivalTeamSelect(int continues_before);
// Cup (CONTINUES_IN_GLC.md "Cup"): the castle as cups of 8. A cup is two castle selections fought in a row, gym
// modeSelection 2k then 2k+1, or the Elite Four (8) then the rival's room (9), which holds four trainers in Cup: the
// rival, Blue, Gary and Prof. Oak (a trainer file and a portrait built at run time).
// GlcCup: a castle battle in Cup. GlcCupHalfDone: the cup's first half was just won (its 4th battle). GlcRunCleared:
// a won battle finishes the run (BattlePrep_ShowCastleResult's clear path). GlcAdvanceRound: on to the next battle,
// the second half's first in Cup. GlcCupRestart: a run started again (Re-enter, Re-start, Quit) starts at the cup's
// first half. GlcCupRivalSlot: the rival-room trainer slot for the current round (Team_LoadOpponentPreset).
// GlcCupRoundName: that trainer's name (the castle header). GlcArchiveFile: BinArchive_GetFile's hook: the Cup's
// rival-room trainer file and Prof. Oak's portrait (portrait file PORT_GLC_OAK_PORTRAIT), else NULL.
#define PORT_GLC_OAK_PORTRAIT 54
// Trainer memory keys of the Cup's rival room (GlcCupMemorySlot: its slot 0-3 to the key's trainer number): the rival
// keeps the castle's rental-team slot (6), Blue and Gary their team's slot plus PORT_GLC_MEMORY_RGB (apart from the
// castle's own rival battle, who has the same teams under the name RIVAL), Prof. Oak PORT_GLC_MEMORY_OAK.
#define PORT_GLC_MEMORY_RGB 10
#define PORT_GLC_MEMORY_OAK 16
int PortEnh_GlcCupMemorySlot(int cup_slot);
int PortEnh_GlcCup(void);
// GlcCastleFinale: the castle-clear announcer line and fanfare may play (false for the Cup rival room's rounds 1-3).
int PortEnh_GlcCastleFinale(void);
int PortEnh_GlcCupHalfDone(void);
int PortEnh_GlcRunCleared(void);
void PortEnh_GlcAdvanceRound(void);
void PortEnh_GlcCupRestart(void);
int PortEnh_GlcCupRivalSlot(int vanilla_slot);
const char* PortEnh_GlcCupRoundName(void);
struct BinArchive;
void* PortEnh_GlcArchiveFile(struct BinArchive* archive, int file_number);
// Prof. Oak's Pokémon Lab art (game/src/fragments/pokemon_lab/pokemon_lab.c), host-order words of RGBA 5551 pixels
// (two a word, the first in the high half): the 144x144 bust and the 64x32 eyes and mouth drawn over it
void Port_LabOakArt(const uint32_t** base, const uint32_t** eyes, const uint32_t** mouth);
// Harder vs Mewtwo (src/port/enhancements/harder_mewtwo.c, heal_bell.c; hippodrome-utils
// docs/specs/game_specific/1/HARDER_VS_MEWTWO.md). The ActivePokemon arguments are void* here so the port's C++ can
// include this header; each hook does nothing outside the harder Vs. Mewtwo battle.
// the moves Mewtwo knows in the harder battle; Heal Bell, the move gMoveData gains after Struggle (165), and its effect
// (the free slot after Disable's 0x56)
#define MEWTWO_MOVES 12
#define PORT_MOVE_HEAL_BELL 166
#define PORT_EFFECT_HEAL_BELL 0x57
void PortEnh_MewtwoBattleBegin(void);
int PortEnh_MewtwoActive(void);
int PortEnh_MewtwoFreezeImmune(void* target);       // BattleEffect_SecondaryStatusChance: Mewtwo can't be frozen
void PortEnh_MewtwoTransformed(void* user_runtime, void* target_active); // Transform on it: the vanilla moveset
void PortEnh_MewtwoLegality(void* active);          // after the illegality mask: Earthquake and Heal Bell are legal
int PortEnh_MewtwoChooseAction(void* cpu, int game_choice); // BattleScene_TriggerCpuChoice: the rule tables' slot
int PortEnh_MewtwoSkipResidual(void);               // Battle_ResolveMonAction: 1 to hold residual damage
void PortEnh_MewtwoActionResolved(void);            // after it
int PortEnh_MewtwoActAgainPending(void);            // where Mewtwo's action ends: its second action is due
int PortEnh_MewtwoActAgain(void);                   // 1 when it resolved the second action (the phase is set)
int PortEnh_MewtwoPassAction(void);                 // ProcessBattleTurn: 1 for the skipped action's caption
void PortEnh_MewtwoRevealPending(void);             // the action's presentation starts
int PortEnh_MewtwoIsCard(int side);
int PortEnh_MewtwoCardMoves(uint16_t* moves, int max);
// Heal Bell (src/port/enhancements/heal_bell.c): its effect (sMoveEffectHandlers' 0x57), the presentation stand-in
// once the move has resolved, the bell (drawn with the battle's effects) and its melody (mixed into the game's sound)
void PortEnh_HealBellEffect(void);
void PortEnh_HealBellResolved(void);
int PortEnh_HealBellPresenting(void* active);
void PortEnh_HealBellStart(void* active);
int PortEnh_HealBellBusy(void);
int PortEnh_HealBellSettled(int row_settled);
void PortEnh_HealBellReset(void);
void PortEnh_HealBellDraw(void);
void PortEnh_HealBellMix(int16_t* samples, int frames, int rate);

// ---------------------------------------------------------------------------------------------------------------------
// Hooks the game implements for the port
// ---------------------------------------------------------------------------------------------------------------------

// The size of the memory-pool block holding data (game/src/memory_main.c).
size_t Port_PoolBlockSize(void* data);
// The host pointer for a virtual N64 address, and whether p is raw ROM-loaded data (game/src/memmap.c).
void* Port_VResolve(uintptr_t addr);
int Port_VIsRaw(const void* p);
// Reseeds guRandom (game/lib/ultralib/src/gu/random.c), for the battle cross-check.
void Port_GuRandomSeed(unsigned int seed);
// Fills the Japanese game's name and character tables from its ROM (game/src/gb_data.c), before the game starts.
void Port_JpGbDataInit(void);
// Battle cross-check events and the case's parties (game/src/fragments/battle_engine/battle_engine_mechanics.c).
void Port_XcheckBattleEvent(const char* name);
void Port_XcheckBattleOver(void); // PORT_XCHECK_OVER: one more event, "over", when the battle has ended
void Port_XcheckApplyCaseParties(void);
// Display-list buffer debugging (game/src/gfx_buffer.c; weak references in the libultraship fork, interpreter.cpp).
void Port_DlBufferWhere(uintptr_t p, int* which, long* off);
int Port_DlBufferActive(void);
uintptr_t Port_DlBufferBase(void);
// Whether the ROM font draws a character, by its byte or, in the Japanese game, its JIS code (game/src/graphics_textures.c)
int Port_FontHasGlyph(uint16_t code);
// The GB Tower's Transfer Pak handle (an OSPfs): it gets a Japanese cartridge's battery RAM as it is, not the
// international view the rest of Stadium reads (src/port/transfer_pak.cpp, gb_jp_save.h).
void Port_GbPakRawSave(void* pfs);
// A controller port's menu gradient, top and bottom colours as RGB (battle_engine_hud.c), for the enhancements' windows.
void BattleHud_PortMenuColors(int port, uint8_t start[3], uint8_t end[3]);
// Field offsets of the Game Boy Tower's emulator context, used by src/port/gb_core.c
// (game/src/fragments/gb_tower_emulator/gb_tower_emulator_7F9A0.c).
extern const size_t Port_GbEmuOffsets[11];

#ifdef __cplusplus
}
#endif

#endif // STADION_PORT_H
