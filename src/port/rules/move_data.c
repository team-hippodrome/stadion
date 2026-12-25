// The numbers of single moves: the games' move tables differ. The rows below are written into the move table while a
// battle runs, so that the menus, the computer and the engine read the same numbers and nothing outside a battle does.
// Power points are set before that, from the same rows.
#include "rule_answers.h"

#include <stddef.h>

typedef struct {
    s32 rule, option, move, field, value;
} MoveRow;

#define ROW(rule, option, move, field, value) { RULE_##rule, RULE_##rule##__##option, move, offsetof(MoveData, field), value }
#define TYPE(rule, option, move, value) ROW(rule, option, move, type, value)
#define EFFECT(rule, option, move, value) ROW(rule, option, move, effect, value)
#define POWER(rule, option, move, value) ROW(rule, option, move, power, value)
#define ACCURACY(rule, option, move, percent) ROW(rule, option, move, accuracy, (percent) * 255 / 100)
#define PP(rule, option, move, value) ROW(rule, option, move, pp, value)

// An option that is this game's own answer needs no row. Where two rows write one number, the later one wins.
static const MoveRow sRows[] = {
    POWER(MOVEDATA_BLIZZARD_POWER, 110_POWER, BLIZZARD, 110),
    POWER(MOVEDATA_BUBBLE_POWER, 40_POWER, BUBBLE, 40),
    POWER(MOVEDATA_CRABHAMMER_POWER, 100_POWER, CRABHAMMER, 100),
    POWER(MOVEDATA_DOUBLE_EDGE_POWER, 120_POWER, DOUBLE_EDGE, 120),
    POWER(MOVEDATA_EXPLOSION_POWER, 250_POWER, EXPLOSION, 250),
    POWER(MOVEDATA_FIRE_BLAST_POWER, 110_POWER, FIRE_BLAST, 110),
    POWER(MOVEDATA_FIRE_SPIN_POWER, 35_POWER, FIRE_SPIN, 35),
    POWER(MOVEDATA_FLAMETHROWER_POWER, 90_POWER, FLAMETHROWER, 90),
    POWER(MOVEDATA_HIGH_JUMP_KICK_POWER, 130_POWER, HI_JUMP_KICK, 130),
    POWER(MOVEDATA_HYDRO_PUMP_POWER, 110_POWER, HYDRO_PUMP, 110),
    POWER(MOVEDATA_ICE_BEAM_POWER, 90_POWER, ICE_BEAM, 90),
    POWER(MOVEDATA_JUMP_KICK_POWER, 100_POWER, JUMP_KICK, 100),
    POWER(MOVEDATA_LEECH_LIFE_POWER, 80_POWER, LEECH_LIFE, 80),
    POWER(MOVEDATA_LICK_POWER, 30_POWER, LICK, 30),
    POWER(MOVEDATA_PETAL_DANCE_POWER, 120_POWER, PETAL_DANCE, 120),
    POWER(MOVEDATA_PIN_MISSILE_POWER, 25_POWER, PIN_MISSILE, 25),
    POWER(MOVEDATA_SELF_DESTRUCT_POWER, 200_POWER, SELFDESTRUCT, 200),
    POWER(MOVEDATA_SMOG_POWER, 30_POWER, SMOG, 30),
    POWER(MOVEDATA_SURF_POWER, 90_POWER, SURF, 90),
    POWER(MOVEDATA_TACKLE_POWER, 40_POWER, TACKLE, 40),
    POWER(MOVEDATA_THRASH_POWER, 120_POWER, THRASH, 120),
    POWER(MOVEDATA_THUNDER_POWER, 110_POWER, THUNDER, 110),
    POWER(MOVEDATA_THUNDERBOLT_POWER, 90_POWER, THUNDERBOLT, 90),
    POWER(MOVEDATA_VINE_WHIP_POWER, 45_POWER, VINE_WHIP, 45),
    POWER(MOVEDATA_WING_ATTACK_POWER, 60_POWER, WING_ATTACK, 60),
    POWER(MOVE_GUILLOTINE_POWER_ZERO, 0_FOR_GUILLOTINE_1, GUILLOTINE, 0),
    POWER(MOVE_GUILLOTINE_POWER_ZERO, 0_FOR_ALL_THREE, GUILLOTINE, 0),
    POWER(MOVE_GUILLOTINE_POWER_ZERO, 0_FOR_ALL_THREE, HORN_DRILL, 0),
    POWER(MOVE_GUILLOTINE_POWER_ZERO, 0_FOR_ALL_THREE, FISSURE, 0),
    ACCURACY(MOVEDATA_BIND_ACCURACY, 85_ACCURACY, BIND, 85),
    ACCURACY(MOVEDATA_BLIZZARD_ACCURACY, 70_ACCURACY, BLIZZARD, 70),
    ACCURACY(MOVEDATA_CLAMP_ACCURACY, 85_ACCURACY, MOVE_CLAMP, 85),
    ACCURACY(MOVEDATA_CRABHAMMER_ACCURACY, 90_ACCURACY, CRABHAMMER, 90),
    ACCURACY(MOVEDATA_FIRE_SPIN_ACCURACY, 85_ACCURACY, FIRE_SPIN, 85),
    ACCURACY(MOVEDATA_GLARE_ACCURACY, 100_ACCURACY, GLARE, 100),
    ACCURACY(MOVEDATA_LOW_KICK_ACCURACY, 100_ACCURACY, LOW_KICK, 100),
    ACCURACY(MOVEDATA_PIN_MISSILE_ACCURACY, 95_ACCURACY, PIN_MISSILE, 95),
    ACCURACY(MOVEDATA_POISON_GAS_ACCURACY, 90_ACCURACY, POISON_GAS, 90),
    ACCURACY(MOVEDATA_PSYWAVE_ACCURACY, 100_ACCURACY, PSYWAVE, 100),
    ACCURACY(MOVEDATA_RAZOR_WIND_ACCURACY, 100_ACCURACY, RAZOR_WIND, 100),
    ACCURACY(MOVEDATA_ROCK_THROW_ACCURACY, 90_ACCURACY, ROCK_THROW, 90),
    ACCURACY(MOVEDATA_TACKLE_ACCURACY, 100_ACCURACY, TACKLE, 100),
    ACCURACY(MOVEDATA_WHIRLWIND_ACCURACY, 100_ACCURACY, WHIRLWIND, 100),
    ACCURACY(MOVEDATA_WHIRLWIND_ACCURACY, NEVER_MISSES, WHIRLWIND, 100),
    ACCURACY(MOVEDATA_WRAP_ACCURACY, 90_ACCURACY, WRAP, 90),
    PP(MOVEDATA_ABSORB_PP, 25_PP, ABSORB, 25),
    PP(MOVEDATA_ACID_ARMOR_PP, 20_PP, ACID_ARMOR, 20),
    PP(MOVEDATA_BARRIER_PP, 20_PP, BARRIER, 20),
    PP(MOVEDATA_CLAMP_PP, 15_PP, MOVE_CLAMP, 15),
    PP(MOVEDATA_GROWTH_PP, 20_PP, GROWTH, 20),
    PP(MOVEDATA_HIGH_JUMP_KICK_PP, 10_PP, HI_JUMP_KICK, 10),
    PP(MOVEDATA_JUMP_KICK_PP, 10_PP, JUMP_KICK, 10),
    PP(MOVEDATA_LEECH_LIFE_PP, 10_PP, LEECH_LIFE, 10),
    PP(MOVEDATA_MEGA_DRAIN_PP, 15_PP, MEGA_DRAIN, 15),
    PP(MOVEDATA_MINIMIZE_PP, 10_PP, MINIMIZE, 10),
    PP(MOVEDATA_PETAL_DANCE_PP, 10_PP, PETAL_DANCE, 10),
    PP(MOVEDATA_RECOVER_PP, 5_PP, RECOVER, 5),
    PP(MOVEDATA_REST_PP, 5_PP, REST, 5),
    PP(MOVEDATA_SKULL_BASH_PP, 10_PP, SKULL_BASH, 10),
    PP(MOVEDATA_SOFT_BOILED_PP, 5_PP, SOFTBOILED, 5),
    PP(MOVEDATA_SUBMISSION_PP, 20_PP, SUBMISSION, 20),
    PP(MOVEDATA_SWORDS_DANCE_PP, 20_PP, SWORDS_DANCE, 20),
    PP(MOVEDATA_THRASH_PP, 10_PP, THRASH, 10),
    PP(MOVEDATA_VINE_WHIP_PP, 25_PP, VINE_WHIP, 25),
};

