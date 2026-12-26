// The end of a turn and what follows a faint (battle_engine_battle_phases.c): residual damage that does not follow its
// Pokémon's action, the other Pokémon's action after a faint, and the winner of a double knockout.
#include <stdio.h>

#include "flow.h"

void Port_XcheckBattleEvent(const char* name); // battle_engine_mechanics.c

enum { STEP_STATUS, STEP_POISON, STEP_BURN, STEP_SEED, STEP_HOLD };

#define POISON_OR_BURN (STATUS_POISON | STATUS_BURN)

static struct {
    u8 running;  // a turn with actions is under way; its end is still to come
    u8 ending;   // the steps of its end are being shown
    u8 in_step;  // a damage step is on screen
    u8 kind;     // which
    u8 shown;    // this end had a step
    u8 first;    // the side that acts first
    u8 both;     // both sides switch
    u8 count, next;
    struct {
        u8 side, kind;
    } steps[16];
    u8 skipped[2]; // its residual damage was not worked out after its action
    u8 spared[2];  // it knocked the foe out
    u8 entered[2]; // it was switched in this turn
    u8 cannot[2];  // held, it could not move
} sTurn;

void RuleTurn_Reset(void) {
    bzero(&sTurn, sizeof(sTurn));
}

static s32 DamageAtTurnEnd(void) {
    return RULE_IS(ORDER_END_OF_TURN_TIMING, AT_THE_END_OF_THE_TURN);
}

static s32 KnockoutSpares(void) {
    return !RULE_IS(ORDER_RESIDUAL_SKIPPED_ON_KO, A_KNOCKOUT_DOES_NOT_SPARE);
}

static void Queue(s32 side, s32 kind) {
    if (sTurn.count < ARRAY_COUNT(sTurn.steps)) {
        sTurn.steps[sTurn.count].side = side;
        sTurn.steps[sTurn.count].kind = kind;
        sTurn.count++;
    }
}

static void QueueResidual(s32 side) {
    Queue(side, STEP_STATUS);
    Queue(side, STEP_SEED);
}

// Battle_StartTurn and BattleScene_InitializeSwitchActions. first: the side that acts first
void PortRule_TurnOrdered(s32 first) {
    s32 replacing = sActivePokemon[0]->state.replacementState == REPLACEMENT_INVOLUNTARY_SWITCH ||
                    sActivePokemon[1]->state.replacementState == REPLACEMENT_INVOLUNTARY_SWITCH;

    sTurn.running = !replacing; // a replacement is a round without moves, so nothing follows it
    sTurn.ending = sTurn.in_step = sTurn.shown = 0;
    sTurn.count = sTurn.next = 0;
    sTurn.first = first;
    sTurn.both = IsLeaving(0) && IsLeaving(1);
    sTurn.skipped[0] = sTurn.skipped[1] = 0;
    sTurn.spared[0] = sTurn.spared[1] = 0;
    sTurn.entered[0] = sTurn.entered[1] = 0;
    sTurn.cannot[0] = sTurn.cannot[1] = 0;
}

void RuleTurn_CannotMove(s32 side) {
    sTurn.cannot[side] = 1;
}

// BeginBattleForEntity: a Pokémon comes in. No damage step is on screen any more, and no hold lasts.
void PortRule_EntersBattle(ActivePokemon* pokemon) {
    sTurn.in_step = 0;
    Rules_PoisonedMonLeaves(pokemon);
    RuleTrap_Release(pokemon == sActivePokemon[1]);
    RuleTrap_Release(pokemon != sActivePokemon[1]);
}

s32 RuleTurn_InStep(void) {
    return sTurn.in_step;
}

void RuleTurn_ActionBegins(void) {
    RuleTrap_ActionBegins();
    sTurn.in_step = 0;
    sTurn.skipped[0] = sTurn.skipped[1] = 0;
}

static void Skip(void) {
    BattleMonRuntime* user = sBattleUser;
    BattleMonRuntime* target = sBattleTarget;

    sTurn.skipped[SideOf(user)] = 1;
    user->statusHp = user->seedHp = user->displayHp; // or the faint check reads old numbers
    target->statusHp = target->seedHp = target->displayHp;
}

