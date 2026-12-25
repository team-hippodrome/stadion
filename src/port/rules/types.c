// Types of Pokémon and moves, the type chart, and what a type protects from.
#include <string.h>

#include "rule_answers.h"
#include "pokemon.h"
#include "StadionPort.h"
#include "src/gb_data.h"
#include "src/status_icons.h"

static s32 HasType(const BattleMonRuntime* mon, s32 type) {
    return mon->types[0] == type || mon->types[1] == type;
}

// The types the rules give a species; FALSE where they leave the Pokémon its own.
static s32 SpeciesTypes(s32 species, s32 menu, u8* types) {
    switch (species) {
        case CLEFAIRY:
        case CLEFABLE:
            types[0] = RULE_IS_FOR(TYPE_CLEFAIRY_LINE, FAIRY, menu) ? FAIRY : NORMAL;
            types[1] = FAIRY;
            return types[0] == FAIRY || RULE_IS_FOR(TYPE_CLEFAIRY_LINE, NORMAL_FAIRY, menu);
        case RATTATA:
        case RATICATE:
            types[0] = NORMAL;
            types[1] = DARK;
            return RULE_IS_FOR(TYPE_RATTATA_LINE, NORMAL_DARK, menu);
        case MAGNEMITE:
        case MAGNETON:
            types[0] = ELECTRIC;
            types[1] = STEEL;
            return RULE_IS_FOR(TYPE_MAGNEMITE_LINE, ELECTRIC_STEEL, menu);
        case JIGGLYPUFF:
        case WIGGLYTUFF:
            types[0] = NORMAL;
            types[1] = FAIRY;
            return RULE_IS_FOR(TYPE_JIGGLYPUFF_LINE, NORMAL_FAIRY, menu);
        case MR_MIME:
            types[0] = PSYCHIC;
            types[1] = FAIRY;
            return RULE_IS_FOR(TYPE_MR_MIME, PSYCHIC_FAIRY, menu);
        default:
            return FALSE;
    }
}

// slot: 0 or 1; own: the type in the Pokémon's record, which is never written to
u8 PortRule_SpeciesType(s32 species, s32 slot, u8 own) {
    u8 types[2];

    return SpeciesTypes(species, FALSE, types) ? types[slot] : own;
}

// The Pokémon as the cards of the menus before a battle show it: by the rules chosen in the settings. A copy, good until
// the next call.
BattleMon* PortRule_ShownMon(BattleMon* mon) {
    static BattleMon shown;
    u8 types[2];

    if (!SpeciesTypes(mon->species.id, TRUE, types)) {
        return mon;
    }
    shown = *mon;
    shown.type1 = types[0];
    shown.type2 = types[1];
    return &shown;
}

// The type the rules give a move
static u8 MoveType(s32 move, s32 menu, u8 own) {
    switch (move) {
        case BITE:
            return RULE_IS_FOR(TYPE_BITE, DARK, menu) ? DARK : own;
        case KARATE_CHOP:
            return RULE_IS_FOR(TYPE_OTHER_MOVE_RETYPES_KARATE_CHOP, FIGHTING, menu) ? FIGHTING : own;
        case GUST:
            return RULE_IS_FOR(TYPE_OTHER_MOVE_RETYPES_GUST, FLYING, menu) ? FLYING : own;
        case SAND_ATTACK:
            return RULE_IS_FOR(TYPE_OTHER_MOVE_RETYPES_SAND_ATTACK, GROUND, menu) ? GROUND : own;
        default:
            return own;
    }
}

// the same as the menus' tables hold types: by display index
s32 PortRule_ShownMoveType(s32 move, s32 own) {
    u8 type = MoveType(move, TRUE, 0xFF);

    return type == 0xFF ? own : (s32)PokemonType_ToDisplayIndex(type);
}

// The move tables hold the battle's types while it runs, for everything that reads them.
static const u8 sRetypedMoves[] = { BITE, KARATE_CHOP, GUST, SAND_ATTACK };
static u8 sOwnTypes[ARRAY_COUNT(sRetypedMoves)][2]; // gMoveData's, gMoveDisplayInfo's
static s32 sMovesRetyped;

static void RestoreMoveTypes(void) {
    s32 i;

    for (i = 0; sMovesRetyped && i < ARRAY_COUNT(sRetypedMoves); i++) {
        gMoveData[sRetypedMoves[i] - 1].type = sOwnTypes[i][0];
        gMoveDisplayInfo[sRetypedMoves[i] - 1].type = sOwnTypes[i][1];
    }
    sMovesRetyped = FALSE;
}

