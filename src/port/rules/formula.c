// The damage formula (InitBattleParameters, Battle_CalcDamage, Battle_ApplyDamageRandomFactor and what follows them)
// and the computer's estimate of it.
#include "rule_answers.h"

// Critical hits

s32 PortRule_CritDoublesLevel(void) {
    return RULE_IS(CRIT_DAMAGE_MULTIPLIER, LEVEL_DOUBLED);
}

// raw: the damage before the limit and the 2 that are added
s32 PortRule_CritRaw(s32 raw, s32 crit) {
    return (crit == 1 && RULE_IS(CRIT_DAMAGE_MULTIPLIER, DAMAGE_X2)) ? raw * 2 : raw;
}

s32 PortRule_CritDamage(s32 damage, s32 crit) {
    return (crit == 1 && RULE_IS(CRIT_DAMAGE_MULTIPLIER, DAMAGE_X1_5)) ? damage + damage / 2 : damage;
}

s32 PortRule_ExplosionHalvesDefense(void) {
    return !RULE_IS(DMG_EXPLOSION_DEFENSE_HALVED, NO_FULL_DEFENSE);
}

// Burn and screens

s32 PortRule_BurnCutsTheStat(void) {
    return !RULE_IS(DMG_BURN_HALVING_WHERE, HALVES_THE_FINAL_DAMAGE_OF_PHYSICAL);
}

s32 Rules_ScreensDouble(void) {
    return !RULE_IS(DMG_SCREENS_EFFECT, HALVE_DAMAGE);
}

// The screens that stand against a hit: the target's, but a confused Pokémon's self-hit looks elsewhere
static u8 ScreensAgainst(const BattleMonRuntime* user, const BattleMonRuntime* target, s32 self_hit) {
    if (self_hit) {
        if (RULE_IS(DMG_SCREENS_AFFECT_CONFUSION, THE_USERS_OWN_REFLECT)) {
            return user->uniqueStatusFlags;
        }
        if (RULE_IS(DMG_SCREENS_AFFECT_CONFUSION, NEITHER)) {
            return 0;
        }
    }
    return target->uniqueStatusFlags;
}

static s32 IsSelfHit(void) {
    return sBattleScene.scene->moveEffectKind == MOVE_PRESENTATION_CONFUSION_SELF_HIT;
}

// whether the defending stat is doubled, before a critical hit is looked at
s32 PortRule_ScreenDoubles(const BattleMonRuntime* user, const BattleMonRuntime* target, s32 special) {
    // the computer's estimates come in with their own copies, whatever the last action was
    return Rules_ScreensDouble() &&
           (ScreensAgainst(user, target, user == sBattleUser && IsSelfHit()) & (special ? UNIQUE_STATUS_LIGHT_SCREEN : UNIQUE_STATUS_REFLECT));
}

// What comes after the type matchup
static s32 Halved(s32 damage) {
    return damage >= 2 ? damage / 2 : damage;
}

static s32 Finish(s32 damage, BattleMonRuntime* user, BattleMonRuntime* target, s32 special, s32 crit, s32 self_hit,
                  s32 doubled) {
    if (!special && !self_hit && !PortRule_BurnCutsTheStat() && Rules_BurnCounts(user, target, crit == 1)) {
        damage = Halved(damage);
    }
    if (!Rules_ScreensDouble() && Rules_ScreenCounts(user, target, special, crit == 1) &&
        (ScreensAgainst(user, target, self_hit) & (special ? UNIQUE_STATUS_LIGHT_SCREEN : UNIQUE_STATUS_REFLECT))) {
        if (doubled) { // twice and half are one step
            return damage;
        }
        damage = Halved(damage);
    }
    return doubled ? damage * 2 : damage;
}

s32 PortRule_FinalDamage(s32 damage, BattleMonRuntime* user, BattleMonRuntime* target, s32 crit) {
    if (user->moveCache.effect == 0x26) { // a one-hit KO
        return damage;
    }
    damage = Finish(damage, user, target, PortRule_AttackIsSpecial(), crit, IsSelfHit(),
                    !IsSelfHit() && Rules_HitsHiddenTwice(user, target));
    damage = Rules_MinimizeDamage(user, target, damage);
    return damage > 0xFFFF ? 0xFFFF : damage;
}

// the computer's estimate
s32 PortRule_ComFinalDamage(s32 damage, BattleMonRuntime* user, BattleMonRuntime* target, s32 special, s32 crit) {
    return Finish(damage, user, target, special, crit, FALSE, FALSE);
}

// The random factor

s32 PortRule_RandomBeforeBonus(void) {
    return RULE_IS(DMG_RANDOM_POSITION, BEFORE_SAME_TYPE_BONUS_AND_MATCHUP) && !IsSelfHit();
}

// FALSE: the game rolls itself
s32 PortRule_RandomFactor(u16* damage) {
    s32 value;

    if (!RULE_IS(DMG_RANDOM_RANGE, 85_TO_100_16_EQUALLY_LIKELY)) {
        return FALSE;
    }
    if (*damage != 0) {
        value = *damage * (100 - (Battle_Random() & 15)) / 100;
        *damage = value < 1 ? 1 : value;
    }
    return TRUE;
}
