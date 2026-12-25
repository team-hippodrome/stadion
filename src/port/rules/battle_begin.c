// A battle starts: its rules are fixed from here on, and the game's tables hold them until it ends.
#include "rule_answers.h"
#include "StadionPort.h"
#include "flow.h"

extern void Random_Begin(void);

void PortRule_BattleBegin(void) {
    Port_FreezeRules(PortReplay_Active());
    Rules_ScreensReset();
    Rules_StatusBattleBegin();
    Rules_Reset();
    Rules_BadPoisonReset();
    StatusMoves_Reset();
    RuleTurn_Reset();
    RuleTrap_Reset();
    Rules_ApplyTypeData();
    Pp_FillParties();
    Random_Begin();
}

// A turn begins, with moves or, if switched, with a switch. Whoever remembers something by turns learns it here.
void PortRule_TurnBegins(s32 switched) {
    Rules_ScreensTurn();
    Rules_DamageTurn();
    Rules_RageTurn();
    Rules_MemoryTurn();
    StatusMoves_Turn(switched);
}

// one side's action begins
void PortRule_ActionBegins(void) {
    Rules_SayThawed();
    Rules_MemoryAction();
    StatusMoves_Action();
    RuleTurn_ActionBegins();
    Rules_RageActionBegins(sBattleUser);
}

void PortRule_BattleEnd(void) {
    Rules_UndoTypeData();
}