// Battle_ApplyResidualEffects: whether the damage is not to be worked out here
s32 PortRule_ResidualDeferred(void) {
    s32 side = SideOf(sBattleUser);

    if (sBattleTarget->displayHp == 0 && KnockoutSpares()) {
        sTurn.spared[side] = 1;
    }
    if (DamageAtTurnEnd()) {
        Skip();
        return TRUE;
    }
    // The held player's "cannot move" turn charges the other side once more.
    if (RULE_IS(ORDER_RESIDUAL_WRONG_SIDE, THE_COM_TAKES_ITS_DAMAGE) && side == 0 && !IsCom(sBattleUser) &&
        IsCom(sBattleTarget) && (sTurn.cannot[0] || (sBattleUser->usedMove == 0xFF && RuleTrap_Holds(0)))) {
        QueueResidual(1);
        Skip();
        return TRUE;
    }
    if (sBattleTarget->displayHp == 0 && !KnockoutSpares()) {
        QueueResidual(side);
        Skip();
        return TRUE;
    }
    return FALSE;
}

// Battle_ApplyResidualEffects, after Leech Seed: a Pokémon that already had no HP left still feeds the seeder
void PortRule_LeechAtZeroHp(void) {
    BattleMonRuntime* user = sBattleUser;
    BattleMonRuntime* target = sBattleTarget;
    s32 hp = (user->pendingStatusCondition & POISON_OR_BURN) ? user->statusHp
             : (user->currentHp != 0xFFFF)                    ? user->currentHp
                                                              : user->displayHp;
    s32 drain = PortRule_SeedShare(user->maxHp);

    if (!RULE_IS(ORDER_ZERO_HP_CONTINUES, THE_REMAINING_RESIDUAL_DAMAGE_STILL_RUNS) || hp != 0 || Rules_SeedFirst(user)) {
        return;
    }
    if ((user->uniqueStatusFlags & UNIQUE_STATUS_TOXIC) && PortRule_SeedUsesToxic()) {
        drain *= PortRule_ToxicSteps(user->toxicCounter);
    }
    target->seedHp = (target->displayHp + drain > target->maxHp) ? target->maxHp : target->displayHp + drain;
}

// The presentation: a Pokémon with 0 HP whose Leech Seed is still to be shown before it faints
s32 PortRule_SeedStillToShow(BattleMonRuntime* mon) {
    s32 side = SideOf(mon);

    return RULE_IS(ORDER_ZERO_HP_CONTINUES, THE_REMAINING_RESIDUAL_DAMAGE_STILL_RUNS) && !sTurn.in_step && !Rules_SeedFirst(mon) &&
           !sTurn.skipped[side] && (mon->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED) && mon->displayHp == 0 &&
           RuntimeOf(!side)->displayHp != 0;
}

// The presentation asks these two instead of the Pokémon's status
s32 PortRule_ShowsStatusDamage(BattleMonRuntime* mon) {
    if (sTurn.in_step) {
        return sTurn.kind != STEP_SEED;
    }
    return !sTurn.skipped[SideOf(mon)] && (mon->pendingStatusCondition & POISON_OR_BURN);
}

s32 PortRule_ShowsSeedDamage(BattleMonRuntime* mon) {
    if (sTurn.in_step) {
        return sTurn.kind == STEP_SEED;
    }
    return !sTurn.skipped[SideOf(mon)] && (mon->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED);
}

// a hold's damage has no animation of poison or burn
s32 PortRule_StepHasNoAnimation(void) {
    return sTurn.in_step && sTurn.kind == STEP_HOLD;
}

