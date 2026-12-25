// A battle starts: its rules are fixed from here on, and the game's tables hold them until it ends.
#include "rule_answers.h"
#include "StadionPort.h"

void PortRule_BattleBegin(void) {
    Port_FreezeRules(PortReplay_Active());
    Rules_ScreensReset();
    Rules_DamageReset();
    Rules_StatusBattleBegin();
    Rules_ApplyTypeData();
}

void PortRule_BattleEnd(void) {
    Rules_UndoTypeData();
}
