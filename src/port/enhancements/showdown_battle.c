// Plays a Pokémon Showdown Gen 1 battle (showdown_replay.h) in the battle engine. Compiled with the game code.
//
// The engine runs with sBattleMechanicsSetting 2, its rules closest to the Game Boy's (sleep lasts up to 7 turns and has
// no clause, a critical hit depends on Speed / 512, no recharge after a Hyper Beam that knocks out ...). Both sides are
// "players" whose orders come from the log (PortReplay_CollectAction), every random roll gives what the log shows
// (PortReplay_Roll, PortReplay_HitCheck), and damage is what leaves the HP the log shows (PortReplay_Damage).
//
// Showdown's rules still differ here and there, and a log says HP in percent only, so nothing is left to add up over
// turns: before an action the states that decide its course (sleep, flinching, being trapped, locked moves) are set
// from the log (PortReplay_BeforeAction), and after it both Pokémon are left as the log leaves them
// (PortReplay_AfterMove, PortReplay_AfterResidual). All of that happens before the action is shown.
// PORT_SHOWDOWN_LOG=1 prints each action and every state that had to be corrected.
#include <stdio.h>
#include <stdlib.h>

#include "global.h"
#include "fragments/battle_engine/battle_engine.h"
#include "src/audio_loop_point.h"
#include "moves.h"
#include "status.h"
#include "StadionPort.h"
#include "showdown_replay.h"

// ActivePokemonState.selectedCommand (battle_engine_action_selection.c)
#define SELECTED_COMMAND_FIGHT 1
#define SELECTED_COMMAND_SWITCH 2

// game frames each side's orders stay up before the log's choice is made
#define THINK_FRAMES 24
#define SMALLER(a, b) ((a) < (b) ? (a) : (b))
#define LARGER(a, b) ((a) > (b) ? (a) : (b))

void ApplyParalysisSpeedCut(ActivePokemon* arg0);
void ApplyBurnAttackCut(ActivePokemon* arg0);
void BattleScene_AutoSelectReplacementMon(ActivePokemon* pokemon);

typedef enum ReplayPhase {
    PHASE_TURN,        // the orders of a turn
    PHASE_REPLACEMENT, // a Pokémon comes in after a faint
    PHASE_CATCH_UP     // the log sent out a replacement that the engine did not ask for
} ReplayPhase;

static struct {
    const SdBattle* battle; // NULL: no replay is playing
    s32 turn;               // the turn being played, -1 before the first
    ReplayPhase phase;
    u8 replaced[2];
    u8 acted[2]; // the side's action of this turn has been played
    s32 waited[2];
    const SdAction* action; // the action being resolved
    s32 side;               // its side
    s32 hit;                // the hit of a move that hits several times
    s32 quit;
    s32 corrections;
} sReplay;

static s32 Log_On(void) {
    static s32 on = -1;
    if (on < 0) {
        const char* v = getenv("PORT_SHOWDOWN_LOG");
        on = v != NULL && *v != '\0' && *v != '0';
    }
    return on;
}

#define REPLAY_LOG(...)                             \
    do {                                            \
        if (Log_On()) {                             \
            fprintf(stderr, "[showdown] " __VA_ARGS__); \
        }                                           \
    } while (0)

void PortReplay_Begin(const SdBattle* battle) {
    bzero(&sReplay, sizeof(sReplay));
    sReplay.battle = battle;
    sReplay.turn = -1;
    sBattleMechanicsSetting[0] = 2;
}

void PortReplay_End(void) {
    REPLAY_LOG("over at turn %d of %d, %d corrections%s\n", sReplay.turn + 1,
               sReplay.battle != NULL ? sReplay.battle->turnCount : 0, sReplay.corrections, sReplay.quit ? ", stopped" : "");
    sReplay.battle = NULL;
    sBattleMechanicsSetting[0] = 1;
}

int PortReplay_Active(void) {
    return sReplay.battle != NULL;
}

// Battle_FrameCallback: START leaves the replay
int PortReplay_QuitRequested(void) {
    if (sReplay.battle == NULL) {
        return 0;
    }
    if (BTN_IS_PRESSED(gPlayer1Controller, BTN_START)) {
        sReplay.quit = 1;
    }
    return sReplay.quit;
}