#define MOVE_ENTRIES 166 // the 165 moves and Heal Bell

// The western engine and the Japanese one have a table each: what was changed, and what stood there
static struct {
    MoveData* table;
    MoveData saved[MOVE_ENTRIES];
} sChanged[2];

static void WriteRows(MoveData* table) {
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sRows); i++) {
        if (RuleIs(sRows[i].rule, sRows[i].option)) {
            ((u8*)&table[sRows[i].move - 1])[sRows[i].field] = sRows[i].value;
        }
    }
}

static void Change(s32 slot, MoveData* table) {
    sChanged[slot].table = table;
    bcopy(table, sChanged[slot].saved, sizeof(sChanged[slot].saved));
    WriteRows(table);
}

void PortRule_MovesRestore(void) {
    s32 slot;

    for (slot = 1; slot >= 0; slot--) {
        if (sChanged[slot].table != NULL) {
            bcopy(sChanged[slot].saved, sChanged[slot].table, sizeof(sChanged[slot].saved));
            sChanged[slot].table = NULL;
        }
    }
}

// table: the running engine's. The menus of the port read the western one.
void PortRule_MovesApply(MoveData* table) {
    PortRule_MovesRestore();
    Change(0, gMoveData);
    if (table != gMoveData) {
        Change(1, table);
    }
}

