// Gags (hippodrome-utils docs/specs/GAGS.md): joke "enhancements", all off by default (enhancements.h). Compiled with
// the game code. Each hook gives the game's own answer while its option is off.
//
// - Baldtres: Moltres' model without its top flame, a node that model_callback_library draws from a simulated mesh
//   (DisplayList_InitAnimatedModelTexture, jump-table slot 0xD8).
// - Metronome Mode: whatever move a Pokémon is about to use is Metronome instead, and no move costs PP. The move is
//   swapped as the turn starts (Battle_StartTurn, so a picked Quick Attack or Counter keeps no priority) and again as
//   the Pokémon acts (ProcessBattleTurn), for the actions that do not go through the first. A Pokémon in the middle of
//   a move (the second turn of Dig, Thrash, Bide, Wrap, Rage...) goes on with it.
// - Missingno Rental: one more rental after the game's own, in every mode. It is species 152 of the game, the
//   Substitute's doll, which has a record in all of the game's species tables; while the option is on, that record
//   holds MissingNo.'s stats, types and moves, and the doll of a Pokémon that is species 152 gets glitched textures.
//   The doll of a Substitute stays as it is.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "game_state.h"
#include "moves.h"
#include "pokemon.h"
#include "status.h"
#include "variables.h"
#include "src/gb_data.h"
#include "fragments/battle_engine/battle_engine.h"
#include "fragments/rental_team_selection/rental_team_selection.h"

#include "StadionPort.h"
#include "enhancements.h"
#include "battle_enhancements.h"

#define MISSINGNO 152 // = SUBSTITUTE_DOLL, the species after Mew in the game's tables
#define MISSINGNO_GB_INDEX 0x1F // one of MissingNo.'s numbers in the Game Boy games, which a saved team keeps
#define MISSINGNO_NAME JP_INTL("\xA4\xB1\xA4\xC4\xA4\xD0\xA4\xF3", "MISSINGNO.") // けつばん in EUC-JP; at most 10 bytes

// ---- Baldtres ----

int PortEnh_BaldtresHidesFlame(int species) {
    return species == MOLTRES && Port_Enh_BaldtresEnabled();
}

// ---- Metronome Mode ----

static s32 MetronomeModeActive(void) {
    // a Showdown replay repeats a recorded battle, and the attract mode's battles are the game's own show
    return Port_Enh_MetronomeModeEnabled() && !PortReplay_Active() && !PortEnh_BattleIsDemo();
}

void PortEnh_MetronomeMove(BattleMonRuntime* runtime) {
    // bide, thrash, multi-hit, recharge, the charged second turn, a trapping move
    const u32 locked = 1 | 2 | 4 | 8 | 0x10 | 0x20;

    if (!MetronomeModeActive() || runtime->usedMove == 0 || runtime->usedMove > PORT_MOVE_HEAL_BELL ||
        runtime->usedMove == METRONOME || (runtime->immobilizedReason & locked) ||
        (runtime->volatileStatusFlags & VOLATILE_STATUS_RAGE)) {
        return;
    }
    if (Port_Enh_Log()) {
        fprintf(stderr, "[gags] metronome mode: species %d: move %d becomes Metronome\n", runtime->id,
                runtime->usedMove);
    }
    runtime->usedMove = METRONOME;
}

void PortEnh_MetronomeTurn(void) {
    PortEnh_MetronomeMove(&sActivePokemon[0]->state.runtime);
    PortEnh_MetronomeMove(&sActivePokemon[1]->state.runtime);
}

int PortEnh_MetronomeKeepsPp(void) {
    return MetronomeModeActive();
}

// A Pokémon that comes in with a used-up move can pick it like the others.
void PortEnh_MetronomeInitRuntime(ActivePokemon* active) {
    BattleMonRuntime* runtime = &active->state.runtime;
    s32 i;

    if (!MetronomeModeActive()) {
        return;
    }
    for (i = 0; i < 4; i++) {
        if (runtime->moves[i] > 0 && runtime->moves[i] <= STRUGGLE && (runtime->pp[i] & 0x3F) == 0) {
            runtime->pp[i] |= 1;
        }
    }
}

// ---- Missingno Rental ----

// Species 152's record: MissingNo.'s while the option is on, else the game's own.
static void SyncMissingnoRecord(s32 on) {
    static SpeciesData original;
    static s32 saved;
    SpeciesData* record = &gSpeciesData[MISSINGNO - 1];

    if (!saved) {
        original = *record;
        saved = 1;
    }
    *record = original;
    if (on) {
        record->baseHitPoints = 33;
        record->baseAttack = 136;
        record->baseDefense = 0;
        record->baseSpeed = 29;
        record->baseSpecial = 6;
        record->type1 = 2; // Flying
        record->type2 = 0; // Normal
        record->startingMoves[0] = WATER_GUN;
        record->startingMoves[1] = SKY_ATTACK;
        record->startingMoves[2] = PAY_DAY;
        record->startingMoves[3] = BIND;
    }
}