static const SdTurn* Replay_Turn(void) {
    if (sReplay.battle == NULL || sReplay.turn < 0 || sReplay.turn >= sReplay.battle->turnCount) {
        return NULL;
    }
    return &sReplay.battle->turns[sReplay.turn];
}

// Showdown rounds a percentage up, and shows 99 for anything just below full
static s32 Replay_Percent(s32 hp, s32 max) {
    s32 percent = (hp * 100 + max - 1) / max;
    return (percent == 100 && hp < max) ? 99 : percent;
}

// The HP closest to `hp` that Showdown would show as `percent`
static s32 Replay_Hp(s32 hp, s32 max, s32 percent) {
    s32 low, high;

    if (percent <= 0 || max <= 0) {
        return 0;
    }
    if (percent >= 100) {
        return max;
    }
    if (hp > 0 && hp <= max && Replay_Percent(hp, max) == percent) {
        return hp;
    }
    low = max * (percent - 1) / 100 + 1;
    high = percent == 99 ? max - 1 : max * percent / 100;
    if (high < low) {
        high = low; // fewer than 100 HP: some percentages do not exist
    }
    return hp < low ? low : hp > high ? high : hp;
}

static BattleMonRuntime* Replay_Runtime(s32 side) {
    return &sActivePokemon[side]->state.runtime;
}

static u8 Replay_Status(u8 current, u8 wanted) {
    if (wanted & SD_STATUS_SLEEP) {
        return (current & SD_STATUS_SLEEP) ? (current & SD_STATUS_SLEEP) : SD_STATUS_SLEEP;
    }
    return wanted;
}

static void Replay_Correct(s32 side, const char* what, s32 from, s32 to) {
    const SdTurn* turn = Replay_Turn();

    sReplay.corrections++;
    REPLAY_LOG("  corrected: turn %d p%d %s %d -> %d\n", turn != NULL ? turn->number : 0, side + 1, what, from, to);
}

// The status and the lasting effects of a Pokémon as the log has them
static void Replay_SetEffects(s32 side, const SdMonState* state) {
    static const struct {
        u8 log;
        u8 field; // 0 immobilizedReason, 1 volatileStatusFlags, 2 uniqueStatusFlags
        u8 bit;
        const char* name;
    } kFlags[] = {
        { SD_FLAG_CONFUSED, 0, IMMOBILIZED_CONFUSED, "confusion" },
        { SD_FLAG_SUBSTITUTE, 1, VOLATILE_STATUS_SUBSTITUTE, "Substitute" },
        { SD_FLAG_SEEDED, 1, VOLATILE_STATUS_LEECH_SEED, "Leech Seed" },
        { SD_FLAG_MIST, 1, VOLATILE_STATUS_MIST, "Mist" },
        { SD_FLAG_FOCUS_ENERGY, 1, VOLATILE_STATUS_FOCUS_ENERGY, "Focus Energy" },
        { SD_FLAG_REFLECT, 2, UNIQUE_STATUS_REFLECT, "Reflect" },
        { SD_FLAG_LIGHT_SCREEN, 2, UNIQUE_STATUS_LIGHT_SCREEN, "Light Screen" },
        { SD_FLAG_TOXIC, 2, UNIQUE_STATUS_TOXIC, "Toxic" },
    };
    BattleMonRuntime* runtime = Replay_Runtime(side);
    u8* fields[3] = { &runtime->immobilizedReason, &runtime->volatileStatusFlags, &runtime->uniqueStatusFlags };
    u8 status = Replay_Status(runtime->pendingStatusCondition, state->status);
    s32 i;

    if (state->hp == 0) {
        return; // fainted: the log's condition says nothing else
    }
    if (status != runtime->pendingStatusCondition) {
        Replay_Correct(side, "status", runtime->pendingStatusCondition, status);
        runtime->pendingStatusCondition = status;
        if (status & SD_STATUS_PARALYSIS) {
            ApplyParalysisSpeedCut(sActivePokemon[side]);
        }
        if (status & SD_STATUS_BURN) {
            ApplyBurnAttackCut(sActivePokemon[side]);
        }
    }
    for (i = 0; i < ARRAY_COUNT(kFlags); i++) {
        s32 has = (*fields[kFlags[i].field] & kFlags[i].bit) != 0;
        s32 wants = (state->flags & kFlags[i].log) != 0;

        if (has != wants) {
            Replay_Correct(side, kFlags[i].name, has, wants);
            *fields[kFlags[i].field] ^= kFlags[i].bit;
            if (kFlags[i].log == SD_FLAG_SUBSTITUTE && wants) {
                runtime->substituteHp = runtime->maxHp >> 2;
            }
        }
    }
}