static void RetypeMoves(void) {
    s32 i;

    RestoreMoveTypes();
    for (i = 0; i < ARRAY_COUNT(sRetypedMoves); i++) {
        s32 move = sRetypedMoves[i];
        u8 type = MoveType(move, FALSE, 0xFF);

        sOwnTypes[i][0] = gMoveData[move - 1].type;
        sOwnTypes[i][1] = gMoveDisplayInfo[move - 1].type;
        if (type != 0xFF) {
            gMoveData[move - 1].type = type;
            gMoveDisplayInfo[move - 1].type = PokemonType_ToDisplayIndex(type);
        }
    }
    sMovesRetyped = TRUE;
}

// The battle's type chart: the game's, with the rules' multipliers (in tenths) in place and the new types' rows behind
static u8 sChart[3 * 128];
static s32 sChartBuilt;

static void SetMatchup(s32 attack, s32 defend, s32 tenths) {
    u8* row;

    for (row = sChart; row[0] != 0xFF; row += 3) {
        if (row[0] == attack && row[1] == defend) {
            if (tenths != 10) {
                row[2] = tenths;
                return;
            }
            do { // the engine counts every row it matches, so a matchup of 1x has none
                memcpy(row, row + 3, 3);
                row += 3;
            } while (row[0] != 0xFF);
            return;
        }
    }
    if (tenths != 10) {
        row[0] = attack;
        row[1] = defend;
        row[2] = tenths;
        row[3] = 0xFF;
        row[4] = row[5] = 0;
    }
}

// The Generation 2 chart lists what each type meets in one and the same order, except that Ice comes to Fire last. The
// order only matters between rows of the same attacking type.
static void OrderAsInGen2(void) {
    static const u8 order[] = { NORMAL, FIRE,   WATER,   ELECTRIC, GRASS, ICE,   FIGHTING, POISON, GROUND,
                                FLYING, PSYCHIC, BUG,    ROCK,     GHOST, DRAGON, DARK,    STEEL,  FAIRY };
    static u8 sorted[sizeof(sChart)];
    u8* out = sorted;
    u8* row;
    s32 i;

    for (i = 0; i <= ARRAY_COUNT(order); i++) {
        for (row = sChart; row[0] != 0xFF; row += 3) {
            s32 last = row[0] == ICE && row[1] == FIRE;

            if (i == ARRAY_COUNT(order) ? last : !last && row[1] == order[i]) {
                memcpy(out, row, 3);
                out += 3;
            }
        }
    }
    memcpy(sChart, sorted, out - sorted);
}

