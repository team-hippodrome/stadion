// Continues in the Gym Leader Castle (hippodrome-utils docs/specs/CONTINUES_IN_GLC.md). Compiled with the game code.
//
// The Stadium Cups give a continue for each battle won without a Pokémon fainting (BattlePrep_IsPerfectCupWin: the
// PERFECT and extra continue labels) and let a lost battle be fought again by spending one (the cup loss menu:
// Continue / Save / Re-enter / From the start / Quit). The castle has neither: BattlePrep_ShowCastleResult only offers
// Re-enter / Re-start at this GYM / Quit after a loss. "On" gives the castle the cups' rules, run by run:
// - a castle battle won without a faint earns a continue (the cups' PERFECT reveal and extra continue label, the
//   latter left out after the last battle of a run: the gym leader, or the rival);
// - after a loss, the cups' loss menu, its fourth row being the castle's Re-start at this GYM: Continue fights the
//   same trainer again, Save spends a continue and suspends the run (not offered against the rival: the game's
//   suspend data has no place for him);
// - "Keep battling?" shows the continues left, as it does in the cups.
// The count lives where the cups keep theirs (gSessionContext.continueCount, kept by the game's suspend data); a run
// is one gym, or the Elite Four and the rival after them: team selection starts a new one (Team_ResetOpponentHistory)
// except for the rival, who is fought with what was left from the Elite Four.
//
// "Cup" (the spec's second format) also fights the castle as the Stadium Cups are fought, 8 trainers in a row with
// one run's continues: the gyms in pairs (Pewter then Cerulean, Vermilion then Celadon, Fuchsia then Saffron, Cinnabar
// then Viridian) and the Elite Four followed by the rival's room, which in Cup holds four trainers: the rival with his
// rental team (the one with Clefable), Blue with his Red/Blue/Green team and Gary with his Yellow team for the starter
// the player's Game Boy game picked (the rival battle's own rule, RIVAL_BUG_FIX.md; with rentals, the Squirtle row:
// Venusaur and Jolteon), and Prof. Oak. Each battle keeps its own castle selection (gSessionContext.modeSelection),
// so the arena, music, banner and trainer file are the vanilla ones; a cup is modeSelection 2k then 2k+1 (the Elite
// Four: 8 then 9), and winning the first half's 4th battle goes on to the second half's first. The castle map shows
// a cup's two rooms as one (gym_leader_castle.c).
#include <stdio.h>
#include <string.h>

#include "global.h"
#include "game_state.h"
#include "session.h"
#include "jpeg_stream.h"
#include "memory.h"
#include "pokemon_stats.h"
#include "gb_data.h"
#include "sections.h"

#include "StadionPort.h"
#include "enhancements.h"
#include "rom_version.h"

#define GLC_MIN(a, b) (((a) < (b)) ? (a) : (b))
#define GLC_MAX(a, b) (((a) > (b)) ? (a) : (b))
#define GLC_RIVAL 9 // gSessionContext.modeSelection of the rival battle (8: the Elite Four)

int PortEnh_GlcContinuesActive(void) {
    return (gSessionContext.mode == SESSION_MODE_GYM_LEADER_CASTLE) && (Port_Enh_GlcContinues() != PORT_GLC_OFF);
}

int PortEnh_GlcLastBattle(void) {
    if (PortEnh_GlcCup()) {
        // the second half's 4th battle: the second gym's leader, or Prof. Oak
        return (gSessionContext.modeSelection & 1) && (gSessionContext.roundOrDemoId >= 4);
    }
    if (gSessionContext.modeSelection == GLC_RIVAL) {
        return 1;
    }
    // the gym leader closes a gym's run; Lance (Elite Four 4) is followed by the rival
    return (gSessionContext.modeSelection < 8) && (gSessionContext.roundOrDemoId >= 4);
}

int PortEnh_GlcRivalBattle(void) {
    // in Cup the rival's room is a cup's second half, which suspends as any other
    return PortEnh_GlcContinuesActive() && !PortEnh_GlcCup() && (gSessionContext.modeSelection == GLC_RIVAL);
}

void PortEnh_GlcRivalTeamSelect(int continues_before) {
    if (gSessionContext.mode == SESSION_MODE_GYM_LEADER_CASTLE && Port_Enh_GlcContinues() != PORT_GLC_OFF) {
        gSessionContext.continueCount = (u8)continues_before;
    }
    if (Port_Enh_Log()) {
        fprintf(stderr, "[glc-continues] rival: %d continue(s)\n", (int)gSessionContext.continueCount);
    }
}

