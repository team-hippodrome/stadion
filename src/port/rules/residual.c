// The damage after a move: poison, burns and Leech Seed (Battle_ApplyResidualEffects, Haze, and the two presentations
// of it). Some games do it after each action, some for both sides when the turn ends.
#include "rule_answers.h"

#define BOTH 0
#define SEED 1
#define POISON 2
#define POISONED_OR_BURNED 0x18

void Port_XcheckBattleEvent(const char* name);

static struct {
    s32 pending; // the turn's end has not been dealt with
    s32 next;    // of the four steps of it
    s32 step;    // the one being shown, BOTH: none
    s32 seed_shown;
} sEnd;

void Rules_ResidualReset(void) {
    bzero(&sEnd, sizeof(sEnd));
}

s32 PortRule_ResidualsAtTurnEnd(void) {
    return RULE_IS(SEED_ORDER_VS_OWN_STATUS, AT_THE_END_OF_THE_TURN);
}

void Rules_ResidualTurnBegins(void) {
    sEnd.pending = PortRule_ResidualsAtTurnEnd();
    sEnd.next = 0;
    sEnd.step = BOTH;
}

s32 PortRule_SeedShare(s32 max_hp) {
    s32 share = max_hp >> (RULE_IS(SEED_FRACTION, 1_8_OF_MAXIMUM_HP) ? 3 : 4);

    return (share == 0 && !RULE_IS(PSN_MIN_RESIDUAL_ZERO, CAN_BE_0)) ? 1 : share;
}

s32 PortRule_SeedUsesToxic(void) {
    return !RULE_IS(SEED_TOXIC_INTERACTION, NO_LEECH_SEED_ALWAYS_DRAINS);
}

// the volatile states that Haze leaves beyond the game's own
s32 PortRule_HazeKeeps(void) {
    return RULE_IS(SEED_CLEARED_BY, HAZE_LEAVES_LEECH_SEED_IN_PLACE) ? VOLATILE_STATUS_LEECH_SEED : 0;
}

// within one action, the seed before the poison
static s32 SeedFirst(const BattleMonRuntime* mon) {
    return sEnd.step == BOTH && (mon->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED) &&
           (mon->pendingStatusCondition & POISONED_OR_BURNED) &&
           RULE_IS(SEED_ROUNDING_AND_ORDER, LEECH_SEED_FIRST_THEN_POISON);
}

// whether this time deals with that kind
s32 PortRule_ResidualHas(s32 kind) {
    return sEnd.step == BOTH || sEnd.step == kind;
}

s32 PortRule_InTurnEndStep(void) {
    return sEnd.step != BOTH;
}

void PortRule_PoisonDamage(void) {
    if (!SeedFirst(sBattleUser)) {
        Battle_ApplyPoisonOrBurnDamage();
    }
}

// The game keeps the HP after poison in unk_0E and after the seed in unk_10. Seed first: poison works on unk_10.
void PortRule_SeedDamage(void) {
    u16 current = sBattleUser->currentHp;
    u16 seeded;

    if (!SeedFirst(sBattleUser)) {
        Battle_ApplyLeechSeedDamage();
        return;
    }
    sBattleUser->unk_10 = current != 0xFFFF ? current : sBattleUser->displayHp;
    Battle_ApplyLeechSeedDamage();
    seeded = sBattleUser->unk_10;
    sBattleUser->currentHp = seeded;
    Battle_ApplyPoisonOrBurnDamage();
    sBattleUser->currentHp = current;
    sBattleUser->unk_10 = seeded;
    sBattleTarget->unk_0E = sBattleTarget->unk_10;
}

// The presentation: whether the poison or burn is shown now, and Leech Seed after it
s32 PortRule_PoisonIsShown(BattleMonRuntime* mon) {
    return (mon->pendingStatusCondition & POISONED_OR_BURNED) && sEnd.step != SEED &&
           !(SeedFirst(mon) && !sEnd.seed_shown);
}

