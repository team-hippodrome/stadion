// The battle rules' hooks: what the battle engine asks when the games disagree (rules.json lists every such question).
// One function per question, in the file of its chapter beside this one. The engine calls each in one line marked
// "PORT:", and where a rule has a value of the game's own, passes it in and gets it back while the rule is on this
// game's answer.
//
// How to add one: write the rule or option into rules.json (tools/gen_rules.py says how that file works), run that
// tool, write the function here. A function asks for the answer to its question (RULE_IS), never for a game: two games
// may agree on one question and not on the next, and the player may mix them. Everything a function needs comes in as
// arguments, so that the computer opponent's estimates call the same one. tools/check_rules.py holds all of this to it.
#ifndef PORT_RULES_H
#define PORT_RULES_H

#include <stdint.h>

struct ActivePokemon;
struct BattleAiTeamState;
struct BattleMon;
struct BattleMonRuntime;
struct StatStageMultiplier;

#ifdef __cplusplus
extern "C" {
#endif

// rules.cpp: the answers of the battle that is on, taken from the settings once as it starts, so that nothing changes
// under a running battle. replay: a Showdown replay, which has its own (rules.json "replay_viewer").
void Port_FreezeRules(int replay);
int Port_RuleAnswer(int rule);
int Port_RuleChosen(int rule); // the settings' answer, for the menus between battles

// BattleScene_Init, before anything of the battle is set up
void PortRule_BattleBegin(void);
void PortRule_BattleEnd(void); // Battle_Main, as it leaves
void PortRule_TurnBegins(int32_t switched);
void PortRule_ActionBegins(void);

// types.c
void Rules_ApplyTypeData(void); // the move tables and the type chart of this battle
void Rules_UndoTypeData(void);
uint8_t PortRule_SpeciesType(int32_t species, int32_t slot, uint8_t own);
struct BattleMon* PortRule_ShownMon(struct BattleMon* mon); // for the menus' cards
int32_t PortRule_ShownMoveType(int32_t move, int32_t own);  // the same, a move's type by display index
uint8_t* PortRule_TypeChart(void);
int32_t PortRule_MoveIsSpecial(int32_t move, int32_t type);
int32_t PortRule_AttackIsSpecial(void);
int32_t PortRule_MatchupStep(int32_t damage, int32_t tenths);
int32_t PortRule_ZeroFails(int32_t tenths);
void PortRule_ApplyTypeAndRandom(void);
int32_t PortRule_ImmunityEndsMove(void);
void PortRule_FixedDamageImmunity(uint8_t* effectiveness);
int32_t PortRule_TypeStopsSideStatus(int32_t effect, int32_t move_type, struct BattleMonRuntime* target);
int32_t PortRule_SteelStopsPoison(int32_t move, struct BattleMonRuntime* target);
int32_t PortRule_GlareStopped(int32_t move, struct BattleMonRuntime* target);
int32_t PortRule_PowderStopped(void);

// move_data.c: single moves' numbers, changed only while a battle runs
struct MoveData;
struct BattleMon;
struct BattleSessionTeams;
void PortRule_MovesApply(struct MoveData* table);
void PortRule_MovesRestore(void);
void PortRule_MovesSetTeamPp(struct BattleSessionTeams* sides);
void PortRule_MovesSetPickedPp(struct BattleMon* mon);

// single_moves.c
void PortRule_MonEnters(struct ActivePokemon* pokemon);
void PortRule_UsedMinimize(struct BattleMonRuntime* user, int32_t evasion_can_rise);
void PortRule_TransformCopiesMinimize(struct BattleMonRuntime* user);
int32_t PortRule_NeverMisses(struct BattleMonRuntime* user, struct BattleMonRuntime* target);
void PortRule_CallsMove(struct BattleMonRuntime* user);
int32_t PortRule_LastMoveRecorded(struct BattleMonRuntime* user, int32_t move);
int32_t PortRule_CannotMirror(int32_t move);
int32_t PortRule_CrashLeftForCounter(int32_t damage);
int32_t PortRule_MovePower(int32_t move, int32_t power, const struct BattleMonRuntime* target);


// critical_hits.c
int32_t PortRule_CritChance(const struct BattleMonRuntime* user, int32_t chance, int32_t base_speed, int32_t high_move); // of 256
int32_t PortRule_CritHits(int32_t roll, int32_t chance);
int32_t PortRule_IsHighCrit(int32_t move, int32_t games_own);
int32_t PortRule_FocusEnergyHelps(void);
int32_t PortRule_CritSpecies(struct BattleMonRuntime* user);
void PortRule_CritStats(struct BattleMonRuntime* user, struct BattleMonRuntime* target, int32_t special,
                        uint16_t* attack, uint16_t* defense);

// accuracy.c
struct StatStageMultiplier* PortRule_AccuracyStages(void* accuracy_table, struct StatStageMultiplier* general_table);
int32_t PortRule_SwiftIgnoresStages(void);
int32_t PortRule_SwiftHitsFlyAndDig(void);
int32_t PortRule_AccuracyStartsFresh(struct BattleMonRuntime* user); // each turn of a move that goes on by itself
int32_t PortRule_BideReleaseCanMiss(void);            // against Fly and Dig
int32_t PortRule_SwiftNeverMisses(void);
int32_t PortRule_SwiftMissesInTheAir(const struct BattleMonRuntime* target);
int32_t PortRule_StagedAccuracy(int32_t accuracy, int32_t accuracy_stage, int32_t evasion_stage,
                                const struct StatStageMultiplier* table, int32_t effect); // -1: the game's own

// chances.c. roll: a random byte
int32_t PortRule_ChanceComesUp(int32_t roll, int32_t percent); // a side effect's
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
int32_t PortRule_SubstituteStopsDrain(int32_t effect);
int32_t PortRule_SelfHitLandsElsewhere(struct BattleMonRuntime* hurt, struct BattleMonRuntime* other);
int32_t PortRule_CrashLandsElsewhere(struct BattleMonRuntime* hurt, struct BattleMonRuntime* other);

// sleep.c
int32_t PortRule_SleepClause(void);
int32_t PortRule_SleepClauseKeepsRecharge(void);

// status_effects.c
int32_t PortRule_BlizzardFreezesRarely(void);
int32_t PortRule_FlinchMovesCancelRecharge(void);
int32_t PortRule_HazeCuresUser(void);
int32_t PortRule_HazeStopsCharging(void);
int32_t PortRule_HazeLostTurn(struct BattleMonRuntime* target, int32_t games_own); // the target's usedMove
int32_t PortRule_FaintingEndsFreeze(void);
int32_t PortRule_ThawedUsesStoredMove(struct BattleMonRuntime* thawed);
int32_t PortRule_RestEndsBadPoison(void);
int32_t PortRule_RestUndoesStatCuts(void);
int32_t PortRule_FlinchCancelsRecharge(void);
int32_t PortRule_FreezeClause(void);
int32_t PortRule_FreezingCancelsRecharge(struct BattleMonRuntime* frozen);
int32_t PortRule_ToxicSteps(int32_t counter);

// stat_changes.c. stat: an index of statChanges
int32_t PortRule_DropRepeatsParalysisCut(int32_t speed_changed, int32_t stat);
int32_t PortRule_DropRepeatsBurnCut(int32_t attack_changed, int32_t stat);
int32_t PortRule_RaiseRepeatsParalysisCut(int32_t speed_changed, int32_t stat, int32_t rage);
int32_t PortRule_RaiseRepeatsBurnCut(int32_t attack_changed, int32_t stat, int32_t rage);
void PortRule_StatRaised(struct ActivePokemon* other, int32_t stat, int32_t rage);
int32_t PortRule_StageAtStatLimit(int32_t stage, int32_t stage_before);
int32_t PortRule_ComStatDropFails(struct BattleMonRuntime* user);
int32_t PortRule_EntersUncut(struct ActivePokemon* pokemon);

// com_by_priority.c: a second way for the computer to think
struct TeamRoster;
void PortRule_ComPicksTeam(struct TeamRoster* player, struct TeamRoster* partner, struct TeamRoster* com, uint8_t* order,
                           int32_t count);
int32_t PortRule_ComChooses(int32_t games_own);
void PortRule_ComSawMoves(int32_t order);
int32_t PortRule_ComLearnsWhoIsFaster(void);
int32_t PortRule_ComPredictsSwitch(void);
int32_t PortRule_ComSuperFangHp(const struct BattleMonRuntime* user, const struct BattleMonRuntime* target);

// stats.c. stat: an index of statChanges
struct BattleMon;
int32_t PortRule_BaseSpeed(int32_t species, int32_t games_own);
uint16_t PortRule_PartySpeed(const struct BattleMon* mon);
struct hu_speed_rules;
void PortRule_SpeedRules(struct hu_speed_rules* out);
struct BattleMon* PortRule_EnteringMon(struct ActivePokemon* pokemon, struct BattleMon* mon);
void PortRule_ComStats(struct BattleMonRuntime* copy);
uint16_t PortRule_Staged(uint16_t stat, int32_t stage);
uint16_t PortRule_LoweredStat(uint16_t stat, int32_t stage);
int32_t PortRule_StatLimit(void);
int32_t PortRule_StatStuck(int32_t value, int32_t end);
int32_t PortRule_CutLeavesOne(void);
uint16_t PortRule_SpDefUnstaged(struct BattleMonRuntime* mon, uint16_t games_own);
uint16_t PortRule_SpDef(struct BattleMonRuntime* mon, uint16_t games_own);
void PortRule_SpDefCopied(struct ActivePokemon* user, struct ActivePokemon* target);
int32_t PortRule_ChangedStat(const struct BattleMonRuntime* mon, int32_t stat, int32_t move, int32_t end);
void PortRule_SpDefFollows(struct BattleMonRuntime* mon, int32_t stat, int32_t move, int32_t before);
int32_t PortRule_StatMessage(int32_t stat);

// formula.c. crit: sBattleCritFlag, 1 for a critical hit
int32_t PortRule_CritDoublesLevel(void);
int32_t PortRule_RawDamage(int32_t raw, struct BattleMonRuntime* user, struct BattleMonRuntime* target, int32_t special,
                           int32_t crit);
int32_t PortRule_CritDamage(int32_t damage, int32_t crit);
int32_t PortRule_ExplosionHalvesDefense(void);
int32_t PortRule_BurnCutsTheStat(void);
int32_t PortRule_ScreenDoubles(const struct BattleMonRuntime* user, const struct BattleMonRuntime* target,
                               int32_t special);
int32_t PortRule_FinalDamage(int32_t damage, struct BattleMonRuntime* user, struct BattleMonRuntime* target,
                             int32_t crit);
int32_t PortRule_ComFinalDamage(int32_t damage, struct BattleMonRuntime* user, struct BattleMonRuntime* target,
                                int32_t type, int32_t crit);
int32_t PortRule_RandomBeforeBonus(void);
int32_t PortRule_RandomFactor(uint16_t* damage);

// screens.c
void PortRule_ScreenRaised(const struct BattleMonRuntime* user, int32_t screen);
void PortRule_ScreensLeave(struct ActivePokemon* pokemon, int32_t fainted);
void PortRule_ScreensMeet(struct ActivePokemon* pokemon);

// last_damage.c
int32_t PortRule_DamageAfterSubstitute(int32_t damage, int32_t hp);
uint16_t PortRule_DamageBeforeMove(uint16_t last, int32_t power);
int32_t PortRule_BlockedTurnForgets(void);
int32_t PortRule_MissKeepsDamage(int32_t effect);

// flow of a move (moves.c)
int32_t PortRule_ExplosionUserFaintsFirst(void);
int32_t PortRule_StrikesAnew(void);
int32_t PortRule_GroundBeforeStatus(const struct BattleMonRuntime* user, const struct BattleMonRuntime* target);
int32_t PortRule_SeedShowsImmunity(const struct BattleMonRuntime* target);

// damage.c
int32_t PortRule_StruggleHasNoType(void);
int32_t PortRule_LastDamageResetsOften(void);
int32_t PortRule_DamageOfStrikes(int32_t total, int32_t last); // a multi-hit move ended: what is remembered
int32_t PortRule_DamageToCounter(int32_t damage);
int32_t PortRule_LastSeedDrain(int32_t drain, int32_t hp_left); // what the seeder gets
int32_t PortRule_ScalesStats(uint16_t* attack, uint16_t* defense);
int32_t PortRule_BaseDamage(int32_t games_own, int32_t raw);
int32_t PortRule_RollsPsywave(struct BattleMonRuntime* user, int32_t* damage);

// moves.c
int32_t PortRule_TrappingNeedsVulnerableTarget(void);
int32_t PortRule_TrappingStartsBeforeHit(struct BattleMonRuntime* user, struct BattleMonRuntime* target);
int32_t PortRule_TrappingHitCancelsRecharge(void);
int32_t PortRule_SubstituteStopsTrapping(struct BattleMonRuntime* target);
int32_t PortRule_AfterLostTurn(struct BattleMonRuntime* mon, struct BattleMonRuntime* other); // its next usedMove
int32_t PortRule_TransformBlocksDitto(void);
int32_t PortRule_ChargeTurnIsLastMove(void);
int32_t PortRule_CounterKeepsCritText(void);
int32_t PortRule_BideErasesTargetsEffect(void);
int32_t PortRule_TakesHpForFull(int32_t hp, int32_t max_hp);
int32_t PortRule_TransformCannotCopy(struct BattleMonRuntime* user, struct BattleMonRuntime* target);
void PortRule_Transformed(struct ActivePokemon* user);

// turn_end.c
void PortRule_TurnOrdered(int32_t first);
void PortRule_EntersBattle(struct ActivePokemon* pokemon);
int32_t PortRule_ResidualDeferred(void);
void PortRule_LeechAtZeroHp(void);
int32_t PortRule_SeedStillToShow(struct BattleMonRuntime* mon);
int32_t PortRule_ShowsStatusDamage(struct BattleMonRuntime* mon);
int32_t PortRule_ShowsSeedDamage(struct BattleMonRuntime* mon);
int32_t PortRule_StepHasNoAnimation(void);
int32_t PortRule_EndOfTurnStep(void);
int32_t PortRule_SwitchInDamage(void);
int32_t PortRule_NoMoreDamageFor(struct ActivePokemon* other);
int32_t PortRule_StillItsTurn(struct BattleMonRuntime* acting, struct BattleMonRuntime* other);
int32_t PortRule_AlreadyDown(struct ActivePokemon* pokemon);
int32_t PortRule_SurvivorStillActs(void);
int32_t PortRule_NoTarget(void);
int32_t PortRule_Winner(int32_t winner);

// trapping.c
int32_t PortRule_TrapStarts(struct BattleMonRuntime* user, struct BattleMonRuntime* target);
int32_t PortRule_HeldSkipsMenu(struct BattleMonRuntime* mon);
int32_t PortRule_HeldMove(struct BattleMonRuntime* mon);
int32_t PortRule_CannotMove(struct BattleMonRuntime* mon);
int32_t PortRule_HoldsEndAfterAction(void);
void PortRule_SubstituteMade(struct BattleMonRuntime* user);
void PortRule_HoldAfterLostTurn(struct BattleMonRuntime* user, int32_t reason);
int32_t PortRule_HeldGoesSecond(struct BattleMonRuntime* mon);
int32_t PortRule_MayNotSwitch(struct BattleMonRuntime* mon);
int32_t PortRule_SwitchRefused(struct ActivePokemon* pokemon);
int32_t PortRule_SwitchCancelsAction(struct BattleMonRuntime* mon, struct BattleMonRuntime* holder);

// switching.c
int32_t PortRule_SwitchesGoFirst(int32_t switching);
int32_t PortRule_FirstToAct(int32_t first);
int32_t PortRule_FirstSwitcher(void);
void PortRule_FaintCancelsSwitch(struct ActivePokemon* pokemon);
int32_t PortRule_OrderMove(struct ActivePokemon* pokemon);
int32_t PortRule_MoveOrder(int32_t first_move, int32_t second_move, struct BattleMonRuntime* first,
                           struct BattleMonRuntime* second);
int32_t PortRule_SpeedDecidedOrder(int32_t first_side);
int32_t PortRule_ComMayLeaveLock(struct BattleMonRuntime* mon);
int32_t PortRule_ComAction(int32_t action, struct ActivePokemon* opponent);
int32_t PortRule_UsableMoves(struct ActivePokemon* pokemon, int32_t pp);
int32_t PortRule_StruggleSlot(struct BattleMonRuntime* mon);

// two_turn.c
void PortRule_TwoTurnPower(struct BattleMonRuntime* user);
void PortRule_ChargeTurn(struct BattleMonRuntime* user);
void PortRule_DisabledChargeEnds(struct BattleMonRuntime* user);
void PortRule_TurnLost(struct BattleMonRuntime* user, int32_t reason, int32_t slept);
void PortRule_MoveFailed(struct BattleMonRuntime* user);
int32_t PortRule_RampageTurns(int32_t games_own);
int32_t PortRule_RampageConfusion(const struct BattleMonRuntime* user, int32_t roll);
int32_t PortRule_RampageMove(struct BattleMonRuntime* user);
int32_t PortRule_ReachesHidden(struct BattleMonRuntime* user, struct BattleMonRuntime* target);
int32_t PortRule_AlwaysHits(struct BattleMonRuntime* user);
int32_t PortRule_ChargeWasBroken(struct ActivePokemon* pokemon);
int32_t PortRule_RechargeChecksFirst(void);
int32_t PortRule_RechargeChecksBeforeFlinch(void);
int32_t PortRule_DisableChecksBeforeConfusion(void);

// pp.c
int32_t PortRule_PpSlot(struct BattleMonRuntime* user, int32_t selected); // -1: none pays
int32_t PortRule_SlotHasPp(int32_t move);
int32_t PortRule_TransformedRefundsPartyPp(void);
int32_t PortRule_DisableSkips(struct BattleMonRuntime* target, int32_t slot);
int32_t PortRule_DisableFindsNoPp(struct BattleMonRuntime* target);

// pp.c: paying, running out and PP Ups
void PortRule_PpActionStarts(void);
int32_t PortRule_RagePaysPp(void);
void PortRule_ChargeTurnPp(void);
void PortRule_ChargeReleased(void);
int32_t PortRule_PpNotGivenBack(void);
void PortRule_ReplaceEmptyMove(void);
int32_t PortRule_FailsForLackOfPp(void);
int32_t PortRule_MaxPp(int32_t base, int32_t ups);
int32_t PortRule_PpBitsCounted(void);

// status_moves.c
void PortRule_MonEntered(struct ActivePokemon* pokemon);
int32_t PortRule_TurnEnds(void);
int32_t PortRule_Replacement(struct ActivePokemon* pokemon, int32_t chosen);
int32_t PortRule_SwitchingMove(void);                                   // Roar, Whirlwind, Teleport
void PortRule_MoveRecorded(struct BattleMonRuntime* user);
int32_t PortRule_LastMoveAfterSleep(int32_t last);
int32_t PortRule_LastMoveOfStayer(int32_t last);
void PortRule_MoveTaken(void);
int32_t PortRule_MoveToMirror(const struct BattleMonRuntime* user, const struct BattleMonRuntime* foe);
int32_t PortRule_MirrorFails(struct BattleMonRuntime* user, struct BattleMonRuntime* foe);
int32_t PortRule_MirrorMoveGetsPpBack(int32_t move);
int32_t PortRule_MetronomeRedraws(struct BattleMonRuntime* user, int32_t move);
int32_t PortRule_MimicMove(struct BattleMonRuntime* user, struct BattleMonRuntime* target); // -1 drawn, 0 fails
int32_t PortRule_MimicRefuses(struct BattleMonRuntime* user, int32_t move);
void PortRule_Mimicked(struct BattleMonRuntime* user, int32_t slot, int32_t move);
int32_t PortRule_SlotHasOwnPp(int32_t side, int32_t slot);
int32_t PortRule_MenuShowsBattlePp(struct ActivePokemon* pokemon);
int32_t PortRule_MimicNeverMisses(struct BattleMonRuntime* user);
int32_t PortRule_MimicAsks(struct ActivePokemon* pokemon);
int32_t PortRule_MimicPick(struct ActivePokemon* pokemon, int32_t slot);
int32_t PortRule_MimicMenuInput(struct ActivePokemon* pokemon);
void PortRule_MimicMenuClosed(struct ActivePokemon* pokemon);
struct BattleMonRuntime* PortRule_MoveMenuMoves(struct ActivePokemon* pokemon);
int32_t PortRule_DisabledMoveSlot(struct BattleMonRuntime* target); // -1 drawn, -2 fails
int32_t PortRule_DisableRefusesEmpty(struct BattleMonRuntime* target, int32_t slot);
int32_t PortRule_DisableCount(int32_t roll);
int32_t PortRule_DisableTicksFirst(struct BattleMonRuntime* user);
void PortRule_DisabledMoveRefused(struct BattleMonRuntime* user);
void PortRule_MoveLoaded(struct BattleMonRuntime* user);
int32_t PortRule_OwnStages(int32_t move, int32_t stages);
int32_t PortRule_DropStages(int32_t move, int32_t stages);
int32_t PortRule_Grew(struct BattleMonRuntime* user);
int32_t PortRule_Converted(struct BattleMonRuntime* user);
void PortRule_MistSet(void);
int32_t PortRule_MistStopsSideEffect(struct BattleMonRuntime* target);
int32_t PortRule_HazeCuresTarget(void);
int32_t PortRule_HazeRemovesDisable(void);
int32_t PortRule_HazeConfusionBit(void);
int32_t PortRule_HazeKeepsVolatile(int32_t kept);
int32_t PortRule_HazeKeepsUnique(struct BattleMonRuntime* mon, int32_t kept);
void PortRule_HazeDone(void);
int32_t PortRule_TransformRefusesTransformed(struct BattleMonRuntime* user, struct BattleMonRuntime* target);
int32_t PortRule_TransformCopiesDvs(void);
void PortRule_TransformCopied(struct BattleMonRuntime* user, struct BattleMonRuntime* target);
// sleep.c
struct ActivePokemon;
int32_t PortRule_SleepClauseCounts(struct ActivePokemon* active, int32_t slot, int32_t game_slot);
void PortRule_SleepClauseSleepLanded(struct ActivePokemon* target);
int32_t PortRule_ComSeesFoeAsleep(struct BattleAiTeamState* team);
int32_t PortRule_ClausesCountPartner(void);
void PortRule_ClauseText(int32_t blocked);

// com_by_priority.c, random.c. stream 2: the computer's
uint32_t PortRule_TimerReading(uint32_t count, int32_t stream);
int32_t PortRule_ComSharesRandom(int32_t below_or_equal, int32_t* roll);

// moves.c, com.c
int32_t PortRule_MoveBanned(int32_t move);
int32_t PortRule_ComUnbanned(int32_t choice);

// com.c
int32_t PortRule_ComWaitsForPlayer(struct ActivePokemon* player);
int32_t PortRule_ComChoosesNow(float elapsed);
void PortRule_ComLooksAtSwitch(struct ActivePokemon* player);
void PortRule_ComLooksBack(struct ActivePokemon* player);
int32_t PortRule_ShiftOffersSwitch(struct ActivePokemon* player, struct ActivePokemon* com);

// substitute.c
int32_t PortRule_DollStaysForCharge(int32_t presentation);

// messages.c: what is on the screen
int32_t PortRule_MoveLabelReplaced(const struct BattleMonRuntime* mon, int32_t slot);
void PortRule_TintDisabledMove(const struct BattleMonRuntime* mon, int32_t slot);
int32_t PortRule_DisabledMoveIsGray(void);
void PortRule_DrawDisabledLabel(const struct BattleMonRuntime* mon, int32_t x, int32_t y);
int32_t PortRule_HpNumberHidden(const struct ActivePokemon* pokemon);
void PortRule_DrawHpPercentage(const struct ActivePokemon* pokemon, int32_t hp, int32_t max_hp, int32_t x, int32_t y);
void PortRule_SideEffectStatus(int32_t side);
int32_t PortRule_HudShake(int32_t side);

// random.c. stream 1: accuracy
int32_t PortRule_RollsByTimer(int32_t stream, int32_t* roll);
int32_t PortRule_AccuracyRollsApart(void);

// messages.c
int32_t PortRule_EffectivenessShown(int32_t games_own, int32_t last_row, int32_t immune_row);
int32_t PortRule_FailedMirrorMoveIsUnannounced(void);
int32_t PortRule_SelfHitNamesMetronomesMove(void);
int32_t PortRule_PartnerPikachuSpeaks(void);
int32_t PortRule_RampageTellsOfConfusion(void);
void PortRule_AccuracyCheckBegins(void);
void PortRule_AccuracyRolled(int32_t roll);
void PortRule_FailureText(int32_t missed);
void PortRule_LeechSeedFailureText(void);
void PortRule_SubstituteBrokeAfterHit(int32_t side, int32_t self_hit, int32_t effectiveness);

// status_turns.c: sleep, freeze, paralysis, poison, confusion, flinching
struct ActivePokemonState;
int32_t PortRule_SleepRoll(int32_t roll); // turns lost; 0: again
int32_t PortRule_SleepCounter(struct BattleMonRuntime* target, int32_t lost);
void PortRule_SleepLasts(struct BattleMonRuntime* sleeper);
int32_t PortRule_StatusChoosesMove(struct BattleMonRuntime* mon);
int32_t PortRule_StatusKeepsStoredMove(struct BattleMonRuntime* mon);
int32_t PortRule_FightOffersNoMoves(void);
int32_t PortRule_StatusKeepsSlot(struct BattleMonRuntime* mon);
void PortRule_MoveOnWaking(struct ActivePokemonState* state);
int32_t PortRule_SleepKeepsRecharge(void);
int32_t PortRule_SleepAlwaysHitsRecharging(void);
int32_t PortRule_SleepRollsHitFirst(void);
int32_t PortRule_RechargeComesFirst(struct BattleMonRuntime* mon);
int32_t PortRule_ThawsBeforeMoving(void);
void PortRule_OrdersAreIn(void);
int32_t PortRule_FireSpinThaws(struct BattleMonRuntime* target);
int32_t PortRule_HazeThawedActs(struct BattleMonRuntime* target);
int32_t PortRule_ParalysisImmune(struct BattleMonRuntime* target);
int32_t PortRule_ParalysisSpeedShift(void);
void PortRule_AfterFullParalysis(struct BattleMonRuntime* mon);
int32_t PortRule_StatusDamage(struct BattleMonRuntime* mon);
int32_t PortRule_SelfHitComesUp(int32_t roll);
int32_t PortRule_SelfHitVaries(void);
int32_t PortRule_ConfusedSkipsDisable(struct BattleMonRuntime* mon);
int32_t PortRule_ChoiceClearsFlinch(struct BattleMonRuntime* mon);
int32_t PortRule_CannotBeMadeToFlinch(struct BattleMonRuntime* target);
void PortRule_LostAsleepOrFrozen(struct BattleMonRuntime* mon);

// status_substitute.c
void PortRule_NoteDamage(struct BattleMonRuntime* hurt, int32_t damage);
int32_t PortRule_SubstituteBreaks(int32_t doll_hp, int32_t damage);
int32_t PortRule_DrainedDamage(struct BattleMonRuntime* user, int32_t damage);
int32_t PortRule_BreakCutsStrikes(struct BattleMonRuntime* user);
void PortRule_CutStrikes(struct BattleMonRuntime* user);
int32_t PortRule_EffectSurvivesBreak(struct BattleMonRuntime* user);
int32_t PortRule_SoundPassesSubstitute(struct BattleMonRuntime* user);

// side_effects.c
int32_t PortRule_SideEffectPercent(struct BattleMonRuntime* user, int32_t percent);
void PortRule_AddSideEffect(struct BattleMonRuntime* user);
int32_t PortRule_ConfusionComesUp(struct BattleMonRuntime* user, int32_t roll);
int32_t PortRule_DroppedStat(struct BattleMonRuntime* user, int32_t stat);
int32_t PortRule_IsTriAttack(struct BattleMonRuntime* user);
int32_t PortRule_RollTriAttack(void);
int32_t PortRule_TriAttackThaws(struct BattleMonRuntime* user);
int32_t PortRule_TriAttackFails(struct BattleMonRuntime* target, int32_t effect);
// memory.c
void PortRule_Entered(int32_t side);
void PortRule_MoveBegins(struct BattleMonRuntime* user);
void PortRule_HitBegins(struct BattleMonRuntime* target);
void PortRule_HitDone(struct BattleMonRuntime* user, struct BattleMonRuntime* target, int32_t damage);
void PortRule_SelfHit(struct BattleMonRuntime* hurt);
void PortRule_Drained(struct BattleMonRuntime* target, int32_t full, int32_t left);
void PortRule_ActionChecked(struct BattleMonRuntime* user, int32_t result, int32_t presentation);

// counter.c
int32_t PortRule_CounterAccepts(struct BattleMonRuntime* user, struct BattleMonRuntime* foe);
void PortRule_CounterHitTest(struct BattleMonRuntime* user, struct BattleMonRuntime* foe, uint8_t* effectiveness);

// bide.c
int32_t PortRule_BideTurns(int32_t games_own);
void PortRule_BideStarts(struct BattleMonRuntime* user);
int32_t PortRule_BideStores(struct BattleMonRuntime* user, int32_t damage);
void PortRule_BideReleaseHitTest(uint8_t* effectiveness);
int32_t PortRule_BideTotalAfterFaint(struct BattleMonRuntime* survivor, int32_t total);
void PortRule_LowHpAlarmSpills(struct BattleMonRuntime* fainted, struct BattleMonRuntime* survivor, int32_t hp_before);
int32_t PortRule_LockedReasons(void); // immobilizedReason bits without a menu

// rage.c
int32_t PortRule_LockedFlags(void); // volatileStatusFlags bits without a menu
int32_t PortRule_RageGrows(struct BattleMonRuntime* target, struct BattleMonRuntime* user);
void PortRule_RageContinues(struct BattleMonRuntime* user);

// residual.c. kind: 1 Leech Seed, 2 poison or burn
int32_t PortRule_SeedShare(int32_t max_hp);
int32_t PortRule_SeedUsesToxic(void);
void PortRule_PoisonDamage(void);
void PortRule_SeedDamage(void);
int32_t PortRule_PoisonIsShown(struct BattleMonRuntime* mon);
int32_t PortRule_SeedFollowsPoison(struct BattleMonRuntime* mon);
int32_t PortRule_PoisonFollowsSeed(struct BattleMonRuntime* mon);

// recoil.c
int32_t PortRule_RecoilDamage(struct BattleMonRuntime* user, int32_t damage);
void PortRule_RecoilStaged(struct BattleMonRuntime* target);
int32_t PortRule_RecoilKnocksUserOut(struct BattleMonRuntime* user);
int32_t PortRule_RecoilShownAfterKnockout(int32_t presentation);
void PortRule_AttackFailed(int32_t damage);
int32_t PortRule_CrashHappens(void);
int32_t PortRule_CrashDamage(struct BattleMonRuntime* user, int32_t games_own);
int32_t PortRule_DrainHalf(int32_t damage);
int32_t PortRule_DrainHeal(struct BattleMonRuntime* user, int32_t damage, int32_t half);
int32_t PortRule_RecoverAmount(struct BattleMonRuntime* user, int32_t games_own);
int32_t PortRule_RestTurns(struct BattleMonRuntime* user, int32_t slot);
void PortRule_SleptByMove(struct BattleMonRuntime* target, int32_t slot);
int32_t PortRule_ActsOnWaking(struct BattleMonRuntime* user, int32_t slot);

// multi.c
int32_t PortRule_StrikeCount(void);
int32_t PortRule_PoisonsBetweenStrikes(struct BattleMonRuntime* user);
int32_t PortRule_HitsToAnnounce(struct BattleMonRuntime* user);
int32_t PortRule_OhkoAccuracy(struct BattleMonRuntime* user, struct BattleMonRuntime* target);
int32_t PortRule_OhkoFails(struct BattleMonRuntime* user, struct BattleMonRuntime* target);
void PortRule_OhkoDamage(struct BattleMonRuntime* user, uint16_t* damage, uint8_t* effectiveness);

#ifdef __cplusplus
}
#endif

#endif