// --- Cup ------------------------------------------------------------------------------------------------------------

int PortEnh_GlcCup(void) {
    return (gSessionContext.mode == SESSION_MODE_GYM_LEADER_CASTLE) && (Port_Enh_GlcContinues() == PORT_GLC_CUP);
}

int PortEnh_GlcCastleFinale(void) {
    // The rival room's music category (0xD, index 5) also brings the castle-clear announcer line and victory fanfare.
    // In Cup the room holds four trainers, so only Prof. Oak (round 4) gets them.
    int finale = !(PortEnh_GlcCup() && (gSessionContext.modeSelection == GLC_RIVAL) && (gSessionContext.roundOrDemoId < 4));
    if (Port_Enh_Log()) {
        fprintf(stderr, "[glc-cup] castle finale audio: %s (round %d)\n", finale ? "yes" : "no",
                (int)gSessionContext.roundOrDemoId);
    }
    return finale;
}

int PortEnh_GlcCupHalfDone(void) {
    return PortEnh_GlcCup() && !(gSessionContext.modeSelection & 1) && (gSessionContext.roundOrDemoId >= 4);
}

int PortEnh_GlcRunCleared(void) {
    if (PortEnh_GlcCup()) {
        return (gSessionContext.modeSelection & 1) && (gSessionContext.roundOrDemoId >= 4);
    }
    return (gSessionContext.roundOrDemoId == 4) || (gSessionContext.modeSelection == GLC_RIVAL);
}

void PortEnh_GlcAdvanceRound(void) {
    if ((gSessionContext.mode == SESSION_MODE_GYM_LEADER_CASTLE) && PortEnh_GlcCupHalfDone()) {
        gSessionContext.modeSelection++;
        gSessionContext.roundOrDemoId = 1;
        if (Port_Enh_Log()) {
            fprintf(stderr, "[glc-cup] second half: castle selection %d\n", (int)gSessionContext.modeSelection);
        }
    } else {
        gSessionContext.roundOrDemoId++;
    }
}

void PortEnh_GlcCupRestart(void) {
    if (PortEnh_GlcCup()) {
        gSessionContext.modeSelection &= ~1;
        if (Port_Enh_Log()) {
            fprintf(stderr, "[glc-cup] run starts again at castle selection %d\n", (int)gSessionContext.modeSelection);
        }
    }
}

// Rival-room slots of the castle's trainer file 21 (round 2: 52): the rival's Red/Blue/Green teams for each starter
// row (0 Venusaur, 1 Blastoise, 2 Charizard), his Yellow teams (3 Vaporeon, 4 Jolteon, 5 Flareon) and the rental team
// (6). Cup's file: 0 the rival (rental team), 1 Blue, 2 Gary, 3 Prof. Oak.
#define GLC_FILE_RIVAL 21
#define GLC_ROUND2_FILES 0x1F
#define GLC_RECORD 0x230
#define GLC_NAME1 0x04
#define GLC_NAME2 0x10
#define GLC_GFX 0x38
#define GLC_MON_COUNT 0x3A
#define GLC_MONS 0x3C
#define GLC_MON 0x54
#define GLC_OT 0x3B
#define GLC_SLOT_RENTAL 6

int PortEnh_GlcCupRivalSlot(int vanilla_slot) {
    if (PortEnh_GlcCup() && (gSessionContext.modeSelection == GLC_RIVAL)) {
        int slot = gSessionContext.roundOrDemoId - 1;
        return (slot >= 0 && slot < 4) ? slot : 0;
    }
    return vanilla_slot;
}

// Blue's and Gary's slots for the player's starter row, as the rival battle picks them (Team_LoadOpponentPreset):
// gbStarterChoice is the Red/Blue/Green rival's starter (0x99 Venusaur, 0xB0 Charizard, 0xB1 Blastoise) or Yellow's
// fight history (1, 2, 3); rentals (anything else) take the Squirtle row
// (Venusaur and Jolteon), whose teams share the fewest Pokemon.
static void GlcCupRivalSlots(int* blue, int* gary) {
    switch (gSessionContext.gbStarterChoice) {
        case 0x99: // Squirtle row
        case 0x1:
            *blue = 0;
            *gary = 4;
            break;

        case 0xB0: // Bulbasaur row
        case 0x2:
            *blue = 2;
            *gary = 5;
            break;

        case 0xB1: // Charmander row
        case 0x3:
            *blue = 1;
            *gary = 3;
            break;

        default: // rentals (no Game Boy starter): Venusaur / Jolteon teams, so the two share fewer Pokemon
            *blue = 0;
            *gary = 4;
            break;
    }
}