static void Replay_SetHp(s32 side, u16* hp, s32 percent) {
    BattleMonRuntime* runtime = Replay_Runtime(side);
    s32 wanted = Replay_Hp(*hp, runtime->maxHp, percent);

    if (wanted != *hp) {
        // a percent of rounding is expected, the log has no more to say
        if (ABS(wanted - *hp) > runtime->maxHp / 50 + 1) {
            Replay_Correct(side, "HP", *hp, wanted);
        }
        *hp = wanted;
    }
}

// ---- the orders ------------------------------------------------------------------------------------------------------

static s32 Replay_Think(s32 side) {
    if (sReplay.waited[side]++ < THINK_FRAMES) {
        return 0;
    }
    sReplay.waited[side] = 0;
    return 1;
}

static void Replay_OrderSwitch(ActivePokemon* pokemon, s32 slot, s32 replacement) {
    ActivePokemonState* state = &pokemon->state;
    TeamRoster* roster = pokemon->sessionTeams->tagTeamMember[0];

    if (slot < 0 || slot >= roster->numberOfPokemonBrought || slot == state->rosterIndex) {
        if (replacement) {
            BattleScene_AutoSelectReplacementMon(pokemon);
        } else {
            state->selectedCommand = SELECTED_COMMAND_FIGHT;
            state->selectedCommandOption = 3;
            state->moveIndex = state->selectedMoveIndex = 0;
        }
        return;
    }
    if (roster->pokemonPicked[slot].hp == 0) {
        roster->pokemonPicked[slot].hp = 1; // (PortReplay_Entering sets what the log shows)
    }
    state->selectedCommand = SELECTED_COMMAND_SWITCH;
    state->showingCommandOptions = 0;
    state->actionDelayTimer = 0;
    state->selectedCommandOption = 3;
    state->actionChosen = slot;
}

static void Replay_OrderMove(ActivePokemon* pokemon, s32 slot) {
    ActivePokemonState* state = &pokemon->state;

    state->selectedCommand = SELECTED_COMMAND_FIGHT;
    state->showingCommandOptions = 0;
    state->actionDelayTimer = 0;
    state->selectedCommandOption = 3;
    state->moveIndex = state->selectedMoveIndex = slot & 3;
}

// Counts the actions of the turn before that the engine never played
static void Replay_CheckActed(void) {
    const SdTurn* turn = Replay_Turn();
    s32 side;

    for (side = 0; turn != NULL && side < 2; side++) {
        if (turn->action[side].kind != SD_ACT_NONE && !sReplay.acted[side]) {
            Replay_Correct(side, "action not played, kind", turn->action[side].kind, 0);
        }
    }
}