// Shows one step on the screen of the residual damage of a Pokémon without a move. FALSE: there is nothing to it
static s32 RunStep(s32 side, s32 kind) {
    ActivePokemon* pokemon = sActivePokemon[side];
    BattleMonRuntime* mon = RuntimeOf(side);
    BattleMonRuntime* other = RuntimeOf(!side);
    s32 damage = 0;

    if (mon->displayHp == 0 || pokemon->state.replacementState == REPLACEMENT_INVOLUNTARY_SWITCH) {
        return FALSE;
    }
    switch (kind) {
        case STEP_STATUS:
            if (!(mon->pendingStatusCondition & POISON_OR_BURN)) {
                return FALSE;
            }
            break;
        case STEP_POISON:
            if (!(mon->pendingStatusCondition & STATUS_POISON)) {
                return FALSE;
            }
            break;
        case STEP_BURN:
            if (!(mon->pendingStatusCondition & STATUS_BURN)) {
                return FALSE;
            }
            break;
        case STEP_SEED:
            if (!(mon->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED) || other->displayHp == 0) {
                return FALSE;
            }
            break;
        case STEP_HOLD:
            damage = RuleTrap_EndOfTurn(side);
            if (damage == 0) {
                return FALSE;
            }
            break;
    }

    sBattleScene.scene->actingSide = side;
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_NORMAL;
    sBattleScene.scene->hitReactionKind = BATTLE_HIT_REACTION_NONE;
    sBattleScene.scene->rageFollowupPhase = 0;
    Battle_ClearAllMessageQueues();
    Battle_StoreMajorStatus(sActivePokemon[0]);
    Battle_StoreMajorStatus(sActivePokemon[1]);
    mon->currentHp = other->currentHp = 0xFFFF;
    mon->statusHp = mon->seedHp = mon->displayHp;
    other->statusHp = other->seedHp = other->displayHp;
    sBattleUser = mon;
    sBattleTarget = other;
    sTurn.in_step = 1;
    sTurn.kind = kind;

    if (kind == STEP_SEED) {
        Battle_ApplyLeechSeedDamage();
        mon->statusHp = mon->seedHp;
        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(pokemon));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[9], 2, Battle_GetActiveMonNickname(pokemon));
    } else if (kind == STEP_HOLD) {
        mon->statusHp = (damage < mon->displayHp) ? mon->displayHp - damage : 0;
        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!side]));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[8], 0x13, Battle_GetActiveMonNickname(sActivePokemon[!side]));
    } else {
        s32 message = (mon->pendingStatusCondition & STATUS_POISON) ? 0 : 1;

        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(pokemon));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[8], message, Battle_GetActiveMonNickname(pokemon));
        Battle_ApplyPoisonOrBurnDamage();
    }
    if (mon->statusHp == 0) {
        Battle_CheckDefeatAtStatusHp(pokemon);
    }

    sBattleScene.scene->phase = BATTLE_PHASE_RESIDUAL_WITHOUT_MOVE;
    sBattleScene.scene->phaseStep = 0;
    sBattleScene.scene->stepFrameTimer = 0;
    fprintf(stderr, "[rules] side %d takes end damage %d\n", side, kind);
    return TRUE;
}

static s32 Spared(s32 side) {
    return sTurn.spared[side] || (sTurn.entered[side] && !RULE_IS(SW_PASSIVE_SWITCH_DAMAGE, YES_AT_THE_END));
}

static void QueueByPokemon(const s32* order) {
    s32 i;

    for (i = 0; i < 2; i++) {
        if (!Spared(order[i])) {
            Queue(order[i], STEP_SEED);
            Queue(order[i], STEP_POISON);
            Queue(order[i], STEP_BURN);
        }
        Queue(order[i], STEP_HOLD);
    }
}

static void QueueTurnEnd(void) {
    s32 order[2] = { 0, 1 };
    s32 i, side;

    if (RULE_IS(ORDER_END_OF_TURN_PHASES, LEECH_SEED_POISON_BURN_TRAPPING_THEN)) {
        s32 speed0 = RuntimeOf(0)->modifiedSpeed;
        s32 speed1 = RuntimeOf(1)->modifiedSpeed;

        order[0] = (speed0 != speed1) ? speed1 > speed0 : Battle_Random() & 1;
        order[1] = !order[0];
    }

    if (DamageAtTurnEnd()) {
        static const u8 sBySide[] = { STEP_STATUS, STEP_SEED };
        static const u8 sByKind[] = { STEP_SEED, STEP_POISON, STEP_BURN };
        s32 by_kind = RULE_IS(ORDER_RESIDUAL_ORDER, LEECH_SEED_FOR_BOTH_POKEMON_FIRST);
        s32 kinds = by_kind ? 3 : 2;

        if (RULE_IS(ORDER_RESIDUAL_ORDER, ONE_POKEMON_AT_A_TIME)) {
            QueueByPokemon(order);
            return;
        }
        for (i = 0; i < 2 * kinds; i++) {
            side = order[by_kind ? i % 2 : i / 2];
            if (Spared(side)) {
                continue;
            }
            Queue(side, by_kind ? sByKind[i / 2] : sBySide[i % 2]);
        }
    } else if (RULE_IS(SW_PASSIVE_SWITCH_DAMAGE, YES_AT_THE_END)) {
        for (i = 0; i < 2; i++) {
            if (sTurn.entered[order[i]]) {
                Queue(order[i], STEP_STATUS);
            }
        }
    }
    Queue(order[0], STEP_HOLD);
    Queue(order[1], STEP_HOLD);
}