int PortEnh_GlcCupMemorySlot(int cup_slot) {
    int blue;
    int gary;

    GlcCupRivalSlots(&blue, &gary);
    switch (cup_slot) {
        case 0:
            return GLC_SLOT_RENTAL; // the rental-team rival, as in the castle's own rival battle
        case 1:
            return PORT_GLC_MEMORY_RGB + blue;
        case 2:
            return PORT_GLC_MEMORY_RGB + gary;
        default:
            return PORT_GLC_MEMORY_OAK;
    }
}

// `text` (the game's encoding) into room bytes with its terminator, never cutting a two-byte character
static void GlcPutName(u8* dst, int room, const char* text) {
    int n = 0;
    int len = (int)strlen(text);

    memset(dst, 0, room);
    while (n < len) {
        int w = ((u8)text[n] >= PORT_TEXT_WIDE_FIRST && (u8)text[n] <= PORT_TEXT_WIDE_LAST) ? 2 : 1;
        if (n + w > room - 1) {
            break;
        }
        n += w;
    }
    memcpy(dst, text, n);
}

static void GlcCupNameTrainer(u8* record, const char* name) {
    int i;
    int count = (record[GLC_MON_COUNT] << 8) | record[GLC_MON_COUNT + 1];

    GlcPutName(record + GLC_NAME1, 12, name);
    GlcPutName(record + GLC_NAME2, 40, name);
    for (i = 0; i < count && i < 6; i++) {
        GlcPutName(record + GLC_MONS + i * GLC_MON + GLC_OT, 11, name);
    }
}

// Prof. Oak's teams (CONTINUES_IN_GLC.md): round 1 from his unused Red/Blue fight and the anime, round 2 a "Big 5"
// Generation 1 OU team. Species are national dex numbers, moves Generation 1 move ids.
static const u8 sOakTeams[2][6][5] = {
    {
        { 103, 153, 79, 94, 72 },  // Exeggutor: Explosion, Sleep Powder, Psychic, Mega Drain
        { 130, 56, 85, 34, 63 },   // Gyarados: Hydro Pump, Thunderbolt, Body Slam, Hyper Beam
        { 59, 53, 34, 126, 92 },   // Arcanine: Flamethrower, Body Slam, Fire Blast, Toxic
        { 128, 63, 59, 34, 89 },   // Tauros: Hyper Beam, Blizzard, Body Slam, Earthquake
        { 6, 89, 14, 34, 53 },     // Charizard: Earthquake, Swords Dance, Body Slam, Flamethrower
        { 149, 35, 86, 58, 85 },   // Dragonite: Wrap, Thunder Wave, Ice Beam, Thunderbolt
    },
    {
        { 65, 94, 69, 86, 105 },   // Alakazam: Psychic, Seismic Toss, Thunder Wave, Recover
        { 103, 94, 79, 72, 153 },  // Exeggutor: Psychic, Sleep Powder, Mega Drain, Explosion
        { 121, 94, 59, 86, 105 },  // Starmie: Psychic, Blizzard, Thunder Wave, Recover
        { 113, 58, 85, 86, 135 },  // Chansey: Ice Beam, Thunderbolt, Thunder Wave, Soft-Boiled
        { 143, 34, 120, 115, 156 }, // Snorlax: Body Slam, Self-Destruct, Reflect, Rest
        { 128, 34, 89, 59, 63 },   // Tauros: Body Slam, Earthquake, Blizzard, Hyper Beam
    },
};

// Prof. Oak's record, over a copy of the rental-team rival's: his portrait, the castle's level 50, maximum DVs and
// Stat Exp. (as the spec asks: comparable to the Elite Four's and the champion's)
static void GlcCupBuildOak(u8* record) {
    int i;
    int j;
    int ai = record[GLC_GFX + 1];

    record[GLC_GFX] = PORT_GLC_OAK_PORTRAIT;
    record[GLC_GFX + 1] = (u8)ai;
    record[GLC_MON_COUNT] = 0;
    record[GLC_MON_COUNT + 1] = 6;
    for (i = 0; i < 6; i++) {
        const u8* def = sOakTeams[gSessionContext.inRound2 ? 1 : 0][i];
        BattleMon mon;
        BattleMon be;

        memset(&mon, 0, sizeof(mon));
        Pokemon_CreateDefault(&mon, def[0], 50);
        for (j = 0; j < 4; j++) {
            mon.moves[j] = def[1 + j];
            mon.pp[j] = 0;
        }
        mon.hpStatExp = mon.attackStatExp = mon.defenseStatExp = mon.speedStatExp = mon.specialStatExp = 0xFFFF; // Stat Exp.
        mon.dvs = 0xFFFF;                                                      // DVs
        Pokemon_PrepareBattleMon(&mon);
        Port_BattleMonFromBE(&be, &mon); // a swap: host order to the ROM's big-endian
        memcpy(record + GLC_MONS + i * GLC_MON, &be, GLC_MON);
    }
}

