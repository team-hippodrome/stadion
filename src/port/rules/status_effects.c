// Status conditions and stat stages (battle_engine_move_mechanics.c).
#include "rule_answers.h"

#define STAT_ACCURACY 4 // BattleMonRuntime.statChanges: Attack, Defense, Speed, Special, accuracy, evasion

// After a stat stage changed: whether the Speed cut of paralysis is made (again). A Speed that changed was just worked
// out anew, without the cut.
s32 PortRule_RepeatsParalysisCut(s32 speed_changed, s32 stat) {
    if (speed_changed) {
        return TRUE;
    }
    if (stat >= STAT_ACCURACY) {
        return RULE_IS(STAT_ACCURACY_DROP_RECUTS_STATUS, CHANGED_POKEMON);
    }
    return RULE_IS(STAT_STAGE_RECALC_REAPPLIES_STATUS_PARALYSIS, ANY_CHANGE_REPEATS);
}

// the same for the Attack cut of a burn
s32 PortRule_RepeatsBurnCut(s32 attack_changed, s32 stat) {
    if (attack_changed) {
        return TRUE;
    }
    if (stat >= STAT_ACCURACY) {
        return RULE_IS(STAT_ACCURACY_DROP_RECUTS_STATUS, CHANGED_POKEMON);
    }
    return RULE_IS(STAT_STAGE_RECALC_REAPPLIES_STATUS_BURN, ANY_CHANGE_REPEATS);
}

// Blizzard's data say 77 in 256; the code makes it 26
s32 PortRule_BlizzardFreezesRarely(void) {
    return !RULE_IS(SEC_BLIZZARD, CHANCE_30_PERCENT);
}

s32 PortRule_FlinchMovesCancelRecharge(void) {
    return RULE_IS(FLN_CLEARS_RECHARGE, EVERY_HIT);
}

s32 PortRule_HazeCuresUser(void) {
    return !RULE_IS(SM_HAZE_CURES_USER, NO);
}

s32 PortRule_RestEndsBadPoison(void) {
    return !RULE_IS(PSN_TOXIC_REST, COUNTER_SURVIVES);
}

s32 PortRule_RestUndoesStatCuts(void) {
    return !RULE_IS(HEAL_REST_NO_STAT_FIX, CUT_STAYS);
}

// Haze cures a sleeping or frozen target, which then loses its turn: its usedMove says "cannot move" (0xFE).
#define NO_ACTION 0xFF // the same, and nothing puts a move back in its place until the player chooses one

s32 PortRule_HazeStopsCharging(void) {
    return RULE_IS(SM_HAZE_LOST_TURN_CHARGING, YES);
}

// A Pokémon in Rage, Thrash or a two-turn move doesn't choose
static s32 IsLocked(BattleMonRuntime* mon) {
    return (mon->immobilizedReason & IMMOBILIZED_ACTION_LOCKED) || (mon->volatileStatusFlags & VOLATILE_STATUS_RAGE);
}

s32 PortRule_HazeLostTurn(BattleMonRuntime* target, s32 games_own) {
    return (RULE_IS(SM_HAZE_LOCKED_SOFTLOCK, IT_NEVER_ACTS_AGAIN_UNTIL) && IsLocked(target)) ? NO_ACTION : games_own;
}

// A turn is over in which mon could not move. The game puts Struggle in its usedMove, which the next choice replaces.
s32 PortRule_AfterLostTurn(BattleMonRuntime* mon, BattleMonRuntime* other) {
    if (mon->usedMove == NO_ACTION &&
        ((RULE_IS(SM_HAZE_LOCKED_SOFTLOCK, IT_NEVER_ACTS_AGAIN_UNTIL) && IsLocked(mon)) ||
         (!PortRule_SwitchAlwaysEndsHoldersTurn() && (other->immobilizedReason & IMMOBILIZED_TRAPPING)))) {
        return NO_ACTION;
    }
    if ((mon->immobilizedReason & IMMOBILIZED_CHARGING) && mon->moveCache.moveId != 0) {
        return mon->moveCache.moveId; // the charged move still goes off
    }
    return STRUGGLE;
}

s32 PortRule_FaintingEndsFreeze(void) {
    return !RULE_IS(FRZ_CLAUSE_FAINTED_MEMBER, A_FAINTED_FROZEN_POKEMON_STILL_COUNTS);
}

// A Fire move thawed a Pokémon that had not moved yet. The stored move is the last one chosen on its side, maybe by
// another Pokémon; there may be none yet.
s32 PortRule_ThawedUsesStoredMove(BattleMonRuntime* thawed) {
    if (!RULE_IS(FRZ_DEFROST_USES_STALE_MOVE, THE_MOVE_STORED_BEFORE_IT_FROZE)) {
        return FALSE;
    }
    if (thawed->usedMove == 0) {
        thawed->usedMove = NO_ACTION;
    }
    return TRUE;
}
