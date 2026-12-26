// Status moves (battle_engine_move_mechanics.c), and what a move remembers of the ones before it.
#include <stdio.h>
#include <string.h>

#include "rule_answers.h"
#include "StadionPort.h"
#include "src/gb_data.h"
#include "src/text_system.h"

// what the rules remember of each side beyond the game's own state
typedef struct {
    u8 own_move;   // the move of its own that it used last
    u8 called;     // the game's record (lastMove) is a move called through it
    u8 own_pp;     // slots whose PP are not the party Pokémon's
    u8 mist_turns; // of a Mist that covers the side
    u8 mimic_pick; // the move the player ordered Mimic to copy
    u8 picking;    // the player's move menu shows the other side's moves
    u8 disable_over; // Disable ended with the last turn, and nobody has been told yet
    u8 taken;      // the last move that was aimed at it and hit
    u8 hit;        // the same, called ones too, since its own last action; a miss clears it
    u8 leaving;    // FORCED or LEAVES: it is to be switched at the end of the turn
} SideMemory;

enum { STAYS, FORCED, LEAVES };

static SideMemory sSide[2];
static u8 sActions;      // actions of this turn, a switch counted
static u8 sTurnRunning;  // the turn's end is still to come
static u8 sDraggedSlot;  // who comes in for a Pokémon that is forced out

// a text of the port's own, as the message of the move
static void Say(const char* id) {
    sBattleMessageQueues->buffer[1][0] = 0;
    strncpy((char*)&sBattleMessageQueues->buffer[1][1], Port_TextPortString(id), 0x3E);
    sBattleMessageQueues->buffer[1][0x3F] = 0;
}

static s32 KnowsMove(const BattleMonRuntime* mon, s32 move) {
    return mon->moves[0] == move || mon->moves[1] == move || mon->moves[2] == move || mon->moves[3] == move;
}

// ---- the flow of the battle ----

void StatusMoves_Reset(void) {
    memset(sSide, 0, sizeof(sSide));
    sActions = sTurnRunning = 0;
}

// switched: a side switches, which counts as having moved
void StatusMoves_Turn(s32 switched) {
    sActions = switched;
    sTurnRunning = TRUE;
}

void StatusMoves_Action(void) {
    sActions++;
}

void PortRule_MonEntered(ActivePokemon* pokemon) {
    BattleMonRuntime* mon = &pokemon->state.runtime;
    SideMemory* side = &sSide[SideOf(mon)];

    sSide[0].taken = sSide[1].taken = 0;
    side->hit = 0;
    side->own_move = side->called = side->own_pp = side->mimic_pick = side->picking = side->disable_over = 0;
    side->leaving = STAYS;
    Rules_PoisonedMonEnters(pokemon);
    if (side->mist_turns != 0) {
        mon->volatileStatusFlags |= VOLATILE_STATUS_MIST;
    }
}

static s32 HealthyTeammate(ActivePokemon* pokemon, s32 wanted) {
    s32 size = BattleScene_GetTeamMemberTeamSize(pokemon);
    s32 found = 0;
    s32 slot;

    for (slot = 0; slot < size; slot++) {
        if (slot != pokemon->state.rosterIndex && pokemon->teamRoster->pokemonPicked[slot].hp != 0) {
            if (found == wanted) {
                return slot;
            }
            found++;
        }
    }
    return -1;
}

static s32 HealthyTeammates(ActivePokemon* pokemon) {
    s32 count = 0;

    while (HealthyTeammate(pokemon, count) >= 0) {
        count++;
    }
    return count;
}

// The end of a turn. TRUE: a Pokémon is forced out first, and the turn ends once it has been switched.
s32 PortRule_TurnEnds(void) {
    s32 i;

    if (sTurnRunning) {
        sTurnRunning = FALSE;
        for (i = 0; i < 2; i++) {
            if (sSide[i].mist_turns != 0 && --sSide[i].mist_turns == 0) {
                sActivePokemon[i]->state.runtime.volatileStatusFlags &= ~VOLATILE_STATUS_MIST;
            }
        }
    }
    for (i = 0; i < 2; i++) {
        ActivePokemon* pokemon = sActivePokemon[i];
        s32 why = sSide[i].leaving;

        sSide[i].leaving = STAYS;
        if (why == STAYS || pokemon->state.replacementState != 0 || pokemon->state.runtime.displayHp == 0 ||
            HealthyTeammates(pokemon) == 0) {
            continue;
        }
        if (why == LEAVES) { // the player chooses, as after a faint
            Battle_StoreMajorStatus(pokemon);
            pokemon->state.replacementState = REPLACEMENT_INVOLUNTARY_SWITCH;
            continue;
        }
        Battle_StoreMajorStatus(pokemon);
        pokemon->state.actionChosen = sDraggedSlot;
        pokemon->state.ownerTeamMemberIndex = pokemon->state.teamMemberIndex;
        pokemon->state.replacementState = REPLACEMENT_VOLUNTARY_SWITCH;
        sBattleScene.scene->actingSide = !i;
        Battle_ActSecondAttacker(BATTLE_PHASE_SECOND_ACTION);
        sBattleScene.scene->phaseStep = 0;
        sBattleScene.scene->stepFrameTimer = 0;
        return TRUE;
    }
    return FALSE;
}

