// Sleep moves (BattleEffect_Sleep).
#include "rule_answers.h"

s32 PortRule_SleepClause(void) {
    return !RULE_IS(SLP_CLAUSE, OFF);
}

// A sleep move takes away the recharge its target owes; whether it gives it back when Sleep Clause stops it
s32 PortRule_SleepClauseKeepsRecharge(void) {
    return !RULE_IS(SLP_RECHARGE_CLEARED_BY_SLEEP, ALWAYS_CANCELLED);
}