static const char* GlcCupName(int slot, const u8* rival_record) {
    static char sRival[13];

    switch (slot) {
        case 1:
            return Port_TextPortString("GLC_CUP_BLUE");
        case 2:
            return Port_TextPortString("GLC_CUP_GARY");
        case 3:
            return Port_TextPortString("GLC_CUP_OAK");
        default:
            memcpy(sRival, rival_record + GLC_NAME1, 12);
            sRival[12] = '\0';
            return sRival;
    }
}

// The Cup's rival-room file from the ROM's (archive: the trainer archive, entry: the file's), in a main pool block
static void* GlcCupTrainerFile(BinArchive* archive, BinArchiveFile* entry) {
    u8* file;
    u8* rival;
    u8 slots[4][GLC_RECORD];
    int blue;
    int gary;
    int i;

    if (entry->size < 4 + 7 * GLC_RECORD - 4) {
        return NULL;
    }
    file = main_pool_alloc(entry->size, 0);
    if (file == NULL) {
        return NULL;
    }
    if (Port_RomRead(archive->unk_04 + entry->offset, file, entry->size) != entry->size) {
        main_pool_try_free(file);
        return NULL;
    }
    GlcCupRivalSlots(&blue, &gary);
    // a record is the GLC_RECORD bytes from slot * GLC_RECORD; its first 4 bytes are not its own (slot 0's: the count)
    rival = file + GLC_SLOT_RENTAL * GLC_RECORD;
    memcpy(slots[0] + 4, rival + 4, GLC_RECORD - 4);
    memcpy(slots[1] + 4, file + blue * GLC_RECORD + 4, GLC_RECORD - 4);
    memcpy(slots[2] + 4, file + gary * GLC_RECORD + 4, GLC_RECORD - 4);
    memcpy(slots[3] + 4, rival + 4, GLC_RECORD - 4);
    GlcCupBuildOak(slots[3]);
    for (i = 1; i < 4; i++) {
        GlcCupNameTrainer(slots[i], GlcCupName(i, slots[0]));
    }
    for (i = 0; i < 4; i++) {
        memcpy(file + i * GLC_RECORD + 4, slots[i] + 4, GLC_RECORD - 4);
    }
    if (Port_Enh_Log()) {
        fprintf(stderr, "[glc-cup] rival room: rival, Blue (slot %d), Gary (slot %d), Oak (round %d)\n", blue, gary,
                gSessionContext.inRound2 ? 2 : 1);
    }
    return file;
}

const char* PortEnh_GlcCupRoundName(void) {
    static u8 sRivalRecord[GLC_RECORD];
    int slot = gSessionContext.roundOrDemoId - 1;

    if (slot == 0) {
        // the rival's name, as the loaded ROM gives it
        u8 head[0x10];
        u8 entry[0x10];
        u32 archive = Port_RomToRaw((u32)(uintptr_t)TRAINER_DATA_ROM_START);
        int file = GLC_FILE_RIVAL + (gSessionContext.inRound2 ? GLC_ROUND2_FILES : 0);

        memset(sRivalRecord, 0, sizeof(sRivalRecord));
        if ((Port_RomRead(archive, head, sizeof(head)) == sizeof(head)) &&
            (Port_RomRead(archive + 0x10 + file * 0x10, entry, sizeof(entry)) == sizeof(entry))) {
            u32 at = (entry[0] << 24) | (entry[1] << 16) | (entry[2] << 8) | entry[3];
            Port_RomRead(archive + at + GLC_SLOT_RENTAL * GLC_RECORD, sRivalRecord, GLC_NAME1 + 12);
        }
    }
    return GlcCupName(slot, sRivalRecord);
}

// Prof. Oak's portrait: his Pokémon Lab art (pokemon_lab.c: a 144x144 bust with blank eyes and mouth, and the eyes
// and mouth drawn over it at (40, 54) and (40, 86)) as one picture, columns 4-139 and rows 0-135 scaled down to 60x60
// (an area average) inside the frame of the other portraits (a copy of Lance's, file 13). Transparent pixels are
// black, as the portraits' backgrounds. RGBA 5551, big-endian as the archive's files.

