// Substitute: what breaking it ends (Battle_ApplyDamage) and what it keeps out (HandleMoveEffectFlags).
#include "rule_answers.h"
#include "src/text_system.h"

s32 PortRule_BrokenSubstituteEndsMultiHit(void) {
    return !RULE_IS(MULTI_SUB_BREAK_MID, STRIKES_GO_ON);
}

s32 PortRule_BrokenSubstituteSavesExploder(void) {
    return RULE_IS(EXPLOSION_ON_MISS, SURVIVES_BREAKING_SUBSTITUTE);
}

s32 PortRule_SubstituteStops(s32 effect, s32 games_own) {
    switch (effect) {
        case EFFECT_SLEEP:
            return !RULE_IS(SUB_BLOCKS_STATUS_SLEEP, WORKS) && !PortRule_SoundPassesSubstitute(sBattleUser);
        case EFFECT_PARALYZE:
            return !RULE_IS(SUB_BLOCKS_STATUS_PARALYSIS, WORKS);
        case EFFECT_LEECH_SEED:
            return !RULE_IS(SUB_BLOCKS_LEECH_SEED, WORKS);
        case EFFECT_DISABLE:
            return !RULE_IS(SM_DISABLE_BLOCKED_BY_SUB, WORKS);
    }
    return games_own;
}

s32 PortRule_SubstituteStopsConfusionChance(void) {
    return !RULE_IS(SUB_BLOCKS_SECONDARY, ALL_EXCEPT_THE_CHANCE_TO_CONFUSE);
}

s32 PortRule_SubstituteCostsTooMuch(s32 cost, s32 hp) {
    return RULE_IS(SUB_HP_25_PERCENT_FAINT, YES_AND_THE_USER_DROPS) ? cost > hp : cost >= hp;
}

// Absorb and its like, and Dream Eater. Once they hit, breaking the Substitute ends their effect like any other's.
s32 PortRule_SubstituteStopsDrain(s32 effect) {
    if (effect == EFFECT_DREAM_EATER) {
        return RULE_IS(SUB_BLOCKS_DREAM_EATER, IT_ALWAYS_MISSES);
    }
    return effect == EFFECT_DRAIN_HP && RULE_IS(SUB_BLOCKS_DRAIN, ALWAYS_MISS);
}

#define MSG_TOOK_DAMAGE 0x2B // "The substitute took damage for ..."
#define MSG_BROKE 0x2C

// A Pokémon with a Substitute hurts itself, and the other side's Substitute pays, even one that isn't there: then an
// old number shrinks and nobody loses HP.
static void HurtOthersSubstitute(BattleMonRuntime* hurt, BattleMonRuntime* other) {
    s32 side = other == &sActivePokemon[1]->state.runtime;

    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[side]));
    BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[7], MSG_TOOK_DAMAGE, Battle_GetActiveMonNickname(sActivePokemon[side]));
    if (!PortRule_SubstituteBreaks(other->substituteHp, sBattleDamage)) {
        other->substituteHp -= sBattleDamage;
        return;
    }
    other->substituteHp = 0;
    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[side]));
    BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[7], MSG_BROKE, Battle_GetActiveMonNickname(sActivePokemon[side]));
    if (other->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE) {
        other->volatileStatusFlags &= ~VOLATILE_STATUS_SUBSTITUTE;
        Battle_SetRuntimeFlags(sActivePokemon[side], 0x1000); // (the doll goes)
    }
    if (RULE_IS(CNF_SELF_HIT_SUB_BREAK_MULTIHIT, THE_CONFUSED_POKEMONS_OWN_EFFECT)) {
        hurt->moveCache.effect = 0;
    } else {
        other->moveCache.effect = 0;
    }
}

static void HurtBehindSubstitute(BattleMonRuntime* hurt) {
    hurt->volatileStatusFlags &= ~VOLATILE_STATUS_SUBSTITUTE;
    Battle_ApplyDamage();
    hurt->volatileStatusFlags |= VOLATILE_STATUS_SUBSTITUTE;
}

// hurt: about to take sBattleDamage from its own confusion. TRUE: done here, not from its Substitute
s32 PortRule_SelfHitLandsElsewhere(BattleMonRuntime* hurt, BattleMonRuntime* other) {
    if (!(hurt->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE)) {
        return FALSE;
    }
    if (RULE_IS(CNF_SELF_HIT_VS_SUBSTITUTE, OPPONENTS_SUBSTITUTE)) {
        HurtOthersSubstitute(hurt, other);
        return TRUE;
    }
    if (RULE_IS(CNF_SELF_HIT_VS_SUBSTITUTE, POKEMON_ITSELF)) {
        HurtBehindSubstitute(hurt);
        return TRUE;
    }
    return FALSE;
}

// the same for Jump Kick's crash
s32 PortRule_CrashLandsElsewhere(BattleMonRuntime* hurt, BattleMonRuntime* other) {
    if (!(hurt->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE)) {
        return FALSE;
    }
    if (RULE_IS(SUB_CRASH_AND_CONFUSION_DAMAGE, OPPONENTS_SUBSTITUTE)) {
        HurtOthersSubstitute(hurt, other);
        return TRUE;
    }
    if (RULE_IS(SUB_CRASH_AND_CONFUSION_DAMAGE, REAL_HP)) {
        HurtBehindSubstitute(hurt);
        return TRUE;
    }
    return FALSE;
}

// whether the Substitute stays out while its owner starts a move of two turns
s32 PortRule_DollStaysForCharge(s32 presentation) {
    return RULE_IS(UI_CHARGE_TURN_SUBSTITUTE, NO_THE_ANIMATION_PLAYS) &&
           (presentation == MOVE_PRESENTATION_CHARGE || presentation == MOVE_PRESENTATION_FLY_START ||
            presentation == MOVE_PRESENTATION_DIG_START);
}