// The computer chose a replacement. For one that can still fight it may answer with a move (below 0) or name it.
s32 PortRule_Replacement(ActivePokemon* pokemon, s32 chosen) {
    if (pokemon->state.runtime.displayHp == 0 || (chosen >= 0 && chosen != pokemon->state.rosterIndex)) {
        return chosen;
    }
    return HealthyTeammate(pokemon, 0);
}

// ---- Roar, Whirlwind, Teleport ----

// TRUE: the move switches a Pokémon here, or tried to
s32 PortRule_SwitchingMove(void) {
    s32 move = sBattleUser->moveCache.moveId;
    s32 user = sBattleScene.scene->actingSide;
    s32 count;

    if (move == TELEPORT) {
        if (!RULE_IS(SM_TELEPORT, SWITCHES_THE_USER_OUT)) {
            return FALSE;
        }
        if (HealthyTeammates(sActivePokemon[user]) == 0) {
            sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_FAILED;
            BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x59);
            return TRUE;
        }
        sSide[user].leaving = LEAVES;
        sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_TELEPORT;
        Say("PORT_RULE_TELEPORTED_BACK");
        return TRUE;
    }
    if (RULE_IS(SM_ROAR_WHIRLWIND, NOTHING)) {
        return FALSE;
    }
    count = HealthyTeammates(sActivePokemon[!user]);
    if (RULE_IS(SM_ROAR_WHIRLWIND, FORCE_A_RANDOM_SWITCH_BUT_ONLY)) {
        if (sActions < 2) {
            count = 0;
        } else if (!(sBattleTarget->immobilizedReason & IMMOBILIZED_SEMI_INVULNERABLE)) {
            HandleMoveEffectFlags();
        } else if (move != WHIRLWIND || sBattleTarget->usedMove != FLY) {
            count = 0;
        }
    } else if (sBattleTarget->immobilizedReason & IMMOBILIZED_SEMI_INVULNERABLE) {
        count = 0;
    } else if (RULE_IS(SM_ROAR_WHIRLWIND, FORCE_A_RANDOM_SWITCH_BUT_CAN_MISS)) {
        HandleMoveEffectFlags();
    }
    if (count == 0 || sBattleMoveFailed != 0) {
        sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_FAILED;
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x59);
        return TRUE;
    }
    sDraggedSlot = HealthyTeammate(sActivePokemon[!user], Battle_Random() % count);
    sSide[!user].leaving = FORCED;
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_SELF_TARGET;
    Say("PORT_RULE_FORCED_OUT");
    return TRUE;
}

// ---- the move a Pokémon used last ----

void PortRule_MoveRecorded(BattleMonRuntime* user) {
    SideMemory* side = &sSide[SideOf(user)];

    side->called = Rules_CalledMove(SideOf(user));
    if (!side->called) {
        side->own_move = user->lastMove;
    }
}

static s32 LastIsCalled(const BattleMonRuntime* mon) {
    return mon->lastMove != 0 && sSide[SideOf(mon)].called;
}

// what a Pokémon that lost its turn to sleep or freeze remembers
s32 PortRule_LastMoveAfterSleep(s32 last) {
    return RULE_IS(SM_MIRROR_MOVE_MEMORY_RESET_ON_SLEEP_FREEZE, NO) ? last : 0;
}

// what the Pokémon that stays in remembers when the other side sends one out or loses one
s32 PortRule_LastMoveOfStayer(s32 last) {
    return RULE_IS(SM_MIRROR_MOVE_MEMORY_RESET_ON_SWITCH, NO_ONLY_A_POKEMON_THAT_LEAVES) ? last : 0;
}

// ---- Mirror Move ----

