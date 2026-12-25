// What has happened in this battle and the games remember differently: who did the last damage, who lost a turn, which
// move was called. Counter (counter.c), Bide (bide.c) and others ask it.
#include "rule_answers.h"

#define NOBODY 2

static struct {
    s32 turn;
    s32 serial;
    u8 side;
    u8 self_hit;
    u8 drained;
    u16 drain_full;
    u16 drain_left;
    s32 strikes_total; // of a multi-hit move, if that was the last damage
    s32 last_strike;
} sDamage;

static s32 sHitTurn[2];
static s32 sLostTurn[2];
static s32 sSubstituteHp; // of the target, before the hit
static s32 sSubstituteLost;

void Rules_Reset(void) {
    s32 side;

    bzero(&sDamage, sizeof(sDamage));
    sDamage.side = NOBODY;
    for (side = 0; side < 2; side++) {
        sHitTurn[side] = sLostTurn[side] = -1;
        Rules_BideReset(side);
        Rules_RageReset(side);
    }
    sSubstituteHp = sSubstituteLost = -1;
    Rules_RecoilReset();
}

s32 Rules_Turn(void) {
    return sDamage.turn;
}

s32 Rules_HitThisTurn(s32 side) {
    return sHitTurn[side] == sDamage.turn;
}

s32 Rules_LostTurn(s32 side) {
    return sLostTurn[side] == sDamage.turn;
}

s32 Rules_DamageSide(void) {
    return sDamage.side;
}

s32 Rules_DamageIsSelfHit(void) {
    return sDamage.self_hit;
}

s32 Rules_DamageSerial(void) {
    return sDamage.serial;
}

s32 Rules_FullDamage(s32 damage) {
    return (sDamage.drained && damage == sDamage.drain_left) ? sDamage.drain_full : damage;
}

// The game remembers the total of a multi-hit move. Counter and Bide may see its last strike instead.
s32 Rules_LastStrike(s32 damage) {
    return (damage != 0 && damage == sDamage.strikes_total) ? sDamage.last_strike : damage;
}

s32 Rules_SubstituteLost(void) {
    return sSubstituteLost;
}

// a turn begins, with moves or with a switch
void Rules_MemoryTurn(void) {
    sDamage.turn++;
}

// one side's action begins
void Rules_MemoryAction(void) {
    sSubstituteHp = sSubstituteLost = -1;
    Rules_RecoilNewAction();
    Rules_ResidualShowBegins();
}

// a Pokémon comes in
void PortRule_Entered(s32 side) {
    Rules_BideReset(side);
    Rules_RageReset(side);
}

// a move newly chosen is about to be used
void PortRule_MoveBegins(BattleMonRuntime* user) {
    Rules_MoveChosen(user);
    Rules_RageMoveBegins(user);
}

// around Battle_ApplyDamage of an attack. damage: afterwards, cut to the Pokémon's HP
void PortRule_HitBegins(BattleMonRuntime* target) {
    sSubstituteHp = (target->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE) ? target->substituteHp : -1;
}

void PortRule_HitDone(BattleMonRuntime* user, BattleMonRuntime* target, s32 damage) {
    sSubstituteLost = sSubstituteHp < 0 ? -1 : damage < sSubstituteHp ? damage : sSubstituteHp;
    if (damage == 0) {
        return;
    }
    sDamage.side = SideOf(user);
    sDamage.self_hit = sDamage.drained = FALSE;
    sDamage.strikes_total = 0;
    sDamage.serial++;
    sHitTurn[sDamage.side] = sDamage.turn;
    Rules_BideReceived(target, damage);
}

// a confused Pokémon is about to hurt itself
void PortRule_SelfHit(BattleMonRuntime* hurt) {
    sDamage.side = SideOf(hurt);
    sDamage.self_hit = TRUE;
    sDamage.drained = FALSE;
    sDamage.strikes_total = 0;
    sDamage.serial++;
}

// a multi-hit move has ended: the damage the game remembers
s32 PortRule_DamageOfStrikes(s32 total, s32 last) {
    sDamage.strikes_total = total;
    sDamage.last_strike = last;
    return total;
}

// a drain move has taken full and halved the last damage to left
void PortRule_Drained(BattleMonRuntime* target, s32 full, s32 left) {
    sDamage.drained = TRUE;
    sDamage.drain_full = full;
    sDamage.drain_left = left;
    if (!RULE_IS(BIDE_COUNTS_OPPONENT_DRAIN_HALVED, ALL_OF_IT)) {
        Rules_BideDrained(target, full - left);
    }
}

// The computer weighs its moves in its own move data, so one that then can't act holds the last one it looked at, for
// Counter to judge
static void LoadLastMoveLookedAt(BattleMonRuntime* mon) {
    s32 slot;

    if ((mon->immobilizedReason & (IMMOBILIZED_BIDING | IMMOBILIZED_ACTION_LOCKED | IMMOBILIZED_TRAPPING)) ||
        (mon->volatileStatusFlags & VOLATILE_STATUS_RAGE)) {
        return;
    }
    for (slot = 3; slot >= 0; slot--) {
        s32 move = mon->moves[slot];

        if (move >= POUND && move <= STRUGGLE) {
            mon->moveCache.moveId = move;
            mon->moveCache.power = gMoveData[move - 1].power;
            mon->moveCache.type = gMoveData[move - 1].type;
            return;
        }
    }
}

// after the game has checked whether the Pokémon can act. result: Battle_CheckMonCanAct's, presentation: what it shows
void PortRule_ActionChecked(BattleMonRuntime* user, s32 result, s32 presentation) {
    s32 side = SideOf(user);

    if (result != 0 || (presentation != MOVE_PRESENTATION_UNABLE_TO_ACT &&
                        presentation != MOVE_PRESENTATION_FULL_PARALYSIS && presentation != MOVE_PRESENTATION_NO_ACTION)) {
        return;
    }
    sLostTurn[side] = sDamage.turn;
    if (RULE_IS(BIDE_INTERRUPTED_BY, ANY_LOST_TURN_INCLUDING_SLEEP_FREEZE) &&
        (user->immobilizedReason & IMMOBILIZED_BIDING)) {
        user->immobilizedReason &= ~IMMOBILIZED_BIDING;
        user->effectCounter = 0;
    }
    if (presentation != MOVE_PRESENTATION_NO_ACTION && IsCom(user) &&
        RULE_IS(COUNTER_AI_SCAN_CLOBBERS_MOVE, THE_LAST_MOVE_THE_COM_LOOKED)) {
        LoadLastMoveLookedAt(user);
    }
}
