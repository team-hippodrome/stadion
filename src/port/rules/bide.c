// Bide: how long, what it stores and whether the release hits (BattleEffect_Bide, Battle_CheckMonCanAct,
// Battle_HandleFaint, and the menus).
#include "rule_answers.h"

static struct {
    u16 sum;      // damage received since the last storing turn
    u16 last;     // the last hit of it
    u16 previous; // what the last storing turn added
    s32 seen;     // Rules_DamageSerial then
} sBide[2];

void Rules_BideReset(s32 side) {
    bzero(&sBide[side], sizeof(sBide[side]));
}

void Rules_BideReceived(BattleMonRuntime* target, s32 damage) {
    s32 side = SideOf(target);

    if (!(target->immobilizedReason & IMMOBILIZED_BIDING) || Rules_BideStoresNothing(target)) {
        return;
    }
    sBide[side].sum = sBide[side].sum + damage > 0xFFFF ? 0xFFFF : sBide[side].sum + damage;
    sBide[side].last = damage;
}

// a drain move: of the hit just received, this much does not count
void Rules_BideDrained(BattleMonRuntime* target, s32 not_counted) {
    s32 side = SideOf(target);

    sBide[side].sum -= not_counted < sBide[side].sum ? not_counted : sBide[side].sum;
    sBide[side].last -= not_counted < sBide[side].last ? not_counted : sBide[side].last;
}

s32 PortRule_BideTurns(s32 games_own) {
    return RULE_IS(BIDE_DURATION, ALWAYS_RELEASED_ON_THE_3RD_TURN) ? 2 : games_own;
}

void PortRule_BideStarts(BattleMonRuntime* user) {
    s32 side = SideOf(user);

    Rules_BideReset(side);
    sBide[side].seen = Rules_DamageSerial();
}

// What a storing turn adds. damage: the last damage
s32 PortRule_BideStores(BattleMonRuntime* user, s32 damage, BattleMonRuntime* foe) {
    s32 side = SideOf(user);
    s32 new_damage = sBide[side].seen != Rules_DamageSerial();
    s32 again = !RULE_IS(BIDE_DAMAGE_ACCOUNTING_NO_NEW_DAMAGE, NOTHING);
    s32 adds;

    sBide[side].seen = Rules_DamageSerial();
    if (!RULE_IS(BIDE_DAMAGE_ACCOUNTING_SOURCE, ONLY_DAMAGE_FROM_ATTACKS_IT_RECEIVED)) {
        return ((new_damage || again) && !Rules_BideStoresNothing(user)) ? Rules_DamageForBide(damage, foe) : 0;
    }
    adds = RULE_IS(BIDE_DAMAGE_ACCOUNTING_MULTI_HIT, ONLY_THE_LAST_STRIKE) ? sBide[side].last : sBide[side].sum;
    if (adds == 0 && again) {
        adds = sBide[side].previous;
    }
    sBide[side].previous = adds;
    sBide[side].sum = sBide[side].last = 0;
    return user->effectCounter + adds > 0xFFFF ? 0xFFFF - user->effectCounter : adds;
}

// The release is about to hit, or has failed already. effectiveness: the game's, for the text
void PortRule_BideReleaseHitTest(u8* effectiveness) {
    s32 roll;

    if (sBattleMoveFailed != 0) {
        return;
    }
    if (RULE_IS(BIDE_ACCURACY_TYPE_GHOST, NO_GHOSTS_ARE_IMMUNE) &&
        (sBattleTarget->types[0] == GHOST || sBattleTarget->types[1] == GHOST)) {
        *effectiveness &= 0x80;
        MarkAttackFailed();
        return;
    }
    if (RULE_IS(BIDE_ACCURACY_TYPE_ACCURACY, IT_ROLLS_FOR_ACCURACY_LIKE)) {
        sBattleUser->moveCache.accuracy = gMoveData[BIDE - 1].accuracy;
        ApplyAccuracyStageMultipliers();
        roll = Battle_RandomAccuracy();
        if (roll == 0xFF && PortRule_AccuracyRollsAgain(sBattleUser->moveCache.accuracy)) {
            roll = Battle_RandomAccuracy();
        }
        if (PortRule_AccuracyMisses(roll, sBattleUser->moveCache.accuracy)) {
            MarkAttackFailed();
        }
    }
}

// The foe of a Pokémon fainted: what is left of the total that one has stored
s32 PortRule_BideTotalAfterFaint(BattleMonRuntime* survivor, s32 total) {
    if (!(survivor->immobilizedReason & IMMOBILIZED_BIDING)) {
        return 0;
    }
    if (RULE_IS(BIDE_FAINT_CLEARS_HIGH_BYTE, KEPT_IN_FULL)) {
        return total;
    }
    Rules_BideReset(SideOf(survivor));
    sBide[SideOf(survivor)].seen = Rules_DamageSerial();
    if (RULE_IS(BIDE_FAINT_CLEARS_HIGH_BYTE, RESET_BUT_THE_PLAYER_KEEPS) && !IsCom(survivor)) {
        return total & 0xFF;
    }
    return 0;
}

// The player's Pokémon fainted with its HP in the red, where the alarm sounds: a sound value lands in the computer's
// Bide total and in the fainted Pokémon's status
void PortRule_LowHpAlarmSpills(BattleMonRuntime* fainted, BattleMonRuntime* survivor, s32 hp_before) {
    s32 value;

    if (!(RULE_IS(BIDE_GARBAGE_REGISTER_BUG, YES_BIDE_TOTAL_32896_STATUS_BYTE) ||
          RULE_IS(BIDE_GARBAGE_REGISTER_BUG, YES_BIDE_TOTAL_65535_STATUS_BYTE)) ||
        IsCom(fainted) || !IsCom(survivor) ||
        hp_before * 48 / fainted->maxHp >= 10) {
        return;
    }
    value = RULE_IS(BIDE_GARBAGE_REGISTER_BUG, YES_BIDE_TOTAL_65535_STATUS_BYTE) ? 0xFF : 0x80;
    survivor->effectCounter = value << 8 | value;
    fainted->pendingStatusCondition = value;
}

// the states in which a Pokémon's next action is settled: it gets no menu
s32 PortRule_LockedReasons(void) {
    return IMMOBILIZED_ACTION_LOCKED |
           (RULE_IS(BIDE_SWITCH_OR_STATUS_INTERRUPT, NO_IT_IS_LOCKED_IN) ? IMMOBILIZED_BIDING : 0);
}
