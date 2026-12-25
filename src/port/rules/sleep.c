// Sleep moves (BattleEffect_Sleep).
#include "rule_answers.h"

s32 PortRule_SleepClause(void) {
    return !RULE_IS(SLP_CLAUSE, OFF);
}

// A sleep move takes away the recharge its target owes; whether it gives it back when Sleep Clause stops it
s32 PortRule_SleepClauseKeepsRecharge(void) {
    return !RULE_IS(SLP_RECHARGE_CLEARED_BY_SLEEP, ALWAYS_CANCELLED);
}

extern int PortEnh_SleepClauseNotResting(ActivePokemon* active, int slot, int game_slot);

// whether the sleeping Pokémon of a team slot stops a sleep move; game_slot: of the one the move is aimed at
s32 PortRule_SleepClauseCounts(ActivePokemon* active, s32 slot, s32 game_slot) {
    if (RULE_IS(RULE_SLEEP_CLAUSE_REST, NO_REST_SLEEPERS_ALWAYS_COUNT)) {
        return TRUE;
    }
    if (RULE_IS(RULE_SLEEP_CLAUSE_REST, YES_ONLY_SLEEP_CAUSED)) {
        return slot < 0 || slot >= 6 || active->state.runtime.roster[slot] == 0;
    }
    return PortEnh_SleepClauseNotResting(active, slot, game_slot);
}

// a sleep move landed: whatever Rest had left behind for this Pokémon no longer stands
void PortRule_SleepClauseSleepLanded(ActivePokemon* target) {
    s32 slot = target->state.rosterIndex + target->state.teamMemberIndex * 3;

    if (RULE_IS(RULE_SLEEP_CLAUSE_REST, YES_ONLY_SLEEP_CAUSED) && slot >= 0 && slot < 6) {
        target->state.runtime.roster[slot] = 0;
    }
}
