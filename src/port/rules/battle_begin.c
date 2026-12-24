// A battle starts: its rules are fixed from here on.
#include "rule_answers.h"
#include "StadionPort.h"

void PortRule_BattleBegin(void) {
    Port_FreezeRules(PortReplay_Active());
}
