// The memory of damage (sBattleDamage and what some games keep beside it), which Counter and Bide read.
#include "rule_answers.h"

static s32 sTurn;
static struct {
    s32 turn;     // when the foe last hit
    u16 hit;      // the last physical hit
    u16 for_bide; // everything the foe's moves did since it was last counted
} sTaken[2];

static s32 SideOf(const BattleMonRuntime* mon) {
    return mon == &sActivePokemon[1]->state.runtime;
}

void Rules_DamageReset(void) {
    sTurn = 0;
    sTaken[0].turn = sTaken[1].turn = -1;
    sTaken[0].for_bide = sTaken[1].for_bide = 0;
}

static s32 ClearedEachTurn(void) {
    return RULE_IS(DMG_LAST_DAMAGE_SHARED, SHARED_CLEARED_EACH_TURN) ||
           RULE_IS(DMG_LAST_DAMAGE_CLEARED_BY_STATUS_MOVES, START_OF_EACH_TURN_AND_EVERY);
}

void PortRule_DamageTurn(void) {
    sTurn++;
    if (ClearedEachTurn()) {
        sBattleDamage = 0;
    }
}

// a foe's move is about to take damage HP from the target
void PortRule_DamageTaken(const BattleMonRuntime* target, s32 damage) {
    s32 side = SideOf(target);
    s32 effect = sBattleScene.scene->moveEffectKind;

    if (effect == MOVE_PRESENTATION_CONFUSION_SELF_HIT || effect == MOVE_PRESENTATION_JUMP_KICK_CRASH) {
        return;
    }
    // Gen 2's Bide adds what the move would have done, the later one what it did
    if (RULE_IS(DMG_OVERKILL_TRIMMED, HP_REALLY_LOST_ALSO_AGAINST) && damage > target->displayHp) {
        damage = target->displayHp;
    }
    sTaken[side].for_bide += damage;
    if (!PortRule_AttackIsSpecial()) {
        sTaken[side].turn = sTurn;
        sTaken[side].hit = damage > target->displayHp ? target->displayHp : damage;
    }
}

// after a hit on a Substitute. hp: what the Substitute had
s32 PortRule_DamageAfterSubstitute(s32 damage, s32 hp) {
    if (RULE_IS(DMG_OVERKILL_TRIMMED, HP_REALLY_LOST_AND_0_AFTER)) {
        return 0;
    }
    if (RULE_IS(DMG_OVERKILL_TRIMMED, HP_REALLY_LOST_ALSO_AGAINST) && damage > hp) {
        return hp;
    }
    return damage;
}

// what Counter doubles
s32 PortRule_CounterSees(const BattleMonRuntime* user, s32 last) {
    s32 side = SideOf(user);

    if (!RULE_IS(DMG_LAST_DAMAGE_SHARED, PER_POKEMON)) {
        return last;
    }
    return sTaken[side].turn == sTurn ? sTaken[side].hit : 0;
}

// what a storing Bide adds. Where the shared value does not last, it keeps a sum of its own.
s32 PortRule_BideSees(const BattleMonRuntime* user, s32 last) {
    s32 side = SideOf(user);
    s32 sum = sTaken[side].for_bide;

    sTaken[side].for_bide = 0;
    return (RULE_IS(DMG_LAST_DAMAGE_SHARED, PER_POKEMON) || ClearedEachTurn()) ? sum : last;
}

// Bide starts, or a Pokémon comes in: nothing is stored yet
void PortRule_BideStarts(const BattleMonRuntime* user) {
    sTaken[SideOf(user)].for_bide = 0;
}

// a move's damage is about to be calculated. Gen 2 does not forget for a status move.
u16 PortRule_DamageBeforeMove(u16 last, s32 power) {
    return (power == 0 && RULE_IS(DMG_LAST_DAMAGE_CLEARED_BY_STATUS_MOVES, START_OF_EACH_TURN_AND_EVERY)) ? last : 0;
}

s32 PortRule_BlockedTurnForgets(void) {
    return RULE_IS(DMG_LAST_DAMAGE_CLEARED_BY_STATUS_MOVES, START_OF_EACH_TURN_AND_EVERY);
}

// a move missed
s32 PortRule_MissKeepsDamage(s32 effect) {
    return effect == 0x2D && RULE_IS(ACC_MISS_ANIMATION_OR_DAMAGE_CALC, 0_EXCEPT_FOR_JUMP_KICK);
}
