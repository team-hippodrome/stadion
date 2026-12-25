// Rage: the lock, what it gains and from which events (Battle_ApplyRageContinuation, Battle_CheckMonCanAct, the menus).
#include "rule_answers.h"

static u8 sHits[2]; // the hits a raging Pokémon has taken, where they multiply its damage

void Rules_RageReset(s32 side) {
    sHits[side] = 0;
}

// The moves of a turn are chosen, or the switches. Another move than Rage ends the count, and the state itself where Rage
// is a move like any other, whether or not that move is ever used. (0xFF: no move)
void Rules_RageTurn(void) {
    s32 side;

    for (side = 0; side < 2; side++) {
        BattleMonRuntime* mon = &sActivePokemon[side]->state.runtime;

        if (mon->usedMove == RAGE || mon->usedMove == 0xFF) {
            continue;
        }
        Rules_RageReset(side);
        if (RULE_IS(RAGE_LOCK, FREE) && RULE_IS(RAGE_ENDS, WHEN_ANOTHER_MOVE_IS_CHOSEN)) {
            mon->volatileStatusFlags &= ~VOLATILE_STATUS_RAGE;
        }
    }
}

// the user's action begins, whatever comes of it
void Rules_RageActionBegins(BattleMonRuntime* user) {
    if (RULE_IS(RAGE_LOCK, FREE) && RULE_IS(RAGE_ENDS, AT_ITS_NEXT_TURN)) {
        user->volatileStatusFlags &= ~VOLATILE_STATUS_RAGE;
    }
}

// the volatile states in which a Pokémon gets no menu
s32 PortRule_LockedFlags(void) {
    return VOLATILE_STATUS_RECHARGE | (RULE_IS(RAGE_LOCK, FREE) ? 0 : VOLATILE_STATUS_RAGE);
}

// The attack has reached its target. 0: nothing for Rage, 1: its Attack rises, 2: its hit count rises
s32 PortRule_RageGrows(BattleMonRuntime* target, BattleMonRuntime* user) {
    s32 multiplies = RULE_IS(RAGE_ATTACK_BOOST_CONDITION, RAGES_DAMAGE_IS_MULTIPLIED_BY_1);
    s32 side = SideOf(target);

    if (!(target->volatileStatusFlags & VOLATILE_STATUS_RAGE)) {
        return 0;
    }
    if ((sBattleMoveFailed && RULE_IS(RAGE_BOOST_ON_FAILED_EXPLOSION, NO)) ||
        (user->moveCache.effect == EFFECT_DISABLE && RULE_IS(RAGE_DISABLE_MISS_BUILDS, NO)) ||
        (Rules_SubstituteLost() >= 0 && RULE_IS(RAGE_BOOST_FROM_SUB_OR_STATUS, NO_ONLY_HITS_ON_THE_POKEMON))) {
        return 0;
    }
    if (!multiplies) {
        return target->statChanges[0] != 13;
    }
    if (sHits[side] == 255) {
        return 0;
    }
    sHits[side]++;
    return 2;
}

// after the bonus and the matchup, before the random factor
s32 Rules_RageDamage(BattleMonRuntime* user, s32 damage) {
    if (user->moveCache.moveId != RAGE || !RULE_IS(RAGE_ATTACK_BOOST_CONDITION, RAGES_DAMAGE_IS_MULTIPLIED_BY_1)) {
        return damage;
    }
    damage *= 1 + sHits[SideOf(user)];
    return damage > 0xFFFF ? 0xFFFF : damage;
}

// a locked Rage goes on: the move data stay loaded, a self-hit's power of 40 included
void PortRule_RageContinues(BattleMonRuntime* user) {
    if (RULE_IS(RAGE_POWER_AFTER_CONFUSION, YES_ALWAYS_20_POWER)) {
        user->moveCache.power = gMoveData[RAGE - 1].power;
    }
}