static void BuildChart(void) {
    s32 size;

    for (size = 0; sTypeEffects[size] != 0xFF; size += 3) {}
    memcpy(sChart, sTypeEffects, size + 3);

    SetMatchup(GHOST, PSYCHIC, RULE_IS(TYPE_GHOST_VS_PSYCHIC, DOUBLE_DAMAGE_2X) ? 20 : 0);
    SetMatchup(ICE, FIRE, RULE_IS(TYPE_ICE_VS_FIRE, HALF_DAMAGE_0_5X) ? 5 : 10);
    SetMatchup(BUG, POISON, RULE_IS(TYPE_BUG_VS_POISON, HALF_DAMAGE_0_5X) ? 5 : 20);
    SetMatchup(POISON, BUG, RULE_IS(TYPE_POISON_VS_BUG, NORMAL_DAMAGE_1X) ? 10 : 20);

    // what all games with the new types agree on
    SetMatchup(BUG, DARK, 20);
    SetMatchup(DARK, GHOST, 20);
    SetMatchup(DARK, PSYCHIC, 20);
    SetMatchup(GHOST, DARK, 5);
    SetMatchup(ROCK, STEEL, 5);
    SetMatchup(BUG, FAIRY, 5);
    SetMatchup(DARK, FAIRY, 5);
    SetMatchup(FIGHTING, FAIRY, 5);
    SetMatchup(DRAGON, FAIRY, 0);

    SetMatchup(NORMAL, STEEL,
               RULE_IS(TYPE_STEEL_BROAD_RESISTANCES_NORMAL, HALF_DAMAGE_0_5X) ? 5 : RULE_IS(TYPE_STEEL_BROAD_RESISTANCES_NORMAL, NORMAL_DAMAGE_1X) ? 10 : 10);
    SetMatchup(FLYING, STEEL,
               RULE_IS(TYPE_STEEL_BROAD_RESISTANCES_FLYING, HALF_DAMAGE_0_5X) ? 5 : RULE_IS(TYPE_STEEL_BROAD_RESISTANCES_FLYING, NORMAL_DAMAGE_1X) ? 10 : 10);
    SetMatchup(BUG, STEEL,
               RULE_IS(TYPE_STEEL_BROAD_RESISTANCES_BUG, HALF_DAMAGE_0_5X) ? 5 : RULE_IS(TYPE_STEEL_BROAD_RESISTANCES_BUG, NORMAL_DAMAGE_1X) ? 10 : 10);
    SetMatchup(GRASS, STEEL,
               RULE_IS(TYPE_STEEL_BROAD_RESISTANCES_GRASS, HALF_DAMAGE_0_5X) ? 5 : RULE_IS(TYPE_STEEL_BROAD_RESISTANCES_GRASS, NORMAL_DAMAGE_1X) ? 10 : 10);
    SetMatchup(PSYCHIC, STEEL,
               RULE_IS(TYPE_STEEL_BROAD_RESISTANCES_PSYCHIC, HALF_DAMAGE_0_5X) ? 5 : RULE_IS(TYPE_STEEL_BROAD_RESISTANCES_PSYCHIC, NORMAL_DAMAGE_1X) ? 10 : 10);
    SetMatchup(ICE, STEEL,
               RULE_IS(TYPE_STEEL_BROAD_RESISTANCES_ICE, HALF_DAMAGE_0_5X) ? 5 : RULE_IS(TYPE_STEEL_BROAD_RESISTANCES_ICE, NORMAL_DAMAGE_1X) ? 10 : 10);
    SetMatchup(GHOST, STEEL,
               RULE_IS(TYPE_STEEL_RESISTS_GHOST_DARK_GHOST, HALF_DAMAGE_0_5X) ? 5 : RULE_IS(TYPE_STEEL_RESISTS_GHOST_DARK_GHOST, NORMAL_DAMAGE_1X) ? 10 : 10);
    SetMatchup(DARK, STEEL,
               RULE_IS(TYPE_STEEL_RESISTS_GHOST_DARK_DARK, HALF_DAMAGE_0_5X) ? 5 : RULE_IS(TYPE_STEEL_RESISTS_GHOST_DARK_DARK, NORMAL_DAMAGE_1X) ? 10 : 10);
    SetMatchup(FIGHTING, STEEL,
               RULE_IS(TYPE_FIGHTING_VS_STEEL, DOUBLE_DAMAGE_2X) ? 20 : RULE_IS(TYPE_FIGHTING_VS_STEEL, HALF_DAMAGE_0_5X) ? 5 : 10);
    SetMatchup(POISON, STEEL,
               RULE_IS(TYPE_POISON_VS_STEEL, NO_EFFECT_0X) ? 0 : RULE_IS(TYPE_POISON_VS_STEEL, HALF_DAMAGE_0_5X) ? 5 : 10);
    SetMatchup(FIRE, STEEL,
               RULE_IS(TYPE_FIRE_GROUND_VS_STEEL_FIRE, DOUBLE_DAMAGE_2X) ? 20 : RULE_IS(TYPE_FIRE_GROUND_VS_STEEL_FIRE, NORMAL_DAMAGE_1X) ? 10 : 10);
    SetMatchup(GROUND, STEEL,
               RULE_IS(TYPE_FIRE_GROUND_VS_STEEL_GROUND, DOUBLE_DAMAGE_2X) ? 20 : RULE_IS(TYPE_FIRE_GROUND_VS_STEEL_GROUND, NORMAL_DAMAGE_1X) ? 10 : 10);
    SetMatchup(WATER, STEEL,
               RULE_IS(TYPE_WATER_ELECTRIC_VS_STEEL_WATER, NORMAL_DAMAGE_1X) ? 10 : RULE_IS(TYPE_WATER_ELECTRIC_VS_STEEL_WATER, DOUBLE_DAMAGE_2X) ? 20 : 10);
    SetMatchup(ELECTRIC, STEEL,
               RULE_IS(TYPE_WATER_ELECTRIC_VS_STEEL_ELECTRIC, NORMAL_DAMAGE_1X) ? 10 : RULE_IS(TYPE_WATER_ELECTRIC_VS_STEEL_ELECTRIC, DOUBLE_DAMAGE_2X) ? 20 : 10);
    SetMatchup(DARK, DARK,
               RULE_IS(TYPE_DARK_VS_DARK, HALF_DAMAGE_0_5X) ? 5 : RULE_IS(TYPE_DARK_VS_DARK, DOUBLE_DAMAGE_2X) ? 20 : 10);
    SetMatchup(DARK, FIGHTING,
               RULE_IS(TYPE_DARK_CHART_DARK_TO_FIGHTING, HALF_DAMAGE_0_5X) ? 5 : RULE_IS(TYPE_DARK_CHART_DARK_TO_FIGHTING, NORMAL_DAMAGE_1X) ? 10 : 10);
    SetMatchup(DARK, NORMAL,
               RULE_IS(TYPE_NORMAL_VS_DARK_DARK_TO_NORMAL, NORMAL_DAMAGE_1X) ? 10 : RULE_IS(TYPE_NORMAL_VS_DARK_DARK_TO_NORMAL, HALF_DAMAGE_0_5X) ? 5 : 10);
    SetMatchup(NORMAL, DARK,
               RULE_IS(TYPE_NORMAL_VS_DARK_NORMAL_TO_DARK, NORMAL_DAMAGE_1X) ? 10 : RULE_IS(TYPE_NORMAL_VS_DARK_NORMAL_TO_DARK, DOUBLE_DAMAGE_2X) ? 20 : 10);
    SetMatchup(FIGHTING, DARK,
               RULE_IS(TYPE_FIGHTING_VS_DARK, DOUBLE_DAMAGE_2X) ? 20 : RULE_IS(TYPE_FIGHTING_VS_DARK, NORMAL_DAMAGE_1X) ? 10 : 10);
    SetMatchup(PSYCHIC, DARK,
               RULE_IS(TYPE_PSYCHIC_VS_DARK, NO_EFFECT_0X) ? 0 : RULE_IS(TYPE_PSYCHIC_VS_DARK, HALF_DAMAGE_0_5X) ? 5 : 10);
    SetMatchup(FIRE, FAIRY,
               RULE_IS(TYPE_FAIRY_VS_FIRE_ICE_FIRE_TO_FAIRY, NORMAL_DAMAGE_1X) ? 10 : RULE_IS(TYPE_FAIRY_VS_FIRE_ICE_FIRE_TO_FAIRY, DOUBLE_DAMAGE_2X) ? 20 : 10);
    SetMatchup(ICE, FAIRY,
               RULE_IS(TYPE_FAIRY_VS_FIRE_ICE_ICE_TO_FAIRY, NORMAL_DAMAGE_1X) ? 10 : RULE_IS(TYPE_FAIRY_VS_FIRE_ICE_ICE_TO_FAIRY, DOUBLE_DAMAGE_2X) ? 20 : 10);
    SetMatchup(POISON, FAIRY,
               RULE_IS(TYPE_POISON_VS_FAIRY_POISON_TO_FAIRY, DOUBLE_DAMAGE_2X) ? 20 : RULE_IS(TYPE_POISON_VS_FAIRY_POISON_TO_FAIRY, NORMAL_DAMAGE_1X) ? 10 : 10);
    if (RULE_IS(TYPE_DUAL_TYPE_MULTIPLICATION, ONE_AFTER_THE_OTHER_IN_GEN2)) {
        OrderAsInGen2();
    }
    sChartBuilt = TRUE;
}

