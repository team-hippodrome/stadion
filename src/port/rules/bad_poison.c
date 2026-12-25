// Bad poison across a switch. The party only holds the status "poisoned", so whoever left badly poisoned is kept here.
#include "rule_answers.h"

static const BattleMon* sInBattle[2]; // the party records
static const BattleMon* sBad[12]; // on the bench

void Rules_BadPoisonReset(void) {
    bzero(sInBattle, sizeof(sInBattle));
    bzero(sBad, sizeof(sBad));
}

// the Pokémon that is in battle makes way for another
void Rules_PoisonedMonLeaves(ActivePokemon* pokemon) {
    const BattleMonRuntime* mon = &pokemon->state.runtime;
    const BattleMon* leaving = sInBattle[SideOf(mon)];
    s32 i;

    if (leaving == NULL || !(mon->uniqueStatusFlags & UNIQUE_STATUS_TOXIC) ||
        !(mon->pendingStatusCondition & STATUS_POISON)) {
        return;
    }
    for (i = 0; i < ARRAY_COUNT(sBad); i++) {
        if (sBad[i] == NULL) {
            sBad[i] = leaving;
            return;
        }
    }
}

void Rules_MonInBattle(s32 side, const BattleMon* mon) {
    sInBattle[side] = mon;
}

// its data are loaded
void Rules_PoisonedMonEnters(ActivePokemon* pokemon) {
    BattleMonRuntime* mon = &pokemon->state.runtime;
    const BattleMon* entering = sInBattle[SideOf(mon)];
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sBad); i++) {
        if (entering == NULL || sBad[i] != entering) {
            continue;
        }
        sBad[i] = NULL;
        if ((mon->pendingStatusCondition & STATUS_POISON) &&
            RULE_IS(PSN_TOXIC_ON_SWITCH, IT_STAYS_BAD_POISON_AND_RESTARTS)) {
            mon->uniqueStatusFlags |= UNIQUE_STATUS_TOXIC;
            mon->toxicCounter = 0;
        }
    }
}
