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

// The same for what the menus between battles show (menu != 0): the answer chosen in the settings.
#define RULE_IS_FOR(rule, option, menu) \
    (((menu) ? Port_RuleChosen(RULE_##rule) : Port_RuleAnswer(RULE_##rule)) == RULE_##rule##__##option)
// the same for a rule and an option taken from a table
static inline s32 RuleIs(s32 rule, s32 option) {
    return Port_RuleAnswer(rule) == option;
}

// Some games treat the player and the computer differently. Between two players nobody is the computer.
static inline s32 IsCom(const BattleMonRuntime* mon) {
    s32 side = mon == &sActivePokemon[1]->state.runtime;

    return (sActivePokemon[side]->teamRoster->isHuman & 2) != 0;
}

// Shared between the files of this directory, not called by the game
s32 Rules_MinimizeDamage(BattleMonRuntime* user, BattleMonRuntime* target, s32 damage);
s32 Rules_BadgesBoost(struct ActivePokemon* pokemon);
s32 Rules_BaseOf(s32 species, s32 special, s32 defending);
s32 Rules_BurnCounts(struct BattleMonRuntime* user, struct BattleMonRuntime* target, s32 crit);
void Rules_DamageReset(void);
u8 Rules_DefendingStage(const struct BattleMonRuntime* mon, s32 special);
u16 Rules_PartyStat(const struct BattleMon* mon, s32 special, s32 defending);
s32 Rules_ScreenCounts(struct BattleMonRuntime* user, struct BattleMonRuntime* target, s32 special,
                              s32 crit);
s32 Rules_ScreensDouble(void);
void Rules_ScreensReset(void);
s32 Rules_SpecialIsSplit(void);
struct StatStageMultiplier* Rules_StatStages(void);
void Rules_Frozen(struct BattleMonRuntime* mon);
s32 Rules_ConfusionChanceComesUp(s32 roll);         // the same for Confusion's and Psybeam's 10%
void Rules_StatusBattleBegin(void);

#endif