u8* PortRule_TypeChart(void) {
    return sChartBuilt ? sChart : sTypeEffects;
}

void Rules_ApplyTypeData(void) {
    RetypeMoves();
    BuildChart();
}

void Rules_UndoTypeData(void) {
    RestoreMoveTypes();
    sChartBuilt = FALSE;
}

// the attack that is being calculated
s32 PortRule_AttackIsSpecial(void) {
    // a confused Pokémon's hit on itself has no move; the one that is loaded doesn't count
    if (sBattleScene.scene->moveEffectKind == MOVE_PRESENTATION_CONFUSION_SELF_HIT) {
        return FALSE;
    }
    return PortRule_MoveIsSpecial(sBattleUser->moveCache.moveId, sBattleUser->moveCache.type);
}

// The order of the steps on the damage, and what becomes of the matchups

static s32 sImmune;   // the target of this attack is immune to it
static s32 sResisted; // a resistance was applied
static s32 sScratch;  // the miss is told as "no scratch"
static s32 sNet;      // weaknesses minus resistances
static s32 sBeforeChart;
static s32 sRows;

static s32 NetEffect(void) {
    return RULE_IS(TYPE_DUAL_TYPE_MULTIPLICATION, NET_EFFECT_FIRST_THEN_DOUBLED);
}

