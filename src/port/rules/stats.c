// The stats a Pokémon fights with: the second Special stat, buffed base stats, stage factors, limits.
//
// With Sp. Atk and Sp. Def apart, the battle's one Special is Sp. Atk. Sp. Def is kept here, per side, and its stage in
// statChanges[SP_DEF_STAGE], which Transform, Haze and a new Pokémon treat like the others.
#include "rule_answers.h"
#include "src/gb_data.h"

#include <hippodrome/stats.h>

#define SP_DEF_STAGE 6 // the game leaves this one unused
#define NEUTRAL 7
#define SPECIAL_STAGE 3

enum { STAT_A, STAT_D, STAT_S, STAT_SPA, STAT_SPD };

// Sp. Atk and Sp. Def of the 151, as of the second generation
static const u8 sSpecials[151][2] = {
    {65,65}, {80,80}, {100,100}, {60,50}, {80,65}, {109,85}, {50,64}, {65,80},
    {85,105}, {20,20}, {25,25}, {80,80}, {20,20}, {25,25}, {45,80}, {35,35},
    {50,50}, {70,70}, {25,35}, {50,70}, {31,31}, {61,61}, {40,54}, {65,79},
    {50,40}, {90,80}, {20,30}, {45,55}, {40,40}, {55,55}, {75,85}, {40,40},
    {55,55}, {85,75}, {60,65}, {85,90}, {50,65}, {81,100}, {45,25}, {75,50},
    {30,40}, {65,75}, {75,65}, {85,75}, {100,90}, {45,55}, {60,80}, {40,55},
    {90,75}, {35,45}, {50,70}, {40,40}, {65,65}, {65,50}, {95,80}, {35,45},
    {60,70}, {70,50}, {100,80}, {40,40}, {50,50}, {70,90}, {105,55}, {120,70},
    {135,85}, {35,35}, {50,60}, {65,85}, {70,30}, {85,45}, {100,60}, {50,100},
    {80,120}, {30,30}, {45,45}, {55,65}, {65,65}, {80,80}, {40,40}, {100,80},
    {95,55}, {120,70}, {58,62}, {35,35}, {60,60}, {45,70}, {70,95}, {40,50},
    {65,100}, {45,25}, {85,45}, {100,35}, {115,55}, {130,75}, {30,45}, {43,90},
    {73,115}, {25,25}, {50,50}, {55,55}, {80,80}, {60,45}, {125,65}, {40,50},
    {50,80}, {35,110}, {35,110}, {60,75}, {60,45}, {85,70}, {30,30}, {45,45},
    {35,105}, {100,40}, {40,80}, {70,25}, {95,45}, {35,50}, {65,80}, {70,55},
    {100,85}, {100,120}, {55,80}, {115,95}, {95,85}, {100,85}, {55,70}, {40,70},
    {15,20}, {60,100}, {85,95}, {48,48}, {45,65}, {110,95}, {110,95}, {95,110},
    {85,75}, {90,55}, {115,70}, {55,45}, {65,70}, {60,75}, {65,110}, {95,125},
    {125,90}, {125,85}, {50,50}, {70,70}, {100,100}, {154,90}, {100,100},
};

s32 Rules_SpecialIsSplit(void) {
    return RULE_IS(STAT_SPECIAL_SPLIT, SP_ATK_SP_DEF);
}