// Acid Armor and the other moves that are not marked for copying, Struggle among them
static s32 CanBeMirrored(s32 move) {
    static const u8 kNot[] = {
        ACID_ARMOR, AGILITY,      AMNESIA,    BARRIER,     BIDE,         CONVERSION, COUNTER,  DEFENSE_CURL,
        DOUBLE_TEAM, FOCUS_ENERGY, GROWTH,    HARDEN,      HAZE,         LIGHT_SCREEN, MEDITATE, METRONOME,
        MIMIC,      MINIMIZE,     MIRROR_MOVE, MIST,       RECOVER,      REFLECT,    REST,     SHARPEN,
        SOFTBOILED, SPLASH,       STRUGGLE,   SUBSTITUTE,  SWORDS_DANCE, TELEPORT,   TRANSFORM, WITHDRAW,
    };
    s32 i;

    for (i = 0; i < (s32)sizeof(kNot); i++) {
        if (kNot[i] == move) {
            return FALSE;
        }
    }
    return TRUE;
}

// One side's action is worked out: what its target remembers of it
void PortRule_MoveTaken(void) {
    BattleMonRuntime* user = sBattleUser;
    s32 move = user->usedMove;
    s32 aimed_at_foe = move == COUNTER || move == STRUGGLE || (move != SOFTBOILED && CanBeMirrored(move));
    s32 side = SideOf(user);

    sSide[side].hit = 0;
    if (move == 0 || move > STRUGGLE || !aimed_at_foe) {
        return;
    }
    sSide[!side].hit = 0;
    if (!Rules_LostTurn(side) && sBattleMoveFailed == 0 &&
        sBattleScene.scene->moveEffectKind != MOVE_PRESENTATION_FAILED &&
        sBattleScene.scene->moveEffectKind != MOVE_PRESENTATION_CONFUSION_SELF_HIT) {
        sSide[!side].hit = move;
        if (!Rules_CalledMove(side)) {
            sSide[!side].taken = move;
        }
    }
}

s32 StatusMoves_HitSinceMoved(const ActivePokemon* pokemon) {
    return sSide[SideOf(&pokemon->state.runtime)].hit;
}

s32 PortRule_MoveToMirror(const BattleMonRuntime* user, const BattleMonRuntime* foe) {
    return RULE_IS(SM_MIRROR_MOVE, IF_NOTHING_HAS_HIT_THE_USER) ? sSide[SideOf(user)].taken : foe->lastMove;
}

// there is a move to copy: whether Mirror Move fails all the same
s32 PortRule_MirrorFails(BattleMonRuntime* user, BattleMonRuntime* foe) {
    if (PortRule_MoveToMirror(user, foe) == STRUGGLE && RULE_IS(SM_MIRROR_STRUGGLE_FREE, NO_IT_FAILS)) {
        return TRUE;
    }
    if (RULE_IS(SM_MIRROR_MOVE, IF_THE_FOE_HAS_NO_LAST_MOVE_OR_THE_USER_KNOWS_THAT_MOVE)) {
        return LastIsCalled(foe) || KnowsMove(user, foe->lastMove);
    }
    if (RULE_IS(SM_MIRROR_MOVE, IF_THE_FOES_LAST_MOVE)) {
        return LastIsCalled(foe) || !CanBeMirrored(foe->lastMove);
    }
    return FALSE;
}

// Mirror Move gets its PP back before the copied move takes one of it
s32 PortRule_MirrorMoveGetsPpBack(s32 move) {
    return move != STRUGGLE || !RULE_IS(SM_MIRROR_STRUGGLE_FREE, YES_FOR_1_PP_OF_MIRROR);
}

// ---- Metronome ----