// BattleScene_CollectPlayerAction: takes the side's order from the log. 1 while a replay plays.
int PortReplay_CollectAction(ActivePokemon* pokemon, ActivePokemon* other) {
    ActivePokemonState* state = &pokemon->state;
    ActivePokemonState* other_state = &other->state;
    const SdBattle* battle = sReplay.battle;
    const SdTurn* turn = Replay_Turn();
    const SdTurn* next;
    s32 side;

    if (battle == NULL) {
        return 0;
    }
    side = BattleScene_GetParticipantSideIndex(pokemon);
    if (sBattleScene.scene->winner != 0) {
        return 1;
    }
    if (state->selectedCommandOption == 3) {
        state->actionDelayTimer += 0x38E; // (BattleScene_ApplyForcedActionDelay)
        return 1;
    }

    if (state->replacementState == REPLACEMENT_INVOLUNTARY_SWITCH) {
        sReplay.phase = PHASE_REPLACEMENT;
        if (turn != NULL && turn->replacement[side] < 0 && sReplay.turn + 1 >= battle->turnCount) {
            // the player left instead of sending out another Pokémon
            sBattleScene.scene->winner = battle->winner;
            Audio_FadeOutAll(0x14);
            return 1;
        }
        state->selectedCommand = SELECTED_COMMAND_SWITCH;
        state->selectedCommandOption = 2;
        if (other_state->replacementState != REPLACEMENT_INVOLUNTARY_SWITCH) {
            other_state->selectedCommand = SELECTED_COMMAND_FIGHT;
            other_state->selectedCommandOption = 3;
        }
        if (Replay_Think(side)) {
            Replay_OrderSwitch(pokemon, turn != NULL ? turn->replacement[side] : -1, 1);
            sReplay.replaced[side] = 1;
        }
        return 1;
    }
    if (other_state->replacementState == REPLACEMENT_INVOLUNTARY_SWITCH) {
        return 1; // the other side's replacement comes first
    }

    // a replacement the engine did not ask for, as the Pokémon still stands here: it is switched
    if (turn != NULL && ((turn->replacement[0] >= 0 && !sReplay.replaced[0]) ||
                         (turn->replacement[1] >= 0 && !sReplay.replaced[1]))) {
        sReplay.phase = PHASE_CATCH_UP;
        if (Replay_Think(side)) {
            if (turn->replacement[side] >= 0 && !sReplay.replaced[side]) {
                Replay_OrderSwitch(pokemon, turn->replacement[side], 0);
            } else {
                Replay_OrderMove(pokemon, 0);
            }
        }
        return 1;
    }

    if (sReplay.turn + 1 >= battle->turnCount) {
        Replay_CheckActed();
        REPLAY_LOG("the log ends here: winner %d\n", battle->winner);
        sBattleScene.scene->winner = battle->winner;
        Audio_FadeOutAll(0x14);
        return 1;
    }
    sReplay.phase = PHASE_TURN;
    next = &battle->turns[sReplay.turn + 1];
    if (state->selectedCommandOption == 0) {
        state->selectedCommandOption = 1;
    }
    if (Replay_Think(side)) {
        if (next->choice[side] == SD_CHOICE_SWITCH) {
            Replay_OrderSwitch(pokemon, next->arg[side], 0);
        } else {
            Replay_OrderMove(pokemon, next->arg[side]);
        }
    }
    return 1;
}

static void Replay_SetUsedMove(s32 side, const SdAction* action) {
    ActivePokemonState* state = &sActivePokemon[side]->state;
    BattleMonRuntime* runtime = &state->runtime;

    if (action == NULL || action->kind == SD_ACT_NONE) {
        runtime->usedMove = 0xFF; // no move this turn
        return;
    }
    state->selectedMoveIndex = action->slot & 3;
    runtime->usedMove = action->move != 0 ? action->move : runtime->moves[state->selectedMoveIndex];
    if (runtime->usedMove == 0) {
        runtime->usedMove = STRUGGLE; // it never used a move in the log: asleep, frozen ... it does not use one now
    }
    if ((runtime->pp[state->selectedMoveIndex] & 0x3F) == 0) {
        runtime->pp[state->selectedMoveIndex]++; // PP the log cannot tell (Transform, Mimic)
    }
}

// BattleScene_CollectActions: both orders are in
void PortReplay_OrdersGiven(void) {
    const SdTurn* turn;
    s32 side;

    if (sReplay.battle == NULL) {
        return;
    }
    if (sReplay.phase == PHASE_REPLACEMENT) {
        return;
    }
    if (sReplay.phase == PHASE_CATCH_UP) {
        for (side = 0; side < 2; side++) {
            Replay_SetUsedMove(side, NULL);
        }
        turn = Replay_Turn();
        REPLAY_LOG("  corrected: turn %d a replacement without a faint\n", turn->number);
        sReplay.corrections++;
        for (side = 0; side < 2; side++) {
            if (turn->replacement[side] >= 0) {
                sReplay.replaced[side] = 1;
            }
        }
        return;
    }
    Replay_CheckActed();
    sReplay.turn++;
    sReplay.replaced[0] = sReplay.replaced[1] = 0;
    sReplay.acted[0] = sReplay.acted[1] = 0;
    turn = Replay_Turn();
    REPLAY_LOG("turn %d\n", turn->number);
    for (side = 0; side < 2; side++) {
        BattleMonRuntime* runtime = Replay_Runtime(side);

        // poison and burns hurt a Pokémon as it comes in on Showdown
        Replay_SetHp(side, &runtime->displayHp, turn->start[side].hp);
        if (turn->choice[side] != SD_CHOICE_SWITCH) {
            Replay_SetUsedMove(side, &turn->action[side]);
        } else {
            runtime->usedMove = 0; // 0xFF, left from a trapping move, would cost the other side its action
        }
    }
}