// whether this species has the stat buffed by so much
static s32 Buff(s32 species, s32 stat) {
    switch (species) {
        case 65: // Alakazam
            return (stat == STAT_SPD && RULE_IS(STAT_BASE_STAT_REVISIONS_ALAKAZAM, BUFFED_SP_DEF_95)) ? 10 : 0;
        case 24: // Arbok
            return (stat == STAT_A && RULE_IS(STAT_BASE_STAT_REVISIONS_ARBOK, BUFFED_ATTACK_95)) ? 10 : 0;
        case 15: // Beedrill
            return (stat == STAT_A && RULE_IS(STAT_BASE_STAT_REVISIONS_BEEDRILL, BUFFED_ATTACK_90)) ? 10 : 0;
        case 12: // Butterfree
            return (stat == STAT_SPA && RULE_IS(STAT_BASE_STAT_REVISIONS_BUTTERFREE, BUFFED_SP_ATK_90)) ? 10 : 0;
        case 36: // Clefable
            return (stat == STAT_SPA && RULE_IS(STAT_BASE_STAT_REVISIONS_CLEFABLE, BUFFED_SP_ATK_95)) ? 10 : 0;
        case 85: // Dodrio
            return (stat == STAT_S && RULE_IS(STAT_BASE_STAT_REVISIONS_DODRIO, BUFFED_SPEED_110)) ? 10 : 0;
        case 51: // Dugtrio
            return (stat == STAT_A && RULE_IS(STAT_BASE_STAT_REVISIONS_DUGTRIO, BUFFED_ATTACK_100)) ? 20 : 0;
        case 101: // Electrode
            return (stat == STAT_S && RULE_IS(STAT_BASE_STAT_REVISIONS_ELECTRODE, BUFFED_SPEED_150)) ? 10 : 0;
        case 103: // Exeggutor
            return (stat == STAT_SPD && RULE_IS(STAT_BASE_STAT_REVISIONS_EXEGGUTOR, BUFFED_SP_DEF_75)) ? 10 : 0;
        case 83: // Farfetch'd
            return (stat == STAT_A && RULE_IS(STAT_BASE_STAT_REVISIONS_FARFETCHD, BUFFED_ATTACK_90)) ? 25 : 0;
        case 76: // Golem
            return (stat == STAT_A && RULE_IS(STAT_BASE_STAT_REVISIONS_GOLEM, BUFFED_ATTACK_120)) ? 10 : 0;
        case 34: // Nidoking
            return (stat == STAT_A && RULE_IS(STAT_BASE_STAT_REVISIONS_NIDOKING, BUFFED_ATTACK_102)) ? 10 : 0;
        case 31: // Nidoqueen
            return (stat == STAT_A && RULE_IS(STAT_BASE_STAT_REVISIONS_NIDOQUEEN, BUFFED_ATTACK_92)) ? 10 : 0;
        case 18: // Pidgeot
            return (stat == STAT_S && RULE_IS(STAT_BASE_STAT_REVISIONS_PIDGEOT, BUFFED_SPEED_101)) ? 10 : 0;
        case 25: // Pikachu
            return ((stat == STAT_D || stat == STAT_SPD) && RULE_IS(STAT_BASE_STAT_REVISIONS_PIKACHU, BUFFED_DEFENSE_40_SP_DEF_50)) ? 10 : 0;
        case 62: // Poliwrath
            return (stat == STAT_A && RULE_IS(STAT_BASE_STAT_REVISIONS_POLIWRATH, BUFFED_ATTACK_95)) ? 10 : 0;
        case 26: // Raichu
            return (stat == STAT_S && RULE_IS(STAT_BASE_STAT_REVISIONS_RAICHU, BUFFED_SPEED_110)) ? 10 : 0;
        case 71: // Victreebel
            return (stat == STAT_SPD && RULE_IS(STAT_BASE_STAT_REVISIONS_VICTREEBEL, BUFFED_SP_DEF_70)) ? 10 : 0;
        case 45: // Vileplume
            return (stat == STAT_SPA && RULE_IS(STAT_BASE_STAT_REVISIONS_VILEPLUME, BUFFED_SP_ATK_110)) ? 10 : 0;
        case 40: // Wigglytuff
            return (stat == STAT_SPA && RULE_IS(STAT_BASE_STAT_REVISIONS_WIGGLYTUFF, BUFFED_SP_ATK_85)) ? 10 : 0;
        default:
            return 0;
    }
}

// games_own: the species' base Speed
s32 PortRule_BaseSpeed(s32 species, s32 games_own) {
    return games_own + Buff(species, STAT_S);
}