// move: drawn, neither Metronome nor Struggle. Whether it is drawn again
s32 PortRule_MetronomeRedraws(BattleMonRuntime* user, s32 move) {
    // the first 165 that have since been taken out of the games, without Mirror Move
    static const u8 kGone[] = {
        BARRAGE,     BARRIER,     BIDE,        BONE_CLUB,   BONEMERANG,  BUBBLE,       MOVE_CLAMP,  COMET_PUNCH,
        CONSTRICT,   DIZZY_PUNCH, DOUBLESLAP,  DRAGON_RAGE, EGG_BOMB,    FLASH,        HYPER_FANG,  JUMP_KICK,
        KARATE_CHOP, KINESIS,     LOVELY_KISS, MEDITATE,    PSYWAVE,     RAGE,         RAZOR_WIND,  ROLLING_KICK,
        SHARPEN,     SKULL_BASH,  SONICBOOM,   SPIKE_CANNON, SUBMISSION, TWINEEDLE,
    };
    s32 i;

    if ((move == MIMIC || move == COUNTER) &&
        (RULE_IS(SM_METRONOME_EXCLUDED_MOVES, METRONOME_STRUGGLE_MIMIC_AND_COUNTER) ||
         RULE_IS(SM_METRONOME_EXCLUDED_MOVES, METRONOME_STRUGGLE_MIMIC_COUNTER_MIRROR_MOVE))) {
        return TRUE;
    }
    if ((move == MIRROR_MOVE || move == TRANSFORM) &&
        RULE_IS(SM_METRONOME_EXCLUDED_MOVES, METRONOME_STRUGGLE_MIMIC_COUNTER_MIRROR_MOVE)) {
        return TRUE;
    }
    if (RULE_IS(SM_METRONOME_OWN_MOVES, NO) && KnowsMove(user, move)) {
        return TRUE;
    }
    if (RULE_IS(SM_METRONOME_CUT_MOVES, NO_30_OF_THE_OLD_MOVES)) {
        for (i = 0; i < (s32)sizeof(kGone); i++) {
            if (kGone[i] == move) {
                return TRUE;
            }
        }
    }
    return FALSE;
}

// ---- Mimic ----

// The player is asked only against the computer: between two players it is random
static s32 PlayerPicksMimic(const BattleMonRuntime* user) {
    return RULE_IS(SM_MIMIC_CHOICE_MODES, THE_PLAYER_PICKS_FROM_A_MENU) && !IsCom(user) &&
           IsCom(&sActivePokemon[!SideOf(user)]->state.runtime);
}

// The move to copy: -1 the game draws it, 0 Mimic fails
s32 PortRule_MimicMove(BattleMonRuntime* user, BattleMonRuntime* target) {
    SideMemory* side = &sSide[SideOf(user)];

    if ((RULE_IS(SM_MIMIC_COPIES_ANYTHING, STRUGGLE_MIMIC_AND_TRANSFORM) ||
         RULE_IS(SM_MIMIC_COPIES_ANYTHING, STRUGGLE_MIMIC_AND_METRONOME)) &&
        (user->uniqueStatusFlags & UNIQUE_STATUS_TRANSFORM)) {
        return 0;
    }
    if (RULE_IS(SM_MIMIC_CHOICE_MODES, THE_LAST_MOVE_THE_TARGET_USED)) {
        if (LastIsCalled(target) && RULE_IS(SM_MIMIC_COPIES_ANYTHING, STRUGGLE)) {
            return 0;
        }
        return target->lastMove;
    }
    if (PlayerPicksMimic(user) && side->mimic_pick != 0 && KnowsMove(target, side->mimic_pick)) {
        return side->mimic_pick;
    }
    return -1;
}

s32 PortRule_MimicRefuses(BattleMonRuntime* user, s32 move) {
    if (move == STRUGGLE && (RULE_IS(SM_MIMIC_COPIES_ANYTHING, STRUGGLE) ||
                             RULE_IS(SM_MIMIC_COPIES_ANYTHING, STRUGGLE_MIMIC_AND_TRANSFORM))) {
        return TRUE;
    }
    if (RULE_IS(SM_MIMIC_COPIES_ANYTHING, STRUGGLE_MIMIC_AND_METRONOME) &&
        (move == STRUGGLE || move == MIMIC || move == METRONOME)) {
        return TRUE;
    }
    if (RULE_IS(SM_MIMIC_COPIES_ANYTHING, STRUGGLE_MIMIC_AND_TRANSFORM) &&
        (move == MIMIC || move == TRANSFORM)) {
        return TRUE;
    }
    return RULE_IS(SM_MIMIC_DUPLICATE, NO_IT_FAILS) && KnowsMove(user, move);
}

// The copy is in the slot: its PP
void PortRule_Mimicked(BattleMonRuntime* user, s32 slot, s32 move) {
    if (slot >= 4 || !(RULE_IS(SM_MIMIC_PP, 5_PP) || RULE_IS(SM_MIMIC_PP, THE_FULL_BASE_PP))) {
        return;
    }
    user->pp[slot] = RULE_IS(SM_MIMIC_PP, 5_PP) ? 5 : gMoveData[move - 1].pp;
    sSide[SideOf(user)].own_pp |= 1 << slot;
}

