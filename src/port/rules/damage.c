// Damage (Battle_ApplyTypeEffectAndSTAB) and the memory of it that Counter and Bide use (sBattleDamage).
#include "rule_answers.h"

s32 PortRule_StruggleHasNoType(void) {
    return !RULE_IS(TYPE_TYPELESS_DAMAGE_STRUGGLE, NORMAL);
}

// whether status moves, charge turns, full paralysis, recharging and sending out a Pokémon forget the last damage
s32 PortRule_LastDamageResetsOften(void) {
    return !RULE_IS(DMG_LAST_DAMAGE_CLEARED_BY_STATUS_MOVES, FEW_MOVES) &&
           !RULE_IS(DMG_LAST_DAMAGE_CLEARED_BY_STATUS_MOVES, START_OF_EACH_TURN_AND_EVERY);
}

// After a multi-hit move the game remembers the total. Counter and Bide may see the last strike instead.
static s32 sStrikesTotal;
static s32 sLastStrike;

s32 PortRule_DamageOfStrikes(s32 total, s32 last) {
    sStrikesTotal = total;
    sLastStrike = last;
    return total;
}

static s32 LastStrike(s32 damage, BattleMonRuntime* foe) {
    s32 effect = (foe->usedMove >= POUND && foe->usedMove <= STRUGGLE) ? gMoveData[foe->usedMove - 1].effect : 0;
    s32 multi_hit = effect == EFFECT_TWO_TO_FIVE_ATTACKS || effect == EFFECT_ATTACK_TWICE || effect == EFFECT_TWINEEDLE;

    return (multi_hit && damage == sStrikesTotal) ? sLastStrike : damage;
}

s32 PortRule_DamageToCounter(s32 damage, BattleMonRuntime* foe) {
    if (RULE_IS(COUNTER_RETURNS_DRAIN_HALVED, THE_FULL_HP_LOST_DOUBLED)) {
        damage = Rules_FullDamage(damage);
    }
    return RULE_IS(MULTI_COUNTER, TWICE_THE_LAST_STRIKE_ONLY) ? LastStrike(damage, foe) : damage;
}

s32 Rules_DamageForBide(s32 damage, BattleMonRuntime* foe) {
    if (RULE_IS(BIDE_COUNTS_OPPONENT_DRAIN_HALVED, ALL_OF_IT)) {
        damage = Rules_FullDamage(damage);
    }
    return RULE_IS(BIDE_DAMAGE_ACCOUNTING_MULTI_HIT, ONLY_THE_LAST_STRIKE) ? LastStrike(damage, foe) : damage;
}

// The seeded Pokémon has fewer HP left than Leech Seed takes: what the seeder gets
s32 PortRule_LastSeedDrain(s32 drain, s32 hp_left) {
    if (RULE_IS(SEED_DRAIN_FROM_LOW_HP, HEALS_THE_FULL_NOMINAL_AMOUNT)) {
        return drain;
    }
    return RULE_IS(SEED_DRAIN_FROM_LOW_HP, HEALS_NOTHING) ? 0 : hp_left;
}

// The formula works with stats of one byte: larger ones are divided by 4. FALSE: as the game itself does it
s32 PortRule_ScalesStats(u16* attack, u16* defense) {
    s32 overflow = RULE_IS(DMG_REFLECT_OVERFLOW, IT_WRAPS_AROUND_TO_A_VERY);

    if (RULE_IS(DMG_SCALING_NEEDS_BOTH, NEVER_DIVIDED)) {
        return TRUE;
    }
    if (RULE_IS(DMG_SCALING_NEEDS_BOTH, WHEN_EITHER_STAT_IS_ABOVE_255) ? (*attack > 255 || *defense > 255)
                                                                      : (*attack > 255 && *defense > 255 && overflow)) {
        *attack >>= 2;
        *defense >>= 2;
        if (overflow) {
            *attack &= 0xFF;
            *defense &= 0xFF;
        }
        if (*attack == 0) {
            *attack = 1;
        }
        if (*defense == 0) { // where Red and Blue divide by it, and freeze
            *defense = 1;
        }
        return TRUE;
    }
    return RULE_IS(DMG_SCALING_NEEDS_BOTH, WHEN_EITHER_STAT_IS_ABOVE_255);
}

// raw: the damage before the limit and the 2 that are added
s32 PortRule_BaseDamage(s32 games_own, s32 raw) {
    if (RULE_IS(DMG_CAP_EXACT, NO_CAP)) {
        return raw > 0xFFFD ? 0xFFFF : raw + 2;
    }
    if (!RULE_IS(DMG_U16_WRAP_BEFORE_CAP, NO_THE_FULL_VALUE_IS_TESTED)) {
        raw &= 0xFFFF;
    }
    if (RULE_IS(DMG_CAP_EXACT, CAP_999)) {
        return (raw > 997 ? 997 : raw) + 2;
    }
    if (RULE_IS(DMG_CAP_EXACT, CAP_1000)) {
        return (raw >= 999 ? 996 : raw) + 2;
    }
    return RULE_IS(DMG_U16_WRAP_BEFORE_CAP, NO_THE_FULL_VALUE_IS_TESTED) ? (raw > 996 ? 996 : raw) + 2 : games_own;
}

static s32 RollBelow(s32 limit) {
    s32 roll;

    do {
        roll = Battle_Random();
    } while (roll >= limit);
    return roll;
}

// damage: the user's level comes in. FALSE: the game rolls itself. At level 1 Red and Blue wait forever for a player's
// roll, here it is 1.
s32 PortRule_RollsPsywave(BattleMonRuntime* user, s32* damage) {
    s32 level = *damage;
    s32 most = level + (level >> 1);

    if (RULE_IS(FIXED_NIGHT_SHADE_PSYWAVE_PSYWAVE_RANGE, PLAYER_1_COM_0_UP)) {
        *damage = IsCom(user) ? RollBelow(most) : most > 1 ? RollBelow(most - 1) + 1 : 1;
        return TRUE;
    }
    if (RULE_IS(FIXED_NIGHT_SHADE_PSYWAVE_PSYWAVE_RANGE, 1_UP_TO_1_5_X_LEVEL_FOR_BOTH_SIDES)) {
        *damage = RollBelow(most) + 1;
        return TRUE;
    }
    if (RULE_IS(FIXED_NIGHT_SHADE_PSYWAVE_PSYWAVE_RANGE, 50_TO_150_OF_THE_USERS)) {
        *damage = level * (RollBelow(202) % 101 + 50) / 100;
        if (*damage == 0) {
            *damage = 1;
        }
        return TRUE;
    }
    return FALSE;
}
