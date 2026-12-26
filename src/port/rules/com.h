// Shared by the computer opponents of com_by_points.c, com_by_scripts.c and com_by_teams.c (com.c).
#ifndef PORT_RULE_COM_H
#define PORT_RULE_COM_H

#include "rule_answers.h"
#include "moves.h"
#include "status.h"

#define TEAM 6
#define NONE (-1)

enum { US, FOE }; // the computer's side and the player's

s32 Com_Random(s32 below_or_equal);

ActivePokemon* Com_Active(s32 side);
TeamRoster* Com_Trainer(s32 side);
BattleMon* Com_Party(s32 side, s32 slot); // NULL: no such Pokémon
s32 Com_Slot(s32 side);                   // of the one in battle
s32 Com_Living(s32 side);

// a Pokémon of the party as it would come into battle
void Com_Fresh(const BattleMon* mon, BattleMonRuntime* out);
// the one in battle
const BattleMonRuntime* Com_Mon(s32 side);

s32 Com_CanUse(const BattleMonRuntime* mon, s32 slot);
s32 Com_AnyMove(const BattleMonRuntime* mon); // a move slot it can use

// moves the player's Pokémon of a party slot has been seen to use (4, 0: not yet)
const u8* Com_SeenMoves(s32 slot);

// com_by_points.c
s32 ComPoints_Move(void);        // a move slot
s32 ComPoints_Switch(void);      // the party slot to withdraw for, or NONE
void ComPoints_Reset(void);

// com_by_scripts.c
s32 ComScripts_Move(void);
s32 ComScripts_Switch(void);
s32 ComScripts_Replacement(void); // a party slot, or NONE

// com_by_teams.c
s32 ComTeams_Choose(s32 may_switch); // a move slot, or 4 + a party slot
s32 ComTeams_BestMove(void);
s32 ComTeams_Replacement(void); // a party slot
void ComTeams_Pick(TeamRoster* player, TeamRoster* partner, TeamRoster* com, u8* order, s32 count);

// com.c
s32 Com_ChooseByOthers(s32 games_own);
void Com_SawMoves(void);
s32 Com_PicksByOthers(TeamRoster* player, TeamRoster* partner, TeamRoster* com, u8* order, s32 count);

#endif