s32 PortRule_SlotHasOwnPp(s32 side, s32 slot) {
    return (sSide[side].own_pp >> slot) & 1;
}

// whether the move menu shows the PP of the Pokémon in battle instead of the party's
s32 PortRule_MenuShowsBattlePp(ActivePokemon* pokemon) {
    return sSide[SideOf(&pokemon->state.runtime)].own_pp != 0;
}

s32 PortRule_MimicNeverMisses(BattleMonRuntime* user) {
    return user->moveCache.moveId == MIMIC && RULE_IS(SM_MIMIC_ACCURACY, NEVER_MISSES);
}

// ---- Mimic's menu ----

// The player confirmed a move. TRUE: it is Mimic, and the menu now asks for the move to copy
s32 PortRule_MimicAsks(ActivePokemon* pokemon) {
    BattleMonRuntime* user = &pokemon->state.runtime;
    SideMemory* side = &sSide[SideOf(user)];

    side->mimic_pick = 0;
    side->picking = pokemon->state.moveIndex < 4 && user->moves[pokemon->state.moveIndex] == MIMIC &&
                    PlayerPicksMimic(user);
    return side->picking;
}

// the order is given with that slot of the other side's moves
s32 PortRule_MimicPick(ActivePokemon* pokemon, s32 slot) {
    SideMemory* side = &sSide[SideOf(&pokemon->state.runtime)];
    s32 move = sActivePokemon[!SideOf(&pokemon->state.runtime)]->state.runtime.moves[slot & 3];

    if (move == 0) {
        return FALSE;
    }
    side->mimic_pick = move;
    side->picking = FALSE;
    pokemon->state.actionDelayTimer = 0;
    pokemon->state.selectedCommandOption = 3;
    pokemon->state.showingCommandOptions = 0;
    return TRUE;
}

// A frame of the move menu. TRUE: it is Mimic's, and this took care of the buttons
s32 PortRule_MimicMenuInput(ActivePokemon* pokemon) {
    static const u16 kButtons[4] = { BTN_CUP, BTN_CRIGHT, BTN_CDOWN, BTN_CLEFT };
    Controller* controller = pokemon->state.controller;
    s32 slot;

    if (!sSide[SideOf(&pokemon->state.runtime)].picking) {
        return FALSE;
    }
    pokemon->state.showingCommandOptions = 1;
    for (slot = 0; slot < 4; slot++) {
        if (BTN_IS_PRESSED(controller, kButtons[slot])) {
            if (PortRule_MimicPick(pokemon, slot)) {
                BattleAnim_PlayMenuConfirmSoundEffect();
            } else {
                BattleAnim_PlayMenuErrorSoundEffect();
            }
            break;
        }
    }
    return TRUE;
}

// the player backed out
void PortRule_MimicMenuClosed(ActivePokemon* pokemon) {
    sSide[SideOf(&pokemon->state.runtime)].picking = FALSE;
}

// whose moves and PP the move menu draws
BattleMonRuntime* PortRule_MoveMenuMoves(ActivePokemon* pokemon) {
    static BattleMonRuntime shown[2];
    BattleMonRuntime* own = &pokemon->state.runtime;
    BattleMonRuntime* foe;
    s32 side = SideOf(own);
    s32 slot;

    if (!sSide[side].picking || pokemon->state.selectedCommandOption != 1) {
        return own;
    }
    foe = &sActivePokemon[!side]->state.runtime;
    shown[side] = *own;
    shown[side].uniqueStatusFlags |= UNIQUE_STATUS_TRANSFORM; // the menu then shows these moves, not the party's
    for (slot = 0; slot < 4; slot++) {
        shown[side].moves[slot] = foe->moves[slot];
        shown[side].pp[slot] = foe->moves[slot] != 0 ? gMoveData[foe->moves[slot] - 1].pp : 0;
    }
    return &shown[side];
}

// ---- Disable ----

// -1: the game draws a slot. -2: Disable fails. Else the slot
s32 PortRule_DisabledMoveSlot(BattleMonRuntime* target) {
    s32 move;
    s32 slot;

    if (!RULE_IS(SM_DISABLE_MOVE_CHOICE, THE_LAST_MOVE_THE_TARGET_USED)) {
        return -1;
    }
    move = LastIsCalled(target) ? sSide[SideOf(target)].own_move : target->lastMove;
    if (move == 0 || move == STRUGGLE) {
        return -2;
    }
    for (slot = 0; slot < 4; slot++) {
        if (target->moves[slot] == move) {
            return slot;
        }
    }
    return -2;
}

