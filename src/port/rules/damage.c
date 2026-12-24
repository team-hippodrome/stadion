// Damage (Battle_ApplyTypeEffectAndSTAB) and the memory of it that Counter and Bide use (sBattleDamage).
#include "rule_answers.h"

s32 PortRule_StruggleHasNoType(void) {
    return !RULE_IS(TYPE_TYPELESS_DAMAGE_STRUGGLE, NORMAL);
}

// whether status moves, charge turns, full paralysis, recharging and sending out a Pokémon forget the last damage
s32 PortRule_LastDamageResetsOften(void) {
    return !RULE_IS(DMG_LAST_DAMAGE_CLEARED_BY_STATUS_MOVES, FEW_MOVES);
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
    return RULE_IS(MULTI_COUNTER, TWICE_THE_LAST_STRIKE_ONLY) ? LastStrike(damage, foe) : damage;
}

s32 PortRule_DamageForBide(s32 damage, BattleMonRuntime* foe) {
    return RULE_IS(BIDE_DAMAGE_ACCOUNTING_MULTI_HIT, ONLY_THE_LAST_STRIKE) ? LastStrike(damage, foe) : damage;
}

// The seeded Pokémon has fewer HP left than Leech Seed takes: what the seeder gets
s32 PortRule_LastSeedDrain(s32 drain, s32 hp_left) {
    if (RULE_IS(SEED_DRAIN_FROM_LOW_HP, HEALS_THE_FULL_NOMINAL_AMOUNT)) {
        return drain;
    }
    return RULE_IS(SEED_DRAIN_FROM_LOW_HP, HEALS_NOTHING) ? 0 : hp_left;
}
