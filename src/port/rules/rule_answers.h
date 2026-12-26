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

static inline s32 SideOf(const BattleMonRuntime* mon) {
    return mon == &sActivePokemon[1]->state.runtime;
}

// Shared between the files of this directory, not called by the game
s32 Rules_MinimizeDamage(BattleMonRuntime* user, BattleMonRuntime* target, s32 damage);
s32 Rules_BaseOf(s32 species, s32 special, s32 defending);
s32 Rules_BurnCounts(struct BattleMonRuntime* user, struct BattleMonRuntime* target, s32 crit);
u8 Rules_DefendingStage(const struct BattleMonRuntime* mon, s32 special);
u16 Rules_PartyStat(const struct BattleMon* mon, s32 special, s32 defending);
s32 Rules_ScreenCounts(struct BattleMonRuntime* user, struct BattleMonRuntime* target, s32 special,
                              s32 crit);
s32 Rules_ScreensDouble(void);
void Rules_ScreensReset(void);
void Rules_ScreensTurn(void);
void Rules_DamageTurn(void);
void Rules_SayThawed(void);
void Rules_MoveChosen(BattleMonRuntime* user);
s32 StatusMoves_HitSinceMoved(const ActivePokemon* pokemon); // the foe's move that hit it since its own last action
void StatusMoves_Reset(void);
void StatusMoves_Turn(s32 switched);
void StatusMoves_Action(void);
void Rules_DisableTurnEnds(void);
void Pp_FillParties(void);
void Random_Begin(void);
s32 Rules_SaysNoScratch(void);
s32 Rules_SpecialIsSplit(void);
struct StatStageMultiplier* Rules_StatStages(void);
void Rules_Frozen(struct BattleMonRuntime* mon);
s32 Rules_PlainChanceComesUp(s32 roll, s32 percent);  // PortRule_ChanceComesUp for what is not a side effect
s32 Rules_ConfusionChanceComesUp(s32 roll);         // the same for Confusion's and Psybeam's 10%
void Rules_StatusBattleBegin(void);
s32 Rules_WakerMoves(void);
s32 Rules_CounterFindsNothing(void);
s32 Rules_BideStoresNothing(const struct BattleMonRuntime* bider);
s32 Rules_SpecialByMove(s32 move);
s32 Rules_RampageKeepsConfusion(const BattleMonRuntime* user);
s32 Rules_HitsHiddenTwice(BattleMonRuntime* user, BattleMonRuntime* target);

// memory.c: what has happened in this battle
void Rules_Reset(void);
void Rules_MemoryTurn(void);
void Rules_MemoryAction(void);
s32 Rules_Turn(void);
s32 Rules_HitThisTurn(s32 side);     // whether that side's attack did damage this turn
s32 Rules_LostTurn(s32 side);        // whether something stopped that side this turn
s32 Rules_CalledMove(s32 side);      // its last move came from Metronome or Mirror Move
s32 Rules_DamageSide(void);          // whose attack or self-hit the last damage came from, 2: nobody's yet
s32 Rules_DamageIsSelfHit(void);
s32 Rules_DamageSerial(void);        // one up for each new damage
s32 Rules_FullDamage(s32 damage);
s32 Rules_LastStrike(s32 damage);    // of a drain move, when the last damage is still its halved value
s32 Rules_SubstituteLost(void);      // the HP the last hit took from a Substitute, -1: it hit no Substitute

// bide.c
void Rules_BideReset(s32 side);
void Rules_BideReceived(BattleMonRuntime* target, s32 damage);
void Rules_BideDrained(BattleMonRuntime* target, s32 not_counted);

// rage.c
void Rules_RageReset(s32 side);
void Rules_RageTurn(void);
void Rules_RageActionBegins(BattleMonRuntime* user);
s32 Rules_RageDamage(BattleMonRuntime* user, s32 damage);

// bad_poison.c: bad poison of Pokémon that are not in battle
void Rules_BadPoisonReset(void);
void Rules_MonInBattle(s32 side, const BattleMon* mon);
void Rules_PoisonedMonLeaves(ActivePokemon* pokemon);
void Rules_PoisonedMonEnters(ActivePokemon* pokemon);

// residual.c, recoil.c
void Rules_ResidualShowBegins(void);
s32 Rules_SeedFirst(const BattleMonRuntime* mon);
void Rules_RecoilReset(void);
void Rules_RecoilNewAction(void);
void Rules_TypesChecked(s32 immune);
s32 Rules_TargetIsImmune(void); // to the move in use
s32 Rules_DamageForBide(s32 damage); // damage.c

// Whether a held Pokémon's switch always ends the turn. Otherwise it does so only if the Pokémon had already lost a
// turn to the hold, or the player opened its menu; the trapping move then starts anew on the newcomer.
static inline s32 SwitchAlwaysEndsHoldersTurn(void) {
    return !RULE_IS(TRAP_ON_TARGET_SWITCH, IT_LOSES_ITS_ACTION_REPEATS_IF);
}

// sleep.c: asleep from Rest, and Sleep Clause does not count that
s32 Rules_SleeperIsExempt(const ActivePokemon* active, s32 slot);

#endif