// Battle_DetermineMoveOrder
int PortReplay_Order(int natural) {
    const SdTurn* turn = Replay_Turn();

    return (turn != NULL && turn->first >= 0) ? turn->first : natural;
}

// BeginBattleForEntity: a Pokémon comes in, with the HP and status the log shows
void PortReplay_Entering(ActivePokemon* pokemon) {
    const SdTurn* turn = Replay_Turn();
    const SdMonState* state;
    BattleMon* mon;
    s32 side;

    if (turn == NULL) {
        return;
    }
    side = BattleScene_GetParticipantSideIndex(pokemon);
    state = sReplay.phase == PHASE_TURN ? &turn->entered[side] : &turn->replaced[side];
    mon = &pokemon->sessionTeams->tagTeamMember[pokemon->state.ownerTeamMemberIndex]
               ->pokemonPicked[pokemon->state.actionChosen];
    if (state->hp > 0) {
        mon->hp = Replay_Hp(mon->hp, mon->maxHp, state->hp);
        mon->statusCondition = Replay_Status(mon->statusCondition, state->status);
    }
}

// ---- an action -------------------------------------------------------------------------------------------------------

// Battle_ResolveMonAction, before anything is decided: the states that decide which way the action goes
void PortReplay_BeforeAction(void) {
    const SdTurn* turn = Replay_Turn();
    BattleMonRuntime* user = sBattleUser;
    BattleMonRuntime* target = sBattleTarget;
    const SdAction* action;
    s32 side;

    sReplay.action = NULL;
    if (turn == NULL) {
        return;
    }
    side = sBattleScene.scene->actingSide;
    action = &turn->action[side];
    sReplay.side = side;
    sReplay.hit = 0;
    if (action->kind == SD_ACT_NONE || sReplay.phase != PHASE_TURN) {
        REPLAY_LOG(" p%d acts, but not in the log\n", side + 1);
        user->usedMove = 0xFF;
        return;
    }
    sReplay.action = action;
    sReplay.acted[side] = 1;
    REPLAY_LOG(" p%d kind %d move %d>%d cont %d miss %d\n", side + 1, action->kind, action->move, action->called,
               action->cont, action->missed);
    Replay_SetUsedMove(side, action);
    Battle_LoadMoveCache();

    // what keeps it from moving
    if (action->kind == SD_ACT_ASLEEP) {
        user->pendingStatusCondition = SD_STATUS_SLEEP; // counted down before it is looked at
    } else if (action->kind == SD_ACT_WOKE_UP) {
        user->pendingStatusCondition = 1;
    } else if (action->kind == SD_ACT_FROZEN) {
        user->pendingStatusCondition = STATUS_FREEZE;
    } else if (user->pendingStatusCondition & (SD_STATUS_SLEEP | SD_STATUS_FREEZE)) {
        Replay_Correct(side, "status", user->pendingStatusCondition, 0);
        user->pendingStatusCondition = 0;
    }
    if (action->kind == SD_ACT_PARALYZED) {
        user->pendingStatusCondition = STATUS_PARALYSIS;
    }
    if (action->kind == SD_ACT_TRAPPED) {
        target->immobilizedReason |= IMMOBILIZED_TRAPPING;
    } else {
        target->immobilizedReason &= ~IMMOBILIZED_TRAPPING;
    }
    user->immobilizedReason &= ~(IMMOBILIZED_FLINCHED | IMMOBILIZED_BIDING | IMMOBILIZED_THRASHING | IMMOBILIZED_TRAPPING |
                                 IMMOBILIZED_CHARGING | IMMOBILIZED_MULTI_HIT);
    user->volatileStatusFlags &= ~(VOLATILE_STATUS_RECHARGE | VOLATILE_STATUS_RAGE);
    if (action->kind == SD_ACT_FLINCHED) {
        user->immobilizedReason |= IMMOBILIZED_FLINCHED;
    }
    if (action->kind == SD_ACT_RECHARGE) {
        user->volatileStatusFlags |= VOLATILE_STATUS_RECHARGE;
    }
    if (action->kind == SD_ACT_DISABLED) {
        user->disabledMove = user->usedMove;
        user->disabledMoveState = (action->slot << 4) | 5;
    } else if (action->disableEnded) {
        user->disabledMoveState = (user->disabledMoveState & 0xF0) | 1;
    } else if (user->disabledMoveState != 0) {
        user->disabledMoveState = (user->disabledMoveState & 0xF0) | 7;
        if (user->disabledMove == user->usedMove) {
            user->disabledMoveState = user->disabledMove = 0;
        }
    }

    // confusion: it ends, or it goes on and may hurt (PortReplay_Roll)
    if (action->confusion != SD_CONF_NONE || action->kind == SD_ACT_HURT_ITSELF) {
        user->immobilizedReason |= IMMOBILIZED_CONFUSED;
        user->confusionTurnsLeft = action->confusion == SD_CONF_ENDED ? 1 : 5;
    } else if (action->kind == SD_ACT_MOVE || action->kind == SD_ACT_PARALYZED || action->kind == SD_ACT_BIDE_STORING) {
        user->immobilizedReason &= ~IMMOBILIZED_CONFUSED;
    }

    // what it is in the middle of
    if (action->kind == SD_ACT_BIDE_STORING) {
        user->immobilizedReason |= IMMOBILIZED_BIDING;
        user->effectTurnsLeft = 3;
    }
    if (action->kind == SD_ACT_MOVE) {
        switch (action->cont) {
            case SD_CONT_TRAP:
                user->immobilizedReason |= IMMOBILIZED_TRAPPING;
                user->effectTurnsLeft = 4;
                break;
            case SD_CONT_THRASH:
                user->immobilizedReason |= IMMOBILIZED_THRASHING;
                user->effectTurnsLeft = action->gotConfused ? 1 : 3;
                user->moveCache.effect = 0;
                break;
            case SD_CONT_CHARGE:
                user->immobilizedReason |= IMMOBILIZED_CHARGING;
                break;
            case SD_CONT_BIDE:
                user->immobilizedReason |= IMMOBILIZED_BIDING;
                user->effectTurnsLeft = 1;
                user->effectCounter = action->hits > 0 ? 50 : 0;
                user->moveCache.effect = 0; // as BattleEffect_Bide leaves it: the effect would start over
                sBattleDamage = 0;
                break;
            case SD_CONT_RAGE:
                user->volatileStatusFlags |= VOLATILE_STATUS_RAGE;
                break;
        }
    }
    if (action->called != 0 && action->move == MIRROR_MOVE) {
        target->lastMove = action->called;
    }
    if (target->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE) {
        // it breaks when the damage is higher than its HP (PortReplay_Damage keeps the rest)
        target->substituteHp = action->subBroke ? 0 : 0xFF;
    }
}