s32 PortRule_DisableRefusesEmpty(BattleMonRuntime* target, s32 slot) {
    return RULE_IS(SM_DISABLE_PP_CHECK_SIDE, NO_IT_FAILS_IF_THE_LAST) && (target->pp[slot] & 0x3F) == 0;
}

static s32 DisableCount(s32 roll) {
    if (RULE_IS(SM_DISABLE_DURATION, 1_TO_7_OF_THE_TARGETS)) {
        while ((roll & 7) == 0) {
            roll = Battle_Random();
        }
        return (roll & 7) + 1;
    }
    if (RULE_IS(SM_DISABLE_DURATION, ALWAYS_4_OF_THE_TARGETS_TURNS)) {
        return 5;
    }
    return (roll & 7) + 1;
}

static s32 DisableTicksEveryTurn(void) {
    return RULE_IS(SM_DISABLE_COUNTS_BLOCKED_TURNS, YES_IT_TICKS_AT_THE_END);
}

// The count ticks before the disabled move is tested, so it blocks one action less than it starts at. Where it ticks at
// the end of the turn instead, that is the count, and one more if the target has already acted in this turn.
s32 PortRule_DisableCount(s32 roll) {
    s32 count = DisableCount(roll);

    if (RULE_IS(SM_DISABLE_DURATION, 2_TO_5_TURNS)) { // the turn of its use is one of them, whoever moved first
        return (roll & 3) + 2;
    }
    return DisableTicksEveryTurn() && sActions < 2 ? count - 1 : count;
}

static void SayDisableOver(s32 side) {
    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[side]));
    BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[13], 0xB, Battle_GetActiveMonNickname(sActivePokemon[side]));
}

// Before anything can end the action. TRUE: the count has nothing to do with the action
s32 PortRule_DisableTicksFirst(BattleMonRuntime* user) {
    s32 side = SideOf(user);

    if (!DisableTicksEveryTurn()) {
        return FALSE;
    }
    if (user->disabledMove != 0 && !(user->disabledMoveState & 0xF)) { // it was to block nothing
        user->disabledMoveState = user->disabledMove = 0;
    }
    if (sSide[side].disable_over) {
        sSide[side].disable_over = FALSE;
        SayDisableOver(side);
    }
    return TRUE;
}

// the turn is over
void Rules_DisableTurnEnds(void) {
    s32 side;

    for (side = 0; side < 2 && DisableTicksEveryTurn(); side++) {
        BattleMonRuntime* mon = &sActivePokemon[side]->state.runtime;

        if ((mon->disabledMoveState & 0xF) && !(--mon->disabledMoveState & 0xF)) {
            mon->disabledMoveState = mon->disabledMove = 0;
            sSide[side].disable_over = TRUE;
        }
    }
}

// the disabled move was refused: what becomes of a Bide, rampage, Rage or charge
void PortRule_DisabledMoveRefused(BattleMonRuntime* user) {
    if (RULE_IS(SM_DISABLED_LOCK_SOFTLOCK, THE_TURN_IS_LOST)) {
        user->immobilizedReason &=
            ~(IMMOBILIZED_BIDING | IMMOBILIZED_THRASHING | IMMOBILIZED_CHARGING | IMMOBILIZED_SEMI_INVULNERABLE);
        user->volatileStatusFlags &= ~VOLATILE_STATUS_RAGE;
        user->effectCounter = 0;
    }
}

// ---- moves' data ----

void PortRule_MoveLoaded(BattleMonRuntime* user) {
    s32 move = user->moveCache.moveId;

    if (move == THUNDER_WAVE && RULE_IS(SM_THUNDER_WAVE_ACCURACY, 90)) {
        user->moveCache.accuracy = 229;
    } else if (move == TOXIC && RULE_IS(SM_TOXIC_ACCURACY, 90)) {
        user->moveCache.accuracy = 229;
    } else if (move == DISABLE && RULE_IS(SM_DISABLE_ACCURACY, 100)) {
        user->moveCache.accuracy = 255;
    } else if (move == FLASH && RULE_IS(SM_KINESIS_FLASH_SMOKESCREEN_FLASH, 100)) {
        user->moveCache.accuracy = 255;
    }
}

// ---- stat moves ----

s32 PortRule_OwnStages(s32 move, s32 stages) {
    return (move == MINIMIZE && RULE_IS(SM_MINIMIZE, 2_STAGES)) ? 2 : stages;
}

