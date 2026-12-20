// Sleep Clause ignores Rest (hippodrome-utils docs/specs/SLEEP_CLAUSE_IGNORES_REST.md). Compiled with the game code.
// Each hook gives the game's own answer while the option (gEnhancements.SleepClauseIgnoresRest) is off.
//
// The game's Sleep Clause (Battle_SleepClauseInEffect, asked by BattleEffect_Sleep) fails a sleep move while another
// Pokémon of the target's team with HP left is asleep. The game already keeps a Rest marker for each team slot:
// BattleMonRuntime.roster[slot + team member * 3] of the side's ActivePokemon, which Rest sets to 2 (its two turns of
// sleep, BattleEffect_Heal) and Battle_CheckMonCanAct counts down with the sleep, so it is non-zero exactly while
// the Pokémon sleeps from its own Rest. The clause means to skip those Pokémon, but it reads the marker of the
// Pokémon being targeted (rosterIndex) instead of the one that is asleep, so a Pokémon resting on the bench counts.
// With the option on:
// - the clause reads each sleeping Pokémon's own marker (PortEnh_SleepClauseNotResting);
// - a sleep move that lands clears the target's marker (PortEnh_SleepClauseSleepLanded): Haze can wake a resting
//   Pokémon early and leave its marker behind, and that Pokémon's next sleep is not from Rest;
// - the COM's move scoring (case 0x20 of the move scorer), which leaves sleep moves out while any Pokémon of the
//   player's team is asleep, leaves out those asleep from Rest too (PortEnh_SleepClauseFoeAsleep).
#include <stdio.h>

#include "global.h"
#include "fragments/battle_engine/battle_engine.h"
#include "StadionPort.h"
#include "enhancements.h"

extern unk_D_843C5568 gBattleAI_ActivePokemon[2]; // battle_engine_com_decision_logic.c
s32 BattleAI_HasCandidateStatusMask(BattleAiTeamState* arg0, u8 arg1);

int PortEnh_SleepClauseNotResting(ActivePokemon* active_pokemon, int slot, int game_slot) {
    BattleMonRuntime* runtime = &active_pokemon->state.runtime;

    const int on = Port_Enh_SleepClauseIgnoresRestEnabled() && slot >= 0 && slot < 6;
    const int counts = runtime->roster[on ? slot : game_slot] == 0;

    if (Port_Enh_Log()) {
        fprintf(stderr, "[enh] sleep clause: slot %d asleep, Rest marker %d (game reads slot %d: %d): %s\n", slot,
               slot >= 0 && slot < 6 ? runtime->roster[slot] : -1, game_slot, runtime->roster[game_slot],
               counts ? "counts" : "resting, not counted");
    }
    return counts;
}

void PortEnh_SleepClauseSleepLanded(ActivePokemon* target) {
    ActivePokemonState* state = &target->state;
    s32 slot = state->rosterIndex + state->teamMemberIndex * 3;

    if (Port_Enh_SleepClauseIgnoresRestEnabled() && slot >= 0 && slot < 6) {
        state->runtime.roster[slot] = 0;
    }
}

int PortEnh_SleepClauseFoeAsleep(BattleAiTeamState* team) {
    s32 side;
    s32 i;
    s32 j;
    s32 first;

    if (!Port_Enh_SleepClauseIgnoresRestEnabled()) {
        return BattleAI_HasCandidateStatusMask(team, 7);
    }
    for (side = 0; side < 2; side++) {
        if ((u8*)team == &gBattleAI_ActivePokemon[side].unk_002) {
            break;
        }
    }
    if (side == 2 || sActivePokemon[side] == NULL) {
        return BattleAI_HasCandidateStatusMask(team, 7);
    }

    // the COM's copy of each team member's Pokémon, as BattleAI_HasCandidateStatusMask walks it: team member i's
    // Pokémon follow the first member's unk_01[0]
    for (i = 0; i < team->unk_00 && i < 2; i++) {
        first = i ? team->unk_01[0] : 0;
        for (j = 0; j < team->unk_04[i]; j++) {
            BattleMonRuntime* mon = &team->unk_14[first + j].unk_12;
            if ((mon->pendingStatusCondition & 7) && mon->displayHp > 0 && j + i * 3 < 6 &&
                sActivePokemon[side]->state.runtime.roster[j + i * 3] == 0) {
                if (Port_Enh_Log()) {
                    fprintf(stderr, "[enh] sleep clause: COM sees foe slot %d asleep: no sleep move\n", j + i * 3);
                }
                return 1;
            }
        }
    }
    return 0;
}