// A random roll of the action being resolved: what it has to give, or `natural`
int PortReplay_Roll(int roll, int natural) {
    const SdAction* action = sReplay.action;

    if (action == NULL) {
        return natural;
    }
    switch (roll) {
        case PORT_REPLAY_ROLL_CRIT: // below the chance: a critical hit
            return action->crit ? 0 : 0xFF;
        case PORT_REPLAY_ROLL_CONFUSION: // 0x80 and up: it hurts itself
            return action->kind == SD_ACT_HURT_ITSELF ? 0xFF : 0;
        case PORT_REPLAY_ROLL_PARALYSIS: // below 0x3F: it cannot move
            return action->kind == SD_ACT_PARALYZED ? 0 : 0xFF;
        case PORT_REPLAY_ROLL_SIDE_EFFECT: // below the chance: the side effect comes up
            return action->secondary ? 0 : 0xFF;
        case PORT_REPLAY_ROLL_HITS: // 0-3: two to five hits
            return action->hits > 2 ? SMALLER(action->hits, 5) - 2 : 0;
        case PORT_REPLAY_ROLL_METRONOME:
            return (action->called != 0 && action->called != METRONOME) ? action->called : natural;
        case PORT_REPLAY_ROLL_LONG: // a length that PortReplay_BeforeAction ends
            return 0xFF;
    }
    return natural;
}

// HandleMoveEffectFlags: 0 the move hits, 1 it misses or fails, -1 no replay
int PortReplay_HitCheck(void) {
    const SdAction* action = sReplay.action;

    if (action == NULL) {
        return -1;
    }
    if (action->gotMove == 0 && (sBattleUser->usedMove == MIMIC || sBattleUser->usedMove == DISABLE)) {
        return 1; // the log shows no move it got
    }
    return action->missed != 0;
}