// the base stat in this battle
static s32 Base(s32 species, s32 stat) {
    const SpeciesData* data = &gSpeciesData[species - 1];

    switch (stat) {
        case STAT_A:
            return data->baseAttack + Buff(species, stat);
        case STAT_D:
            return data->baseDefense + Buff(species, stat);
        case STAT_S:
            return data->baseSpeed + Buff(species, stat);
        default:
            return Rules_SpecialIsSplit() ? sSpecials[species - 1][stat == STAT_SPD] + Buff(species, stat)
                                             : data->baseSpecial;
    }
}

// A stat from its base, as CalculateStatValue has it (without its limit, which no real base stat reaches)
static s32 FromBase(const BattleMon* mon, s32 base, s32 stat_exp, s32 dv) {
    return ((StatExpSqrt(stat_exp) / 4 + (base + dv) * 2) * mon->level) / 100 + 5;
}

// party: what the game holds. The difference the bases make is added to it, so that whatever else changed it stays.
static u16 Moved(const BattleMon* mon, s32 party, s32 old_base, s32 new_base, s32 stat_exp, s32 dv) {
    return party + FromBase(mon, new_base, stat_exp, dv) - FromBase(mon, old_base, stat_exp, dv);
}

static u16 SpDefOfParty(const BattleMon* mon) {
    return Moved(mon, mon->special, gSpeciesData[mon->species.id - 1].baseSpecial, Base(mon->species.id, STAT_SPD),
                 mon->specialStatExp, mon->dvs & 0xF);
}

static void Revise(BattleMon* out, const BattleMon* mon) {
    s32 species = mon->species.id;
    const SpeciesData* data = &gSpeciesData[species - 1];
    u16 dvs = mon->dvs;

    *out = *mon;
    out->attack = Moved(mon, mon->attack, data->baseAttack, Base(species, STAT_A), mon->attackStatExp, (dvs >> 12) & 0xF);
    out->defense = Moved(mon, mon->defense, data->baseDefense, Base(species, STAT_D), mon->defenseStatExp, (dvs >> 8) & 0xF);
    out->speed = Moved(mon, mon->speed, data->baseSpeed, Base(species, STAT_S), mon->speedStatExp, (dvs >> 4) & 0xF);
    out->special = Moved(mon, mon->special, data->baseSpecial, Base(species, STAT_SPA), mon->specialStatExp, dvs & 0xF);
}

static u16 sSpDef[2]; // of the Pokémon in battle, without stages

static s32 PokemonSide(const ActivePokemon* pokemon) {
    return pokemon == sActivePokemon[1];
}

// A Pokémon comes in with the party's data: what its stats are under these rules
BattleMon* PortRule_EnteringMon(ActivePokemon* pokemon, BattleMon* mon) {
    static BattleMon revised[2];
    s32 side = PokemonSide(pokemon);

    Rules_MonInBattle(side, mon);
    if (mon->species.id < 1 || mon->species.id > 151) {
        return mon;
    }
    if (Rules_SpecialIsSplit()) {
        sSpDef[side] = SpDefOfParty(mon);
    }
    Revise(&revised[side], mon);
    if (revised[side].attack == mon->attack && revised[side].defense == mon->defense &&
        revised[side].speed == mon->speed && revised[side].special == mon->special) {
        return mon;
    }
    return &revised[side];
}

// a party member's Speed as it comes into battle
u16 PortRule_PartySpeed(const BattleMon* mon) {
    BattleMon revised;

    if (mon->species.id < 1 || mon->species.id > 151) {
        return mon->speed;
    }
    Revise(&revised, mon);
    return revised.speed;
}

// a party member's stat without any change, for a critical hit that reads it
u16 Rules_PartyStat(const BattleMon* mon, s32 special, s32 defending) {
    BattleMon revised;

    if (special && defending && Rules_SpecialIsSplit()) {
        return SpDefOfParty(mon);
    }
    Revise(&revised, mon);
    return special ? revised.special : defending ? revised.defense : revised.attack;
}

// the base stat behind a Pokémon's attack or defense, for a stat that is worked out anew
s32 Rules_BaseOf(s32 species, s32 special, s32 defending) {
    return Base(species, special ? (defending && Rules_SpecialIsSplit() ? STAT_SPD : STAT_SPA)
                                 : defending ? STAT_D : STAT_A);
}

