// What the files about the order of a turn share (turn_end.c, trapping.c, switching.c, two_turn.c).
#ifndef PORT_RULE_FLOW_H
#define PORT_RULE_FLOW_H

#include "rule_answers.h"
#include "src/text_system.h"

static inline BattleMonRuntime* RuntimeOf(s32 side) {
    return &sActivePokemon[side]->state.runtime;
}

static inline s32 IsLeaving(s32 side) {
    return sActivePokemon[side]->state.replacementState == REPLACEMENT_VOLUNTARY_SWITCH;
}

// turn_end.c: a battle begins, one side's action begins
void RuleTurn_Reset(void);
void RuleTurn_ActionBegins(void);
s32 RuleTurn_InStep(void); // a damage step of the turn's end is on screen
void RuleTurn_CannotMove(s32 side);
// trapping.c: whether the end of a turn takes a held Pokémon's HP; the HP, or 0 when the hold just ends or is over
s32 RuleTrap_EndOfTurn(s32 held_side);
s32 RuleTrap_Holds(s32 held_side); // by either kind of hold
s32 RuleTrap_HeldWithoutMark(s32 side);
void RuleTrap_Release(s32 held_side);
void RuleTrap_Reset(void);
void RuleTrap_ActionBegins(void);
void RuleTrap_MoveFailed(void);
// switching.c: whether a switch waits for its turn
s32 RuleSwitch_Delayed(void);

#endif