int PortEnh_IsMissingno(int species) {
    s32 on;

    if (species != MISSINGNO) {
        return 0;
    }
    on = Port_Enh_MissingnoRentalEnabled();
    SyncMissingnoRecord(on);
    return on;
}

const char* PortEnh_MissingnoName(int species) {
    return PortEnh_IsMissingno(species) ? MISSINGNO_NAME : NULL;
}

// `roster` with MissingNo. after its last Pokémon: a copy, since the game's own is a file in the archive's buffer.
struct RentalRoster* PortEnh_MissingnoRentals(struct RentalRoster* roster) {
    static RentalRoster* sRoster;
    static const u8 moves[4] = { WATER_GUN, SKY_ATTACK, PAY_DAY, BIND };
    const size_t header = offsetof(RentalRoster, pokemon);
    RentalRoster* grown;
    BattleMon* mon;
    u32 n;
    u32 i;
    u32 best = 0;

    if (roster == NULL || !PortEnh_IsMissingno(MISSINGNO)) {
        return roster;
    }
    n = roster->count;
    if (n == 0 || n >= 256) { // (the place in the list is kept in a byte)
        return roster;
    }
    grown = realloc(sRoster, header + (n + 1) * sizeof(BattleMon));
    if (grown == NULL) {
        return roster;
    }
    sRoster = grown;
    memcpy(sRoster, roster, header + n * sizeof(BattleMon));

    // the level, trainer, DVs and stat experience of the best trained rental of the list (it needs them)
    for (i = 1; i < n; i++) {
        if (roster->pokemon[i].hpStatExp > roster->pokemon[best].hpStatExp) {
            best = i;
        }
    }
    mon = &sRoster->pokemon[n];
    *mon = roster->pokemon[best];
    mon->species.id = MISSINGNO;
    mon->species.internalIndex = MISSINGNO_GB_INDEX;
    mon->statusCondition = 0;
    mon->type1 = gSpeciesData[MISSINGNO - 1].type1;
    mon->type2 = gSpeciesData[MISSINGNO - 1].type2;
    mon->exp = Pokemon_ExpForLevel(MISSINGNO, mon->level);
    for (i = 0; i < 4; i++) {
        mon->moves[i] = moves[i];
        mon->pp[i] = gMoveData[moves[i] - 1].pp;
    }
    mon->maxHp = CalculateStatValue(1, MISSINGNO, mon->hpStatExp, mon->level, mon->dvs);
    mon->attack = CalculateStatValue(2, MISSINGNO, mon->attackStatExp, mon->level, mon->dvs);
    mon->defense = CalculateStatValue(3, MISSINGNO, mon->defenseStatExp, mon->level, mon->dvs);
    mon->speed = CalculateStatValue(4, MISSINGNO, mon->speedStatExp, mon->level, mon->dvs);
    mon->special = CalculateStatValue(5, MISSINGNO, mon->specialStatExp, mon->level, mon->dvs);
    mon->hp = mon->maxHp;
    memset(mon->nickname, 0, sizeof mon->nickname);
    strcpy((char*)mon->nickname, MISSINGNO_NAME);
    sRoster->count = n + 1;
    if (Port_Enh_Log()) {
        fprintf(stderr, "[gags] missingno: rental %u, L%d HP %d Atk %d Def %d Spd %d Spc %d\n", (unsigned)n, mon->level,
                mon->maxHp, mon->attack, mon->defense, mon->speed, mon->special);
    }
    return sRoster;
}

// The game's per-species battle data for the doll was only made for a Substitute, which has no moves and never faints:
// - two evolution relatives and two level-up learnsets a species are kept for the 151 Pokémon only, so what is past
//   their end is not the doll's;
// - its faint cues name no frame (0xFF) for the faint to end at, and its model has no faint animation: it gets the
//   timing of a plain faint, counted by the state's timer (PortEnh_FaintFrame) as the doll stands there and fades.
#define FAINT_DURATION 72
#define FAINT_END 90

void PortEnh_MissingnoPresentation(ActivePokemon* active, s32 side) {
    PokemonBattleCues* cues = sSideBattleCues[side];

    if (active->displayObject.objectType != MISSINGNO) {
        return;
    }
    memset(sPlayerTagTeam[side], 0, sizeof *sPlayerTagTeam[side]);
    memset(&active->redBlueLearnsets[0], 0, sizeof active->redBlueLearnsets[0]);
    memset(&active->yellowLearnsets[0], 0, sizeof active->yellowLearnsets[0]);
    cues->faintCue.animationDuration = cues->alternateFaintCue.animationDuration = FAINT_DURATION;
    cues->faintCue.frameCounter = cues->alternateFaintCue.frameCounter = FAINT_END;
}