s32 PortRule_SeedFollowsPoison(BattleMonRuntime* mon) {
    return (mon->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED) && sEnd.step != POISON && !SeedFirst(mon);
}

// Leech Seed has been shown: whether the poison or burn comes now
s32 PortRule_PoisonFollowsSeed(BattleMonRuntime* mon) {
    if (!SeedFirst(mon) || sEnd.seed_shown || mon->displayHp == 0) {
        return FALSE;
    }
    sEnd.seed_shown = TRUE;
    return TRUE;
}

void PortRule_ResidualShowBegins(void) {
    sEnd.seed_shown = FALSE;
}

// after the action, for a game that waits: nothing has changed yet
void PortRule_ResidualPutOff(void) {
    sBattleUser->unk_0E = sBattleUser->unk_10 = sBattleUser->displayHp;
}

static void RunStep(s32 side, s32 kind) {
    ActivePokemon* active = sActivePokemon[side];
    BattleMonRuntime* user = &active->state.runtime;
    BattleMonRuntime* target = &sActivePokemon[!side]->state.runtime;

    sEnd.step = kind;
    sEnd.seed_shown = FALSE;
    sBattleScene.scene->actingSide = side;
    sBattleScene.scene->actionPass = BATTLE_ACTION_SECOND;
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_NORMAL;
    sBattleScene.scene->hitReactionKind = BATTLE_HIT_REACTION_NONE;
    sBattleScene.scene->rageFollowupPhase = 0;
    Battle_ClearAllMessageQueues();
    Battle_StoreMajorStatus(sActivePokemon[0]);
    Battle_StoreMajorStatus(sActivePokemon[1]);
    user->currentHp = target->currentHp = 0xFFFF;
    user->unk_0E = user->unk_10 = user->displayHp;
    target->unk_0E = target->unk_10 = target->displayHp;
    sBattleUser = user;
    sBattleTarget = target;
    Battle_ApplyResidualEffects();
    if (kind == POISON && user->unk_0E == 0) {
        Battle_CheckDefeatAtStatusHp(active);
    } else if (kind == SEED && user->unk_10 == 0) {
        Battle_CheckDefeatAtSeedHp(active);
    }
    Port_XcheckBattleEvent("resolved");
    sBattleScene.scene->phase = BATTLE_PHASE_RESIDUAL_WITHOUT_MOVE;
    sBattleScene.scene->phaseStep = 0;
}

// The turn is over: whether one more piece of its end is shown first. Leech Seed for both sides, faster first, before
// poison and burns. Where poison comes first for a Pokémon that has both, the seeded ones are poisoned before that.
s32 PortRule_TurnEndStep(void) {
    s32 faster;
    s32 poison_first;

    if (!sEnd.pending) {
        sEnd.step = BOTH;
        return FALSE;
    }
    faster = sActivePokemon[1]->state.runtime.modifiedSpeed > sActivePokemon[0]->state.runtime.modifiedSpeed;
    poison_first = !RULE_IS(SEED_ROUNDING_AND_ORDER, LEECH_SEED_FIRST_THEN_POISON);
    while (sEnd.next < 6) {
        s32 round = sEnd.next / 2; // poison of the seeded, Leech Seed, the other poison
        s32 side = faster ^ (sEnd.next & 1);
        BattleMonRuntime* mon = &sActivePokemon[side]->state.runtime;
        s32 seeded = (mon->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED) != 0;
        s32 poisoned = (mon->pendingStatusCondition & POISONED_OR_BURNED) != 0;
        s32 due = round == 1 ? seeded && sActivePokemon[!side]->state.runtime.displayHp != 0
                             : poisoned && (round == 0) == (poison_first && seeded);

        sEnd.next++;
        if (due && mon->displayHp != 0) {
            RunStep(side, round == 1 ? SEED : POISON);
            return TRUE;
        }
    }
    sEnd.pending = FALSE;
    sEnd.step = BOTH;
    return FALSE;
}
