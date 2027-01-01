// Sleep moves (BattleEffect_Sleep).
#include <string.h>

#include "rule_answers.h"
#include "StadionPort.h"
#include "src/text_system.h"

extern BattleAiSideState gBattleAI_ActivePokemon[2]; // battle_engine_com_decision_logic.c
s32 BattleAI_HasCandidateStatusMask(BattleAiTeamState* arg0, u8 arg1);

s32 PortRule_SleepClause(void) {
    return !RULE_IS(SLP_CLAUSE, OFF);
}

// A sleep move takes away the recharge its target owes; whether it gives it back when Sleep Clause stops it
s32 PortRule_SleepClauseKeepsRecharge(void) {
    return !RULE_IS(SLP_RECHARGE_CLEARED_BY_SLEEP, ALWAYS_CANCELLED);
}

// The game marks a Pokémon that sleeps from its own Rest: BattleMonRuntime.roster[slot of the team] is not 0 until it
// wakes up. Its clause means to skip these, but it reads the marker of the Pokémon the move is aimed at.
static s32 Rests(const ActivePokemon* active, s32 slot) {
    return slot >= 0 && slot < 6 && active->state.runtime.restTurnsLeft[slot] != 0;
}

// whether the sleeping Pokémon of a team slot stops a sleep move; game_slot: of the one the move is aimed at
s32 PortRule_SleepClauseCounts(ActivePokemon* active, s32 slot, s32 game_slot) {
    if (RULE_IS(SLP_CLAUSE, REST_COUNTS)) {
        return TRUE;
    }
    return !Rests(active, RULE_IS(SLP_CLAUSE, REST_DOES_NOT_COUNT) ? slot : game_slot);
}

// for the computer opponents that ask the clause themselves
s32 Rules_SleeperIsExempt(const ActivePokemon* active, s32 slot) {
    return RULE_IS(SLP_CLAUSE, REST_DOES_NOT_COUNT) && Rests(active, slot);
}

// A sleep move landed, so this sleep is not from Rest. Haze can wake a resting Pokémon and leave its marker behind.
void PortRule_SleepClauseSleepLanded(ActivePokemon* target) {
    s32 slot = target->state.rosterIndex + target->state.teamMemberIndex * 3;

    if (RULE_IS(SLP_CLAUSE, REST_DOES_NOT_COUNT) && slot >= 0 && slot < 6) {
        target->state.runtime.restTurnsLeft[slot] = 0;
    }
}

// The engine's own computer opponent leaves sleep moves out while it sees a Pokémon asleep on the other team. team: its
// copy of that team, in which the Pokémon of a second member follow those of the first (BattleAI_HasCandidateStatusMask)
s32 PortRule_ComSeesFoeAsleep(BattleAiTeamState* team) {
    s32 side, member, i;

    for (side = 0; side < 2 && (u8*)team != (u8*)&gBattleAI_ActivePokemon[side].trainerCount; side++) {}
    if (!RULE_IS(SLP_CLAUSE, REST_DOES_NOT_COUNT) || side == 2 || sActivePokemon[side] == NULL) {
        return BattleAI_HasCandidateStatusMask(team, 7);
    }
    for (member = 0; member < team->trainerCount && member < 2; member++) {
        s32 first = member ? team->broughtCounts[0] : 0;

        for (i = 0; i < team->pickedCounts[member]; i++) {
            const BattleMonRuntime* mon = &team->mons[first + i].runtime;

            if ((mon->pendingStatusCondition & 7) && mon->displayHp > 0 && !Rests(sActivePokemon[side], member * 3 + i)) {
                return TRUE;
            }
        }
    }
    return FALSE;
}

// both clauses, in a tag battle
s32 PortRule_ClausesCountPartner(void) {
    return !RULE_IS(SLP_CLAUSE_COVERS_PARTNER, ONLY_THE_OWN_TEAM);
}

// after the text of a sleep move that did nothing is queued. blocked: Sleep Clause was the reason
void PortRule_ClauseText(s32 blocked) {
    if (blocked && RULE_IS(SLP_CLAUSE_BLOCKED_MESSAGE, THE_CLAUSE_IS_NAMED)) {
        sBattleMessageQueues->buffer[1][0] = 0;
        strncpy((char*)&sBattleMessageQueues->buffer[1][1], Port_TextPortString("PORT_RULE_SLEEP_CLAUSE"), 0x3E);
        sBattleMessageQueues->buffer[1][0x3F] = 0;
    }
}
