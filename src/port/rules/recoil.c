// What a move costs or gives its user: recoil, Jump Kick's crash, draining and healing (BattleEffect_Recoil,
// Battle_QueueMoveFailureAndApplyRecoil, BattleEffect_DrainHP, BattleEffect_Heal).
#include "rule_answers.h"

static s32 sRecoilAfterKnockout;
static s32 sDamageOfFailedMove;
static s32 sImmune; // a type chart row of the move in use multiplies by 0
static u8 sRestSleep[2][8]; // by party slot: asleep from Rest

void Rules_RecoilReset(void) {
    bzero(sRestSleep, sizeof(sRestSleep));
    Rules_RecoilNewAction();
}

void Rules_RecoilNewAction(void) {
    sRecoilAfterKnockout = FALSE;
    sDamageOfFailedMove = 0;
    sImmune = FALSE;
}

static s32 AtLeast1(s32 amount) {
    return amount == 0 ? 1 : amount;
}

s32 PortRule_RecoilDamage(BattleMonRuntime* user, s32 damage) {
    s32 struggle = user->moveCache.moveId == STRUGGLE;
    s32 num = 1;
    s32 den = 4;

    if (struggle && RULE_IS(RECOIL_STRUGGLE, A_QUARTER_OF_THE_USERS_MAXIMUM)) {
        return AtLeast1((user->maxHp + 2) / 4);
    }
    if (Rules_SubstituteLost() >= 0) {
        if (RULE_IS(RECOIL_AFTER_SUB_UNCAPPED, ALWAYS_1_HP)) {
            return 1;
        }
        if (RULE_IS(RECOIL_AFTER_SUB_UNCAPPED, FROM_THE_HP_THE_SUBSTITUTE_REALLY)) {
            damage = Rules_SubstituteLost();
        }
    }
    if (struggle) {
        return AtLeast1(damage >> (RULE_IS(RECOIL_STRUGGLE, A_QUARTER_OF_THE_DAMAGE_DEALT) ? 2 : 1));
    }
    if (user->moveCache.moveId == DOUBLE_EDGE && RULE_IS(RECOIL_FRACTION_TAKE_DOWN_ETC_DOUBLE_EDGE, ONE_THIRD_33)) {
        num = 33;
        den = 100;
    }
    if (RULE_IS(RECOIL_FRACTION_TAKE_DOWN_ETC_ROUNDING, TO_THE_NEAREST_HALF_UP_MINIMUM)) {
        return AtLeast1((damage * num * 2 + den) / (den * 2));
    }
    return AtLeast1(damage * num / den);
}

static s32 HasOthers(const BattleMonRuntime* mon) {
    ActivePokemon* active = sActivePokemon[SideOf(mon)];
    s32 hp = 0;
    s32 i;

    for (i = 0; i < BattleScene_GetTeamMemberTeamSize(active); i++) {
        if (i != active->state.rosterIndex) {
            hp += active->teamRoster->pokemonPicked[i].hp;
        }
    }
    if (active->sessionTeams->tagTeamSize == 2) {
        for (i = 0; i < BattleScene_GetPartnerTeamSize(active); i++) {
            hp += active->sessionTeams->tagTeamMember[!active->state.teamMemberIndex]->pokemonPicked[i].hp;
        }
    }
    return hp != 0;
}

// the recoil is worked out: whether it is taken although the target has fainted
void PortRule_RecoilStaged(BattleMonRuntime* target) {
    sRecoilAfterKnockout = target->displayHp == 0 &&
                           (RULE_IS(RECOIL_KO_TIMING, YES_ALWAYS) ||
                            (RULE_IS(RECOIL_KO_TIMING, YES_EXCEPT_ON_THE_KNOCKOUT) && HasOthers(target)));
}

// the game looks for the user's fainting only while both stand
s32 PortRule_RecoilKnocksUserOut(BattleMonRuntime* user) {
    return sRecoilAfterKnockout && user->currentHp == 0 && user->displayHp != 0;
}

s32 PortRule_RecoilShownAfterKnockout(s32 presentation) {
    return sRecoilAfterKnockout && presentation == MOVE_PRESENTATION_RECOIL;
}

// MarkAttackFailed, before it forgets the damage
void PortRule_AttackFailed(s32 damage) {
    sDamageOfFailedMove = damage;
}

// the damage step has looked at the types
void Rules_TypesChecked(s32 immune) {
    sImmune = immune;
}

s32 Rules_TargetIsImmune(void) {
    return sImmune;
}

s32 PortRule_CrashHappens(void) {
    return !sImmune || !RULE_IS(CRASH_JUMP_KICK_ON_IMMUNITY, NO);
}

s32 PortRule_CrashDamage(BattleMonRuntime* user, s32 games_own) {
    if (RULE_IS(CRASH_JUMP_KICK_AMOUNT, AN_EIGHTH_OF_THE_DAMAGE)) {
        return AtLeast1(sDamageOfFailedMove >> 3);
    }
    if (RULE_IS(CRASH_JUMP_KICK_AMOUNT, HALF_THE_DAMAGE)) {
        s32 most = sBattleTarget->maxHp / 2;

        return AtLeast1(sDamageOfFailedMove / 2 < most ? sDamageOfFailedMove / 2 : most);
    }
    if (RULE_IS(CRASH_JUMP_KICK_AMOUNT, HALF_THE_USERS_MAXIMUM_HP)) {
        return AtLeast1(user->maxHp / 2);
    }
    return games_own;
}

// a drain move's damage is halved where it lies
s32 PortRule_DrainHalf(s32 damage) {
    if (RULE_IS(DRAIN_FRACTION_AND_ROUNDING, HALF_THE_DAMAGE_ROUNDED)) {
        damage++;
    }
    return AtLeast1(damage / 2);
}

s32 PortRule_DrainHeal(BattleMonRuntime* user, s32 damage, s32 half) {
    if (damage <= 1 && user->moveCache.effect == EFFECT_DREAM_EATER &&
        RULE_IS(DRAIN_HEAL_MIN_ONE_NO_DAMAGE, 1_HP_BUT_NOTHING_FOR_DREAM)) {
        return 0;
    }
    return half;
}

s32 PortRule_RecoverAmount(BattleMonRuntime* user, s32 games_own) {
    return RULE_IS(HEAL_AMOUNTS, HALF_OF_MAXIMUM_HP_ROUNDED_HALF) ? (user->maxHp + 1) / 2 : games_own;
}

// Rest's sleep counter. slot: of the party, as the game counts it
s32 PortRule_RestTurns(BattleMonRuntime* user, s32 slot) {
    sRestSleep[SideOf(user)][slot] = TRUE;
    return (RULE_IS(HEAL_REST_DETAILS, ASLEEP_FOR_TWO_TURNS_WAKES) || Rules_WakerMoves()) ? 3 : 2;
}

// a sleep move has landed
void PortRule_SleptByMove(BattleMonRuntime* target, s32 slot) {
    sRestSleep[SideOf(target)][slot] = FALSE;
}

// whether the Pokémon that just woke up acts at once
s32 PortRule_ActsOnWaking(BattleMonRuntime* user, s32 slot) {
    s32 rested = sRestSleep[SideOf(user)][slot];

    sRestSleep[SideOf(user)][slot] = FALSE;
    return Rules_WakerMoves() || (rested && RULE_IS(HEAL_REST_DETAILS, ASLEEP_FOR_TWO_TURNS_WAKES));
}
