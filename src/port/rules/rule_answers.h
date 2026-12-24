// For the rule functions (this directory's .c files) only: what the answer to a question is in this battle.
#ifndef PORT_RULE_ANSWERS_H
#define PORT_RULE_ANSWERS_H

#include "global.h"
#include "moves.h"
#include "status.h"
#include "types.h"
#include "fragments/battle_engine/battle_engine.h"

#include "port_rules.h"
#include "generated/rule_ids.h"

// RULE_IS(HB_RECHARGE_ON_KO, NO): whether the option "no" of the rule hb.recharge_on_ko is on
#define RULE_IS(rule, option) (Port_RuleAnswer(RULE_##rule) == RULE_##rule##__##option)

#endif