s32 PortRule_DropStages(s32 move, s32 stages) {
    return (move == STRING_SHOT && RULE_IS(SM_STRING_SHOT, 2_STAGES)) ? 2 : stages;
}

// TRUE: Growth raised Attack and Special here
s32 PortRule_Grew(BattleMonRuntime* user) {
    ActivePokemon* pokemon = sActivePokemon[sBattleScene.scene->actingSide];

    if (user->moveCache.moveId != GROWTH || !RULE_IS(SM_GROWTH_SPECIAL, ATTACK_AND_SPECIAL_ATTACK_BY_1)) {
        return FALSE;
    }
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_SELF_TARGET;
    if (user->statChanges[0] >= 13 && user->statChanges[3] >= 13) {
        sStatCanBeChangedFurther = 0;
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x67);
        return TRUE;
    }
    if (user->statChanges[0] < 13) {
        user->statChanges[0]++;
        BattleEffect_ApplyStatStageMultiplier(&user->modifiedAttack, user->unmodifiedAttack, user->statChanges[0]);
        if (PortRule_RaiseRepeatsBurnCut(TRUE, 0, FALSE)) {
            ApplyBurnAttackCut(pokemon);
        }
    }
    if (user->statChanges[3] < 13) {
        user->statChanges[3]++;
        BattleEffect_ApplyStatStageMultiplier(&user->modifiedSpecial, user->unmodifiedSpecial, user->statChanges[3]);
    }
    PortRule_StatRaised(sActivePokemon[!sBattleScene.scene->actingSide], 0, FALSE);
    Say("PORT_RULE_ATTACK_AND_SPECIAL_ROSE");
    return TRUE;
}

// ---- Conversion ----

static s32 HasType(const BattleMonRuntime* mon, s32 type) {
    return mon->types[0] == type || mon->types[1] == type;
}

static void BecomeType(BattleMonRuntime* mon, s32 type) {
    mon->types[0] = mon->types[1] = type;
    Say("PORT_RULE_TYPE_CHANGED");
}

// TRUE: done here, one way or the other
s32 PortRule_Converted(BattleMonRuntime* user) {
    u8 types[4];
    s32 count = 0;
    s32 slot;

    if (RULE_IS(SM_CONVERSION, BOTH_TYPES_OF_THE_TARGET)) {
        return FALSE;
    }
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_SELF_TARGET;
    for (slot = 0; slot < 4; slot++) {
        if (user->moves[slot] != 0 && !HasType(user, gMoveData[user->moves[slot] - 1].type)) {
            types[count++] = gMoveData[user->moves[slot] - 1].type;
        }
    }
    if (RULE_IS(SM_CONVERSION, THE_TYPE_OF_THE_MOVE)) {
        count = count != 0 && !HasType(user, gMoveData[user->moves[0] - 1].type);
        slot = 0;
    } else if (RULE_IS(SM_CONVERSION, THE_TYPE_OF_A_RANDOM_MOVE)) {
        slot = -1;
    }
    if (count == 0) {
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x37);
    } else {
        BecomeType(user, types[slot < 0 ? Battle_Random() % count : 0]);
    }
    return TRUE;
}

// ---- Mist ----

void PortRule_MistSet(void) {
    if (RULE_IS(SM_MIST_DURATION, THE_WHOLE_SIDE_FOR_5_TURNS)) {
        sSide[sBattleScene.scene->actingSide].mist_turns = 5;
    }
}

s32 PortRule_MistStopsSideEffect(BattleMonRuntime* target) {
    return RULE_IS(SM_MIST_SECONDARY_DROPS, YES_EVERY_DROP_CAUSED) &&
           (target->volatileStatusFlags & VOLATILE_STATUS_MIST);
}

// ---- Haze ----

s32 PortRule_HazeCuresTarget(void) {
    return !RULE_IS(SM_HAZE_TARGET_STATUS, KEPT);
}

s32 PortRule_HazeRemovesDisable(void) {
    return !RULE_IS(SM_HAZE_SCOPE_DISABLE, NO);
}

s32 PortRule_HazeConfusionBit(void) {
    return RULE_IS(SM_HAZE_SCOPE_CONFUSION, NO) ? 0 : IMMOBILIZED_CONFUSED;
}