static u16 GlcLabPixel(const u32* words, int i) {
    return (i & 1) ? (u16)(words[i >> 1] & 0xFFFF) : (u16)(words[i >> 1] >> 16);
}

static void GlcCupBuildOakPortrait(u8* portrait) {
    static u16 sBust[144 * 144];
    const u32* base;
    const u32* eyes;
    const u32* mouth;
    int x;
    int y;

    Port_LabOakArt(&base, &eyes, &mouth);
    for (y = 0; y < 144; y++) {
        for (x = 0; x < 144; x++) {
            sBust[y * 144 + x] = GlcLabPixel(base, y * 144 + x);
        }
    }
    for (y = 0; y < 32; y++) {
        for (x = 0; x < 64; x++) {
            u16 e = GlcLabPixel(eyes, y * 64 + x);
            u16 m = GlcLabPixel(mouth, y * 64 + x);
            if (e & 1) {
                sBust[(54 + y) * 144 + 40 + x] = e;
            }
            if (m & 1) {
                sBust[(86 + y) * 144 + 40 + x] = m;
            }
        }
    }
    // each output pixel covers 136/60 source pixels a side: in 1/60ths of a source pixel, [o * 136, (o + 1) * 136)
    for (y = 0; y < 60; y++) {
        for (x = 0; x < 60; x++) {
            int y0 = y * 136;
            int x0 = 4 * 60 + x * 136;
            int sum[3] = { 0, 0, 0 };
            int total = 0;
            int sy;
            int sx;
            u16 out;

            for (sy = y0 / 60; sy * 60 < y0 + 136; sy++) {
                int wy = GLC_MIN((sy + 1) * 60, y0 + 136) - GLC_MAX(sy * 60, y0);
                for (sx = x0 / 60; sx * 60 < x0 + 136; sx++) {
                    int wx = GLC_MIN((sx + 1) * 60, x0 + 136) - GLC_MAX(sx * 60, x0);
                    u16 p = sBust[sy * 144 + sx];
                    int w = wx * wy;
                    if (p & 1) {
                        sum[0] += ((p >> 11) & 0x1F) * w;
                        sum[1] += ((p >> 6) & 0x1F) * w;
                        sum[2] += ((p >> 1) & 0x1F) * w;
                    }
                    total += w;
                }
            }
            out = (u16)((((sum[0] + total / 2) / total) << 11) | (((sum[1] + total / 2) / total) << 6) |
                        (((sum[2] + total / 2) / total) << 1) | 1);
            portrait[((y + 2) * 64 + x + 2) * 2] = (u8)(out >> 8);
            portrait[((y + 2) * 64 + x + 2) * 2 + 1] = (u8)out;
        }
    }
}

#define GLC_PORTRAIT_BYTES (64 * 64 * 2)
#define GLC_PORTRAIT_FRAME 13 // Lance's

void* PortEnh_GlcArchiveFile(BinArchive* archive, int file_number) {
    static int sBusy = 0;
    u32 raw;
    void* out = NULL;

    if ((archive == NULL) || sBusy || (archive->unk_00 & (0x80 | 1))) {
        return NULL;
    }
    raw = archive->unk_04;
    if ((file_number == PORT_GLC_OAK_PORTRAIT) &&
        (raw == Port_RomToRaw((u32)(uintptr_t)battle_portraits_ROM_START))) {
        u8* frame;

        // Lance's portrait for the frame: the archive gives a fresh copy (opened with arg3 1: no file kept), else a
        // copy of the one it keeps
        sBusy = 1;
        frame = BinArchive_GetFile(archive, GLC_PORTRAIT_FRAME);
        sBusy = 0;
        if (frame == NULL) {
            return NULL;
        }
        if (archive->unk_00 & 4) {
            out = frame;
        } else {
            out = main_pool_alloc(GLC_PORTRAIT_BYTES, 0);
            if (out == NULL) {
                return NULL;
            }
            memcpy(out, frame, GLC_PORTRAIT_BYTES);
        }
        GlcCupBuildOakPortrait(out);
        return out;
    }
    if (PortEnh_GlcCup() && (raw == Port_RomToRaw((u32)(uintptr_t)TRAINER_DATA_ROM_START)) &&
        ((file_number == GLC_FILE_RIVAL) || (file_number == GLC_FILE_RIVAL + GLC_ROUND2_FILES)) &&
        (file_number < archive->num_files)) {
        BinArchiveFile* entry = (BinArchiveFile*)((u8*)archive + sizeof(BinArchive)) + file_number;
        return GlcCupTrainerFile(archive, entry);
    }
    return NULL;
}