s32 PortEnh_FaintFrame(ActivePokemon* active) {
    if (active->displayObject.objectType == MISSINGNO) {
        return active->animationTimer;
    }
    return active->displayObject.transformAnim.frameFixed >> 0x10;
}

// ---- the glitched textures ----

// A colour variant (Model_ComputeNicknameColorVariant) no Pokémon has, so that the game's caches of models and icons
// keep the glitched doll apart from the Substitute's.
static arg1_func_80010CA8 GlitchVariant(void) {
    arg1_func_80010CA8 variant;

    variant.raw = 0;
    variant.unk_02 = 0x7F;
    variant.unk_03 = 0x7F;
    return variant;
}

int PortEnh_IsGlitch(uint32_t variant) {
    return variant == GlitchVariant().raw;
}

void PortEnh_MissingnoVariant(int species, arg1_func_80010CA8* variant) {
    if (PortEnh_IsMissingno(species)) {
        *variant = GlitchVariant();
    }
}

// The model a side of the battle asks for: the doll is also what a Pokémon that transformed into MissingNo. looks like.
void PortEnh_MissingnoModel(BattleSessionTeams* teams, int species, arg1_func_80010CA8* variant) {
    s32 side;

    if (species != MISSINGNO) {
        return;
    }
    for (side = 0; side < 2; side++) {
        if (&gSessionContext.battleSides[side] == teams && sActivePokemon[side] != NULL) {
            const ActivePokemonState* state = &sActivePokemon[side]->state;
            if ((state->runtime.uniqueStatusFlags & 8) && state->transformedIntoSpecies == MISSINGNO &&
                !(state->runtime.volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE)) {
                PortEnh_MissingnoVariant(species, variant);
            }
        }
    }
}

#define TILE 8

static u32 Hash(u32 x) {
    x ^= x >> 16;
    x *= 0x45D9F3Bu;
    x ^= x >> 16;
    x *= 0x45D9F3Bu;
    return x ^ (x >> 16);
}

// Turns a picture of RGBA 5551 texels (big-endian, as in the ROM) into Game Boy tiles read from the wrong place: each
// 8 x 8 tile is either rows of a few repeating bit patterns, as a sprite made of other data shows, or another tile of
// the picture, all in the four shades of a Game Boy palette. Texels that are transparent stay so.
void PortEnh_GlitchTexels(u8* texels, s32 width, s32 height) {
    static const u16 shades[4] = { 0xF7BD, 0xAD79, 0x6A2F, 0x18C7 }; // white, lilac, violet, near black
    const s32 count = width * height;
    const s32 columns = width / TILE;
    const s32 rows = height / TILE;
    u16* source;
    s32 x;
    s32 y;

    if (count <= 0) {
        return;
    }
    source = malloc(count * sizeof(u16));
    if (source == NULL) {
        return;
    }
    for (x = 0; x < count; x++) {
        source[x] = (u16)((texels[x * 2] << 8) | texels[x * 2 + 1]);
    }
    for (y = 0; y < height; y++) {
        for (x = 0; x < width; x++) {
            const u16 own = source[y * width + x];
            const u32 tile = (u32)((y / TILE) * 64 + x / TILE);
            const u32 pick = Hash(tile * 7 + width);
            s32 shade;

            if (!(own & 1)) {
                continue;
            }
            if ((pick & 7) < 5 || columns == 0 || rows == 0) {
                // two bit planes a row; the rows come in pairs, and some tiles repeat one row all the way down
                const u32 row = (pick & 0x100) ? 0 : (u32)(y % TILE) / 2;
                const u32 bits = Hash((pick >> 12) % 23 * 31 + row);
                const s32 bit = x % TILE;
                shade = (s32)(((bits >> bit) & 1) | (((bits >> (8 + bit)) & 1) << 1));
            } else {
                const s32 from_x = (s32)((pick >> 4) % (u32)columns) * TILE + x % TILE;
                const s32 from_y = (s32)((pick >> 16) % (u32)rows) * TILE + y % TILE;
                const u16 texel = source[from_y * width + from_x];
                const s32 light = ((texel >> 11) & 0x1F) + ((texel >> 6) & 0x1F) + ((texel >> 1) & 0x1F);
                shade = light > 60 ? 0 : light > 42 ? 1 : light > 26 ? 2 : 3;
            }
            texels[(y * width + x) * 2] = (u8)(shades[shade] >> 8);
            texels[(y * width + x) * 2 + 1] = (u8)shades[shade];
        }
    }
    free(source);
}