// kept: the bits of volatileStatusFlags that the game's Haze leaves
s32 PortRule_HazeKeepsVolatile(s32 kept) {
    if (RULE_IS(SEED_CLEARED_BY, HAZE_LEAVES_LEECH_SEED_IN_PLACE)) {
        kept |= VOLATILE_STATUS_LEECH_SEED;
    }
    if (RULE_IS(SM_HAZE_SCOPE_MIST, NO)) {
        kept |= VOLATILE_STATUS_MIST;
    } else {
        sSide[0].mist_turns = sSide[1].mist_turns = 0;
    }
    if (RULE_IS(SM_HAZE_SCOPE_FOCUS_ENERGY, NO)) {
        kept |= VOLATILE_STATUS_FOCUS_ENERGY;
    }
    return kept;
}

// the same for uniqueStatusFlags
s32 PortRule_HazeKeepsUnique(BattleMonRuntime* mon, s32 kept) {
    if (RULE_IS(SM_HAZE_SCOPE_SCREENS, NO)) {
        kept |= UNIQUE_STATUS_REFLECT | UNIQUE_STATUS_LIGHT_SCREEN;
    }
    if (RULE_IS(SM_HAZE_SCOPE_TOXIC_FLAG, NO) && (mon->pendingStatusCondition & STATUS_POISON)) {
        kept |= UNIQUE_STATUS_TOXIC;
    }
    return kept;
}

// after the stats and statuses are reset
void PortRule_HazeDone(void) {
    if (RULE_IS(SM_HAZE_USER_STATUS_KEPT, NO_THE_CUT_STAYS)) {
        s32 i;

        for (i = 0; i < 2; i++) {
            ApplyParalysisSpeedCut(sActivePokemon[i]);
            ApplyBurnAttackCut(sActivePokemon[i]);
        }
    }
}

// ---- Transform ----

s32 PortRule_TransformRefusesTransformed(BattleMonRuntime* user, BattleMonRuntime* target) {
    if (RULE_IS(SM_TRANSFORM_TWICE, IT_FAILS_IF_EITHER_SIDE)) {
        return (user->uniqueStatusFlags | target->uniqueStatusFlags) & UNIQUE_STATUS_TRANSFORM;
    }
    return RULE_IS(SM_TRANSFORM_TWICE, A_TRANSFORMED_TARGET_FAILS_THE_USER) &&
           (target->uniqueStatusFlags & UNIQUE_STATUS_TRANSFORM);
}

s32 PortRule_TransformCopiesDvs(void) {
    return !RULE_IS(SM_TRANSFORM_DVS, NO);
}

// The disabled move of a user that has new moves now. Its state holds the slot, for the menu, and the turns left.
static void CarryDisableOver(BattleMonRuntime* user) {
    s32 ends = RULE_IS(SM_TRANSFORM_DISABLE, DISABLE_ENDS);
    s32 slot;

    if (user->disabledMove == 0 || !(ends || RULE_IS(SM_TRANSFORM_DISABLE, ONLY_THE_SAME_MOVE))) {
        return;
    }
    for (slot = 0; slot < 4 && !ends; slot++) {
        if (user->moves[slot] == user->disabledMove) {
            user->disabledMoveState = (slot << 4) | (user->disabledMoveState & 0xF);
            return;
        }
    }
    user->disabledMoveState = user->disabledMove = 0;
}

// everything is copied
void PortRule_TransformCopied(BattleMonRuntime* user, BattleMonRuntime* target) {
    ActivePokemon* pokemon = sActivePokemon[SideOf(user)];

    sSide[SideOf(user)].own_pp = 0;
    CarryDisableOver(user);
    if (RULE_IS(SM_TRANSFORM_FOCUS_ENERGY, YES)) {
        user->volatileStatusFlags &= ~VOLATILE_STATUS_FOCUS_ENERGY;
        user->volatileStatusFlags |= target->volatileStatusFlags & VOLATILE_STATUS_FOCUS_ENERGY;
    }
    if (RULE_IS(SM_TRANSFORM_STAT_CUTS, NO)) {
        BattleEffect_ApplyStatStageMultiplier(&user->modifiedAttack, user->unmodifiedAttack, user->statChanges[0]);
        BattleEffect_ApplyStatStageMultiplier(&user->modifiedDefense, user->unmodifiedDefense, user->statChanges[1]);
        BattleEffect_ApplyStatStageMultiplier(&user->modifiedSpeed, user->unmodifiedSpeed, user->statChanges[2]);
        BattleEffect_ApplyStatStageMultiplier(&user->modifiedSpecial, user->unmodifiedSpecial, user->statChanges[3]);
        ApplyParalysisSpeedCut(pokemon);
        ApplyBurnAttackCut(pokemon);
    }
}