// The most PP a move has with this many PP Ups
static s32 FullPp(s32 base, s32 ups) {
    return base + (base >= 40 ? 7 : base / 5) * ups;
}

static s32 RulePp(s32 move, s32 pp) {
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sRows); i++) {
        if (sRows[i].move == move && sRows[i].field == offsetof(MoveData, pp) &&
            RuleIs(sRows[i].rule, sRows[i].option)) {
            pp = sRows[i].value;
        }
    }
    return pp;
}

// original: the move table without the rows. A move whose PP are full gets the full PP of the rules; PP that were set
// to something else stay.
static void SetPp(BattleMon* mon, const MoveData* original) {
    s32 i;

    for (i = 0; i < 4; i++) {
        s32 move = mon->moves[i];
        s32 ups = mon->pp[i] >> 6;

        if (move >= POUND && move <= STRUGGLE) {
            s32 base = original[move - 1].pp;

            if ((mon->pp[i] & 0x3F) == FullPp(base, ups)) {
                mon->pp[i] = (ups << 6) | FullPp(RulePp(move, base), ups);
            }
        }
    }
}

// The battle's rules are on and both sides have picked their Pokémon
void PortRule_MovesSetTeamPp(struct BattleSessionTeams* sides) {
    const MoveData* original = sChanged[0].table != NULL ? sChanged[0].saved : gMoveData;
    s32 side, member, i;

    for (side = 0; side < 2; side++) {
        for (member = 0; member < sides[side].tagTeamSize; member++) {
            TeamRoster* team = sides[side].tagTeamMember[member];

            for (i = 0; i < 6; i++) {
                SetPp(&team->pokemonPicked[i], original);
            }
        }
    }
}

// Before the battle, on the screen where the order is picked, outside of which the move table is the game's own
void PortRule_MovesSetPickedPp(BattleMon* mon) {
    Port_FreezeRules(FALSE);
    SetPp(mon, gMoveData);
}
