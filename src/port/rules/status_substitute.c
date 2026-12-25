// More of what a Substitute does (substitute.c): what gets past it, and what its breaking leaves in place.
#include "rule_answers.h"
#include "src/text_system.h"

static u8 sDollTookHit;  // the last damage went to a Substitute
static const BattleMonRuntime* sHurt; // whom the last damage was for
static u16 sDollAbsorbed; // and this much of it, up to the HP the doll had

// sBattleDamage is about to be taken by hurt or by its Substitute
void PortRule_NoteDamage(BattleMonRuntime* hurt, s32 damage) {
    sHurt = hurt;
    sDollTookHit = (hurt->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE) != 0;
    sDollAbsorbed = sDollTookHit ? (damage < hurt->substituteHp ? damage : hurt->substituteHp) : 0;
}

s32 PortRule_SubstituteBreaks(s32 doll_hp, s32 damage) {
    if (RULE_IS(SUB_ZERO_HP_SURVIVES, YES_IT_BREAKS)) {
        return damage != 0 && damage >= doll_hp;
    }
    return damage > doll_hp;
}

// Counter after a hit on a Substitute
s32 Rules_CounterFindsNothing(void) {
    return sDollTookHit && RULE_IS(SUB_COUNTER_INTERACTION_COUNTER, NO_COUNTER_FAILS);
}

s32 Rules_BideStoresNothing(const BattleMonRuntime* bider) {
    return sDollTookHit && sHurt == bider && RULE_IS(SUB_COUNTER_INTERACTION_BIDE, NO_NOTHING_IS_STORED);
}

// what a draining move halves. From a doll it is what the doll lost, and the half is rounded up
s32 PortRule_DrainedDamage(BattleMonRuntime* user, s32 damage) {
    s32 always = (user->moveCache.effect == EFFECT_DREAM_EATER) ? RULE_IS(SUB_BLOCKS_DREAM_EATER, IT_HITS_AND_ALWAYS_HEALS)
                                                                 : RULE_IS(SUB_BLOCKS_DRAIN, ALWAYS_HEAL);

    return (sDollTookHit && always) ? sDollAbsorbed + (sDollAbsorbed & 1) : damage;
}

static s32 IsMultiHit(s32 effect) {
    return effect == EFFECT_TWO_TO_FIVE_ATTACKS || effect == EFFECT_ATTACK_TWICE || effect == EFFECT_TWINEEDLE;
}

// The first strike of a multi-hit move breaks the doll: its count is not set up yet
static s32 FirstStrikeGoesOn(BattleMonRuntime* user) {
    return IsMultiHit(user->moveCache.effect) && !(user->immobilizedReason & IMMOBILIZED_MULTI_HIT) &&
           RULE_IS(SUB_BREAK_ENDS_MULTIHIT, YES_THE_REMAINING_STRIKES_HIT);
}

// whether a two-to-five hit move is cut to the strike that broke the doll
s32 PortRule_BreakCutsStrikes(BattleMonRuntime* user) {
    return PortRule_BrokenSubstituteEndsMultiHit() && user->moveCache.effect == EFFECT_TWO_TO_FIVE_ATTACKS &&
           !FirstStrikeGoesOn(user);
}

// the move ends after this strike: which count is announced
void PortRule_CutStrikes(BattleMonRuntime* user) {
    if (RULE_IS(SUB_BREAK_MESSAGE_MULTIHIT, THE_REAL_NUMBER_OF_STRIKES)) {
        user->effectCounter -= user->effectTurnsLeft - 1;
    }
    user->effectTurnsLeft = 1;
}

// A broken doll cancels the rest of the move's effect: whether this one stays
s32 PortRule_EffectSurvivesBreak(BattleMonRuntime* user) {
    s32 effect = user->moveCache.effect;

    if (effect == EFFECT_EXPLODE) {
        return !PortRule_BrokenSubstituteSavesExploder();
    }
    if (FirstStrikeGoesOn(user)) {
        return TRUE;
    }
    if (effect == EFFECT_RAGE) {
        return RULE_IS(SUB_BREAK_NULLIFIES_SIDE_EFFECTS_RAGE_START, YES_RAGE_IS_ACTIVE);
    }
    if (effect == EFFECT_TRAPPING) {
        return RULE_IS(SUB_TRAPPING, ONLY_IF_THE_HIT_BREAKS);
    }
    if (effect == EFFECT_DRAIN_HP) {
        return !RULE_IS(SUB_BLOCKS_DRAIN, HEAL_UNLESS_IT_BREAKS); // (always missing, it breaks nothing)
    }
    if (effect == EFFECT_DREAM_EATER) {
        return !RULE_IS(SUB_BLOCKS_DREAM_EATER, IT_HITS_AND_HEALS_UNLESS);
    }
    if (user->moveCache.moveId == ACID || user->moveCache.moveId == TRI_ATTACK) {
        return RULE_IS(SEC_SHEER_STATUS_ON_SUB_BREAK, NO_EXCEPT_FOR_ACID_AND_TRI);
    }
    if (effect == EFFECT_TWINEEDLE) {
        return RULE_IS(MULTI_TWINEEDLE_SUB_BREAK, YES_WITH_THE_STRIKE_AFTER);
    }
    if (effect == EFFECT_RECOIL) {
        return !RULE_IS(RECOIL_AFTER_SUB_UNCAPPED, FROM_THE_FULL_COMPUTED_DAMAGE_NONE);
    }
    return FALSE;
}

// whether a sound move goes past the doll, in the rules where the kind of effect has its own switch
s32 PortRule_SoundPassesSubstitute(BattleMonRuntime* user) {
    switch (user->moveCache.moveId) {
        case GROWL:
        case SCREECH:
            return RULE_IS(SUB_BLOCKS_STAT_DROPS, A_SUBSTITUTE_BLOCKS_ALL_BUT_SOUND);
        case SUPERSONIC:
            return RULE_IS(SUB_BLOCKS_STATUS_CONFUSION, CONFUSE_RAY_FAILS_SUPERSONIC_WORKS);
        case SING:
            return RULE_IS(SUB_BLOCKS_STATUS_SLEEP, YES_EXCEPT_SING);
    }
    return FALSE;
}
