// The battle rules' hooks: what the battle engine asks when the games disagree (rules.json lists every such question).
// One function per question, in the file of its chapter beside this one. The engine calls each in one line marked
// "PORT:", and where a rule has a value of the game's own, passes it in and gets it back while the rule is on this
// game's answer.
//
// How to add one: mark the option as working in rules.json (tools/gen_rules.py says how that file works), run that tool, write the function here. A function
// asks for the answer to its question (RULE_IS), never for a game: two games may agree on one question and not on the
// next, and the player may mix them. Everything a function needs comes in as arguments, so that the computer
// opponent's estimates call the same one. tools/check_rules.py holds all of this to it.
#ifndef PORT_RULES_H
#define PORT_RULES_H

#include <stdint.h>

struct BattleMonRuntime;
struct StatStageMultiplier;

#ifdef __cplusplus
extern "C" {
#endif

// rules.cpp: the answers of the battle that is on, taken from the settings once as it starts, so that nothing changes
// under a running battle. replay: a Showdown replay, which has its own (rules.json "replay_viewer").
void Port_FreezeRules(int replay);
int Port_RuleAnswer(int rule);

// BattleScene_Init, before anything of the battle is set up
void PortRule_BattleBegin(void);

// critical_hits.c
int32_t PortRule_CritChance(int32_t chance, int32_t base_speed, int32_t focus_energy, int32_t high_crit); // of 256
int32_t PortRule_FocusEnergyHelps(void);

// accuracy.c
struct StatStageMultiplier* PortRule_AccuracyStages(void* accuracy_table, struct StatStageMultiplier* general_table);
int32_t PortRule_SwiftIgnoresStages(void);
int32_t PortRule_SwiftHitsFlyAndDig(void);
int32_t PortRule_AccuracyStartsFresh(struct BattleMonRuntime* user); // each turn of a move that goes on by itself
int32_t PortRule_BideReleaseCanMiss(void);            // against Fly and Dig

// chances.c. roll: a random byte
int32_t PortRule_ChanceComesUp(int32_t roll, int32_t percent); // a side effect's
int32_t PortRule_ConfusionChanceComesUp(int32_t roll);         // the same for Confusion's and Psybeam's 10%
int32_t PortRule_FullyParalyzed(int32_t roll);
int32_t PortRule_AccuracyRollsAgain(int32_t accuracy); // after a 255
int32_t PortRule_AccuracyMisses(int32_t roll, int32_t accuracy);

// hyper_beam.c
int32_t PortRule_HyperBeamRechargesOnMiss(void);
int32_t PortRule_HyperBeamRechargesOnKnockout(void);
void PortRule_HyperBeamKnockedOut(struct BattleMonRuntime* user);
void PortRule_HyperBeamBrokeSubstitute(struct BattleMonRuntime* user);

// substitute.c
int32_t PortRule_BrokenSubstituteEndsMultiHit(void);
int32_t PortRule_BrokenSubstituteSavesExploder(void);
int32_t PortRule_SubstituteStops(int32_t effect, int32_t games_own);
int32_t PortRule_SubstituteStopsConfusionChance(void);
int32_t PortRule_SubstituteCostsTooMuch(int32_t cost, int32_t hp);

// sleep.c
int32_t PortRule_SleepClause(void);
int32_t PortRule_SleepClauseKeepsRecharge(void);
int32_t PortRule_SleepRollMask(int32_t games_own);

// status_effects.c
int32_t PortRule_RepeatsParalysisCut(int32_t speed_changed, int32_t stat);
int32_t PortRule_RepeatsBurnCut(int32_t attack_changed, int32_t stat);
int32_t PortRule_BlizzardFreezesRarely(void);
int32_t PortRule_FlinchMovesCancelRecharge(void);
int32_t PortRule_HazeCuresUser(void);
int32_t PortRule_HazeStopsCharging(void);
int32_t PortRule_HazeLostTurn(struct BattleMonRuntime* target, int32_t games_own); // the target's usedMove
int32_t PortRule_FaintingEndsFreeze(void);
int32_t PortRule_ThawedUsesStoredMove(struct BattleMonRuntime* thawed);
int32_t PortRule_RestEndsBadPoison(void);
int32_t PortRule_RestUndoesStatCuts(void);

// com_by_priority.c: a second way for the computer to think
struct TeamRoster;
void PortRule_ComPicksTeam(struct TeamRoster* player, struct TeamRoster* partner, struct TeamRoster* com, uint8_t* order,
                           int32_t count);
int32_t PortRule_ComChooses(int32_t games_own);
void PortRule_ComSawMoves(int32_t order);
int32_t PortRule_ComLearnsWhoIsFaster(void);
int32_t PortRule_ComPredictsSwitch(void);
int32_t PortRule_ComSuperFangHp(const struct BattleMonRuntime* user, const struct BattleMonRuntime* target);

// damage.c
int32_t PortRule_StruggleHasNoType(void);
int32_t PortRule_LastDamageResetsOften(void);
int32_t PortRule_DamageOfStrikes(int32_t total, int32_t last); // a multi-hit move ended: what is remembered
int32_t PortRule_DamageToCounter(int32_t damage, struct BattleMonRuntime* foe);
int32_t PortRule_DamageForBide(int32_t damage, struct BattleMonRuntime* foe);
int32_t PortRule_LastSeedDrain(int32_t drain, int32_t hp_left); // what the seeder gets

// moves.c
int32_t PortRule_TrappingNeedsVulnerableTarget(void);
int32_t PortRule_TrappingStartsBeforeHit(struct BattleMonRuntime* user, struct BattleMonRuntime* target);
int32_t PortRule_TrappingHitCancelsRecharge(void);
int32_t PortRule_SubstituteStopsTrapping(struct BattleMonRuntime* target);
int32_t PortRule_SwitchAlwaysEndsHoldersTurn(void);
int32_t PortRule_AfterLostTurn(struct BattleMonRuntime* mon, struct BattleMonRuntime* other); // its next usedMove
int32_t PortRule_TransformBlocksDitto(void);
int32_t PortRule_ChargeTurnIsLastMove(void);
int32_t PortRule_CounterKeepsCritText(void);

// pp.c
int32_t PortRule_PpSlot(struct BattleMonRuntime* user, int32_t selected); // -1: none pays
int32_t PortRule_SlotHasPp(int32_t move);
int32_t PortRule_TransformedRefundsPartyPp(void);

// random.c. stream 1: accuracy
int32_t PortRule_RollsByTimer(int32_t stream, int32_t* roll);
int32_t PortRule_AccuracyRollsApart(void);

// messages.c
int32_t PortRule_EffectivenessShown(int32_t games_own, int32_t last_row, int32_t immune_row);
int32_t PortRule_FailedMirrorMoveIsUnannounced(void);
int32_t PortRule_SelfHitNamesMetronomesMove(void);
int32_t PortRule_PartnerPikachuSpeaks(void);
int32_t PortRule_RampageTellsOfConfusion(void);

#ifdef __cplusplus
}
#endif

#endif