// BattleScene_PhaseEndTurn: TRUE while the turn has damage to show before the next one begins
s32 PortRule_EndOfTurnStep(void) {
    if (sBattleScene.scene->winner != 0) {
        return FALSE;
    }
    if (sTurn.running) {
        sTurn.running = 0;
        sTurn.ending = 1;
        Rules_DisableTurnEnds();
        QueueTurnEnd();
    }
    while (sTurn.next < sTurn.count) {
        s32 i = sTurn.next++;

        if (RunStep(sTurn.steps[i].side, sTurn.steps[i].kind)) {
            sTurn.shown = 1;
            sBattleScene.scene->actionPass = BATTLE_ACTION_COMPLETE;
            return TRUE;
        }
    }
    sTurn.ending = sTurn.in_step = 0;
    sTurn.count = sTurn.next = 0;
    if (sTurn.shown) {
        sTurn.shown = 0;
        Port_XcheckBattleEvent("turnend");
    }
    return FALSE;
}

// BattleScene_PhaseVoluntarySwitch, the newcomer is out: TRUE when its damage is shown before the turn goes on
s32 PortRule_SwitchInDamage(void) {
    s32 side = sBattleScene.scene->actingSide;
    s32 both = sTurn.both;

    sTurn.entered[side] = 1;
    if (!RULE_IS(SW_PASSIVE_SWITCH_DAMAGE, YES_RIGHT_AFTER_ITS_SWITCH) ||
        !(RuntimeOf(side)->pendingStatusCondition & POISON_OR_BURN)) {
        return FALSE;
    }
    if (both && RULE_IS(ORDER_SWITCH_PRIORITY_BOTH_SWITCH, RANDOM)) { // after both, for the second one first
        Queue(side, STEP_STATUS);
        if (side != sTurn.first && sTurn.count == 2) {
            u8 earlier = sTurn.steps[0].side;

            sTurn.steps[0].side = side;
            sTurn.steps[1].side = earlier;
        }
        return FALSE;
    }
    // An old Quick Attack or Counter still says who is first, so the foe's action may come before the damage.
    if (!both && sBattleScene.scene->actionPass == BATTLE_ACTION_FIRST &&
        RULE_IS(ORDER_STALE_MOVE_PRIORITY, THE_OLD_CHOICE_COUNTS_EVEN) &&
        Battle_DetermineMoveOrder(sActivePokemon[0], sActivePokemon[1]) != side) {
        Queue(side, STEP_STATUS);
        return FALSE;
    }
    return RunStep(side, STEP_STATUS);
}

// BattleScene_HandleFaintStatusCompletion: the Pokémon without a move is not to take its damage (again)
s32 PortRule_NoMoreDamageFor(ActivePokemon* other) {
    s32 side = other == sActivePokemon[1];

    if (sTurn.ending) {
        return TRUE;
    }
    if (RULE_IS(ORDER_TRAPPED_SIDE_GOES_SECOND, NORMAL_SPEED_ORDER) &&
        sBattleScene.scene->actionPass == BATTLE_ACTION_SECOND && side == sTurn.first) {
        return TRUE;
    }
    return sTurn.in_step && (sTurn.entered[side] ||
                             RULE_IS(ORDER_RESIDUAL_FOR_HELD_POKEMON, DAMAGE_IS_TAKEN_EXCEPT));
}