// the computer's copy of a party member it has not seen in battle
void PortRule_ComStats(BattleMonRuntime* copy) {
    const SpeciesData* data;
    s32 species = copy->id, level = copy->level;

    if (species < 1 || species > 151) {
        return;
    }
    data = &gSpeciesData[species - 1];
    copy->modifiedAttack += (Base(species, STAT_A) - data->baseAttack) * 2 * level / 100;
    copy->modifiedDefense += (Base(species, STAT_D) - data->baseDefense) * 2 * level / 100;
    copy->modifiedSpeed += (Base(species, STAT_S) - data->baseSpeed) * 2 * level / 100;
    copy->modifiedSpecial += (Base(species, STAT_SPA) - data->baseSpecial) * 2 * level / 100;
}

// Stages

static StatStageMultiplier sExactStages[] = {
    { 2, 8 }, { 2, 7 }, { 2, 6 }, { 2, 5 }, { 2, 4 }, { 2, 3 }, { 1, 1 },
    { 3, 2 }, { 4, 2 }, { 5, 2 }, { 6, 2 }, { 7, 2 }, { 8, 2 },
};

// the factors of stages -6 to +6 of Attack, Defense, Speed and Special
StatStageMultiplier* Rules_StatStages(void) {
    return RULE_IS(STAT_STAGE_TABLE, EXACT_FRACTIONS_2_8_TO_2) ? sExactStages : sStatStageMultipliers;
}

static u16 StagedUpTo(u16 stat, s32 stage, s32 limit) {
    StatStageMultiplier* factor = &Rules_StatStages()[stage - 1];
    s32 value = stat * factor->multiplier / factor->divisor;

    return value > limit ? limit : value < 1 ? 1 : value;
}

u16 PortRule_Staged(u16 stat, s32 stage) {
    return StagedUpTo(stat, stage, PortRule_StatLimit());
}

// after a move of the opponent took a stage away
u16 PortRule_LoweredStat(u16 stat, s32 stage) {
    return StagedUpTo(stat, stage, RULE_IS(STAT_CAP_999, CAPPED_UNLESS_LOWERED) ? 0xFFFF : PortRule_StatLimit());
}

// the highest a stat gets
s32 PortRule_StatLimit(void) {
    return RULE_IS(STAT_CAP_999, NO_CAP) ? 0xFFFF : 999;
}

// How the live Speed comes from the raw one, for the speed estimate
void PortRule_SpeedRules(hu_speed_rules* out) {
    const StatStageMultiplier* factors = Rules_StatStages();
    s32 i;

    for (i = 0; i < 13; i++) {
        out->stages[i].num = factors[i].multiplier;
        out->stages[i].den = factors[i].divisor;
    }
    out->paralysis.num = 1;
    out->paralysis.den = 1 << PortRule_ParalysisSpeedShift();
    out->cap = PortRule_StatLimit();
}

// whether a stat that stands at 999 or 1 refuses a stage change
s32 PortRule_StatStuck(s32 value, s32 end) {
    return value == end && !RULE_IS(STAT_STAGE_AT_LIMIT_BEHAVIOUR, ONLY_THE_STAGE_LIMIT_COUNTS);
}

// whether the cut of a burn or paralysis leaves at least 1
s32 PortRule_CutLeavesOne(void) {
    return !RULE_IS(STAT_MIN_AFTER_STATUS_CUT, YES_THERE_IS_NO_MINIMUM);
}

// Sp. Def

// The two Pokémon in battle, or the computer's copy of one of them (the same species, level and HP). There are none yet
// while the computer picks its team.
static s32 SideInBattle(const BattleMonRuntime* mon) {
    s32 side;

    if (sActivePokemon[0] == NULL || sActivePokemon[1] == NULL) {
        return -1;
    }
    for (side = 0; side < 2; side++) {
        if (mon == &sActivePokemon[side]->state.runtime) {
            return side;
        }
    }
    for (side = 0; side < 2; side++) {
        const BattleMonRuntime* real = &sActivePokemon[side]->state.runtime;

        if (mon->id == real->id && mon->level == real->level && mon->maxHp == real->maxHp) {
            return side;
        }
    }
    return -1;
}