// a row of the chart matched; what the damage is now
s32 PortRule_MatchupStep(s32 damage, s32 tenths) {
    s32 i;

    sImmune |= tenths == 0;
    sResisted |= tenths < 10;
    if (!NetEffect()) {
        return (damage * tenths) / 10;
    }
    if (sRows++ == 0) {
        sBeforeChart = damage;
    }
    sNet += tenths > 10 ? 1 : tenths < 10 ? -1 : 0;
    if (sImmune) {
        return 0;
    }
    damage = sBeforeChart;
    for (i = 0; i < sNet; i++) {
        damage *= 2;
    }
    for (i = 0; i > sNet; i--) {
        damage /= 2;
    }
    return damage;
}

// whether a row that leaves no damage makes the move fail, there and then
s32 PortRule_ZeroFails(s32 tenths) {
    return tenths == 0 || (!NetEffect() && (RULE_IS(TYPE_ZERO_DAMAGE_AFTER_RESIST, THE_MOVE_COUNTS_AS_A_MISS) ||
                                            RULE_IS(TYPE_ZERO_DAMAGE_AFTER_RESIST, COUNTS_AS_A_MISS_BUT_SAYS)));
}

// One game marks a hit on an immune target too, and says so at a later miss.
static void ForgetScratch(void) {
    if (!RULE_IS(MSG_ZERO_DAMAGE_STALE_FLAG, YES_AFTER_AN_ATTACK)) {
        sScratch = FALSE;
    }
}

// Same-type bonus, type chart and random factor, in the order of the rules
void PortRule_ApplyTypeAndRandom(void) {
    sImmune = sResisted = sNet = sRows = 0;
    ForgetScratch();
    Battle_ApplyTypeEffectAndSTAB();
    sBattleDamage = Rules_RageDamage(sBattleUser, sBattleDamage);
    if (!PortRule_RandomBeforeBonus()) {
        Battle_ApplyDamageRandomFactor();
    }

    if (sImmune && RULE_IS(MSG_ZERO_DAMAGE_STALE_FLAG, YES_AFTER_AN_ATTACK)) {
        sScratch = TRUE;
    }
    if (sImmune || !sResisted || sBattleDamage != 0) {
        return;
    }
    if (RULE_IS(TYPE_ZERO_DAMAGE_AFTER_RESIST, DEALS_AT_LEAST_1_DAMAGE)) {
        sBattleDamage = 1;
    } else if (!RULE_IS(TYPE_ZERO_DAMAGE_AFTER_RESIST, HITS_FOR_0_DAMAGE)) {
        sBattleMoveFailed = 1;
        sScratch = RULE_IS(TYPE_ZERO_DAMAGE_AFTER_RESIST, COUNTS_AS_A_MISS_BUT_SAYS);
    }
}

// The text of a miss: whether it says instead that there was no scratch. A hit on an immune target never does itself.
s32 Rules_SaysNoScratch(void) {
    s32 says = sScratch && !sImmune;

    if (says) {
        sScratch = FALSE;
    }
    return says;
}

// An immune target ends the move before the accuracy roll
s32 PortRule_ImmunityEndsMove(void) {
    return sImmune && sBattleMoveFailed && RULE_IS(TYPE_ZERO_DAMAGE_STILL_ROLLS_ACCURACY, NO);
}