// The move Mimic copies
int PortReplay_GotMove(int natural) {
    return (sReplay.action != NULL && sReplay.action->gotMove != 0) ? sReplay.action->gotMove : natural;
}

// The slot Disable hits
int PortReplay_DisabledSlot(const uint8_t* moves, int natural) {
    s32 i;

    if (sReplay.action != NULL && sReplay.action->gotMove != 0) {
        for (i = 0; i < 4; i++) {
            if (moves[i] == sReplay.action->gotMove) {
                return i;
            }
        }
    }
    return natural;
}

// Before Battle_ApplyDamage: the damage that leaves the HP the log shows
void PortReplay_Damage(int kind) {
    const SdAction* action = sReplay.action;
    BattleMonRuntime* runtime = sBattleTarget;
    s32 percent = -1;
    s32 hp;

    if (action == NULL) {
        return;
    }
    if (kind == PORT_REPLAY_DAMAGE_SELF) {
        runtime = Replay_Runtime(sReplay.side);
        percent = action->selfHp;
    } else if (sReplay.hit < action->hits) {
        percent = action->hitHp[sReplay.hit++];
    }
    if (kind != PORT_REPLAY_DAMAGE_SELF && (runtime->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE)) {
        sBattleDamage = SMALLER(LARGER(sBattleDamage, 1), 0xFF);
        return;
    }
    if (percent < 0) {
        return; // (PortReplay_AfterMove has the last word)
    }
    hp = Replay_Hp(LARGER((s32)runtime->displayHp - (s32)sBattleDamage, 0), runtime->maxHp, percent);
    if (hp < runtime->displayHp) {
        sBattleDamage = runtime->displayHp - hp;
    } else {
        sBattleDamage = 1; // less than the log can show
    }
}

// Battle_ResolveMonAction, once the move is worked out: both sides as the log has them before poison, burn and Leech
// Seed. A recoil's damage waits in currentHp, to be shown after the move's.
void PortReplay_AfterMove(void) {
    const SdAction* action = sReplay.action;
    BattleMonRuntime* user = sBattleUser;
    BattleMonRuntime* target = sBattleTarget;

    if (action == NULL) {
        return;
    }
    if (user->currentHp != 0xFFFF) {
        Replay_SetHp(sReplay.side, &user->currentHp, action->moved[sReplay.side].hp);
    } else {
        Replay_SetHp(sReplay.side, &user->displayHp, action->moved[sReplay.side].hp);
    }
    Replay_SetHp(!sReplay.side, &target->displayHp, action->moved[!sReplay.side].hp);
    if (target->currentHp != 0xFFFF) {
        target->currentHp = target->displayHp;
    }
    Replay_SetEffects(sReplay.side, &action->moved[sReplay.side]);
    Replay_SetEffects(!sReplay.side, &action->moved[!sReplay.side]);
}

// and after them: the engine keeps the HP each step leaves (statusHp, seedHp) until it shows it
void PortReplay_AfterResidual(void) {
    const SdAction* action = sReplay.action;
    BattleMonRuntime* user = sBattleUser;
    BattleMonRuntime* target = sBattleTarget;
    s32 hurt, seeded;

    if (sReplay.battle == NULL || target->displayHp == 0) {
        return;
    }
    if (action == NULL) {
        // an action the log does not show (a trapped Pokémon's, in old logs): it costs nobody HP
        user->statusHp = user->seedHp = user->displayHp;
        target->statusHp = target->seedHp = target->displayHp;
        return;
    }
    hurt = (user->pendingStatusCondition & (SD_STATUS_POISON | SD_STATUS_BURN)) != 0;
    seeded = (user->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED) != 0;
    if (hurt) {
        Replay_SetHp(sReplay.side, &user->statusHp,
                     action->poisonHp >= 0 ? action->poisonHp : action->moved[sReplay.side].hp);
        user->seedHp = user->statusHp;
    }
    if (seeded) {
        Replay_SetHp(sReplay.side, &user->seedHp, action->done[sReplay.side].hp);
        Replay_SetHp(!sReplay.side, &target->seedHp, action->done[!sReplay.side].hp);
    }
}