// without stages. games_own: the one Special
u16 PortRule_SpDefUnstaged(BattleMonRuntime* mon, u16 games_own) {
    s32 side;

    if (!Rules_SpecialIsSplit()) {
        return games_own;
    }
    side = SideInBattle(mon);
    if (side >= 0) {
        return sSpDef[side];
    }
    return games_own + (Base(mon->id, STAT_SPD) - Base(mon->id, STAT_SPA)) * 2 * mon->level / 100;
}

// with its stage
u16 PortRule_SpDef(BattleMonRuntime* mon, u16 games_own) {
    s32 side;
    u16 value;

    if (!Rules_SpecialIsSplit()) {
        return games_own;
    }
    side = SideInBattle(mon);
    if (side < 0) {
        return PortRule_SpDefUnstaged(mon, games_own);
    }
    value = PortRule_Staged(sSpDef[side], sActivePokemon[side]->state.runtime.statChanges[SP_DEF_STAGE]);
    return value;
}

u8 Rules_DefendingStage(const BattleMonRuntime* mon, s32 special) {
    return mon->statChanges[!special ? 1 : Rules_SpecialIsSplit() ? SP_DEF_STAGE : SPECIAL_STAGE];
}

void PortRule_SpDefCopied(ActivePokemon* user, ActivePokemon* target) {
    sSpDef[PokemonSide(user)] = sSpDef[PokemonSide(target)];
}

// Which of the two a move that changes "Special" means: Sp. Atk, Sp. Def or both
#define SP_ATK 1
#define SP_DEF 2

static s32 Specials(s32 move) {
    if (move == AMNESIA && RULE_IS(SM_AMNESIA, SPECIAL_DEFENSE_BY_2_STAGES_ONLY)) {
        return SP_DEF;
    }
    if (move == GROWTH && (RULE_IS(SM_GROWTH_SPECIAL, SPECIAL_ATTACK_BY_1_STAGE) ||
                           RULE_IS(SM_GROWTH_SPECIAL, ATTACK_AND_SPECIAL_ATTACK_BY_1))) {
        return SP_ATK;
    }
    if (move == PSYCHIC_M && RULE_IS(SEC_STAT_MOVES_PSYCHIC, CHANCE_10_PERCENT)) {
        return SP_DEF;
    }
    return SP_ATK | SP_DEF; // as with one Special
}

// stat: an index of statChanges. A move that changes only Sp. Def, or both while Sp. Atk's stage is at its end, goes to
// the Sp. Def stage. end: the stage that can go no further
s32 PortRule_ChangedStat(const BattleMonRuntime* mon, s32 stat, s32 move, s32 end) {
    if (stat != SPECIAL_STAGE || !Rules_SpecialIsSplit()) {
        return stat;
    }
    if (Specials(move) == SP_DEF || (Specials(move) == (SP_ATK | SP_DEF) && mon->statChanges[stat] == end)) {
        return SP_DEF_STAGE;
    }
    return stat;
}

// the stage of Sp. Atk moved from before: Sp. Def's goes with it
void PortRule_SpDefFollows(BattleMonRuntime* mon, s32 stat, s32 move, s32 before) {
    s32 stage;

    if (stat != SPECIAL_STAGE || !Rules_SpecialIsSplit() || Specials(move) != (SP_ATK | SP_DEF)) {
        return;
    }
    stage = mon->statChanges[SP_DEF_STAGE] + mon->statChanges[SPECIAL_STAGE] - before;
    mon->statChanges[SP_DEF_STAGE] = stage < 1 ? 1 : stage > 13 ? 13 : stage;
}

// the message of the change: there is none for Sp. Def
s32 PortRule_StatMessage(s32 stat) {
    return stat == SP_DEF_STAGE ? SPECIAL_STAGE : stat;
}