// BattleScene_CleanupActionAndAdvance, after the first action: whether the other side still gets its part of the turn
// although one of the two has no move
s32 PortRule_StillItsTurn(BattleMonRuntime* acting, BattleMonRuntime* other) {
    s32 side = SideOf(other);
    s32 acting_lost = (acting->usedMove & 0xF0) == 0xF0;
    s32 other_lost = (other->usedMove & 0xF0) == 0xF0;

    if (IsLeaving(side) && (sTurn.in_step || RuleSwitch_Delayed())) {
        return TRUE; // this switch is still to come
    }
    if (RULE_IS(ORDER_TRAPPED_SIDE_GOES_SECOND, NORMAL_SPEED_ORDER) && acting_lost && !other_lost && !IsLeaving(!side)) {
        return TRUE; // the held Pokémon was first
    }
    return RULE_IS(ORDER_RESIDUAL_FOR_HELD_POKEMON, DAMAGE_IS_ALWAYS_TAKEN_EVEN_AFTER) && other_lost &&
           !DamageAtTurnEnd() && other->displayHp != 0 &&
           ((other->pendingStatusCondition & POISON_OR_BURN) ||
            (other->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED));
}

// whether this Pokémon's faint is not yet over
s32 PortRule_AlreadyDown(ActivePokemon* pokemon) {
    return pokemon->state.replacementState == REPLACEMENT_INVOLUNTARY_SWITCH;
}

// A faint has been shown: TRUE when the other side, which had not moved yet, does so now
s32 PortRule_SurvivorStillActs(void) {
    s32 first = sTurn.first;
    s32 second = !first;
    BattleMonRuntime* survivor = RuntimeOf(second);

    if (!RULE_IS(ORDER_TURN_ENDS_ON_FAINT, THE_OTHER_POKEMON_STILL_ACTS) || !sTurn.running ||
        sBattleScene.scene->actionPass != BATTLE_ACTION_FIRST) {
        return FALSE;
    }
    if (RuntimeOf(first)->displayHp != 0 || !PortRule_AlreadyDown(sActivePokemon[first]) || survivor->displayHp == 0 ||
        ((survivor->usedMove & 0xF0) == 0xF0 && !IsLeaving(second))) {
        return FALSE;
    }
    sBattleScene.scene->actingSide = first;
    BattleScene_ResetModelReloadStep();
    Battle_ActSecondAttacker(BATTLE_PHASE_SECOND_ACTION);
    sBattleScene.scene->phaseStep = 0;
    sBattleScene.scene->stepFrameTimer = 0;
    return TRUE;
}

// ProcessBattleTurn: a move at a Pokémon that has fainted fails. Moves that only concern the user still work.
s32 PortRule_NoTarget(void) {
    s32 effect = sBattleUser->moveCache.effect;

    if (!RULE_IS(ORDER_TURN_ENDS_ON_FAINT, THE_OTHER_POKEMON_STILL_ACTS) || sBattleTarget->displayHp != 0) {
        return FALSE;
    }
    if ((effect >= EFFECT_ATTACK_UP1 && effect <= EFFECT_EVASION_UP1) ||
        (effect >= EFFECT_ATTACK_UP2 && effect <= EFFECT_HEAL) || effect == EFFECT_SUBSTITUTE ||
        effect == EFFECT_REFLECT || effect == EFFECT_LIGHT_SCREEN || effect == EFFECT_MIST ||
        effect == EFFECT_FOCUS_ENERGY || effect == EFFECT_SPLASH || effect == EFFECT_BIDE || effect == EFFECT_HAZE ||
        effect == EFFECT_METRONOME) {
        return FALSE;
    }
    sBattleMoveFailed = 1;
    sBattleDamage = 0;
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_FAILED;
    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
    BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x52,
                          Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
    return TRUE;
}

// The winner when the battle ends: winner is the engine's (1 or 2 for a side, 3 a draw)
s32 PortRule_Winner(s32 winner) {
    if (sActivePokemon[0]->state.replacementState != REPLACEMENT_DEFEAT_COMPLETE ||
        sActivePokemon[1]->state.replacementState != REPLACEMENT_DEFEAT_COMPLETE) {
        return winner;
    }
    if (RULE_IS(ORDER_DOUBLE_KO, THE_PLAYER_LOSES_IN_LINK_BOTH)) {
        winner = IsCom(RuntimeOf(0)) ? 1 : IsCom(RuntimeOf(1)) ? 2 : 3;
    }
    fprintf(stderr, "[rules] double knockout, winner %d\n", winner);
    return winner;
}