// Moves of fixed damage skip the type step: whether the target's immunity stops them all the same
void PortRule_FixedDamageImmunity(u8* effectiveness) {
    s32 effect = sBattleUser->moveCache.effect;
    s32 stops;
    u8* row;

    if (effect != EFFECT_SUPER_FANG && effect != EFFECT_SPECIAL_DAMAGE) {
        return;
    }
    sImmune = sResisted = FALSE;
    ForgetScratch();
    switch (sBattleUser->moveCache.moveId) {
        case NIGHT_SHADE:
            stops = RULE_IS(TYPE_IMMUNITY_APPLIES_TO_FIXED_DAMAGE_NIGHT_SHADE, NO_EFFECT_ON_NORMAL_TYPES);
            break;
        case SEISMIC_TOSS:
            stops = RULE_IS(TYPE_IMMUNITY_APPLIES_TO_FIXED_DAMAGE_SEISMIC_TOSS, NO_EFFECT_ON_GHOST_TYPES);
            break;
        case SONICBOOM:
            stops = RULE_IS(TYPE_IMMUNITY_APPLIES_TO_FIXED_DAMAGE_SONIC_BOOM, NO_EFFECT_ON_GHOST_TYPES);
            break;
        case SUPER_FANG:
            stops = RULE_IS(TYPE_IMMUNITY_APPLIES_TO_FIXED_DAMAGE_SUPER_FANG, NO_EFFECT_ON_GHOST_TYPES);
            break;
        case DRAGON_RAGE:
            stops = !RULE_IS(TYPE_IMMUNITY_APPLIES_TO_FIXED_DAMAGE_DRAGON_RAGE, HITS_FAIRY_TYPES) &&
                    RULE_IS(TYPE_IMMUNITY_APPLIES_TO_FIXED_DAMAGE_DRAGON_RAGE, NO_EFFECT_ON_FAIRY_TYPES);
            break;
        case PSYWAVE:
            stops = !RULE_IS(TYPE_IMMUNITY_APPLIES_TO_FIXED_DAMAGE_PSYWAVE, HITS_DARK_TYPES) &&
                    RULE_IS(TYPE_IMMUNITY_APPLIES_TO_FIXED_DAMAGE_PSYWAVE, NO_EFFECT_ON_DARK_TYPES);
            break;
        default:
            return;
    }
    for (row = PortRule_TypeChart(); stops && row[0] != 0xFF; row += 3) {
        if (row[0] == sBattleUser->moveCache.type && row[2] == 0 && HasType(sBattleTarget, row[1])) {
            sImmune = TRUE;
            sBattleDamage = 0;
            sBattleMoveFailed = 1;
            *effectiveness &= 0x80; // "it doesn't affect"
            return;
        }
    }
}

// What a type protects from

// whether the target's type stops a damaging move's side effect from burning, freezing or paralyzing it
s32 PortRule_TypeStopsSideStatus(s32 effect, s32 move_type, BattleMonRuntime* target) {
    if (!HasType(target, move_type)) {
        return FALSE;
    }
    if (effect != EFFECT_PARALYZE_10_PERCENT && effect != EFFECT_PARALYZE_30_PERCENT) {
        return TRUE;
    }
    switch (move_type) {
        case NORMAL:
            return !RULE_IS(TYPE_NO_SECONDARY_STATUS_SAME_TYPE_BODY_SLAM_NORMAL, YES);
        case ELECTRIC:
            return !RULE_IS(TYPE_NO_SECONDARY_STATUS_SAME_TYPE_ELECTRIC_MOVES_ELECTRIC, YES);
        case GHOST:
            return !RULE_IS(TYPE_NO_SECONDARY_STATUS_SAME_TYPE_LICK_GHOST, YES);
        default:
            return TRUE;
    }
}

s32 PortRule_SteelStopsPoison(s32 move, BattleMonRuntime* target) {
    if (!HasType(target, STEEL)) {
        return FALSE;
    }
    if (RULE_IS(TYPE_STATUS_TYPE_IMMUNITY_STEEL_POISON, YES)) {
        return FALSE;
    }
    if (RULE_IS(TYPE_STATUS_TYPE_IMMUNITY_STEEL_POISON, ONLY_BY_THE_SIDE_EFFECT)) {
        return move != TWINEEDLE;
    }
    return RULE_IS(TYPE_STATUS_TYPE_IMMUNITY_STEEL_POISON, NEVER);
}

s32 PortRule_GlareStopped(s32 move, BattleMonRuntime* target) {
    return move == GLARE && HasType(target, GHOST) &&
           RULE_IS(TYPE_IMMUNITY_APPLIES_TO_STATUS_MOVES_GLARE_GHOST, NO_EFFECT_ON_GHOST_TYPES);
}

// A powder or spore on a Grass type: the move fails here, before anything of it happens
s32 PortRule_PowderStopped(void) {
    s32 move = sBattleUser->moveCache.moveId;

    if (!RULE_IS(TYPE_POWDER_FLAG_IMMUNITY, YES_GRASS_TYPES_ARE_IMMUNE) || !HasType(sBattleTarget, GRASS) ||
        (move != POISONPOWDER && move != STUN_SPORE && move != SLEEP_POWDER && move != SPORE)) {
        return FALSE;
    }
    sBattleMoveFailed = 1;
    sBattleDamage = 0;
    sConfused = 0;
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_FAILED;
    BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x42);
    return TRUE;
}
